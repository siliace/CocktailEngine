#include <CocktailEngine/Graphic/Rendering/Pipeline/RenderPipelineInstance.hpp>
#include <CocktailEngine/Graphic/Rendering/Queue/RecordDrawContext.hpp>
#include <CocktailEngine/Graphic/Rendering/Viewport.hpp>
#include <CocktailEngine/Graphic/Scene/Scene.hpp>

namespace Ck
{
    RenderPipelineInstance::RenderPipelineInstance(SharedPtr<Scene> scene, Array<UniquePtr<RenderPass>> passes, UniquePtr<LightCollector> lightCollector) :
        mScene(Move(scene)),
        mLightCollector(Move(lightCollector)),
        mPasses(Move(passes))
    {
        // The scene is known from here on, which is the whole point of an instance: a pass that renders it
        // from a point of view of its own can create that view now, once, instead of per frame.
        for (const UniquePtr<RenderPass>& pass : mPasses)
            pass->Init(*this);
    }

    RenderPipelineInstance::~RenderPipelineInstance()
    {
        // Released before the views they were given, which is also the declaration order, so that a pass
        // never outlives what it points to.
        mPasses.Clear();
    }

    SceneView* RenderPipelineInstance::CreateSceneView(Camera* camera)
    {
        return mSceneViews.Emplace(MakeUnique<SceneView>(mScene.Get(), camera)).Get();
    }

    void RenderPipelineInstance::Render(const Array<UniquePtr<Viewport>>& viewports, Renderer::CommandList& commandList, Renderer::Framebuffer& framebuffer,
                                        RecordDrawContext& drawContext, const SceneRenderSettings& settings)
    {
        struct SceneInfo
        {
            float AmbientFactor;
        };

        SceneInfo sceneInfo;
        sceneInfo.AmbientFactor = settings.AmbientFactor;
        drawContext.BindData(ShaderBindingDomain::Scene, SceneBindingSlots::SceneInfo, Renderer::BufferUsageFlagBits::Uniform, 0, sizeof(SceneInfo), &sceneInfo);

        bool needClean = true;
        for (const UniquePtr<Viewport>& viewport : viewports)
        {
            commandList.BeginDebugLabel("Viewport", LinearColor::Red);

            SceneView* sceneView = viewport->GetSceneView();
            sceneView->Update();

            if (mLightCollector)
                mLightCollector->Collect(*sceneView, drawContext);

            for (const UniquePtr<RenderPass>& pass : mPasses)
                pass->Prepare(*sceneView, drawContext, settings);

            // Offscreen passes (shadow maps, pre-passes...) record their own render passes and must run before
            // the viewport's main render pass is opened, as render passes cannot be nested.
            for (const UniquePtr<RenderPass>& pass : mPasses)
            {
                if (pass->GetScope() == RenderPass::Scope::Offscreen)
                    pass->Execute(commandList, *sceneView, drawContext, settings);
            }

            viewport->Bind(commandList, framebuffer, drawContext, needClean);
            needClean = false;

            // MainFramebuffer passes draw into the now-bound viewport framebuffer.
            for (const UniquePtr<RenderPass>& pass : mPasses)
            {
                if (pass->GetScope() == RenderPass::Scope::MainFramebuffer)
                    pass->Execute(commandList, *sceneView, drawContext, settings);
            }

            commandList.EndRenderPass();
            commandList.EndDebugLabel();
        }
    }

    const SharedPtr<Scene>& RenderPipelineInstance::GetScene() const
    {
        return mScene;
    }

    const Array<UniquePtr<RenderPass>>& RenderPipelineInstance::GetPasses() const
    {
        return mPasses;
    }

    const Array<UniquePtr<SceneView>>& RenderPipelineInstance::GetSceneViews() const
    {
        return mSceneViews;
    }
}
