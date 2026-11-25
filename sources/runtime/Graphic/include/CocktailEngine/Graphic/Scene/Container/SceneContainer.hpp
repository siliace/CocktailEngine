#ifndef COCKTAIL_GRAPHIC_SCENE_CONTAINER_SCENECONTAINER_HPP
#define COCKTAIL_GRAPHIC_SCENE_CONTAINER_SCENECONTAINER_HPP

#include <CocktailEngine/Graphic/Scene/Light/Light.hpp>
#include <CocktailEngine/Graphic/Scene/Scene.hpp>

namespace Ck
{
    class COCKTAILENGINE_GRAPHIC_API SceneContainer
    {
    public:

        struct CameraInfo
        {
            struct PerspectiveInfo
            {
                Angle<float> FieldOfView;
                float AspectRatio = 0.f;
            };

            struct OrthographicInfo
            {
                float HorizontalMagnification;
                float VerticalMagnification;
            };

            String Name;
            PerspectiveInfo Perspective;
            OrthographicInfo Orthographic;
            bool IsPerspective = false;
            Vector2<float> DepthBounds;
        };

        struct LightInfo
        {
            struct SpotInfo
            {
                Angle<float> InnerConeAngle;
                Angle<float> OuterConeAngle;
            };

            String Name;
            LinearColor Color;
            float Intensity = 100.f;
            float Range = 0.f;
            Light::Type Type;
            SpotInfo Spot;
        };

        /**
         * \brief
         * \return
         */
        const Array<CameraInfo>& GetCameras() const;

        /**
         * \brief
         * \return
         */
        const Array<LightInfo>& GetLights() const;

        /**
         * \brief Add the content of the SceneContainer into an existing scene
         *
         * \param scene
         *
         * \return
         */
        SceneNode* AddToScene(Scene& scene);

    protected:

        struct MaterialInfo
        {
            AsciiString Name;
            Material::Parameters Parameters;
            Material::ShadingMode ShadingMode;
            EnumMap<Material::TextureType, SharedPtr<MipMaps>> Textures;
            bool DoubleSided = false;
            Material::AlphaMode AlphaMode = Material::AlphaMode::Opaque;
            float AlphaCutoff = 0.f;
        };

        struct SubMeshInfo
        {
            AsciiString Name;
            unsigned int Count = 0;

            /**
             * \brief The number of vertices referenced by the sub-mesh, starting at FirstVertex
             *
             * Leave it to 0 when the sub-mesh references every vertex from FirstVertex to the end of the array.
             * \see Mesh::SubMesh::VertexCount
             */
            unsigned int VertexCount = 0;
            unsigned int FirstVertex = 0;
            unsigned int FirstIndex = 0;
            Renderer::PrimitiveTopology PrimitiveTopology = Renderer::PrimitiveTopology::Triangle;
            unsigned int MaterialIndex = 0;
        };

        /**
         * \brief Describes a mesh of the container
         *
         * Several MeshInfo are allowed to reference the same vertex and index arrays, each of them
         * covering a distinct range through its sub-meshes. Doing so makes them share a single pair of
         * GPU buffers, which avoids issuing one tiny vertex/index buffer per mesh.
         */
        struct MeshInfo
        {
            AsciiString Name;
            SharedPtr<VertexArray> Vertices;
            SharedPtr<IndexArray> Indices;
            Array<SubMeshInfo> SubMeshes;
        };

        struct NodeInfo
        {
            Array<NodeInfo> Children;
            Array<unsigned int> MeshIndices;
            Transformation LocalTransformation = Transformation::Identity();
            CameraInfo* Camera = nullptr;
            LightInfo* Light = nullptr;
        };

        SceneContainer();

        NodeInfo mRoot;
        Array<CameraInfo> mCameras;
        Array<MeshInfo> mMeshes;
        Array<SharedPtr<MipMaps>> mMipMaps;
        Array<SharedPtr<MipMaps>> mTextures;
        Array<MaterialInfo> mMaterials;
        Array<LightInfo> mLights;

    private:

        /**
         * \brief A mesh paired with the GPU buffers holding its geometry
         *
         * The buffers are shared by every mesh built on the same vertex and index arrays.
         */
        struct MeshResources
        {
            SharedPtr<Mesh> Geometry;
            SharedPtr<VertexBuffer> Vertices;
            SharedPtr<IndexBuffer> Indices;
        };

        /**
         * \brief Create a material to be served a default one for shape that have none (like point or line shapes)
         *
         * \param baseColor The base color of the material to create
         *
         * \return The created material
         */
        static MaterialInfo CreateDefaultMaterial(LinearColor baseColor);

        /**
         * \brief Build the meshes of the container and their GPU buffers
         *
         * Meshes referencing the same vertex or index array share the matching buffer, so a batched
         * container only uploads one vertex and one index buffer per geometry batch.
         *
         * \param graphicEngine The graphic engine used to create the buffers
         *
         * \return The created meshes, in the order of mMeshes
         */
        Array<MeshResources> CreateMeshResources(GraphicEngine& graphicEngine);

        /**
         * \brief
         *
         * \param scene
         * \param parent
         * \param nodeInfo
         * \param meshes
         * \param materials
         *
         * \return
         */
        SceneNode* ProcessNode(Scene& scene, SceneNode* parent, NodeInfo& nodeInfo, const Array<MeshResources>& meshes, const Array<SharedPtr<Material>>& materials);
    };
}

#endif // COCKTAIL_GRAPHIC_SCENE_CONTAINER_SCENECONTAINER_HPP
