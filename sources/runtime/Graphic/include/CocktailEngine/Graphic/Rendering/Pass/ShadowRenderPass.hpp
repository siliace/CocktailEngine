#ifndef COCKTAIL_GRAPHIC_RENDERING_PASS_SHADOWRENDERPASS_HPP
#define COCKTAIL_GRAPHIC_RENDERING_PASS_SHADOWRENDERPASS_HPP

#include <CocktailEngine/Core/Math/Matrix/Matrix4.hpp>
#include <CocktailEngine/Core/Math/Vector/Vector3.hpp>

#include <CocktailEngine/Graphic/Material/Shading/MaterialProgramInterface.hpp>
#include <CocktailEngine/Graphic/Rendering/Pass/RenderPass.hpp>
#include <CocktailEngine/Graphic/Rendering/Queue/RenderQueue.hpp>

#include <CocktailEngine/Renderer/PixelFormat.hpp>

namespace Ck
{
    namespace Renderer
    {
        class Framebuffer;
        class RenderDevice;
        class Sampler;
        class Texture;
        class TextureView;
    }

    class MaterialProgramManager;
    class OrthographicCamera;
    class PerspectiveCamera;
    class Scene;
    class SceneView;

    /**
     * \brief Offscreen pass rendering the cascaded shadow maps of the main directional light
     *
     * The pass owns one square depth map per cascade and, for each of them, an orthographic camera placed in
     * the scene plus the SceneView looking through it. Those cameras are the single description of a cascade:
     * the box fitted to a slice of the camera frustum is written into the camera, so the view culls the
     * casters against the very box the cascade is rendered with.
     *
     * Every frame it fits the cascades to the view being rendered in Prepare(), then in Execute() renders the
     * scene depth into one map per cascade and binds the maps and their light matrices into the Viewport
     * binding domain, so the lit material shaders can sample them. Rendering its own render passes is what
     * makes it an Offscreen pass.
     *
     * The depth pass reuses the regular mesh material programs rather than a depth-only permutation set: the
     * cascade view binds its camera in the slot those programs read the view-projection matrix from.
     *
     * It is a regular RenderPass, so it is added to the pipeline through ForwardRenderPipeline::AddPass()
     * like any other stage.
     */
    class COCKTAILENGINE_GRAPHIC_API ShadowRenderPass : public RenderPass
    {
    public:

        /**
         * \brief Constructor
         *
         * \param name Human readable name of the pass
         * \param materialProgramManager Manager used to resolve the GPU programs of the depth queue
         * \param renderDevice Device used to allocate the shadow map resources
         */
        ShadowRenderPass(const char* name, SharedPtr<MaterialProgramManager> materialProgramManager, Renderer::RenderDevice* renderDevice);

        /**
         * \brief Destructor
         */
        ~ShadowRenderPass() override;

        /**
         * \copydoc RenderPass::Init
         *
         * Creates the orthographic camera and the SceneView of every cascade the settings can ask for. They
         * are all created here because the cascade count is a per-frame setting while a camera and a view
         * belong to the scene, which only the instance knows.
         */
        void Init(RenderPipelineInstance& pipelineInstance) override;

        /**
         * \copydoc RenderPass::Prepare
         */
        void Prepare(SceneView& sceneView, RecordDrawContext& drawContext, const SceneRenderSettings& settings) override;

        /**
         * \copydoc RenderPass::Execute
         */
        void Execute(Renderer::CommandList& commandList, SceneView& sceneView, RecordDrawContext& drawContext, const SceneRenderSettings& settings) override;

        /**
         * \copydoc RenderPass::GetScope
         */
        Scope GetScope() const override;

        /**
         * \copydoc RenderPass::GetName
         */
        const char* GetName() const override;

    private:

        /**
         * \brief Layout of the shadow uniform block bound to the Viewport domain
         *
         * Must stay in sync with the `ShadowInfo` uniform block declared in the lit shaders.
         */
        struct ShadowUniforms
        {
            Matrix4<float> LightViewProjection[MaxShadowCascadeCount]; /*!< Light clip matrices (already transposed for GLSL) */
            float SplitDepths[MaxShadowCascadeCount];                  /*!< View-space far distance of each cascade */
            Vector3<float> LightDirection;                             /*!< Normalized direction the light travels towards */
            float NormalBias;                                          /*!< Depth comparison bias applied in the shader */
            int CascadeCount;                                          /*!< Number of active cascades */
            int Enabled;                                               /*!< 1 if shadows are enabled, 0 otherwise */
            float __Padding[2];
        };

        /**
         * \brief One slice of the view frustum, with what it takes to render it
         */
        struct Cascade
        {
            OrthographicCamera* Camera = nullptr;              /*!< Box the cascade is rendered with, owned by the scene */
            SceneView* View = nullptr;                         /*!< View through that camera, owned by the pipeline instance */
            SharedPtr<Renderer::Framebuffer> Framebuffer;      /*!< Layer of the shadow map the cascade renders into */
        };

        /**
         * \brief (Re)create the depth texture, views and framebuffers for the requested configuration
         *
         * \param cascadeCount Number of layers, hence of cascades, the shadow map holds
         * \param resolution Side, in texels, of each square layer
         */
        void EnsureResources(unsigned int cascadeCount, unsigned int resolution);

        /**
         * \brief Point a cascade camera at the slice of the view frustum it covers
         *
         * Fits a box to the bounding sphere of the slice and writes it into the camera of the cascade, as a
         * position, an orientation facing the light, a lateral area and a depth range.
         *
         * \param cascade The cascade to fit
         * \param camera The camera the cascades are derived from
         * \param lightDirection Normalized direction the light travels towards
         * \param nearSplit View-space near distance of the cascade
         * \param farSplit View-space far distance of the cascade
         */
        static void FitCascade(const Cascade& cascade, const PerspectiveCamera& camera, const Vector3<float>& lightDirection, float nearSplit, float farSplit);

        const char* mName;
        Renderer::RenderDevice* mRenderDevice;
        SharedPtr<Scene> mScene;
        RenderQueue mQueue;
        Cascade mCascades[MaxShadowCascadeCount];
        unsigned int mCascadeCount;
        unsigned int mResolution;
        bool mEnabled;
        PixelFormat mFormat;
        SharedPtr<Renderer::Sampler> mSampler;
        SharedPtr<Renderer::Texture> mTexture;
        SharedPtr<Renderer::TextureView> mTextureView;
        ShadowUniforms mUniforms;
    };
}

#endif // COCKTAIL_GRAPHIC_RENDERING_PASS_SHADOWRENDERPASS_HPP
