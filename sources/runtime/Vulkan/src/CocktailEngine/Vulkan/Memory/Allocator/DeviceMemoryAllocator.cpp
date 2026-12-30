#include <bit>
#include <cassert>

#include <CocktailEngine/Core/Exception.hpp>
#include <CocktailEngine/Core/Log/Log.hpp>
#include <CocktailEngine/Core/Memory/Ptr.hpp>

#include <CocktailEngine/Vulkan/Buffer/Buffer.hpp>
#include <CocktailEngine/Vulkan/Memory/Allocator/DeviceMemoryAllocator.hpp>
#include <CocktailEngine/Vulkan/RenderDevice.hpp>
#include <CocktailEngine/Vulkan/Vulkan.hpp>
#include <CocktailEngine/Vulkan/VulkanUtils.hpp>

namespace Ck::Vulkan
{
    namespace
    {
        /**
         * \brief Fraction of the remaining heap budget a single chunk may reserve
         *
         * A chunk is a speculative reservation: it is sized to serve allocations that have not
         * been requested yet. Spending everything that is left on the first one to ask defeats
         * that, so a chunk is capped to a quarter of what remains once the heap gets tight.
         */
        constexpr VkDeviceSize MaxChunkBudgetDivisor = 4;

        /**
         * \brief Queries the memory properties of a physical device with the budget chained in
         *
         * The budget is re-queried every time it is needed rather than cached: it moves as the
         * rest of the system allocates and frees, so a stored value describes a state that no
         * longer holds.
         */
        bool QueryMemoryProperties(RenderDevice* renderDevice, VkPhysicalDeviceMemoryProperties2KHR& memoryProperties, VkPhysicalDeviceMemoryBudgetPropertiesEXT& budgetProperties)
        {
            if (!renderDevice->IsFeatureSupported(RenderDeviceFeature::MemoryBudget))
                return false;

            memoryProperties = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2_KHR, nullptr };
            budgetProperties = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT, nullptr };
            Chain(memoryProperties, budgetProperties);

            vkGetPhysicalDeviceMemoryProperties2KHR(renderDevice->GetPhysicalDeviceHandle(), &memoryProperties);

            return true;
        }

        /**
         * \brief Retrieves the Vulkan memory properties a renderer memory type asks for
         *
         * Answering in two sets is what lets one memory type describe hardware it cannot make
         * assumptions about: what the resource is unable to work without, and what merely makes it
         * faster wherever the hardware happens to offer it.
         *
         * Renderer::MemoryType::Unified is the case this exists for. It has to be mappable, and it
         * is device local only on hardware that shares its memory with the host or exposes its
         * whole VRAM through a resizable BAR. Asking for both would leave a discrete GPU without a
         * single eligible memory type.
         *
         * Both outputs are assigned unconditionally, so neither has to be initialized beforehand.
         *
         * \param memoryType The memory type to translate
         * \param required Output properties a memory type has to expose, all of them, to be a candidate
         * \param optional Output properties that rank one candidate above another, none being mandatory
         */
        void GetMemoryTypeProperties(Renderer::MemoryType memoryType, VkMemoryPropertyFlags& required, VkMemoryPropertyFlags& optional)
        {
            required = 0;
            optional = 0;

            switch (memoryType)
            {
                // Uploaded once through a staging buffer, then read by the device for the rest of
                // its life: nothing the host does afterwards justifies leaving device memory.
                case Renderer::MemoryType::Static: required = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT; break;

                // Written by the host and copied to its device-local destination, so the device
                // reads it once. Being device local itself would spend VRAM on a transit area.
                case Renderer::MemoryType::Dynamic: required = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT; break;

                // Written by the host and read by the device straight from there, which is the
                // point of the type and makes mapping non-negotiable. Being device local on top
                // saves the device a read over PCIe and is taken wherever it is offered.
                case Renderer::MemoryType::Unified:
                    required = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
                    optional = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
                    break;
            }

            // A memory type left out of the switch would come back requiring nothing, which makes
            // every memory type of the device eligible and the first one win. The switch carries no
            // default so that -Wswitch keeps reporting the omission where it can be fixed.
            assert(required != 0);
        }
    }

    DeviceMemoryAllocator::DeviceMemoryAllocator(RenderDevice* renderDevice, std::size_t defaultChunkSize) :
        mRenderDevice(renderDevice),
        mDefaultChunkSize(defaultChunkSize)
    {
        /// Nothing
    }

    DeviceMemoryAllocator::~DeviceMemoryAllocator()
    {
        mChunks.Clear();
    }

    DeviceMemoryBlock* DeviceMemoryAllocator::Allocate(const AbstractTexture& texture)
    {
        bool dedicated;
        VkMemoryRequirements memoryRequirements;
        GetTextureMemoryRequirements(texture, memoryRequirements, dedicated);

        DeviceMemoryBlock* block = AllocateResourceMemory(&texture, texture.GetMemoryType(), texture.GetPriority(), memoryRequirements, dedicated);

        block->BindToTexture(*mRenderDevice, texture);

        return block;
    }

    DeviceMemoryBlock* DeviceMemoryAllocator::Allocate(const Buffer& buffer)
    {
        bool dedicated;
        VkMemoryRequirements memoryRequirements;
        GetBufferMemoryRequirements(buffer, memoryRequirements, dedicated);

        DeviceMemoryBlock* block = AllocateResourceMemory(&buffer, buffer.GetMemoryType(), buffer.GetPriority(), memoryRequirements, dedicated);

        block->BindToBuffer(*mRenderDevice, buffer);

        return block;
    }

    void DeviceMemoryAllocator::GarbageCollect(bool coalesce)
    {
        mChunks.RemoveIf([&](Ptr<DeviceMemoryChunk> chunk) {
            return chunk->IsFree();
        });

        // Merging frees nothing, so it cannot bring a heap back under its budget. What it does is
        // keep the allocator from growing, a chunk whose free space is in one piece serving what
        // its fragments could not. Over budget, that is the only lever still available.
        if (!coalesce)
            coalesce = IsAnyHeapOverBudget();

        if (coalesce)
        {
            mChunks.ForEach([](Ptr<DeviceMemoryChunk> chunk) {
                chunk->CoalesceFreeBlocks();
            });
        }
    }

    bool DeviceMemoryAllocator::IsAllocationRefused(VkResult result)
    {
        switch (result)
        {
            // The heap, or the host memory the driver keeps its bookkeeping in, has no room left.
            case VK_ERROR_OUT_OF_DEVICE_MEMORY:
            case VK_ERROR_OUT_OF_HOST_MEMORY:

            // maxMemoryAllocationCount reached, which releasing chunks is exactly what undoes.
            case VK_ERROR_TOO_MANY_OBJECTS: return true;

            default: return false;
        }
    }

    void DeviceMemoryAllocator::ReportMemoryTypeFallback(unsigned int refusedMemoryTypeIndex, unsigned int fallbackMemoryTypeIndex, VkDeviceSize size,
                                                         const ApiException& exception)
    {
        CK_LOG(VulkanLogCategory, LogLevel::Warning, CK_TEXT("Memory type %u refused %llu MiB (%s), falling back to memory type %u, which the device may read more slowly."),
               refusedMemoryTypeIndex, size / (1024llu * 1024llu), exception.GetMessage(), fallbackMemoryTypeIndex);
    }

    DeviceMemoryAllocator::HeapBudget DeviceMemoryAllocator::QueryHeapBudget(unsigned int memoryTypeIndex) const
    {
        HeapBudget heapBudget;

        VkPhysicalDeviceMemoryProperties2KHR memoryProperties;
        VkPhysicalDeviceMemoryBudgetPropertiesEXT budgetProperties;
        if (!QueryMemoryProperties(mRenderDevice, memoryProperties, budgetProperties))
            return heapBudget;

        assert(memoryTypeIndex < memoryProperties.memoryProperties.memoryTypeCount);

        const unsigned int heapIndex = memoryProperties.memoryProperties.memoryTypes[memoryTypeIndex].heapIndex;

        heapBudget.Known = true;
        heapBudget.Budget = budgetProperties.heapBudget[heapIndex];
        heapBudget.Usage = budgetProperties.heapUsage[heapIndex];

        return heapBudget;
    }

    bool DeviceMemoryAllocator::IsAnyHeapOverBudget() const
    {
        VkPhysicalDeviceMemoryProperties2KHR memoryProperties;
        VkPhysicalDeviceMemoryBudgetPropertiesEXT budgetProperties;
        if (!QueryMemoryProperties(mRenderDevice, memoryProperties, budgetProperties))
            return false;

        for (unsigned int i = 0; i < memoryProperties.memoryProperties.memoryHeapCount; i++)
        {
            if (budgetProperties.heapUsage[i] > budgetProperties.heapBudget[i])
                return true;
        }

        return false;
    }

    void DeviceMemoryAllocator::GetBufferMemoryRequirements(const Buffer& buffer, VkMemoryRequirements& requirements, bool& dedicated) const
    {
        const bool supportedDedicatedAllocation = mRenderDevice->IsFeatureSupported(RenderDeviceFeature::DedicatedAllocation);
        if (supportedDedicatedAllocation)
        {
            VkMemoryRequirements2KHR memoryRequirements{ VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2_KHR, nullptr };
            VkMemoryDedicatedRequirementsKHR memoryDedicatedRequirements{ VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS_KHR, nullptr };
            Chain(memoryRequirements, memoryDedicatedRequirements);

            VkBufferMemoryRequirementsInfo2KHR memoryRequirementsInfo{ VK_STRUCTURE_TYPE_BUFFER_MEMORY_REQUIREMENTS_INFO_2_KHR, nullptr };
            {
                memoryRequirementsInfo.buffer = buffer.GetHandle();
            }
            vkGetBufferMemoryRequirements2KHR(mRenderDevice->GetHandle(), &memoryRequirementsInfo, &memoryRequirements);

            dedicated = memoryDedicatedRequirements.prefersDedicatedAllocation || memoryDedicatedRequirements.requiresDedicatedAllocation;
            requirements = memoryRequirements.memoryRequirements;
        }
        else
        {
            dedicated = false;
            vkGetBufferMemoryRequirements(mRenderDevice->GetHandle(), buffer.GetHandle(), &requirements);
        }
    }

    void DeviceMemoryAllocator::GetTextureMemoryRequirements(const AbstractTexture& texture, VkMemoryRequirements& requirements, bool& dedicated) const
    {
        const bool supportedDedicatedAllocation = mRenderDevice->IsFeatureSupported(RenderDeviceFeature::DedicatedAllocation);
        if (supportedDedicatedAllocation)
        {
            VkMemoryRequirements2KHR memoryRequirements{ VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2_KHR, nullptr };
            VkMemoryDedicatedRequirementsKHR memoryDedicatedRequirements{ VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS_KHR, nullptr };
            Chain(memoryRequirements, memoryDedicatedRequirements);

            VkImageMemoryRequirementsInfo2KHR memoryRequirementsInfo{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_REQUIREMENTS_INFO_2_KHR, nullptr };
            {
                memoryRequirementsInfo.image = texture.GetHandle();
            }
            vkGetImageMemoryRequirements2KHR(mRenderDevice->GetHandle(), &memoryRequirementsInfo, &memoryRequirements);

            dedicated = memoryDedicatedRequirements.prefersDedicatedAllocation || memoryDedicatedRequirements.requiresDedicatedAllocation;
            requirements = memoryRequirements.memoryRequirements;
        }
        else
        {
            dedicated = false;
            vkGetImageMemoryRequirements(mRenderDevice->GetHandle(), texture.GetHandle(), &requirements);
        }
    }

    unsigned int DeviceMemoryAllocator::CollectMemoryTypeIndexes(unsigned int typeIndexMask, Renderer::MemoryType memoryType,
                                                                 StaticArray<unsigned int, VK_MAX_MEMORY_TYPES>& memoryTypeIndexes) const
    {
        VkMemoryPropertyFlags required;
        VkMemoryPropertyFlags optional;
        GetMemoryTypeProperties(memoryType, required, optional);

        VkPhysicalDevice physicalDevice = mRenderDevice->GetPhysicalDeviceHandle();

        VkPhysicalDeviceMemoryProperties memoryProperties;
        vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memoryProperties);

        StaticArray<int, VK_MAX_MEMORY_TYPES> scores;
        unsigned int count = 0;

        for (unsigned int i = 0; i < memoryProperties.memoryTypeCount; i++)
        {
            if (!(typeIndexMask & Bit(i)))
                continue;

            const VkMemoryPropertyFlags propertyFlags = memoryProperties.memoryTypes[i].propertyFlags;

            if ((propertyFlags & required) != required)
                continue;

            const int score = std::popcount(propertyFlags & optional);

            // Inserted by descending score, and among equal scores behind those already held.
            // Vulkan lists a memory type before another whose properties are a superset, so
            // keeping that order puts the type carrying the least of what nothing asked for first.
            unsigned int position = count;
            while (position > 0 && scores[position - 1] < score)
            {
                memoryTypeIndexes[position] = memoryTypeIndexes[position - 1];
                scores[position] = scores[position - 1];
                --position;
            }

            memoryTypeIndexes[position] = i;
            scores[position] = score;
            ++count;
        }

        // Falling back to an arbitrary memory type is what the required properties exist to
        // prevent: one that is not host visible leaves the chunk unmapped, and the write that
        // follows goes through a null pointer instead of failing here.
        if (count == 0)
        {
            throw RuntimeException(CK_TEXT("No memory type exposes the properties required by %s : 0x%08X required, memory types allowed by the resource 0x%08X"), memoryType,
                                   required, typeIndexMask);
        }

        return count;
    }

    DeviceMemoryBlock* DeviceMemoryAllocator::AllocateBlock(Renderer::MemoryPriority priority, const VkMemoryRequirements& memoryRequirements, unsigned int memoryTypeIndex)
    {
        if (DeviceMemoryBlock* block = FindBlock(priority, memoryRequirements, memoryTypeIndex))
            return block;

        // Past this point the allocator grows, which means one more VkDeviceMemory, and that is
        // the only moment the heap budget can still change the outcome. The budget is queried here
        // rather than cached because it moves with what the rest of the system allocates, and the
        // cost of the query is negligible next to the vkAllocateMemory it guards.
        HeapBudget budget = QueryHeapBudget(memoryTypeIndex);

        std::size_t wantedChunkSize = std::max<std::size_t>(memoryRequirements.size, mDefaultChunkSize);
        if (budget.Known && budget.GetAvailable() < wantedChunkSize)
        {
            // Two things are attempted before asking the heap for more. Releasing the chunks that
            // became free returns whatever they held, which is what the budget is read again for
            // below. Merging what is left makes the retry worth attempting: a chunk unable to
            // serve this allocation out of one fragment may be able to out of several merged.
            GarbageCollect(true);

            if (DeviceMemoryBlock* block = FindBlock(priority, memoryRequirements, memoryTypeIndex))
                return block;

            budget = QueryHeapBudget(memoryTypeIndex);
        }

        std::size_t chunkSize = ChooseChunkSize(memoryRequirements.size, budget);
        ReportBudgetPressure(memoryTypeIndex, budget, chunkSize);

        ObjectPoolUniquePtr<DeviceMemoryChunk> chunk = CreateChunk(priority, chunkSize, memoryTypeIndex);
        DeviceMemoryBlock* block = chunk->AllocateBlock(memoryRequirements.alignment, memoryRequirements.size);

        mChunks.Add(Move(chunk));

        return block;
    }

    DeviceMemoryBlock* DeviceMemoryAllocator::FindBlock(Renderer::MemoryPriority priority, const VkMemoryRequirements& memoryRequirements, unsigned int memoryTypeIndex)
    {
        for (Ptr<DeviceMemoryChunk> chunk : mChunks)
        {
            if (chunk->IsDedicated())
                continue;

            if (chunk->GetMemoryTypeIndex() != memoryTypeIndex)
                continue;

            if (chunk->GetMemoryPriority() != priority)
                continue;

            DeviceMemoryBlock* block = chunk->AllocateBlock(memoryRequirements.alignment, memoryRequirements.size);
            if (block == nullptr)
                continue;

            return block;
        }

        return nullptr;
    }

    std::size_t DeviceMemoryAllocator::ChooseChunkSize(VkDeviceSize requiredSize, const HeapBudget& budget) const
    {
        std::size_t chunkSize = mDefaultChunkSize;

        if (budget.Known)
        {
            // Carving the full default chunk out of a heap that has little left is precisely what
            // pushes it over budget. Staying well under what remains leaves room for the
            // allocations that follow, and for the driver's own bookkeeping.
            const VkDeviceSize budgetedChunkSize = budget.GetAvailable() / MaxChunkBudgetDivisor;
            if (budgetedChunkSize < chunkSize)
                chunkSize = budgetedChunkSize;
        }

        // The requirement is a floor: a chunk unable to hold the allocation it exists for is
        // useless, budget or not. Going over the budget here is deliberate, and reported.
        return std::max<std::size_t>(requiredSize, chunkSize);
    }

    void DeviceMemoryAllocator::ReportBudgetPressure(unsigned int memoryTypeIndex, const HeapBudget& budget, std::size_t chunkSize)
    {
        if (!budget.Known)
            return;

        if (budget.GetAvailable() >= chunkSize)
        {
            mBudgetPressureReported = false;
            return;
        }

        // Once per episode: under pressure this path is taken by every allocation, and the useful
        // signal is the transition, not its repetition.
        if (mBudgetPressureReported)
            return;

        mBudgetPressureReported = true;

        CK_LOG(VulkanLogCategory, LogLevel::Warning,
               CK_TEXT("Memory type %u exceeds the budget of its heap: %llu MiB used, %llu MiB granted. Further allocations are likely to be backed by host memory, without the "
                       "driver reporting it."),
               memoryTypeIndex, budget.Usage / (1024llu * 1024llu), budget.Budget / (1024llu * 1024llu));
    }
}
