#include <CocktailEngine/Graphic/Scene/Camera/PerspectiveCamera.hpp>
#include <CocktailEngine/Graphic/Scene/Scene.hpp>

namespace Ck
{
    PerspectiveCamera* PerspectiveCamera::Create(SharedPtr<Scene> scene, String name, Angle<float> fov, float aspectRatio, Vector2<float> zBounds)
    {
        TransformationNode* transformationNode = scene->CreateTransformationNode();

        UniquePtr<PerspectiveCamera> camera = MakeUnique<PerspectiveCamera>(transformationNode, Ck::Move(name), fov, aspectRatio, zBounds);
        PerspectiveCamera* cameraPtr = camera.Get();
        scene->AddCamera(Ck::Move(camera));

        return cameraPtr;
    }

    PerspectiveCamera::PerspectiveCamera(TransformationNode* transformationNode, String name, Angle<float> fov, float aspectRatio, Vector2<float> zBounds) :
        Camera(transformationNode, Ck::Move(name)),
        mFov(fov),
        mAspectRatio(aspectRatio),
        mZBounds(zBounds)
    {
        /// Nothing
    }

    Angle<float> PerspectiveCamera::GetFov() const
    {
        return mFov;
    }

    void PerspectiveCamera::SetFov(Angle<float> fov)
    {
        mFov = fov;
    }

    float PerspectiveCamera::GetAspectRatio() const
    {
        return mAspectRatio;
    }

    void PerspectiveCamera::SetAspectRatio(float aspectRatio)
    {
        mAspectRatio = aspectRatio;
    }

    Vector2<float> PerspectiveCamera::GetZBounds() const
    {
        return mZBounds;
    }

    Frustum<float> PerspectiveCamera::ComputeFrustum() const
    {
        return Frustum<float>::Perspective(mFov, mAspectRatio, mZBounds, GetPosition(), -GetFront(), GetRight(), GetUp());
    }

    Matrix4<float> PerspectiveCamera::ComputeProjectionViewMatrix()
    {
        float front = mZBounds.X();
        float back = mZBounds.Y();
        float top = front * std::tan(mFov / 2.f);
        float right = top * mAspectRatio;

        Matrix4<float> projection(0.f);
        projection.At(0, 0) = front / right;
        projection.At(1, 1) = front / top;
        projection.At(2, 2) = -(back + front) / (back - front);
        projection.At(2, 3) = -(2 * back * front) / (back - front);
        projection.At(3, 2) = -1.f;

        return projection * ComputeViewMatrix();
    }

    Camera::Type PerspectiveCamera::GetType() const
    {
        return Type::Perspective;
    }
}
