#include <cassert>

#include <CocktailEngine/Vulkan/Buffer/Buffer.hpp>
#include <CocktailEngine/Vulkan/Memory/Allocator/DeviceMemoryBlock.hpp>
#include <CocktailEngine/Vulkan/Memory/Allocator/DeviceMemoryChunk.hpp>
#include <CocktailEngine/Vulkan/RenderDevice.hpp>
#include <CocktailEngine/Vulkan/VulkanUtils.hpp>

namespace Ck::Vulkan
{
    DeviceMemoryBlock::DeviceMemoryBlock(DeviceMemoryChunk* chunk, VkDeviceSize offset, VkDeviceSize size, void* ptr) :
        mChunk(chunk),
        mOffset(offset),
        mPadding(0),
        mSize(size),
        mPtr(ptr),
        mFree(true)
    {
        /// Nothing
    }

    VkDeviceSize DeviceMemoryBlock::ComputeAllocationPadding(VkDeviceSize alignment) const
    {
        if (alignment == 0)
            return 0;

        // The outer modulo is what an offset already on the alignment needs: the distance to the
        // next multiple is a full alignment for it, where nothing has to be skipped at all. Vulkan
        // sizes being mostly multiples of the alignment they come with, offsets stay on it as the
        // chunk fills, so that is the common case rather than the corner one.
        return (alignment - (mOffset % alignment)) % alignment;
    }

    void DeviceMemoryBlock::BindToBuffer(const RenderDevice& renderDevice, const Buffer& buffer) const
    {
        COCKTAIL_VK_CHECK(vkBindBufferMemory(renderDevice.GetHandle(), buffer.GetHandle(), GetChunk()->GetDeviceMemory()->GetHandle(), mOffset + mPadding));
    }

    void DeviceMemoryBlock::BindToTexture(const RenderDevice& renderDevice, const AbstractTexture& texture) const
    {
        COCKTAIL_VK_CHECK(vkBindImageMemory(renderDevice.GetHandle(), texture.GetHandle(), GetChunk()->GetDeviceMemory()->GetHandle(), mOffset + mPadding));
    }

    ObjectPoolUniquePtr<DeviceMemoryBlock> DeviceMemoryBlock::Split(ObjectPool<DeviceMemoryBlock>& blockPool, VkDeviceSize alignment, VkDeviceSize size)
    {
        assert(mFree);

        mPadding = ComputeAllocationPadding(alignment);
        assert(mPadding + size <= mSize);

        VkDeviceSize oldSize = mSize;
        mSize = mPadding + size;

        if (mSize == oldSize)
            return nullptr;

        void* ptr = nullptr;
        if (mPtr)
            ptr = static_cast<unsigned char*>(mPtr) + mSize;

        return blockPool.Allocate(mChunk, mOffset + mSize, oldSize - mSize, ptr);
    }

    void DeviceMemoryBlock::Merge(const DeviceMemoryBlock& block)
    {
        assert(mOffset + mSize == block.mOffset);
        mSize += block.mSize;
    }

    void* DeviceMemoryBlock::Map(VkDeviceSize offset) const
    {
        if (!mPtr)
            return nullptr;

        return static_cast<unsigned char*>(mPtr) + mPadding + offset;
    }

    void DeviceMemoryBlock::Acquire()
    {
        mFree = false;
    }

    void DeviceMemoryBlock::Release()
    {
        mFree = true;
    }

    DeviceMemoryChunk* DeviceMemoryBlock::GetChunk() const
    {
        return mChunk;
    }

    VkDeviceSize DeviceMemoryBlock::GetSize() const
    {
        return mSize;
    }

    bool DeviceMemoryBlock::IsFree() const
    {
        return mFree;
    }
}
