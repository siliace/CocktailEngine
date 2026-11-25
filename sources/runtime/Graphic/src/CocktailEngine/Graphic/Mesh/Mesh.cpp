#include <CocktailEngine/Graphic/Geometry/Index/IndexArray.hpp>
#include <CocktailEngine/Graphic/Geometry/Vertex/VertexArray.hpp>
#include <CocktailEngine/Graphic/Mesh/Mesh.hpp>

namespace Ck
{
    Mesh::Mesh(SharedPtr<VertexArray> vertices, SharedPtr<IndexArray> indices, Array<SubMesh> subMeshes) :
        mVertices(Move(vertices)),
        mIndices(Move(indices)),
        mSubMeshes(Move(subMeshes))
    {
        assert(mVertices);
        assert(!mSubMeshes.IsEmpty());

        for (const SubMesh& subMesh : mSubMeshes)
            mMaterialIndices.Add(subMesh.MaterialIndex);

        GenerateBoundingBox();
    }

    Mesh::Mesh(SharedPtr<VertexArray> vertices, SharedPtr<IndexArray> indices, Renderer::PrimitiveTopology primitiveTopology) :
        mVertices(Move(vertices)),
        mIndices(Move(indices))
    {
        assert(mVertices);

        SubMesh subMesh;
        subMesh.Count = mIndices ? mIndices->GetIndexCount() : mVertices->GetVertexCount();
        subMesh.VertexCount = mVertices->GetVertexCount();
        subMesh.PrimitiveTopology = primitiveTopology;
        subMesh.MaterialIndex = 0;
        mSubMeshes.Add(subMesh);

        mMaterialIndices.Add(0);

        GenerateBoundingBox();
    }

    bool Mesh::IsIndexed() const
    {
        return mIndices != nullptr;
    }

    const SharedPtr<VertexArray>& Mesh::GetVertices() const
    {
        return mVertices;
    }

    const SharedPtr<IndexArray>& Mesh::GetIndices() const
    {
        return mIndices;
    }

    const Array<Mesh::SubMesh>& Mesh::GetSubMeshes() const
    {
        return mSubMeshes;
    }

    const HashSet<unsigned int>& Mesh::GetMaterialIndices() const
    {
        return mMaterialIndices;
    }

    Box<float> Mesh::GetBoundingBox() const
    {
        return mBoundingBox;
    }

    void Mesh::GenerateBoundingBox()
    {
        SharedPtr<VertexLayout> vertexLayout = mVertices->GetVertexLayout();
        const VertexAttribute* positionAttribute = vertexLayout->FindAttribute(VertexAttributeSemantic::Position);
        if (!positionAttribute)
            return;

        assert(positionAttribute->GetType() == DataType::Float32);
        assert(positionAttribute->GetElementCount() == 2 || positionAttribute->GetElementCount() == 3);

        Vector3<float> maxBounds = Vector3<float>(std::numeric_limits<float>::lowest());
        Vector3<float> minBounds = Vector3<float>(std::numeric_limits<float>::max());

        const std::size_t totalVertexCount = mVertices->GetVertexCount();
        const bool isFlat = positionAttribute->GetElementCount() == 2;

        // The vertex array can be shared with other meshes, so only the vertices referenced by our own
        // sub-meshes must be taken into account
        bool empty = true;
        for (const SubMesh& subMesh : mSubMeshes)
        {
            const std::size_t firstVertex = std::min<std::size_t>(subMesh.FirstVertex, totalVertexCount);
            const std::size_t vertexCount = subMesh.VertexCount > 0 ? subMesh.VertexCount : totalVertexCount - firstVertex;
            const std::size_t lastVertex = std::min<std::size_t>(firstVertex + vertexCount, totalVertexCount);

            for (std::size_t i = firstVertex; i < lastVertex; i++)
            {
                VertexRef vertex = mVertices->At(i);

                const float* position = static_cast<const float*>(vertex.Get(VertexAttributeSemantic::Position));

                maxBounds.X() = std::max(maxBounds.X(), position[0]);
                minBounds.X() = std::min(minBounds.X(), position[0]);

                maxBounds.Y() = std::max(maxBounds.Y(), position[1]);
                minBounds.Y() = std::min(minBounds.Y(), position[1]);

                if (!isFlat)
                {
                    maxBounds.Z() = std::max(maxBounds.Z(), position[2]);
                    minBounds.Z() = std::min(minBounds.Z(), position[2]);
                }

                empty = false;
            }
        }

        if (empty)
            return;

        if (isFlat)
        {
            minBounds.Z() = 0.f;
            maxBounds.Z() = 0.f;
        }

        mBoundingBox = Box<float>(minBounds, maxBounds);
    }
}
