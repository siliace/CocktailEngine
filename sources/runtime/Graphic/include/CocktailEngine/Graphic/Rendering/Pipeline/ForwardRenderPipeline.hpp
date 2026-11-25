#ifndef COCKTAIL_GRAPHIC_RENDERING_PIPELINE_FORWARDRENDERPIPELINE_HPP
#define COCKTAIL_GRAPHIC_RENDERING_PIPELINE_FORWARDRENDERPIPELINE_HPP

#include <functional>

#include <CocktailEngine/Core/Array.hpp>

#include <CocktailEngine/Graphic/Rendering/Lighting/LightCollector.hpp>
#include <CocktailEngine/Graphic/Rendering/Pass/RenderPass.hpp>
#include <CocktailEngine/Graphic/Rendering/Pipeline/RenderPipeline.hpp>

namespace Ck
{
    class MaterialProgramManager;

    namespace Renderer
    {
        class RenderDevice;
    }

    /**
     * \brief Default forward rendering pipeline
     *
     * Describes a shadow pass, an opaque pass and a transparent pass, in that order, lit by a
     * DefaultLightCollector. The shadow pass is only described when a render device is available to allocate
     * its maps.
     *
     * Being a template, the pipeline holds no pass of its own: it holds how to build them, and builds a fresh
     * set for every scene it is instantiated for. Extra stages are therefore appended as factories through
     * AddPass() rather than as passes, since the same pipeline may serve several scenes and a pass belongs to
     * exactly one.
     */
    class COCKTAILENGINE_GRAPHIC_API ForwardRenderPipeline : public RenderPipeline
    {
    public:

        /**
         * \brief Builds one pass of the pipeline for a scene being instantiated
         */
        using RenderPassFactory = std::function<UniquePtr<RenderPass>()>;

        /**
         * \brief Builds the light collector of a scene being instantiated
         */
        using LightCollectorFactory = std::function<UniquePtr<LightCollector>()>;

        /**
         * \brief Describe the default forward pipeline (shadow + opaque + transparent passes)
         *
         * \param materialProgramManager Manager used to resolve GPU programs
         * \param renderDevice Device used to allocate the cascaded shadow map resources. When null, shadow
         *                     mapping is disabled and the pipeline describes the two forward passes only.
         */
        explicit ForwardRenderPipeline(SharedPtr<MaterialProgramManager> materialProgramManager, Renderer::RenderDevice* renderDevice = nullptr);

        /**
         * \brief Append a custom pass at the end of the pipeline
         *
         * \param passFactory Builds the pass, once per instance of the pipeline
         */
        void AddPass(RenderPassFactory passFactory);

        /**
         * \brief Replace the light collector used by the pipeline
         *
         * \param lightCollectorFactory Builds the collector, once per instance of the pipeline. A null factory
         *                              leaves the instances without a collector.
         */
        void SetLightCollector(LightCollectorFactory lightCollectorFactory);

        /**
         * \copydoc RenderPipeline::CreateInstance
         */
        UniquePtr<RenderPipelineInstance> CreateInstance(SharedPtr<Scene> scene) override;

    private:

        Array<RenderPassFactory> mPassFactories;
        LightCollectorFactory mLightCollectorFactory;
    };
}

#endif // COCKTAIL_GRAPHIC_RENDERING_PIPELINE_FORWARDRENDERPIPELINE_HPP
