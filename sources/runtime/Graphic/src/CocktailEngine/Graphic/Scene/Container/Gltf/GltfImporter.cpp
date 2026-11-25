#include <CocktailEngine/Core/Exception.hpp>
#include <CocktailEngine/Core/IO/Input/Reader/BufferedReader.hpp>
#include <CocktailEngine/Core/IO/Input/Reader/InputStreamReader.hpp>
#include <CocktailEngine/Core/IO/Output/Writer/StringWriter.hpp>
#include <CocktailEngine/Core/Log/Log.hpp>

#include <CocktailEngine/Graphic/Scene/Container/Gltf/GltfImporter.hpp>
#include <CocktailEngine/Graphic/Scene/Container/Gltf/GltfSceneContainer.hpp>

namespace Ck
{
    COCKTAIL_DECLARE_EXCEPTION_FROM(GltfParseError, RuntimeException);

    namespace
    {
        void ToGltfImage(const SharedPtr<MipMaps>& mipMaps, tinygltf::Image& outImage)
        {
            outImage.as_is = true;
            outImage.image.resize(sizeof(SharedPtr<MipMaps>));

            new (outImage.image.data()) SharedPtr<MipMaps>(mipMaps);
        }

        void ToGltfImage(const Image& inImage, tinygltf::Image& outImage)
        {
            PixelFormat format = PixelFormat::FromImageRawFormat(inImage.GetRawFormat(), inImage.GetGammaSpace());
            outImage.component = static_cast<int>(format.GetChannelCount());

            const PixelFormat::Channel* channel = format.GetChannel(0);
            assert(channel);
            assert(channel->Length > 0);

            if (channel->IsUnsigned)
            {
                switch (channel->Length)
                {
                    case 8: outImage.pixel_type = TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE; break;
                    case 16: outImage.pixel_type = TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT; break;
                    case 32: outImage.pixel_type = TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT; break;
                }
            }
            else
            {
                if (channel->IsFloatingPoint)
                {
                    outImage.pixel_type = channel->Length == 64 ? TINYGLTF_COMPONENT_TYPE_DOUBLE : TINYGLTF_COMPONENT_TYPE_FLOAT;
                }
                else
                {
                    switch (channel->Length)
                    {
                        case 8: outImage.pixel_type = TINYGLTF_COMPONENT_TYPE_BYTE; break;
                        case 16: outImage.pixel_type = TINYGLTF_COMPONENT_TYPE_SHORT; break;
                        case 32: outImage.pixel_type = TINYGLTF_COMPONENT_TYPE_INT; break;
                    }
                }
            }

            outImage.bits = static_cast<int>(channel->Length);

            Extent2D<unsigned int> size = inImage.GetSize();
            outImage.width = static_cast<int>(size.Width);
            outImage.height = static_cast<int>(size.Height);

            const unsigned char* inPixels = inImage.GetPixels().GetData();
            std::size_t allocationSize = format.ComputeAllocationSize(size);
            outImage.image.resize(allocationSize, 0);
            Memory::Copy(outImage.image.data(), inPixels, allocationSize);
        }
    }

    GltfImporter::GltfImporter(ImageLoader* imageLoader, MipMapsLoader* mipMapLoader) :
        mImageLoader(imageLoader),
        mMipMapLoader(mipMapLoader)
    {
        mLoader.SetImageLoader(GltfImporter::LoadImageData, this);
    }

    SharedPtr<SceneContainer> GltfImporter::LoadFromPath(const Path& path, const SceneImportParameters& parameters)
    {
        tinygltf::Model model;
        std::string errors, warnings;

        CK_LOG(SceneLoaderLogCategory, LogLevel::Info, CK_TEXT("Loading scene from %s"), path.ToString());

        AsciiString p = AsciiString::Convert(path.ToString());
        bool success = mLoader.LoadASCIIFromFile(&model, &errors, &warnings, p.GetData());
        if (!success)
            throw GltfParseError(String::ConvertFrom<Encoders::Utf8>(reinterpret_cast<const Utf8Char*>(errors.c_str())));

        if (!warnings.empty())
            CK_LOG(SceneLoaderLogCategory, LogLevel::Error, CK_TEXT("Scene %s loaded with warnings: %hs"), path.ToString(), warnings.c_str());

        return MakeShared<GltfSceneContainer>(model);
    }

    SharedPtr<SceneContainer> GltfImporter::LoadFromStream(InputStream<>& inputStream, const SceneImportParameters& parameters)
    {
        tinygltf::Model model;
        std::string errors, warnings;

        InputStreamReader<Encoders::Utf8> inputStreamReader(inputStream);
        BufferedReader reader(inputStreamReader);

        StringWriter<Encoders::Utf8> stringWriter;
        reader.TransferTo(stringWriter);
        Utf8String gltfContent = stringWriter.ToString();

        Utf8String baseDirectory = Utf8String::Convert(parameters.BaseDirectory.ToString());

        bool success = mLoader.LoadASCIIFromString(&model, &errors, &warnings, reinterpret_cast<const AnsiChar*>(gltfContent.GetData()), gltfContent.GetLength(),
                                                   reinterpret_cast<const AnsiChar*>(baseDirectory.GetData()));

        if (!success)
            return nullptr;

        return MakeShared<GltfSceneContainer>(model);
    }

    bool GltfImporter::SupportExtension(StringView extension) const
    {
        return extension == CK_TEXT(".gltf");
    }

    bool GltfImporter::SupportParameters(const SceneImportParameters& parameters) const
    {
        return parameters.FlipUpUV == false; // Not supposed to be needed
    }

    bool GltfImporter::LoadImageData(tinygltf::Image* gltfImage, const int imageIndex, std::string* errors, std::string* warnings, int requestWidth, int requestHeight,
                                     const unsigned char* data, int size, void* userData)
    {
        GltfImporter* self = static_cast<GltfImporter*>(userData);

        AsciiStringView uri(gltfImage->uri.data(), gltfImage->uri.size());

        if (uri.EndsWith(".dds"))
        {
            SharedPtr<MipMaps> mipMaps;
            try
            {
                mipMaps = self->mMipMapLoader->LoadFromMemory(data, size);
            }
            catch (const std::exception& exception)
            {
                if (errors)
                    errors->append(exception.what());
            }

            if (!mipMaps)
                return false;

            ToGltfImage(mipMaps, *gltfImage);
        }
        else
        {
            SharedPtr<Image> image;
            try
            {
                image = self->mImageLoader->LoadFromMemory(data, size);
            }
            catch (const std::exception& exception)
            {
                if (errors)
                    errors->append(exception.what());
            }

            if (!image)
                return false;

            ToGltfImage(*image, *gltfImage);
        }

        return true;
    }
}
