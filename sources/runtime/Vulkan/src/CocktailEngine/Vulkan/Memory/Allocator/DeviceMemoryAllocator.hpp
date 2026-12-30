#ifndef COCKTAILENGINE_VULKAN_MEMORY_ALLOCATOR_DEVICEMEMORYALLOCATOR_HPP
#define COCKTAILENGINE_VULKAN_MEMORY_ALLOCATOR_DEVICEMEMORYALLOCATOR_HPP

#include <CocktailEngine/Vulkan/Memory/Allocator/DeviceMemoryChunk.hpp>
#include <CocktailEngine/Vulkan/VulkanUtils.hpp>

namespace Ck::Vulkan
{
    class RenderDevice;

    /**
     * \brief High-level Vulkan device memory allocator
     *
     * This class manages Vulkan memory allocations by organizing them into
     * DeviceMemoryChunk objects and sub-allocating DeviceMemoryBlock instances.
     *
     * It handles resource allocation for buffers and textures, selecting appropriate
     * memory types, managing dedicated allocations when required, and performing
     * garbage collection to reduce fragmentation.
     */
    class DeviceMemoryAllocator
    {
    public:

        /**
         * \brief Constructs a memory allocator
         *
         * \param renderDevice The render device used for Vulkan memory operations
         * \param defaultChunkSize Default size (in bytes) used when creating new memory chunks
         */
        DeviceMemoryAllocator(RenderDevice* renderDevice, std::size_t defaultChunkSize);

        /**
         * \brief Destructor
         *
         * Releases all allocated memory chunks and associated resources.
         */
        ~DeviceMemoryAllocator();

        /**
         * \brief Allocates memory for a texture
         *
         * Determines memory requirements, selects a suitable memory type,
         * and allocates a memory block. May use a dedicated allocation if required.
         *
         * \param texture The texture to allocate memory for
         *
         * \return Pointer to the allocated memory block, or nullptr on failure
         */
        DeviceMemoryBlock* Allocate(const AbstractTexture& texture);

        /**
         * \brief Allocates memory for a buffer
         *
         * Determines memory requirements, selects a suitable memory type,
         * and allocates a memory block. May use a dedicated allocation if required.
         *
         * \param buffer The buffer to allocate memory for
         *
         * \return Pointer to the allocated memory block, or nullptr on failure
         */
        DeviceMemoryBlock* Allocate(const Buffer& buffer);

        /**
         * \brief Performs garbage collection on memory chunks
         *
         * Releases every chunk that no longer holds a live block, then optionally merges the
         * adjacent free blocks of the chunks that remain.
         *
         * Only the release hands memory back to the driver. Merging hands back none: it widens the
         * free blocks a chunk already holds, so that an allocation no single fragment could take is
         * served from there rather than from a new chunk. It is forced when a heap is over its
         * budget for that reason, nothing being returnable at that point, while the allocations
         * that follow can still be kept from making it worse.
         *
         * \param coalesce True to merge the adjacent free blocks of the surviving chunks
         */
        void GarbageCollect(bool coalesce);

    private:

        /**
         * \brief How much of a memory heap this process may use, and how much it already uses
         *
         * Reported by VK_EXT_memory_budget. Unlike VkMemoryHeap::size, which is the physical size
         * of the heap, a budget accounts for what the rest of the system is doing: another
         * process, the compositor, the desktop. It is therefore only valid at the instant it was
         * queried and is never cached.
         *
         * Both values are a driver estimate rather than a contract: an allocation that fits in
         * \p Budget can still fail, and one that does not fit can still succeed. They drive the
         * allocator's policy, never its correctness.
         *
         * \see RenderDeviceFeature::MemoryBudget
         * \see QueryHeapBudget
         */
        struct HeapBudget
        {
            /**
             * \brief Whether the driver actually reported a budget
             *
             * False when the RenderDeviceFeature::MemoryBudget feature is unsupported, in which
             * case every other member is meaningless and the allocator behaves as unconstrained.
             */
            bool Known = false;

            /**
             * \brief Number of bytes of the heap this process may use
             *
             * Only meaningful when \p Known is true.
             */
            VkDeviceSize Budget = 0;

            /**
             * \brief Number of bytes of the heap this process currently uses
             *
             * Counts only this process' allocations, and counts them per heap rather than per
             * memory type, so usage cannot be attributed to one memory type when several share a
             * heap. Only meaningful when \p Known is true.
             */
            VkDeviceSize Usage = 0;

            /**
             * \brief Retrieves how many bytes are left before the budget is reached
             *
             * \return The remaining bytes, zero when already over budget or when unknown
             */
            VkDeviceSize GetAvailable() const
            {
                if (!Known || Usage >= Budget)
                    return 0;

                return Budget - Usage;
            }
        };

        /**
         * \brief Tells whether a result is a heap refusing an allocation rather than a misuse
         *
         * Only a refusal is worth reclaiming memory for and falling back on. Anything else is a
         * defect in how the allocation was formed, which retrying would merely repeat.
         *
         * \param result The result returned by the failing allocation
         *
         * \return True when the allocation can be worth attempting differently
         */
        static bool IsAllocationRefused(VkResult result);

        /**
         * \brief Reports that a memory type refused an allocation and another will be tried
         *
         * The fallback keeps the resource working on memory the device reads more slowly, which
         * nothing downstream can observe. Reporting it is what makes that cost attributable.
         *
         * \param refusedMemoryTypeIndex Memory type that refused the allocation
         * \param fallbackMemoryTypeIndex Memory type about to be tried instead
         * \param size Size of the refused allocation
         * \param exception Exception carrying the result the heap answered with
         */
        static void ReportMemoryTypeFallback(unsigned int refusedMemoryTypeIndex, unsigned int fallbackMemoryTypeIndex, VkDeviceSize size, const ApiException& exception);

        /**
         * \brief Queries the budget of the heap backing a memory type
         *
         * \param memoryTypeIndex Index of the memory type whose heap is queried
         *
         * \return The budget of the heap, unknown when the feature is unsupported
         */
        HeapBudget QueryHeapBudget(unsigned int memoryTypeIndex) const;

        /**
         * \brief Tells whether any heap of the physical device is over its budget
         *
         * Being over budget is not an error and nothing else will report it: drivers commonly back
         * the excess with host memory reached over PCIe, which keeps everything working while
         * costing an order of magnitude in bandwidth on the resources concerned.
         *
         * \return True when at least one heap is over budget, false otherwise or when unsupported
         */
        bool IsAnyHeapOverBudget() const;

        /**
         * \brief Retrieves memory requirements for a buffer
         *
         * \param buffer The buffer to query
         * \param requirements Output Vulkan memory requirements
         * \param dedicated Output flag indicating whether a dedicated allocation is required
         */
        void GetBufferMemoryRequirements(const Buffer& buffer, VkMemoryRequirements& requirements, bool& dedicated) const;

        /**
         * \brief Retrieves memory requirements for a texture
         *
         * \param texture The texture to query
         * \param requirements Output Vulkan memory requirements
         * \param dedicated Output flag indicating whether a dedicated allocation is required
         */
        void GetTextureMemoryRequirements(const AbstractTexture& texture, VkMemoryRequirements& requirements, bool& dedicated) const;

        /**
         * \brief Collects the memory types able to serve a renderer memory type, best first
         *
         * A memory type is eligible when the resource accepts it and when it exposes every
         * property its Renderer::MemoryType requires. The eligible ones are ordered by how many of
         * the properties that memory type merely prefers they expose, so that hardware offering
         * them is used for what it offers while hardware that does not is still served.
         *
         * More than the first is reported because the first can still be refused by its heap, and
         * the ones behind it remain correct, only slower.
         *
         * \param typeIndexMask Bitmask of the memory types the resource can be bound to
         * \param memoryType Desired memory usage type
         * \param memoryTypeIndexes Output indexes of the eligible memory types, best first
         *
         * \throw RuntimeException When no memory type exposes the required properties
         *
         * \return The number of indexes written to \p memoryTypeIndexes, never zero
         */
        unsigned int CollectMemoryTypeIndexes(unsigned int typeIndexMask, Renderer::MemoryType memoryType, StaticArray<unsigned int, VK_MAX_MEMORY_TYPES>& memoryTypeIndexes) const;

        /**
         * \brief Allocates memory for a resource, falling back when a memory type refuses it
         *
         * \tparam T Resource type (buffer or texture)
         *
         * \param resource The resource to allocate memory for
         * \param memoryType Desired memory usage type
         * \param priority Memory priority hint
         * \param memoryRequirements Vulkan memory requirements
         * \param dedicated Whether the resource needs a chunk of its own
         *
         * \return Pointer to the allocated memory block
         */
        template <typename T>
        DeviceMemoryBlock* AllocateResourceMemory(const T* resource, Renderer::MemoryType memoryType, Renderer::MemoryPriority priority,
                                                  const VkMemoryRequirements& memoryRequirements, bool dedicated)
        {
            StaticArray<unsigned int, VK_MAX_MEMORY_TYPES> memoryTypeIndexes;
            const unsigned int count = CollectMemoryTypeIndexes(memoryRequirements.memoryTypeBits, memoryType, memoryTypeIndexes);

            // Candidates are tried best first, and giving up on one is the whole point: a Unified
            // resource that no longer fits the device-local window it would prefer is served from
            // plain host memory rather than not served at all. The last candidate is tried outside
            // the loop, so that a refusal with nothing left behind it reaches the caller.
            for (unsigned int i = 0; i + 1 < count; i++)
            {
                try
                {
                    return AllocateFromMemoryType(resource, priority, memoryRequirements, memoryTypeIndexes[i], dedicated);
                }
                catch (const ApiException& exception)
                {
                    if (!IsAllocationRefused(exception.GetErrorCode()))
                        throw;

                    ReportMemoryTypeFallback(memoryTypeIndexes[i], memoryTypeIndexes[i + 1], memoryRequirements.size, exception);
                }
            }

            return AllocateFromMemoryType(resource, priority, memoryRequirements, memoryTypeIndexes[count - 1], dedicated);
        }

        /**
         * \brief Allocates memory for a resource from one given memory type
         *
         * \tparam T Resource type (buffer or texture)
         *
         * \param resource The resource to allocate memory for
         * \param priority Memory priority hint
         * \param memoryRequirements Vulkan memory requirements
         * \param memoryTypeIndex Memory type to allocate from
         * \param dedicated Whether the resource needs a chunk of its own
         *
         * \throw ApiException When the heap backing the memory type refuses the allocation
         *
         * \return Pointer to the allocated memory block
         */
        template <typename T>
        DeviceMemoryBlock* AllocateFromMemoryType(const T* resource, Renderer::MemoryPriority priority, const VkMemoryRequirements& memoryRequirements,
                                                  unsigned int memoryTypeIndex, bool dedicated)
        {
            if (dedicated)
                return AllocateDedicatedBlock(resource, priority, memoryRequirements, memoryTypeIndex);

            return AllocateBlock(priority, memoryRequirements, memoryTypeIndex);
        }

        /**
         * \brief Creates a memory chunk, reclaiming and trying once more when a heap refuses it
         *
         * The arguments are taken by reference rather than forwarded because they are passed to
         * the pool twice, once per attempt, which a forwarded argument would not survive.
         *
         * \tparam Args Types of the DeviceMemoryChunk constructor arguments
         *
         * \param args Arguments to construct the chunk with
         *
         * \throw ApiException When the heap refuses the allocation a second time
         *
         * \return The newly created chunk
         */
        template <typename... Args>
        ObjectPoolUniquePtr<DeviceMemoryChunk> CreateChunk(const Args&... args)
        {
            try
            {
                return mChunkPool.Allocate(mRenderDevice, mBlockPool, args...);
            }
            catch (const ApiException& exception)
            {
                if (!IsAllocationRefused(exception.GetErrorCode()))
                    throw;
            }

            // What the allocator holds and nobody uses is worth more to the heap than to us here.
            // Only chunks that became entirely free go back, which is exactly what a heap that just
            // refused an allocation has room for.
            GarbageCollect(true);

            return mChunkPool.Allocate(mRenderDevice, mBlockPool, args...);
        }

        /**
         * \brief Allocates a dedicated memory block for a resource
         *
         * Creates a new chunk dedicated to a single resource and allocates a block
         * matching its exact memory requirements.
         *
         * \tparam T Resource type (buffer or texture)
         *
         * \param resource The resource to allocate memory for
         * \param priority Memory priority hint
         * \param memoryRequirements Vulkan memory requirements
         * \param memoryTypeIndex Selected memory type index
         *
         * \return Pointer to the allocated memory block
         */
        template <typename T>
        DeviceMemoryBlock* AllocateDedicatedBlock(const T* resource, Renderer::MemoryPriority priority, const VkMemoryRequirements& memoryRequirements,
                                                  unsigned int memoryTypeIndex)
        {
            auto chunk = CreateChunk(resource, priority, memoryRequirements.size, memoryTypeIndex);
            auto block = chunk->AllocateBlock(memoryRequirements.alignment, memoryRequirements.size);

            mChunks.Add(Move(chunk));

            return block;
        }

        /**
         * \brief Allocates a block from existing or new chunks
         *
         * Searches for a suitable chunk matching the requested memory type and priority,
         * or creates a new one if necessary.
         *
         * \param priority Memory priority hint
         * \param memoryRequirements Vulkan memory requirements
         * \param memoryTypeIndex Selected memory type index
         *
         * \return Pointer to the allocated block, or nullptr if allocation failed
         */
        DeviceMemoryBlock* AllocateBlock(Renderer::MemoryPriority priority, const VkMemoryRequirements& memoryRequirements, unsigned int memoryTypeIndex);

        /**
         * \brief Searches the chunks already held for one able to satisfy an allocation
         *
         * \param priority Memory priority hint
         * \param memoryRequirements Vulkan memory requirements
         * \param memoryTypeIndex Selected memory type index
         *
         * \return Pointer to the allocated block, or nullptr when no chunk could satisfy it
         */
        DeviceMemoryBlock* FindBlock(Renderer::MemoryPriority priority, const VkMemoryRequirements& memoryRequirements, unsigned int memoryTypeIndex);

        /**
         * \brief Chooses the size of a chunk about to be created
         *
         * Defaults to the configured chunk size, shrinks it when the heap has little budget left,
         * and never returns less than what the allocation itself requires.
         *
         * \param requiredSize Size the allocation the chunk is created for needs
         * \param budget Budget of the heap backing the chunk, possibly unknown
         *
         * \return The size of the chunk to create
         */
        std::size_t ChooseChunkSize(VkDeviceSize requiredSize, const HeapBudget& budget) const;

        /**
         * \brief Reports, once per episode, that a heap no longer has room for what is allocated
         *
         * \param memoryTypeIndex Memory type whose heap is concerned
         * \param budget Budget of the heap backing the memory type
         * \param chunkSize Size of the chunk about to be created
         */
        void ReportBudgetPressure(unsigned int memoryTypeIndex, const HeapBudget& budget, std::size_t chunkSize);

        RenderDevice* mRenderDevice; /*!< Owning render device */
        std::size_t mDefaultChunkSize; /*!< Default size used when allocating new chunks */
        ObjectPool<DeviceMemoryChunk> mChunkPool; /*!< Pool for allocating memory chunks */
        ObjectPool<DeviceMemoryBlock> mBlockPool; /*!< Pool for allocating memory blocks */
        Array<ObjectPoolUniquePtr<DeviceMemoryChunk>> mChunks; /*!< List of active memory chunks */
        bool mBudgetPressureReported = false; /*!< Whether the current budget pressure episode was already reported */
    };
}

#endif // COCKTAILENGINE_VULKAN_MEMORY_ALLOCATOR_DEVICEMEMORYALLOCATOR_HPP
