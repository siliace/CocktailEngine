#ifndef COCKTAIL_GRAPHIC_RENDERING_PIPELINE_RENDERPIPELINEINSTANCE_HPP
#define COCKTAIL_GRAPHIC_RENDERING_PIPELINE_RENDERPIPELINEINSTANCE_HPP

#include <CocktailEngine/Core/Array.hpp>

#include <CocktailEngine/Graphic/Export.hpp>
#include <CocktailEngine/Graphic/Rendering/Lighting/LightCollector.hpp>
#include <CocktailEngine/Graphic/Rendering/Pass/RenderPass.hpp>
#include <CocktailEngine/Graphic/Rendering/SceneRenderSettings.hpp>
#include <CocktailEngine/Graphic/Scene/SceneView.hpp>

#include <CocktailEngine/Renderer/Command/CommandList.hpp>
#include <CocktailEngine/Renderer/Framebuffer/Framebuffer.hpp>

namespace Ck
{
    class Camera;
    class RecordDrawContext;
    class Scene;
    class Viewport;

    /**
     * \brief A RenderPipeline bound to a scene, holding everything a frame needs
     *
     * Where a RenderPipeline only describes a strategy, an instance owns the passes that apply it to one
     * scene, the SceneViews those passes render from, and the light collector. It is what SceneViewer drives
     * every frame.
     *
     * The instance is built by RenderPipeline::CreateInstance() and offers every pass a chance to set itself
     * up through RenderPass::Init(). A pass that renders the scene from somewhere else than the viewport
     * being drawn asks for its views there, through CreateSceneView(): the scene is known for the whole
     * lifetime of the instance, so those views are created once instead of being rebuilt per frame.
     *
     * A frame is recorded in three phases, because a render pass cannot be nested in another one:
     *  - every pass prepares itself for the view being rendered,
     *  - every Offscreen pass executes, recording the render passes it needs of its own,
     *  - the viewport opens its render pass and every MainFramebuffer pass executes inside it.
     */
    class COCKTAILENGINE_GRAPHIC_API RenderPipelineInstance
    {
    public:

        /**
         * \brief Constructor
         *
         * Calls RenderPass::Init() on every pass, in order, before returning.
         *
         * \param scene The scene the instance renders
         * \param passes The passes applying the pipeline strategy, in execution order
         * \param lightCollector The collector packing the lights of a view for the shaders, may be null
         */
        RenderPipelineInstance(SharedPtr<Scene> scene, Array<UniquePtr<RenderPass>> passes, UniquePtr<LightCollector> lightCollector);

        /**
         * \brief Destructor
         */
        ~RenderPipelineInstance();

        /**
         * \brief Create a SceneView on the scene of the instance
         *
         * Meant for passes rendering the scene from a point of view of their own, and called from
         * RenderPass::Init(). The returned view is owned by the instance and stays valid as long as it does,
         * so a pass only keeps the pointer.
         *
         * \param camera The camera viewing the scene
         *
         * \return The created view
         *
         * \pre \p camera should have been added in the scene of the instance
         */
        SceneView* CreateSceneView(Camera* camera);

        /**
         * \brief Render every viewport of the scene for the current frame
         *
         * \param viewports The viewports to render, in order
         * \param commandList The command list receiving the draw commands
         * \param framebuffer The target framebuffer
         * \param drawContext The draw context shared across passes
         * \param settings Global per-frame scene settings
         */
        void Render(const Array<UniquePtr<Viewport>>& viewports, Renderer::CommandList& commandList, Renderer::Framebuffer& framebuffer,
                    RecordDrawContext& drawContext, const SceneRenderSettings& settings);

        /**
         * \brief Get the scene the instance is bound to
         *
         * \return The scene
         */
        const SharedPtr<Scene>& GetScene() const;

        /**
         * \brief Get the passes of the instance, in execution order
         *
         * \return The passes
         */
        const Array<UniquePtr<RenderPass>>& GetPasses() const;

        /**
         * \brief Get the views created by the passes of the instance
         *
         * \return The scene views
         */
        const Array<UniquePtr<SceneView>>& GetSceneViews() const;

    private:

        SharedPtr<Scene> mScene;
        UniquePtr<LightCollector> mLightCollector;
        /// Declared before the passes: a pass only holds pointers to the views it asked for, so the views
        /// have to outlive it.
        Array<UniquePtr<SceneView>> mSceneViews;
        Array<UniquePtr<RenderPass>> mPasses;
    };
}

#endif // COCKTAIL_GRAPHIC_RENDERING_PIPELINE_RENDERPIPELINEINSTANCE_HPP
