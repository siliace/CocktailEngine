#ifndef COCKTAIL_GRAPHIC_MATERIAL_SHADING_MATERIALPROGRAMMANAGER_HPP
#define COCKTAIL_GRAPHIC_MATERIAL_SHADING_MATERIALPROGRAMMANAGER_HPP

#include <CocktailEngine/Core/Utility/CompositeKey.hpp>

#include <CocktailEngine/Graphic/Material/Shading/MaterialProgram.hpp>
#include <CocktailEngine/Graphic/Rendering/RenderableType.hpp>
#include <CocktailEngine/Graphic/Rendering/Pass/RenderPass.hpp>

namespace Ck
{
    class COCKTAILENGINE_GRAPHIC_API MaterialProgramManager
    {
    public:

        /**
         * \brief
         * \param renderDevice
         */
        explicit MaterialProgramManager(Renderer::RenderDevice* renderDevice);

        MaterialProgramManager(const MaterialProgramManager& other) = delete;
        MaterialProgramManager(MaterialProgramManager&& other) = default;
        MaterialProgramManager& operator=(const MaterialProgramManager& other) = delete;
        MaterialProgramManager& operator=(MaterialProgramManager&& other) = default;

        /**
         * \brief
         * \tparam Callable
         * \param callable
         */
        template <typename Callable>
        void SelectMaterialPrograms(RenderPass::Mode renderPassMode, Callable callable)
        {
            for (const auto& [key, materialProgramList] : mMaterialPrograms)
            {
                for (const auto& materialProgram : materialProgramList)
                {
                    RenderPass::Mode materialProgramRenderPassMode = std::get<0>(key);
                    if (renderPassMode != materialProgramRenderPassMode)
                        continue;

                    RenderableType renderableType = std::get<1>(key);
                    std::invoke(callable, renderableType, materialProgram.Get());
                }
            }
        }

    private:

        using MaterialProgramKey = CompositeKey<RenderPass::Mode, RenderableType>;

        /**
         * \brief
         * \param renderPassMode
         * \param renderableType
         * \param materialProgram
         */
        void Register(RenderPass::Mode renderPassMode, RenderableType renderableType, UniquePtr<MaterialProgram> materialProgram);

        Renderer::RenderDevice* mRenderDevice;
        HashMap<MaterialProgramKey, Array<UniquePtr<MaterialProgram>>> mMaterialPrograms;
    };
}

#endif // COCKTAIL_GRAPHIC_MATERIAL_SHADING_MATERIALPROGRAMMANAGER_HPP
