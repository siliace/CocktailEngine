#ifndef COCKTAIL_GRAPHIC_RENDERING_PASS_RENDERPASS_HPP
#define COCKTAIL_GRAPHIC_RENDERING_PASS_RENDERPASS_HPP

#include <CocktailEngine/Graphic/Export.hpp>
#include <CocktailEngine/Graphic/Rendering/SceneRenderSettings.hpp>

#include <CocktailEngine/Renderer/Command/CommandList.hpp>

namespace Ck
{
    class RecordDrawContext;
    class RenderPipelineInstance;
    class SceneView;

    /**
     * \brief A single stage of a rendering pipeline
     *
     * A RenderPass encapsulates everything needed to render one logical step of a
     * frame (an opaque pass, a transparent pass, a depth pre-pass, a shadow pass,
     * a post-process pass, etc.).
     *
     * A pass belongs to one RenderPipelineInstance, hence to one scene, and its life
     * is split in three phases:
     *  - Init(): create what the pass needs from the scene, the SceneViews it renders
     *    from in particular. Called once, when the instance is built.
     *  - Prepare(): gather the renderables / state the pass needs for the frame.
     *  - Execute(): record the actual draw commands into the command list.
     *
     * Prepare() and Execute() are kept apart so a pipeline instance can prepare every
     * pass before executing any of them.
     *
     * Implementing a new rendering step is now a matter of adding a RenderPass
     * subclass instead of modifying SceneViewer.
     */
    class COCKTAILENGINE_GRAPHIC_API RenderPass
    {
    public:

        enum class Mode
        {
            Default,
            Shadow
        };

        /**
         * \brief Describes when a pass runs relative to the viewport's main render pass
         *
         * A frame opens a single render pass on the viewport framebuffer to draw the scene. Passes that
         * need to render into their own framebuffers (shadow maps, depth pre-pass targets, post-process
         * intermediates...) cannot run while that render pass is open, because render passes cannot be
         * nested. The pipeline therefore executes every Offscreen pass before opening the main render
         * pass, then every MainFramebuffer pass inside it.
         */
        enum class Scope
        {
            Offscreen,       /*!< The pass records its own render passes and must run before the main one */
            MainFramebuffer, /*!< The pass draws into the already-bound viewport framebuffer */
        };

        /**
         * \brief Virtual destructor
         */
        virtual ~RenderPass() = default;

        /**
         * \brief Bind the pass to the scene it will render
         *
         * Called once, while \p pipelineInstance is being built, before any frame is recorded. This is where a
         * pass creates the SceneViews it renders from, through RenderPipelineInstance::CreateSceneView(): a
         * view needs a scene, and the scene is only known once the pipeline has been instantiated.
         *
         * A pass that renders the view of the viewport it is given receives it in Prepare() and Execute() and
         * has nothing to create here, which is why the default implementation does nothing.
         *
         * \param pipelineInstance The instance the pass belongs to
         */
        virtual void Init(RenderPipelineInstance& pipelineInstance)
        {
        }

        /**
         * \brief Gather the data required by the pass for the current view
         *
         * Called once per viewport before Execute(). Implementations typically
         * collect the visible renderables of \p sceneView into an internal queue.
         *
         * \param sceneView The scene view being rendered
         * \param drawContext The draw context shared across passes
         * \param settings The per-frame scene render settings
         */
        virtual void Prepare(SceneView& sceneView, RecordDrawContext& drawContext, const SceneRenderSettings& settings) = 0;

        /**
         * \brief Record the draw commands of the pass
         *
         * \param commandList The command list receiving the draw commands
         * \param sceneView The scene view being rendered
         * \param drawContext The draw context shared across passes
         * \param settings The per-frame scene render settings
         */
        virtual void Execute(Renderer::CommandList& commandList, SceneView& sceneView, RecordDrawContext& drawContext, const SceneRenderSettings& settings) = 0;

        /**
         * \brief Get the scope controlling when the pass is executed
         *
         * Defaults to MainFramebuffer, matching the historical forward passes.
         *
         * \return The pass scope
         */
        virtual Scope GetScope() const
        {
            return Scope::MainFramebuffer;
        }

        /**
         * \brief Get a human readable name identifying the pass
         *
         * \return The pass name
         */
        virtual const char* GetName() const = 0;
    };
}

#endif // COCKTAIL_GRAPHIC_RENDERING_PASS_RENDERPASS_HPP
