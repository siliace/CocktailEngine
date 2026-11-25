#include <CocktailEngine/Graphic/Rendering/Lighting/DefaultLightCollector.hpp>
#include <CocktailEngine/Graphic/Rendering/Pass/ForwardRenderPass.hpp>
#include <CocktailEngine/Graphic/Rendering/Pass/ShadowRenderPass.hpp>
#include <CocktailEngine/Graphic/Rendering/Pipeline/ForwardRenderPipeline.hpp>
#include <CocktailEngine/Graphic/Rendering/Pipeline/RenderPipelineInstance.hpp>

namespace Ck
{
    ForwardRenderPipeline::ForwardRenderPipeline(SharedPtr<MaterialProgramManager> materialProgramManager, Renderer::RenderDevice* renderDevice) :
        mLightCollectorFactory([]() -> UniquePtr<LightCollector> {
            return MakeUnique<DefaultLightCollector>();
        })
    {
        mPassFactories.Add([materialProgramManager, renderDevice]() -> UniquePtr<RenderPass> {
            // An Offscreen pass: the instance runs it before opening the main render pass.
            return MakeUnique<ShadowRenderPass>("Shadows", materialProgramManager, renderDevice);
        });

        mPassFactories.Add([materialProgramManager]() -> UniquePtr<RenderPass> {
            return MakeUnique<ForwardRenderPass>("Opaque", materialProgramManager, RenderQueue::BlendingMode::Opaque);
        });

        mPassFactories.Add([materialProgramManager]() -> UniquePtr<RenderPass> {
            return MakeUnique<ForwardRenderPass>("Transparent", materialProgramManager, RenderQueue::BlendingMode::Transparent);
        });
    }

    void ForwardRenderPipeline::AddPass(RenderPassFactory passFactory)
    {
        mPassFactories.Add(Move(passFactory));
    }

    void ForwardRenderPipeline::SetLightCollector(LightCollectorFactory lightCollectorFactory)
    {
        mLightCollectorFactory = Move(lightCollectorFactory);
    }

    UniquePtr<RenderPipelineInstance> ForwardRenderPipeline::CreateInstance(SharedPtr<Scene> scene)
    {
        Array<UniquePtr<RenderPass>> passes;
        passes.Reserve(mPassFactories.GetSize());
        for (const RenderPassFactory& passFactory : mPassFactories)
            passes.Add(passFactory());

        UniquePtr<LightCollector> lightCollector;
        if (mLightCollectorFactory)
            lightCollector = mLightCollectorFactory();

        return MakeUnique<RenderPipelineInstance>(Move(scene), Move(passes), Move(lightCollector));
    }
}
