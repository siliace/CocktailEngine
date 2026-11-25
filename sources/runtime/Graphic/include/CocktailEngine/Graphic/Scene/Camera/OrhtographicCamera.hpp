#ifndef COCKTAIL_GRAPHIC_SCENE_CAMERA_ORHTOGRAPHICCAMERA_HPP
#define COCKTAIL_GRAPHIC_SCENE_CAMERA_ORHTOGRAPHICCAMERA_HPP

#include <CocktailEngine/Core/Math/Polygon/Rectangle.hpp>

#include <CocktailEngine/Graphic/Scene/Camera/Camera.hpp>

namespace Ck
{
    class Scene;

    /**
     * \brief
     */
    class COCKTAILENGINE_GRAPHIC_API OrthographicCamera : public Camera
    {
    public:

        /**
         * \brief
         * \param scene
         * \param name
         * \param zBounds
         * \return
         */
        static OrthographicCamera* Create(SharedPtr<Scene> scene, String name, const Rectangle<float>& area, Vector2<float> zBounds);

        /**
         * \brief
         * \param transformationNode
         * \param name
         * \param area
         * \param zBounds
         */
        OrthographicCamera(TransformationNode* transformationNode, String name, Rectangle<float> area, Vector2<float> zBounds);

        /**
         * \brief
         * \return
         */
        const Rectangle<float>& GetArea() const;

        /**
         * \brief
         * \param area
         */
        void SetArea(const Rectangle<float>& area);

        /**
         * \brief Set the near and far clipping distances of the camera
         *
         * \param zBounds The z bounds (near in X, far in Y)
         */
        void SetZBounds(Vector2<float> zBounds);

        /**
         * \brief
         * \return
         */
        Frustum<float> ComputeFrustum() const override;

        /**
         * \brief
         * \return
         */
        Matrix4<float> ComputeProjectionViewMatrix() override;

        /**
         * \brief
         * \return
         */
        Type GetType() const override;

        Vector2<float> GetZBounds() const override;

    private:

        Rectangle<float> mArea;
        Vector2<float> mZBounds;
        LazyValue<Matrix4<float>> mProjectionViewMatrix;
    };
}

#endif // COCKTAIL_GRAPHIC_SCENE_CAMERA_ORHTOGRAPHICCAMERA_HPP
