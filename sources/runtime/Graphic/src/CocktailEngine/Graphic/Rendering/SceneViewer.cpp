#include <CocktailEngine/Graphic/Rendering/Engine/GraphicEngine.hpp>
#include <CocktailEngine/Graphic/Rendering/HeadlessSceneViewer.hpp>
#include <CocktailEngine/Graphic/Rendering/Pipeline/ForwardRenderPipeline.hpp>
#include <CocktailEngine/Graphic/Scene/Scene.hpp>

#include <CocktailEngine/Renderer/Context/RenderContext.hpp>
#include <CocktailEngine/Renderer/RenderDevice.hpp>

namespace Ck
{
    void SceneViewer::AttachViewport(UniquePtr<Viewport> viewport)
    {
        mViewports.Add(Move(viewport));
    }

    void SceneViewer::Render()
    {
        if (!mRenderPipelineInstance)
            return;

        SharedPtr<GraphicEngine> graphicEngine = mScene->GetGraphicEngine();
        Renderer::Framebuffer* framebuffer = AcquireNextFramebuffer(*graphicEngine->GetRenderContext());
        if (!framebuffer)
            return;

        Renderer::CommandListCreateInfo commandListCreateInfo;
        commandListCreateInfo.Usage = Renderer::CommandListUsageBits::Graphic;
        Renderer::CommandList* commandList = graphicEngine->GetRenderContext()->CreateCommandList(commandListCreateInfo);

        commandList->Begin(nullptr);
        mDrawContext.Reset();

        mRenderPipelineInstance->Render(mViewports, *commandList, *framebuffer, mDrawContext, mRenderSettings);

        commandList->End();

        graphicEngine->GetRenderContext()->SubmitCommandLists(Renderer::CommandQueueType::Graphic, 1, &commandList, nullptr);

        mOnRendered.Emit(*graphicEngine->GetRenderContext(), *framebuffer);
    }

    SceneViewer::SceneViewer(SharedPtr<Scene> scene) :
        mScene(Move(scene)),
        mDrawContext(*mScene->GetGraphicEngine()->GetRenderContext())
    {
        SetRenderPipeline(MakeUnique<ForwardRenderPipeline>(mScene->GetGraphicEngine()->GetMaterialProgramManager(), mScene->GetGraphicEngine()->GetRenderDevice()));
    }

    SharedPtr<Scene> SceneViewer::GetScene() const
    {
        return mScene;
    }

    SceneRenderSettings& SceneViewer::GetRenderSettings()
    {
        return mRenderSettings;
    }

    const SceneRenderSettings& SceneViewer::GetRenderSettings() const
    {
        return mRenderSettings;
    }

    void SceneViewer::SetRenderPipeline(UniquePtr<RenderPipeline> pipeline)
    {
        // The previous instance is released before the new one is built: its passes put resources in the
        // scene, and only one set of them is meant to be there at a time.
        mRenderPipelineInstance.Reset();
        mRenderPipeline = Move(pipeline);

        if (mRenderPipeline)
            mRenderPipelineInstance = mRenderPipeline->CreateInstance(mScene);
    }

    RenderPipeline* SceneViewer::GetRenderPipeline() const
    {
        return mRenderPipeline.Get();
    }

    RenderPipelineInstance* SceneViewer::GetRenderPipelineInstance() const
    {
        return mRenderPipelineInstance.Get();
    }

    Signal<Renderer::RenderContext&, Renderer::Framebuffer&>& SceneViewer::OnRendered()
    {
        return mOnRendered;
    }
}
