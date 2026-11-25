#ifndef COCKTAIL_GRAPHIC_SCENE_GLTF_GLTFSCENECONTAINER_HPP
#define COCKTAIL_GRAPHIC_SCENE_GLTF_GLTFSCENECONTAINER_HPP

#include <tiny_gltf.h>

#include <CocktailEngine/Graphic/Scene/Container/SceneContainer.hpp>

namespace Ck
{
    class GltfSceneContainer : public SceneContainer
    {
    public:

        /**
         * \brief Constructor
         * \param model
         */
        explicit GltfSceneContainer(const tinygltf::Model& model);

    private:

        MaterialInfo ProcessMaterial(const tinygltf::Model& model, const tinygltf::Material& gltfMaterial) const;
        LightInfo ProcessLight(const tinygltf::Model& model, const tinygltf::Light& gltfLight) const;

        /**
         * \brief Convert every mesh of the model, packing their primitives into shared geometry buffers
         *
         * Primitives are not converted mesh by mesh: they are first gathered into batches, one per
         * distinct couple of vertex layout and index type, then written into a single vertex array and a
         * single index array per batch. A model made of many meshes carrying few primitives therefore
         * ends up with a handful of large buffers instead of one small vertex and index buffer per mesh.
         *
         * Each mesh still gets its own MeshInfo, referencing the arrays of the batches it landed in and
         * describing the ranges it owns through its sub-meshes, so nodes keep drawing their own geometry
         * only and keep their own bounding box.
         *
         * \param model The model to convert
         */
        void ProcessMeshes(const tinygltf::Model& model);

        NodeInfo ProcessNode(const tinygltf::Model& model, const tinygltf::Node& gltfNode);

        HashMap<unsigned int, Array<unsigned int>> mMeshIndirections; /*!< gltf meshs can issue several MeshInfo, bind them together here */
    };
}

#endif // COCKTAIL_GRAPHIC_SCENE_GLTF_GLTFSCENECONTAINER_HPP
