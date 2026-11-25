#ifndef COCKTAIL_GRAPHIC_SCENE_GLTF_OBJIMPORTER_HPP
#define COCKTAIL_GRAPHIC_SCENE_GLTF_OBJIMPORTER_HPP

#include <tiny_gltf.h>

#include <CocktailEngine/Core/Image/ImageLoader.hpp>

#include <CocktailEngine/Graphic/Scene/Container/SceneContainer.hpp>
#include <CocktailEngine/Graphic/Scene/SceneLoader.hpp>

#include "CocktailEngine/Graphic/Material/MipMaps/MipMapsLoader.hpp"

namespace Ck
{
    class GltfImporter : public AssetImporter<SceneContainer, SceneImportParameters>
    {
    public:

        /**
         * \brief Constructor
         *
         * \param imageLoader
         * \param mipMapLoader
         */
        GltfImporter(ImageLoader* imageLoader, MipMapsLoader* mipMapLoader);

        /**
         * \brief
         * \param path
         * \param parameters
         * \return
         */
        SharedPtr<SceneContainer> LoadFromPath(const Path& path, const SceneImportParameters& parameters) override;

        /**
         * \brief
         * \param inputStream
         * \param parameters
         * \return
         */
        SharedPtr<SceneContainer> LoadFromStream(InputStream<>& inputStream, const SceneImportParameters& parameters) override;

        /**
         * \brief
         * \param extension
         * \return
         */
        bool SupportExtension(StringView extension) const override;

        /**
         * \brief
         * \param parameters
         * \return
         */
        bool SupportParameters(const SceneImportParameters& parameters) const override;

    private:

        static bool LoadImageData(tinygltf::Image* image, const int imageIndex, std::string* errors, std::string* warnings, int requestWidth, int requestHeight,
                                  const unsigned char* data, int size, void* userData);

        tinygltf::TinyGLTF mLoader;
        ImageLoader* mImageLoader;
        MipMapsLoader* mMipMapLoader;
    };
}

#endif // COCKTAIL_GRAPHIC_SCENE_GLTF_OBJIMPORTER_HPP
