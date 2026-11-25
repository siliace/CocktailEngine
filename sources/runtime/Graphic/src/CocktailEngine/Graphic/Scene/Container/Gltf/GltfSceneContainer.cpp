#include <CocktailEngine/Core/Log/Log.hpp>
#ifdef CK_VERIFY_NO_LOG
#undef CK_LOG
#define CK_LOG(...) ((void)0)
#endif

#include <CocktailEngine/Graphic/Scene/Container/Gltf/GltfSceneContainer.hpp>
#include <CocktailEngine/Graphic/Scene/Container/Gltf/GltfUtils.hpp>
#include <CocktailEngine/Graphic/Scene/SceneLoader.hpp>

namespace Ck
{
    namespace
    {
        /**
         * \brief Maximum size in bytes of the vertex storage of a single geometry batch
         *
         * Primitives are packed together as much as possible, but a large model is still spread over
         * several batches rather than a single huge allocation.
         */
        constexpr std::size_t GltfBatchVertexSizeLimit = 64ull * 1024ull * 1024ull;

        /**
         * \brief A set of gltf primitives sharing the same vertex and index arrays
         */
        struct GeometryBatch
        {
            SharedPtr<VertexLayout> Layout;
            SharedPtr<VertexArray> Vertices;
            SharedPtr<IndexArray> Indices;
            Renderer::IndexType IndexType = Renderer::IndexType::Short;
            bool Indexed = false;
            std::size_t VertexCount = 0;
            std::size_t IndexCount = 0;
        };

        /**
         * \brief A gltf primitive and the range it has been assigned inside its geometry batch
         */
        struct BatchedPrimitive
        {
            const tinygltf::Primitive* Primitive = nullptr;
            unsigned int MeshIndex = 0;
            unsigned int BatchIndex = 0;
            std::size_t FirstVertex = 0;
            std::size_t VertexCount = 0;
            std::size_t FirstIndex = 0;
            std::size_t IndexCount = 0;
        };

        unsigned int GetAccessorElementCount(const tinygltf::Accessor& accessor)
        {
            return accessor.type == TINYGLTF_TYPE_SCALAR ? 1 : static_cast<unsigned int>(accessor.type);
        }

        /**
         * \brief Build the vertex layout describing the attributes of a primitive
         *
         * \param model The model owning the primitive
         * \param primitive The primitive to describe
         * \param outVertexCount Receives the number of vertices of the primitive
         *
         * \return The layout, or null if the primitive carries no usable attribute
         */
        SharedPtr<VertexLayout> BuildVertexLayout(const tinygltf::Model& model, const tinygltf::Primitive& primitive, std::size_t& outVertexCount)
        {
            VertexLayout::Builder vertexLayoutBuilder;
            unsigned int attributeCount = 0;
            std::size_t vertexCount = 0;

            // tinygltf stores attributes in an ordered map, so two primitives sharing the same attributes
            // always produce the very same layout, which is what lets them be batched together
            for (const auto& [name, accessorIndex] : primitive.attributes)
            {
                const tinygltf::Accessor& accessor = model.accessors[accessorIndex];
                if (accessor.bufferView < 0)
                    continue;

                DataType dataType = GltfUtils::ConvertComponentType(accessor.componentType);
                unsigned int elementCount = GetAccessorElementCount(accessor);

                GltfUtils::ConvertAttributeName(name.c_str()).Then([&](VertexAttributeSemantic attributeSemantic) {
                    if (attributeSemantic == VertexAttributeSemantic::Tangent)
                    {
                        vertexLayoutBuilder.AddAttribute(VertexAttributeSemantic::BiTangent, dataType, 3, 1, accessor.normalized);
                        attributeCount++;
                    }

                    vertexLayoutBuilder.AddAttribute(attributeSemantic, dataType, elementCount, 1, accessor.normalized);
                    attributeCount++;

                    vertexCount = std::max(vertexCount, accessor.count);
                });
            }

            outVertexCount = vertexCount;

            if (attributeCount == 0 || vertexCount == 0)
                return nullptr;

            return vertexLayoutBuilder.Get();
        }

        /**
         * \brief Find a batch able to host a primitive
         *
         * \param batches The batches gathered so far
         * \param layout The vertex layout of the primitive
         * \param indexed Whether the primitive is indexed
         * \param indexType The index type of the primitive, ignored when it is not indexed
         * \param vertexCount The number of vertices of the primitive
         *
         * \return The index of the batch, or -1 when a new one has to be created
         */
        int FindBatch(const Array<GeometryBatch>& batches, const VertexLayout& layout, bool indexed, Renderer::IndexType indexType, std::size_t vertexCount)
        {
            const std::size_t requiredSize = vertexCount * layout.GetStride();

            for (unsigned int i = 0; i < batches.GetSize(); i++)
            {
                const GeometryBatch& batch = batches[i];

                // Vertex buffers can only be shared by geometries of the exact same format, and an index
                // buffer is bound with a single index type
                if (batch.Indexed != indexed || (indexed && batch.IndexType != indexType))
                    continue;

                if (*batch.Layout != layout)
                    continue;

                if (batch.VertexCount * layout.GetStride() + requiredSize > GltfBatchVertexSizeLimit)
                    continue;

                return static_cast<int>(i);
            }

            return -1;
        }

        /**
         * \brief Copy the attributes of a primitive into a vertex array
         *
         * \param model The model owning the primitive
         * \param primitive The primitive to read
         * \param vertices The destination vertex array
         * \param firstVertex The index of the first vertex to write
         * \param vertexCount The number of vertices to write
         */
        void CopyVertices(const tinygltf::Model& model, const tinygltf::Primitive& primitive, VertexArray& vertices, std::size_t firstVertex, std::size_t vertexCount)
        {
            const SharedPtr<VertexLayout>& vertexLayout = vertices.GetVertexLayout();

            for (const auto& [name, accessorIndex] : primitive.attributes)
            {
                const tinygltf::Accessor& accessor = model.accessors[accessorIndex];
                if (accessor.bufferView < 0)
                    continue;

                Optional<VertexAttributeSemantic> attributeSemantic = GltfUtils::ConvertAttributeName(name.c_str());
                if (attributeSemantic.IsEmpty() || !vertexLayout->FindAttribute(*attributeSemantic))
                    continue;

                const tinygltf::BufferView& bufferView = model.bufferViews[accessor.bufferView];
                const tinygltf::Buffer& buffer = model.buffers[bufferView.buffer];

                const int stride = accessor.ByteStride(bufferView);
                if (stride <= 0)
                    continue;

                const DataType dataType = GltfUtils::ConvertComponentType(accessor.componentType);
                const unsigned int elementCount = GetAccessorElementCount(accessor);
                const std::size_t baseOffset = accessor.byteOffset + bufferView.byteOffset;
                const std::size_t count = std::min(vertexCount, accessor.count);

                for (std::size_t i = 0; i < count; i++)
                {
                    VertexRef vertex = vertices.At(firstVertex + i);
                    vertex.Set(*attributeSemantic, &buffer.data[baseOffset + i * static_cast<std::size_t>(stride)], dataType, elementCount);
                }
            }
        }

        /**
         * \brief Derive the bi-tangent of a range of vertices from their normal and tangent
         *
         * \param vertices The vertex array to update
         * \param firstVertex The index of the first vertex to update
         * \param vertexCount The number of vertices to update
         */
        void GenerateBiTangents(VertexArray& vertices, std::size_t firstVertex, std::size_t vertexCount)
        {
            const SharedPtr<VertexLayout>& vertexLayout = vertices.GetVertexLayout();
            if (!vertexLayout->FindAttribute(VertexAttributeSemantic::Normal) || !vertexLayout->FindAttribute(VertexAttributeSemantic::Tangent))
                return;

            for (std::size_t i = 0; i < vertexCount; i++)
            {
                VertexRef vertex = vertices.At(firstVertex + i);

                Vector3<float> normal = vertex.GetVector<Vector3<float>>(VertexAttributeSemantic::Normal);
                Vector4<float> tangent = vertex.GetVector<Vector4<float>>(VertexAttributeSemantic::Tangent);

                Vector3<float> biTangent = Vector3<float>::CrossProduct(normal, tangent.XYZ()) * tangent.W();
                vertex.SetVector(VertexAttributeSemantic::BiTangent, biTangent);
            }
        }

        /**
         * \brief Copy the indices of a primitive into an index array
         *
         * Indices are copied as they are, without being rebased on the position of the primitive inside
         * the shared vertex array. That offset is applied at draw time as the base vertex of the draw
         * call, which is also what keeps 16 bit indices usable in a batch holding more than 65536
         * vertices.
         *
         * \param model The model owning the primitive
         * \param accessor The accessor of the indices to read
         * \param indices The destination index array
         * \param firstIndex The position of the first index to write
         * \param indexCount The number of indices to write
         */
        void CopyIndices(const tinygltf::Model& model, const tinygltf::Accessor& accessor, IndexArray& indices, std::size_t firstIndex, std::size_t indexCount)
        {
            const tinygltf::BufferView& bufferView = model.bufferViews[accessor.bufferView];
            const tinygltf::Buffer& buffer = model.buffers[bufferView.buffer];

            const int stride = accessor.ByteStride(bufferView);
            if (stride <= 0)
                return;

            const std::size_t baseOffset = accessor.byteOffset + bufferView.byteOffset;

            for (std::size_t i = 0; i < indexCount; i++)
            {
                IndexRef index = indices.At(firstIndex + i);
                const std::size_t offset = baseOffset + i * static_cast<std::size_t>(stride);

                switch (indices.GetIndexType())
                {
                    case Renderer::IndexType::Byte: index.Set<Uint8>(buffer.data[offset]); break;

                    case Renderer::IndexType::Short: index.Set<Uint16>(*reinterpret_cast<const Uint16*>(&buffer.data[offset])); break;

                    case Renderer::IndexType::Integer: index.Set<Uint32>(*reinterpret_cast<const Uint32*>(&buffer.data[offset])); break;
                }
            }
        }
    }

    GltfSceneContainer::GltfSceneContainer(const tinygltf::Model& model)
    {
        for (const tinygltf::Image& gltfImage : model.images)
        {
            Extent2D<unsigned int> size = MakeExtent<unsigned int>(gltfImage.width, gltfImage.height);

            if (gltfImage.as_is)
            {
                SharedPtr<MipMaps>* mipMaps = (SharedPtr<MipMaps>*)gltfImage.image.data();
                mMipMaps.Add(Move(*mipMaps));
            }
            else
            {
                DataType dataType = GltfUtils::ConvertComponentType(gltfImage.pixel_type);
                ImageRawFormat::Type imageRawFormat = ImageRawFormat::Of(gltfImage.component, dataType);

                LargeByteArray pixels(gltfImage.image.data(), ImageRawFormat::ComputeAllocationSize(size, imageRawFormat));
                Image image(size, imageRawFormat, GammaSpace::Linear, Move(pixels));

                mMipMaps.Add(MipMaps::FromImage(image));
            }
        }

        for (const tinygltf::Texture& gltfTexture : model.textures)
        {
            auto& gltfImage = model.images[gltfTexture.source];

            {
                Extent2D<unsigned int> size = MakeExtent<unsigned int>(gltfImage.width, gltfImage.height);

                if (gltfImage.as_is)
                {
                    SharedPtr<MipMaps>* mipMaps = (SharedPtr<MipMaps>*)gltfImage.image.data();
                    mMipMaps.Add(Move(*mipMaps));
                }
                else
                {
                    DataType dataType = GltfUtils::ConvertComponentType(gltfImage.pixel_type);
                    ImageRawFormat::Type imageRawFormat = ImageRawFormat::Of(gltfImage.component, dataType);

                    LargeByteArray pixels(gltfImage.image.data(), ImageRawFormat::ComputeAllocationSize(size, imageRawFormat));
                    Image image(size, imageRawFormat, GammaSpace::Linear, Move(pixels));

                    mMipMaps.Add(MipMaps::FromImage(image));
                }
            }
        }

        for (const tinygltf::Camera& gltfCamera : model.cameras)
        {
            CameraInfo& cameraInfo = mCameras.Emplace();

            cameraInfo.Name = String::ConvertFrom<Encoders::Ascii>(gltfCamera.name.c_str());
            cameraInfo.IsPerspective = gltfCamera.type == "perspective";
            if (cameraInfo.IsPerspective)
            {
                cameraInfo.Perspective.FieldOfView = Angle<float>::Degree(gltfCamera.perspective.yfov);
                cameraInfo.Perspective.AspectRatio = gltfCamera.perspective.aspectRatio;
                cameraInfo.DepthBounds.X() = gltfCamera.perspective.znear;
                cameraInfo.DepthBounds.Y() = gltfCamera.perspective.zfar;
            }
            else
            {
                cameraInfo.Orthographic.HorizontalMagnification = gltfCamera.orthographic.xmag;
                cameraInfo.Orthographic.VerticalMagnification = gltfCamera.orthographic.ymag;
                cameraInfo.DepthBounds.X() = gltfCamera.orthographic.znear;
                cameraInfo.DepthBounds.Y() = gltfCamera.orthographic.zfar;
            }
        }

        for (const tinygltf::Material& gltfMaterial : model.materials)
        {
            mMaterials.Add(ProcessMaterial(model, gltfMaterial));
        }

        for (const tinygltf::Light& gltfLight : model.lights)
        {
            mLights.Add(ProcessLight(model, gltfLight));
        }

        ProcessMeshes(model);

        const tinygltf::Scene& defautlScene = model.scenes[model.defaultScene];

        Array<NodeInfo> childrenNodeInfo;
        childrenNodeInfo.Reserve(defautlScene.nodes.size());
        for (int sceneNodeIndex : defautlScene.nodes)
        {
            childrenNodeInfo.Add(ProcessNode(model, model.nodes[sceneNodeIndex]));
        }

        mRoot.Children = Move(childrenNodeInfo);
        mRoot.LocalTransformation = Transformation::Identity();
    }

    SceneContainer::MaterialInfo GltfSceneContainer::ProcessMaterial(const tinygltf::Model& model, const tinygltf::Material& gltfMaterial) const
    {
        MaterialInfo materialInfo;
        materialInfo.Name = gltfMaterial.name.c_str();
        materialInfo.Parameters.Base = GltfUtils::ConvertLinearColor(gltfMaterial.pbrMetallicRoughness.baseColorFactor);
        materialInfo.Parameters.Emission = GltfUtils::ConvertLinearColor(gltfMaterial.emissiveFactor);
        materialInfo.ShadingMode = Material::ShadingMode::Lit;
        materialInfo.DoubleSided = gltfMaterial.doubleSided;
        materialInfo.Parameters.Roughness = static_cast<float>(gltfMaterial.pbrMetallicRoughness.roughnessFactor);
        materialInfo.Parameters.Metallic = static_cast<float>(gltfMaterial.pbrMetallicRoughness.metallicFactor);
        materialInfo.AlphaMode = GltfUtils::ConvertAlphaMode(gltfMaterial.alphaMode.c_str());
        materialInfo.AlphaCutoff = static_cast<float>(gltfMaterial.alphaCutoff);

        if (int textureIndex = gltfMaterial.pbrMetallicRoughness.baseColorTexture.index; textureIndex != -1)
        {
            const tinygltf::Texture& texture = model.textures[textureIndex];
            materialInfo.Textures[Material::TextureType::BaseColor] = mMipMaps[texture.source];
        }

        if (int textureIndex = gltfMaterial.pbrMetallicRoughness.metallicRoughnessTexture.index; textureIndex != -1)
        {
            const tinygltf::Texture& texture = model.textures[textureIndex];
            materialInfo.Textures[Material::TextureType::MetallicRoughness] = mMipMaps[texture.source];
        }

        if (int textureIndex = gltfMaterial.normalTexture.index; textureIndex != -1)
        {
            const tinygltf::Texture& texture = model.textures[textureIndex];
            materialInfo.Textures[Material::TextureType::Normal] = mMipMaps[texture.source];
        }

        if (int textureIndex = gltfMaterial.emissiveTexture.index; textureIndex != -1)
        {
            const tinygltf::Texture& texture = model.textures[textureIndex];
            materialInfo.Textures[Material::TextureType::Emission] = mMipMaps[texture.source];
        }

        return materialInfo;
    }

    SceneContainer::LightInfo GltfSceneContainer::ProcessLight(const tinygltf::Model& model, const tinygltf::Light& gltfLight) const
    {
        LightInfo lightInfo;
        lightInfo.Name = String::ConvertFrom<Encoders::Ascii>(gltfLight.name.c_str());
        lightInfo.Color = GltfUtils::ConvertLinearColor(gltfLight.color);
        lightInfo.Intensity = static_cast<float>(gltfLight.intensity) * 100.f;
        lightInfo.Range = gltfLight.range == 0. ? std::numeric_limits<float>::max() : static_cast<float>(gltfLight.range);
        lightInfo.Type = GltfUtils::ConvertLightType(gltfLight.type.c_str());
        if (lightInfo.Type == Light::Type::Spot)
        {
            lightInfo.Spot.InnerConeAngle = Angle<float>::Radian(gltfLight.spot.innerConeAngle);
            lightInfo.Spot.OuterConeAngle = Angle<float>::Radian(gltfLight.spot.outerConeAngle);
        }

        return lightInfo;
    }

    void GltfSceneContainer::ProcessMeshes(const tinygltf::Model& model)
    {
        Array<GeometryBatch> batches;
        Array<BatchedPrimitive> batchedPrimitives;

        // Assign every primitive of every mesh to a geometry batch, reserving its range inside it.
        // Nothing is allocated yet: the final size of a batch is only known once all primitives are seen
        for (unsigned int meshIndex = 0; meshIndex < model.meshes.size(); meshIndex++)
        {
            const tinygltf::Mesh& gltfMesh = model.meshes[meshIndex];
            for (const tinygltf::Primitive& primitive : gltfMesh.primitives)
            {
                std::size_t vertexCount = 0;
                SharedPtr<VertexLayout> vertexLayout = BuildVertexLayout(model, primitive, vertexCount);
                if (!vertexLayout)
                {
                    CK_LOG(SceneLoaderLogCategory, LogLevel::Warning, CK_TEXT("Primitive of mesh %hs carries no supported vertex attribute and is ignored"),
                           gltfMesh.name.c_str());

                    continue;
                }

                bool indexed = false;
                std::size_t indexCount = 0;
                Renderer::IndexType indexType = Renderer::IndexType::Short;
                if (primitive.indices != -1)
                {
                    const tinygltf::Accessor& indexAccessor = model.accessors[primitive.indices];
                    if (indexAccessor.bufferView >= 0 && indexAccessor.count > 0)
                    {
                        indexed = true;
                        indexCount = indexAccessor.count;
                        indexType = GltfUtils::ConvertIndexType(indexAccessor.componentType);
                    }
                }

                int batchIndex = FindBatch(batches, *vertexLayout, indexed, indexType, vertexCount);
                if (batchIndex < 0)
                {
                    GeometryBatch& createdBatch = batches.Emplace();
                    createdBatch.Layout = Move(vertexLayout);
                    createdBatch.Indexed = indexed;
                    createdBatch.IndexType = indexType;

                    batchIndex = static_cast<int>(batches.GetSize()) - 1;
                }

                GeometryBatch& batch = batches[batchIndex];

                BatchedPrimitive& batchedPrimitive = batchedPrimitives.Emplace();
                batchedPrimitive.Primitive = &primitive;
                batchedPrimitive.MeshIndex = meshIndex;
                batchedPrimitive.BatchIndex = static_cast<unsigned int>(batchIndex);
                batchedPrimitive.FirstVertex = batch.VertexCount;
                batchedPrimitive.VertexCount = vertexCount;
                batchedPrimitive.FirstIndex = batch.IndexCount;
                batchedPrimitive.IndexCount = indexCount;

                batch.VertexCount += vertexCount;
                batch.IndexCount += indexCount;
            }
        }

        // Allocate the storage of each batch in one go. Growing the arrays primitive by primitive would
        // reallocate and copy the whole content every time, since ByteArray has no spare capacity
        for (GeometryBatch& batch : batches)
        {
            batch.Vertices = MakeShared<VertexArray>(batch.Layout, batch.VertexCount);
            if (batch.IndexCount > 0)
                batch.Indices = MakeShared<IndexArray>(batch.IndexType, batch.IndexCount);
        }

        for (const BatchedPrimitive& batchedPrimitive : batchedPrimitives)
        {
            GeometryBatch& batch = batches[batchedPrimitive.BatchIndex];

            CopyVertices(model, *batchedPrimitive.Primitive, *batch.Vertices, batchedPrimitive.FirstVertex, batchedPrimitive.VertexCount);
            GenerateBiTangents(*batch.Vertices, batchedPrimitive.FirstVertex, batchedPrimitive.VertexCount);

            if (batchedPrimitive.IndexCount > 0)
            {
                const tinygltf::Accessor& indexAccessor = model.accessors[batchedPrimitive.Primitive->indices];
                CopyIndices(model, indexAccessor, *batch.Indices, batchedPrimitive.FirstIndex, batchedPrimitive.IndexCount);
            }
        }

        // Finally expose one MeshInfo per couple of gltf mesh and batch. All the meshes that landed in a
        // given batch reference its arrays, so they end up sharing a single pair of GPU buffers
        HashMap<Uint64, unsigned int> meshInfoIndices;
        for (const BatchedPrimitive& batchedPrimitive : batchedPrimitives)
        {
            const GeometryBatch& batch = batches[batchedPrimitive.BatchIndex];
            const tinygltf::Mesh& gltfMesh = model.meshes[batchedPrimitive.MeshIndex];
            const bool indexed = batchedPrimitive.IndexCount > 0;

            SubMeshInfo subMesh;
            subMesh.Name = gltfMesh.name.c_str();
            subMesh.Count = static_cast<unsigned int>(indexed ? batchedPrimitive.IndexCount : batchedPrimitive.VertexCount);
            subMesh.VertexCount = static_cast<unsigned int>(batchedPrimitive.VertexCount);
            subMesh.FirstVertex = static_cast<unsigned int>(batchedPrimitive.FirstVertex);
            subMesh.FirstIndex = static_cast<unsigned int>(batchedPrimitive.FirstIndex);
            subMesh.PrimitiveTopology = GltfUtils::ConvertPrimitiveTopology(batchedPrimitive.Primitive->mode);
            subMesh.MaterialIndex = batchedPrimitive.Primitive->material == -1 ? 0 : batchedPrimitive.Primitive->material + 1; // material 0 is the default one (index -1 in gltf)

            const Uint64 meshInfoKey = static_cast<Uint64>(batchedPrimitive.MeshIndex) << 32 | batchedPrimitive.BatchIndex;

            Optional<unsigned int&> meshInfoIndex = meshInfoIndices.TryGet(meshInfoKey);
            if (!meshInfoIndex.IsEmpty())
            {
                mMeshes[*meshInfoIndex].SubMeshes.Add(Move(subMesh));
                continue;
            }

            MeshInfo meshInfo;
            meshInfo.Name = gltfMesh.name.c_str();
            meshInfo.Vertices = batch.Vertices;
            meshInfo.Indices = batch.Indices;
            meshInfo.SubMeshes.Add(Move(subMesh));

            mMeshes.Add(Move(meshInfo));

            const unsigned int createdMeshInfoIndex = static_cast<unsigned int>(mMeshes.GetSize()) - 1;
            meshInfoIndices.Put(meshInfoKey, createdMeshInfoIndex);
            mMeshIndirections[batchedPrimitive.MeshIndex].Add(createdMeshInfoIndex);
        }

        CK_LOG(SceneLoaderLogCategory, LogLevel::Info, CK_TEXT("Packed %u primitives of %u meshes into %u geometry batches"),
               static_cast<unsigned int>(batchedPrimitives.GetSize()), static_cast<unsigned int>(model.meshes.size()), static_cast<unsigned int>(batches.GetSize()));
    }

    SceneContainer::NodeInfo GltfSceneContainer::ProcessNode(const tinygltf::Model& model, const tinygltf::Node& gltfNode)
    {
        Array<NodeInfo> childrenNodes;
        childrenNodes.Reserve(gltfNode.children.size());
        for (int childSceneNodeIndex : gltfNode.children)
        {
            childrenNodes.Add(ProcessNode(model, model.nodes[childSceneNodeIndex]));
        }

        Transformation localTransformation;
        if (gltfNode.matrix.empty())
        {
            localTransformation = Transformation::Identity();

            if (!gltfNode.translation.empty())
                localTransformation.SetTranslation(GltfUtils::ConvertVector3(gltfNode.translation));

            if (!gltfNode.rotation.empty())
                localTransformation.SetRotation(GltfUtils::ConvertQuaternion(gltfNode.rotation));

            if (!gltfNode.scale.empty())
                localTransformation.SetScale(GltfUtils::ConvertVector3(gltfNode.scale));
        }
        else
        {
            Matrix4<float> matrix;
            for (unsigned int i = 0; i < 4; i++)
            {
                for (unsigned int j = 0; j < 4; j++)
                    matrix.At(j, i) = static_cast<float>(gltfNode.matrix.at(i * 4 + j));
            }

            localTransformation = Transformation::Decompose(matrix);
        }

        NodeInfo nodeInfo;
        nodeInfo.Children = Move(childrenNodes);
        nodeInfo.LocalTransformation = localTransformation;

        if (gltfNode.mesh != -1)
        {
            mMeshIndirections.TryGet(static_cast<unsigned int>(gltfNode.mesh)).Then([&](const Array<unsigned int>& meshIndices) {
                nodeInfo.MeshIndices = meshIndices;
            });
        }

        if (int cameraIndex = gltfNode.camera; cameraIndex != -1)
            nodeInfo.Camera = &mCameras[cameraIndex];

        if (int lightIndex = gltfNode.light; lightIndex != -1)
            nodeInfo.Light = &mLights[lightIndex];

        return nodeInfo;
    }
}
