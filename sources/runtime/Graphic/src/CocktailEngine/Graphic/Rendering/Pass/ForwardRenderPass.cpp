#include <CocktailEngine/Graphic/Rendering/Pass/ForwardRenderPass.hpp>
#include <CocktailEngine/Graphic/Scene/SceneView.hpp>

namespace Ck
{
    ForwardRenderPass::ForwardRenderPass(const char* name, SharedPtr<MaterialProgramManager> materialProgramManager, RenderQueue::BlendingMode blendingMode) :
        mName(name),
        mQueue(Move(materialProgramManager), RenderPass::Mode::Default, blendingMode)
    {
        /// Nothing
    }

    void ForwardRenderPass::Prepare(SceneView& sceneView, RecordDrawContext& /*drawContext*/, const SceneRenderSettings& /*settings*/)
    {
        sceneView.AddToQueue(mQueue);
    }

    void ForwardRenderPass::Execute(Renderer::CommandList& commandList, SceneView& /*sceneView*/, RecordDrawContext& drawContext, const SceneRenderSettings& /*settings*/)
    {
        commandList.BeginDebugLabel(mName, LinearColor::White);
        mQueue.Flush(commandList, drawContext);
        commandList.EndDebugLabel();
    }

    const char* ForwardRenderPass::GetName() const
    {
        return mName;
    }

    RenderQueue& ForwardRenderPass::GetQueue()
    {
        return mQueue;
    }
}
