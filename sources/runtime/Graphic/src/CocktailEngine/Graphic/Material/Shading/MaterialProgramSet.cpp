#include <CocktailEngine/Graphic/Material/Shading/MaterialProgramSet.hpp>

namespace Ck
{
    MaterialProgramSet::MaterialProgramSet(SharedPtr<MaterialProgramManager> materialProgramManager, RenderPass::Mode renderPassMode) :
        mMaterialProgramManager(Move(materialProgramManager))
    {
        mMaterialProgramManager->SelectMaterialPrograms(renderPassMode, [&](RenderableType renderableType, MaterialProgram* materialProgram) {
            mMaterialPrograms[renderableType][materialProgram->GetShadingMode()] = materialProgram;
        });
    }

    MaterialProgram* MaterialProgramSet::GetMaterialProgram(RenderableType renderableType, Material::ShadingMode shadingMode) const
    {
        return mMaterialPrograms[renderableType][shadingMode];
    }
}
