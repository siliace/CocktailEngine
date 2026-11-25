#include <CocktailEngine/Core/Memory/Ptr.hpp>

#include <CocktailEngine/Graphic/Scene/Shape/StaticMeshShape.hpp>

namespace Ck
{
    StaticMeshShape::StaticMeshShape(GraphicEngine& graphicEngine, SharedPtr<Mesh> mesh, const Array<SharedPtr<Material>>& materials) :
        mMesh(Move(mesh))
    {
        mVertexBuffer = graphicEngine.CreateVertexBuffer(mMesh->GetVertices());
        if (mMesh->IsIndexed())
            mIndexBuffer = graphicEngine.CreateIndexBuffer(mMesh->GetIndices());

        BuildGeometries(materials);
    }

    StaticMeshShape::StaticMeshShape(SharedPtr<Mesh> mesh, const Array<SharedPtr<Material>>& materials, SharedPtr<VertexBuffer> vertexBuffer,
                                     SharedPtr<IndexBuffer> indexBuffer) :
        mMesh(Move(mesh)),
        mVertexBuffer(Move(vertexBuffer)),
        mIndexBuffer(Move(indexBuffer))
    {
        assert(mVertexBuffer);
        assert(mVertexBuffer->GetVertexArray() == mMesh->GetVertices());
        assert(!mMesh->IsIndexed() || (mIndexBuffer && mIndexBuffer->GetIndexArray() == mMesh->GetIndices()));

        BuildGeometries(materials);
    }

    void StaticMeshShape::BuildGeometries(const Array<SharedPtr<Material>>& materials)
    {
        mMaterials.Reserve(materials.GetSize());

        for (const Mesh::SubMesh& subMesh : mMesh->GetSubMeshes())
        {
            unsigned int materialIndex = subMesh.MaterialIndex;

            SharedPtr<Material> material = materials[materialIndex];

            mMaterials.Add(material);
            mGeometries[material.Get()].Add({ subMesh.Count, subMesh.FirstVertex, subMesh.FirstIndex, subMesh.PrimitiveTopology });
        }
    }

    void StaticMeshShape::AddToQueue(RenderQueue& queue, const Transformation& cameraTransformation, const Transformation& worldTransformation)
    {
        float distanceToCamera = Vector3<float>::DistanceBetween(worldTransformation.GetTranslation(), cameraTransformation.GetTranslation());

        StaticMeshRecordInfo recordInfo;
        recordInfo.Model = worldTransformation.ToMatrix();

        if (mIndexBuffer)
        {
            recordInfo.IndexBuffer = mIndexBuffer->GetUnderlyingResource();
            recordInfo.IndexType = mIndexBuffer->GetIndexArray()->GetIndexType();
            recordInfo.IndexBufferOffset = 0;
        }

        recordInfo.VertexBufferCount = 1;
        recordInfo.VertexBuffers[0].Buffer = mVertexBuffer->GetUnderlyingResource();
        recordInfo.VertexBuffers[0].Offset = 0;
        recordInfo.VertexBuffers[0].Layout = mVertexBuffer->GetVertexArray()->GetVertexLayout().Get();

        for (Ptr<Material> material : mMaterials)
        {
            if (material->GetAlphaMode() == Material::AlphaMode::Opaque && queue.GetBlendingMode() == RenderQueue::BlendingMode::Transparent)
                continue;

            if (material->GetAlphaMode() != Material::AlphaMode::Opaque && queue.GetBlendingMode() == RenderQueue::BlendingMode::Opaque)
                continue;

            recordInfo.AlphaMode = material->GetAlphaMode();
            recordInfo.AlphaCutoff = material->GetAlphaCutoff();
            recordInfo.DoubleSided = material->IsDoubleSided();
            recordInfo.MaterialBaseColor = material->GetParameters().Base;
            recordInfo.MaterialEmissiveColor = material->GetParameters().Emission;
            recordInfo.MaterialMetallic = material->GetParameters().Metallic;
            recordInfo.MaterialRoughness = material->GetParameters().Roughness;
            for (Material::TextureType textureType : Enum<Material::TextureType>::Values)
            {
                if (SharedPtr<TextureResource> texture = material->GetTexture(textureType))
                    recordInfo.MaterialTextures[textureType] = texture->GetView();
            }

            mGeometries.TryGet(material.Get()).Then([&](const Array<Geometry>& geometries) {
                for (const Geometry& geometry : geometries)
                {
                    recordInfo.Count = geometry.Count;
                    recordInfo.FirstVertex = geometry.FirstVertex;
                    recordInfo.FirstIndex = geometry.FirstIndex;

                    EmitRecord(queue, recordInfo, material->GetShadingMode(), distanceToCamera);
                }
            });
        }
    }

    void StaticMeshShape::ExtendBoundingVolume(Volume<float>& volume)
    {
        // The mesh already computed the bounds of the vertices it owns. Re-walking the vertex array here
        // would be wasteful, and plainly wrong when the array is shared with other meshes
        volume.Extend(mMesh->GetBoundingBox());
    }

    void StaticMeshShape::EmitRecord(RenderQueue& queue, const StaticMeshRecordInfo& staticMeshRecordInfo, Material::ShadingMode shadingMode, Uint64 sortingKey)
    {
        queue.PushStaticMesh(staticMeshRecordInfo, shadingMode, sortingKey);
    }
}
