#include <algorithm>
#include <cassert>
#include <cmath>

#include <CocktailEngine/Core/Math/Matrix/Matrix3.hpp>

#include <CocktailEngine/Graphic/Rendering/Pass/ShadowRenderPass.hpp>
#include <CocktailEngine/Graphic/Rendering/Pipeline/RenderPipelineInstance.hpp>
#include <CocktailEngine/Graphic/Rendering/Queue/RecordDrawContext.hpp>
#include <CocktailEngine/Graphic/Scene/Camera/OrhtographicCamera.hpp>
#include <CocktailEngine/Graphic/Scene/Camera/PerspectiveCamera.hpp>
#include <CocktailEngine/Graphic/Scene/Light/DirectionalLight.hpp>
#include <CocktailEngine/Graphic/Scene/Light/Light.hpp>
#include <CocktailEngine/Graphic/Scene/Scene.hpp>
#include <CocktailEngine/Graphic/Scene/SceneView.hpp>

#include <CocktailEngine/Renderer/Command/CommandList.hpp>
#include <CocktailEngine/Renderer/Command/RenderPassBeginInfo.hpp>
#include <CocktailEngine/Renderer/Framebuffer/Framebuffer.hpp>
#include <CocktailEngine/Renderer/Framebuffer/FramebufferCreateInfo.hpp>
#include <CocktailEngine/Renderer/RenderDevice.hpp>
#include <CocktailEngine/Renderer/Texture/Sampler.hpp>
#include <CocktailEngine/Renderer/Texture/SamplerCreateInfo.hpp>
#include <CocktailEngine/Renderer/Texture/Texture.hpp>
#include <CocktailEngine/Renderer/Texture/TextureCreateInfo.hpp>
#include <CocktailEngine/Renderer/Texture/TextureSubResource.hpp>
#include <CocktailEngine/Renderer/Texture/TextureView.hpp>
#include <CocktailEngine/Renderer/Texture/TextureViewCreateInfo.hpp>

namespace Ck
{
    namespace
    {
        /**
         * \brief Finds a depth format usable both as attachment and sampled texture
         */
        PixelFormat SelectShadowFormat(const Renderer::RenderDevice& renderDevice)
        {
            const Renderer::TextureUsageFlags required = Renderer::TextureUsageFlagBits::Attachment | Renderer::TextureUsageFlagBits::Sampled;
            for (unsigned int depthBits : { 32u, 24u, 16u })
            {
                PixelFormat format = PixelFormat::DepthStencil(depthBits, 0);
                if ((renderDevice.GetTextureFormatSupport(format, Renderer::MemoryType::Static) & required) == required)
                    return format;
            }

            // Fall back on a depth-stencil format if a depth-only one is not sampleable
            for (unsigned int depthBits : { 24u, 32u })
            {
                PixelFormat format = PixelFormat::DepthStencil(depthBits, 8);
                if ((renderDevice.GetTextureFormatSupport(format, Renderer::MemoryType::Static) & required) == required)
                    return format;
            }

            return PixelFormat::Undefined();
        }

        /**
         * \brief Vulkan-style clip space conversion matching the one hard-coded in the mesh vertex shaders
         *
         * The lit/unlit mesh shaders flip Y and remap Z from [-1, 1] to [0, 1] after multiplying by
         * `cameraInfo.viewProjection`. Because the depth pass reuses those shaders, the matrix we store for
         * sampling must embed the exact same conversion so that both passes agree on the clip coordinates.
         */
        Matrix4<float> MakeVulkanClipMatrix()
        {
            Matrix4<float> clip = Matrix4<float>::Identity();
            clip.At(1, 1) = -1.f;        // gl_Position.y = -gl_Position.y
            clip.At(2, 2) = 0.5f;        // gl_Position.z = (z + w) / 2
            clip.At(2, 3) = 0.5f;
            return clip;
        }

        /**
         * \brief Finds the light the cascades are rendered for
         *
         * The first directional light of the view, as only one set of cascades is maintained.
         */
        const DirectionalLight* FindShadowCastingLight(const SceneView& sceneView)
        {
            for (const Light* light : sceneView.GetLights())
            {
                if (light->GetType() == Light::Type::Directional)
                    return static_cast<const DirectionalLight*>(light);
            }

            return nullptr;
        }
    }

    ShadowRenderPass::ShadowRenderPass(const char* name, SharedPtr<MaterialProgramManager> materialProgramManager, Renderer::RenderDevice* renderDevice) :
        mName(name),
        mRenderDevice(renderDevice),
        mQueue(Move(materialProgramManager), RenderPass::Mode::Shadow, RenderQueue::BlendingMode::Opaque),
        mCascadeCount(0),
        mResolution(0),
        mEnabled(false),
        mFormat(PixelFormat::Undefined()),
        mUniforms{}
    {
        Renderer::SamplerCreateInfo samplerCreateInfo;
        samplerCreateInfo.MagFilter = Renderer::Filter::Linear;
        samplerCreateInfo.MinFilter = Renderer::Filter::Linear;
        samplerCreateInfo.MipmapMode = Renderer::SamplerMipmapMode::Nearest;
        samplerCreateInfo.AddressModeU = Renderer::SamplerAddressMode::ClampToEdge;
        samplerCreateInfo.AddressModeV = Renderer::SamplerAddressMode::ClampToEdge;
        samplerCreateInfo.AddressModeW = Renderer::SamplerAddressMode::ClampToEdge;
        samplerCreateInfo.Name = "CascadedShadowMapSampler";
        mSampler = mRenderDevice->CreateSampler(samplerCreateInfo);
    }

    ShadowRenderPass::~ShadowRenderPass()
    {
        // Init put the cascade cameras in the scene, and the scene outlives the pass: taking them back out is
        // up to the pass, or a pipeline instance replaced at runtime would leave them behind.
        if (mScene)
        {
            for (const Cascade& cascade : mCascades)
            {
                if (cascade.Camera)
                    mScene->RemoveCamera(cascade.Camera);
            }
        }
    }

    void ShadowRenderPass::Init(RenderPipelineInstance& pipelineInstance)
    {
        mScene = pipelineInstance.GetScene();

        // Every cascade the settings can ask for gets its camera and its view now. The count is a per-frame
        // setting, while a camera belongs to the scene and a view to the instance, so they cannot be created
        // while a frame is being recorded. Unused cascades simply never render.
        static_assert(MaxShadowCascadeCount == 4, "There has to be one cascade camera name per cascade");
        const String cascadeCameraNames[MaxShadowCascadeCount] = {
            CK_TEXT("ShadowCascade0"),
            CK_TEXT("ShadowCascade1"),
            CK_TEXT("ShadowCascade2"),
            CK_TEXT("ShadowCascade3"),
        };

        // Placeholder box: Prepare() fits it to the slice of the view frustum the cascade covers.
        Rectangle<float> area(-1.f, -1.f, 2.f, 2.f);
        Vector2<float> zBounds(0.f, 1.f);

        for (unsigned int i = 0; i < MaxShadowCascadeCount; i++)
        {
            mCascades[i].Camera = OrthographicCamera::Create(mScene, cascadeCameraNames[i], area, zBounds);
            mCascades[i].View = pipelineInstance.CreateSceneView(mCascades[i].Camera);
        }
    }

    void ShadowRenderPass::Prepare(SceneView& sceneView, RecordDrawContext& /*drawContext*/, const SceneRenderSettings& settings)
    {
        // The cascades render through views of their own, which only Init() can create.
        assert(mScene && mCascades[0].View);

        mUniforms = ShadowUniforms{};
        mCascadeCount = std::clamp<unsigned int>(settings.ShadowCascadeCount, 1u, MaxShadowCascadeCount);

        // Cascades are slices of a perspective frustum lit by a directional light. Without either, the pass
        // has nothing to fit, but it still owns the bindings the lit shaders read, so it clears its maps and
        // reports shadows as off rather than leaving those bindings unwritten.
        const DirectionalLight* directionalLight = FindShadowCastingLight(sceneView);
        const PerspectiveCamera* camera = dynamic_cast<const PerspectiveCamera*>(sceneView.GetCamera());
        mEnabled = settings.EnableShadows && directionalLight != nullptr && camera != nullptr;

        EnsureResources(mCascadeCount, std::max(256u, settings.ShadowMapResolution));
        if (!mEnabled)
            return;

        Vector3<float> lightDirection = directionalLight->GetDirection().Normalized();

        // Compute the view-space split distances using the Practical Split Scheme (blend of logarithmic and uniform).
        Vector2<float> cameraZBounds = camera->GetZBounds();
        float nearClip = cameraZBounds.X();
        float farClip = cameraZBounds.Y();
        float range = farClip - nearClip;
        float ratio = farClip / nearClip;
        float lambda = std::clamp(settings.ShadowSplitLambda, 0.f, 1.f);

        float splitDistances[MaxShadowCascadeCount];
        for (unsigned int i = 0; i < mCascadeCount; i++)
        {
            float p = static_cast<float>(i + 1) / static_cast<float>(mCascadeCount);
            float logSplit = nearClip * std::pow(ratio, p);
            float uniformSplit = nearClip + range * p;
            splitDistances[i] = lambda * logSplit + (1.f - lambda) * uniformSplit;
        }

        Matrix4<float> clipConversion = MakeVulkanClipMatrix();

        float lastSplit = nearClip;
        for (unsigned int i = 0; i < mCascadeCount; i++)
        {
            const Cascade& cascade = mCascades[i];

            float splitFar = splitDistances[i];
            FitCascade(cascade, *camera, lightDirection, lastSplit, splitFar);
            lastSplit = splitFar;

            // The cascade box is now in its camera, so the view culls the casters against the very box the
            // cascade will be rendered with.
            cascade.View->Update();

            Matrix4<float> lightMatrix = cascade.Camera->ComputeProjectionViewMatrix();
            mUniforms.LightViewProjection[i] = (clipConversion * lightMatrix).Transpose();
            mUniforms.SplitDepths[i] = splitFar;
        }

        mUniforms.CascadeCount = static_cast<int>(mCascadeCount);
        mUniforms.Enabled = 1;
        mUniforms.LightDirection = lightDirection;
        mUniforms.NormalBias = settings.ShadowNormalBias;
    }

    void ShadowRenderPass::Execute(Renderer::CommandList& commandList, SceneView& /*sceneView*/, RecordDrawContext& drawContext, const SceneRenderSettings& settings)
    {
        commandList.BeginDebugLabel(mName, LinearColor::Green);

        commandList.EnableDepthTest(true);
        commandList.EnableDepthWrite(true);
        commandList.EnableDepthBias(true);
        commandList.SetDepthBias(settings.ShadowDepthBiasConstant, 0.f, settings.ShadowDepthBiasSlope);

        for (unsigned int i = 0; i < mCascadeCount; i++)
        {
            const Cascade& cascade = mCascades[i];

            Renderer::RenderPassBeginInfo renderPassBeginInfo;
            renderPassBeginInfo.Mode = Renderer::RenderPassMode::Clear;
            renderPassBeginInfo.TargetFramebuffer = cascade.Framebuffer.Get();
            renderPassBeginInfo.DepthClearValue = 1.f;
            commandList.BeginRenderPass(renderPassBeginInfo);

            Renderer::Viewport viewport;
            viewport.X = 0.f;
            viewport.Y = 0.f;
            viewport.Width = static_cast<float>(mResolution);
            viewport.Height = static_cast<float>(mResolution);
            viewport.MinDepth = 0.f;
            viewport.MaxDepth = 1.f;
            commandList.SetViewport(viewport);

            Renderer::Scissor scissor;
            scissor.Position.Width = 0;
            scissor.Position.Height = 0;
            scissor.Size.Width = mResolution;
            scissor.Size.Height = mResolution;
            commandList.SetScissor(scissor);

            // The maps are cleared even with shadows off: the lit shaders keep sampling the texture, so it has
            // to hold a defined depth, and the fully lit 1.0 the clear writes is the one to hold.
            if (mEnabled)
            {
                // The depth pass reuses the regular mesh programs, so the cascade view binds its camera in the
                // slot they read the view-projection matrix from.
                cascade.View->Bind(drawContext);

                mQueue.Clear();
                cascade.View->AddToQueue(mQueue);
                mQueue.Flush(commandList, drawContext);
            }

            commandList.EndRenderPass();
        }

        commandList.EnableDepthBias(false);

        commandList.EndDebugLabel();

        // Bind the shadow resources into the Viewport domain so the lit shaders can sample them.
        drawContext.BindData(ShaderBindingDomain::Viewport, ViewportBindingSlots::ShadowInfo, Renderer::BufferUsageFlagBits::Uniform, 0, sizeof(ShadowUniforms), &mUniforms);
        drawContext.BindTextureSampler(ShaderBindingDomain::Viewport, ViewportBindingSlots::ShadowMaps, mTextureView.Get(), mSampler.Get());
    }

    RenderPass::Scope ShadowRenderPass::GetScope() const
    {
        return Scope::Offscreen;
    }

    const char* ShadowRenderPass::GetName() const
    {
        return mName;
    }

    void ShadowRenderPass::EnsureResources(unsigned int cascadeCount, unsigned int resolution)
    {
        if (mFormat == PixelFormat::Undefined())
            mFormat = SelectShadowFormat(*mRenderDevice);

        if (mResolution == resolution && mTexture && mTexture->GetArrayLayerCount() == cascadeCount)
            return;

        Renderer::TextureCreateInfo textureCreateInfo;
        textureCreateInfo.Type = Renderer::TextureType::e2D;
        textureCreateInfo.Format = mFormat;
        textureCreateInfo.ArrayLayerCount = cascadeCount;
        textureCreateInfo.Size = MakeExtent(MakeExtent(resolution, resolution), 1u);
        textureCreateInfo.Usage = Renderer::TextureUsageFlagBits::Attachment | Renderer::TextureUsageFlagBits::Sampled;
        textureCreateInfo.Name = "CascadedShadowMap";
        mTexture = mRenderDevice->CreateTexture(textureCreateInfo);

        Renderer::TextureViewCreateInfo viewCreateInfo;
        viewCreateInfo.Source = mTexture;
        viewCreateInfo.Type = Renderer::TextureViewType::e2DArray;
        viewCreateInfo.Name = "CascadedShadowMapView";
        mTextureView = mRenderDevice->CreateTextureView(viewCreateInfo);

        for (unsigned int i = 0; i < MaxShadowCascadeCount; i++)
        {
            if (i >= cascadeCount)
            {
                mCascades[i].Framebuffer.Reset(nullptr);
                continue;
            }

            Renderer::TextureSubResource subResource = Renderer::TextureSubResource::OneLayerOneLevel(i, 0);

            Renderer::TextureViewCreateInfo attachmentViewCreateInfo;
            attachmentViewCreateInfo.Source = mTexture;
            attachmentViewCreateInfo.SubResource = &subResource;
            attachmentViewCreateInfo.Type = Renderer::TextureViewType::e2D;
            attachmentViewCreateInfo.Name = "CascadedShadowMapView";
            SharedPtr<Renderer::TextureView> framebufferAttachment = mRenderDevice->CreateTextureView(attachmentViewCreateInfo);

            Renderer::FramebufferCreateInfo framebufferCreateInfo;
            framebufferCreateInfo.Samples = Renderer::RasterizationSamples::e1;
            framebufferCreateInfo.ColorAttachmentCount = 0;
            framebufferCreateInfo.DepthStencilAttachment = framebufferAttachment;
            framebufferCreateInfo.Name = "CascadedShadowMapFramebuffer";
            mCascades[i].Framebuffer = mRenderDevice->CreateFramebuffer(framebufferCreateInfo);
        }

        mResolution = resolution;
    }

    void ShadowRenderPass::FitCascade(const Cascade& cascade, const PerspectiveCamera& camera, const Vector3<float>& lightDirection, float nearSplit, float farSplit)
    {
        // Build a perspective frustum restricted to the [nearSplit, farSplit] slice, then extract its world-space corners.
        Frustum<float> sliceFrustum = Frustum<float>::Perspective(camera.GetFov(), camera.GetAspectRatio(), Vector2<float>(nearSplit, farSplit), camera.GetPosition(),
                                                                  -camera.GetFront(), camera.GetRight(), camera.GetUp());

        Vector3<float> corners[8];
        Vector3<float> center(0.f, 0.f, 0.f);
        for (std::size_t i = 0; i < 8; i++)
        {
            corners[i] = sliceFrustum.GetVertex(i);
            center += corners[i];
        }
        center /= 8.f;

        // Bounding sphere radius of the slice. Using the sphere keeps the cascade size stable under camera rotation,
        // which removes most of the shimmering that a raw AABB fit would introduce.
        float radius = 0.f;
        for (const Vector3<float>& corner : corners)
            radius = std::max(radius, Vector3<float>::DistanceBetween(corner, center));
        radius = std::ceil(radius * 16.f) / 16.f;

        // Orthonormal basis of the cascade camera. An engine camera looks down its own -Z, so its Z axis is
        // the direction the light comes from, and the two others are picked to go with it.
        Vector3<float> front = lightDirection.Normalized();

        Vector3<float> up = Vector3<float>::Up();
        if (std::abs(Vector3<float>::DotProduct(front, up)) > 0.99f)
            up = Vector3<float>::Right();

        Vector3<float> right = Vector3<float>::CrossProduct(front, up).Normalized();
        up = Vector3<float>::CrossProduct(right, front);

        Matrix3<float> basis;
        basis.SetColumn(0, right);
        basis.SetColumn(1, up);
        basis.SetColumn(2, -front);

        // The eye sits one radius behind the slice, so the depth range extends on the near side far enough to
        // catch the occluders standing between the light and the slice.
        Transformation transformation(center - front * radius, Quaternion<float>::FromMatrix(basis), Vector3<float>::Unit());
        cascade.Camera->SetLocalTransformation(transformation);

        // Box tightly fitting the bounding sphere, centred on the eye laterally so that the frustum the view
        // culls against and the projection the cascade is rendered with describe the same volume.
        cascade.Camera->SetArea(Rectangle<float>(-radius, -radius, 2.f * radius, 2.f * radius));
        cascade.Camera->SetZBounds(Vector2<float>(0.f, 2.f * radius));
    }
}
