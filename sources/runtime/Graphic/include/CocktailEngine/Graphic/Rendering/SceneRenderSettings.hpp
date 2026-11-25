#ifndef COCKTAIL_GRAPHIC_RENDERING_SCENERENDERSETTINGS_HPP
#define COCKTAIL_GRAPHIC_RENDERING_SCENERENDERSETTINGS_HPP

#include <CocktailEngine/Graphic/Export.hpp>

namespace Ck
{
    /**
     * \brief Global, per-frame rendering settings shared across the whole scene
     *
     * These values are bound in the Scene shader binding domain at the beginning
     * of every frame. Keeping them in a dedicated structure removes the hard-coded
     * magic numbers that used to live inside SceneViewer::Render() and makes the
     * behaviour configurable per viewer.
     */
    struct SceneRenderSettings
    {
        /**
         * \brief Factor applied to the ambient lighting term
         *
         * Controls how much constant ambient light is added to every fragment.
         */
        float AmbientFactor = 0.1f;

        /**
         * \brief Enables cascaded shadow mapping for the first directional light
         *
         * When disabled, the shadow passes are skipped entirely and fragments are
         * considered fully lit (no shadowing).
         */
        bool EnableShadows = true;

        /**
         * \brief Number of shadow cascades to render
         *
         * Clamped to the [1, MaxShadowCascadeCount] range by the ShadowRenderPass.
         */
        unsigned int ShadowCascadeCount = 4;

        /**
         * \brief Resolution (in texels) of each square shadow map
         */
        unsigned int ShadowMapResolution = 2048;

        /**
         * \brief Blend factor between a uniform and a logarithmic cascade split scheme
         *
         * 0 gives a purely uniform split, 1 a purely logarithmic (practical) split.
         * Values around 0.5 - 0.95 usually give the best quality distribution.
         */
        float ShadowSplitLambda = 0.75f;

        /**
         * \brief Constant depth bias applied while rendering the shadow maps
         *
         * Helps to remove shadow acne. Expressed in the units used by
         * CommandList::SetDepthBias (constant factor).
         */
        float ShadowDepthBiasConstant = 1.25f;

        /**
         * \brief Slope-scaled depth bias applied while rendering the shadow maps
         */
        float ShadowDepthBiasSlope = 1.75f;

        /**
         * \brief Normalized depth offset applied when comparing depths in the shader
         *
         * Small additional bias used by the PCF comparison to further fight acne.
         */
        float ShadowNormalBias = 0.0015f;
    };
}

#endif // COCKTAIL_GRAPHIC_RENDERING_SCENERENDERSETTINGS_HPP
