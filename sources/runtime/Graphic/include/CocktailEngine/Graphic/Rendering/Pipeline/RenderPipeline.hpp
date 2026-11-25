#ifndef COCKTAIL_GRAPHIC_RENDERING_PIPELINE_RENDERPIPELINE_HPP
#define COCKTAIL_GRAPHIC_RENDERING_PIPELINE_RENDERPIPELINE_HPP

#include <CocktailEngine/Core/Memory/SharedPtr.hpp>
#include <CocktailEngine/Core/Memory/UniquePtr.hpp>

#include <CocktailEngine/Graphic/Export.hpp>

namespace Ck
{
    class RenderPipelineInstance;
    class Scene;

    /**
     * \brief Describes a rendering strategy, independently of any scene
     *
     * A RenderPipeline is a template: it holds which passes run, in which order, and how the lights are
     * collected, but owns nothing that belongs to a frame or to a scene. It is the reusable half of the
     * rendering strategy, so the same pipeline can describe how to draw any number of scenes.
     *
     * The half that does hold resources is RenderPipelineInstance, obtained from CreateInstance(). An
     * instance is bound to one scene for its whole lifetime, which is what lets its passes create the
     * SceneViews they render from (shadow cascades, reflection probes...) up front rather than per frame.
     *
     * \see RenderPipelineInstance
     */
    class COCKTAILENGINE_GRAPHIC_API RenderPipeline
    {
    public:

        /**
         * \brief Virtual destructor
         */
        virtual ~RenderPipeline() = default;

        /**
         * \brief Instantiate the pipeline for a scene
         *
         * Builds the passes described by the pipeline and binds them to \p scene. Calling it twice yields two
         * independent instances: passes hold per-scene resources, so an instance is never shared.
         *
         * \param scene The scene the instance renders
         *
         * \return The newly created instance
         */
        virtual UniquePtr<RenderPipelineInstance> CreateInstance(SharedPtr<Scene> scene) = 0;
    };
}

#endif // COCKTAIL_GRAPHIC_RENDERING_PIPELINE_RENDERPIPELINE_HPP
