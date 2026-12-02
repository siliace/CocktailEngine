#include <CocktailEngine/Core/Application/App.hpp>
#include <CocktailEngine/Core/Enum.hpp>
#include <CocktailEngine/Core/Log/Log.hpp>
#include "CocktailEngine/Vulkan/ApiVersion.hpp"

#include <CocktailEngine/Renderer/Framebuffer/FramebufferCreateInfo.hpp>
#include <CocktailEngine/Renderer/Texture/SamplerCreateInfo.hpp>

#include <CocktailEngine/Vulkan/Buffer/Buffer.hpp>
#include <CocktailEngine/Vulkan/Buffer/BufferView.hpp>
#include <CocktailEngine/Vulkan/Command/Fence.hpp>
#include <CocktailEngine/Vulkan/Context/RenderContext.hpp>
#include <CocktailEngine/Vulkan/Context/RenderSurface.hpp>
#include <CocktailEngine/Vulkan/Context/Swapchain.hpp>
#include <CocktailEngine/Vulkan/DescriptorSet/Allocator/DescriptorPool.hpp>
#include <CocktailEngine/Vulkan/DescriptorSet/DescriptorUpdateTemplate.hpp>
#include <CocktailEngine/Vulkan/ExtensionManager.hpp>
#include <CocktailEngine/Vulkan/Framebuffer/DepthResolver.hpp>
#include <CocktailEngine/Vulkan/Framebuffer/Framebuffer.hpp>
#include <CocktailEngine/Vulkan/Framebuffer/RenderBuffer.hpp>
#include <CocktailEngine/Vulkan/Framebuffer/RenderPass.hpp>
#include <CocktailEngine/Vulkan/Framebuffer/RenderPassCreateInfo.hpp>
#include <CocktailEngine/Vulkan/Memory/DeviceMemory.hpp>
#include <CocktailEngine/Vulkan/Pipeline/ComputePipeline.hpp>
#include <CocktailEngine/Vulkan/Pipeline/GraphicPipeline.hpp>
#include <CocktailEngine/Vulkan/Pipeline/PipelineCacheSaver.hpp>
#include <CocktailEngine/Vulkan/RenderDevice.hpp>
#include <CocktailEngine/Vulkan/Shader/Shader.hpp>
#include <CocktailEngine/Vulkan/Shader/ShaderProgram.hpp>
#include <CocktailEngine/Vulkan/Shader/ValidationCache.hpp>
#include <CocktailEngine/Vulkan/Texture/Sampler.hpp>
#include <CocktailEngine/Vulkan/Texture/Texture.hpp>
#include <CocktailEngine/Vulkan/Texture/TextureView.hpp>
#include <CocktailEngine/Vulkan/VolkService.hpp>
#include <CocktailEngine/Vulkan/Vulkan.hpp>
#include <CocktailEngine/Vulkan/VulkanUtils.hpp>

namespace Ck::Vulkan
{
    RenderDevice::RenderDevice(const RenderDeviceCreateInfo& createInfo) :
        mInstance(VK_NULL_HANDLE),
        mPhysicalDevice(VK_NULL_HANDLE),
        mHandle(VK_NULL_HANDLE)
    {
        mAllocationCallbacks.pUserData = this;
        mAllocationCallbacks.pfnAllocation = [](void* pUserData, std::size_t size, std::size_t alignment, VkSystemAllocationScope allocationScope) {
            return Memory::Allocate(size, alignment);
        };

        mAllocationCallbacks.pfnInternalAllocation = [](void* pUserData, std::size_t size, VkInternalAllocationType allocationType, VkSystemAllocationScope allocationScope) {
        };

        mAllocationCallbacks.pfnReallocation = [](void* pUserData, void* original, std::size_t size, std::size_t alignment, VkSystemAllocationScope allocationScope) {
            return Memory::Reallocate(original, size, alignment);
        };

        mAllocationCallbacks.pfnFree = [](void* pUserData, void* memory) {
            Memory::Free(memory);
        };

        mAllocationCallbacks.pfnInternalFree = [](void* pUserData, std::size_t size, VkInternalAllocationType allocationType, VkSystemAllocationScope allocationScope) {
        };

        CreateInstance(createInfo.ApplicationName, createInfo.ApplicationVersion, createInfo.ApiVersion, createInfo.EnableValidation);

        ChoosePhysicalDevice();

        CreateDevice();
    }

    RenderDevice::~RenderDevice()
    {
        if (PipelineCacheSaver* pipelineCacheSaver = Resolve<PipelineCacheSaver>())
            pipelineCacheSaver->DumpPipelineCache();

        Clear();

        vkDestroyDevice(mHandle, &mAllocationCallbacks);
        vkDestroyInstance(mInstance, &mAllocationCallbacks);
    }

    SharedPtr<Renderer::Buffer> RenderDevice::CreateBuffer(const Renderer::BufferCreateInfo& createInfo)
    {
        return mBufferPool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<Renderer::BufferView> RenderDevice::CreateBufferView(const Renderer::BufferViewCreateInfo& createInfo)
    {
        return mBufferViewPool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<CommandList> RenderDevice::CreateCommandList(SharedPtr<CommandListPool> pool, DescriptorSetAllocator* descriptorSetAllocator,
                                                           const Renderer::CommandListCreateInfo& createInfo)
    {
        return mCommandListPool.Allocate(this, pool, descriptorSetAllocator, createInfo);
    }

    SharedPtr<ComputePipeline> RenderDevice::CreateComputePipeline(const PipelineCache* pipelineCache, const ComputePipelineCreateInfo& createInfo)
    {
        return mComputePipelinePool.Allocate(this, pipelineCache, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<DescriptorPool> RenderDevice::CreateDescriptorPool(const DescriptorPoolCreateInfo& createInfo)
    {
        return mDescriptorPoolPool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<DescriptorSetLayout> RenderDevice::CreateDescriptorSetLayout(const DescriptorSetLayoutCreateInfo& createInfo)
    {
        return mDescriptorSetLayoutPool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<DescriptorUpdateTemplate> RenderDevice::CreateDescriptorUpdateTemplate(const DescriptorUpdateTemplateCreateInfo& createInfo)
    {
        return mDescriptorUpdateTemplatePool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<DeviceMemory> RenderDevice::CreateDeviceMemory(const DeviceMemoryCreateInfo& createInfo)
    {
        return mDeviceMemoryPool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<Renderer::Fence> RenderDevice::CreateFence(const Renderer::FenceCreateInfo& createInfo)
    {
        return mFencePool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<Renderer::Framebuffer> RenderDevice::CreateFramebuffer(const Renderer::FramebufferCreateInfo& createInfo)
    {
        Renderer::FramebufferLayout framebufferLayout;
        framebufferLayout.Samples = createInfo.Samples;
        framebufferLayout.ColorAttachmentCount = createInfo.ColorAttachmentCount;
        for (unsigned int i = 0; i < createInfo.ColorAttachmentCount; i++)
            framebufferLayout.ColorAttachmentFormats[i] = createInfo.ColorAttachments[i]->GetFormat();

        if (createInfo.DepthStencilAttachment)
            framebufferLayout.DepthStencilAttachmentFormat = createInfo.DepthStencilAttachment->GetFormat();

        RenderPassCreateInfo renderPassCreateInfo;
        renderPassCreateInfo.FramebufferLayout = framebufferLayout;
        renderPassCreateInfo.DepthResolveMode = createInfo.DepthResolveMode;
        renderPassCreateInfo.StencilResolveMode = createInfo.StencilResolveMode;
        renderPassCreateInfo.Presentable = false;

        return CreateFramebuffer(CreateRenderPass(renderPassCreateInfo), createInfo);
    }

    SharedPtr<Renderer::Framebuffer> RenderDevice::CreateFramebuffer(SharedPtr<RenderPass> renderPass, const Renderer::FramebufferCreateInfo& createInfo)
    {
        return mFramebufferPool.Allocate(this, Move(renderPass), createInfo, &mAllocationCallbacks);
    }

    SharedPtr<GraphicPipeline> RenderDevice::CreateGraphicPipeline(const PipelineCache* pipelineCache, const GraphicPipelineCreateInfo& createInfo)
    {
        return mGraphicPipelinePool.Allocate(this, pipelineCache, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<PipelineLayout> RenderDevice::CreatePipelineLayout(const PipelineLayoutCreateInfo& createInfo)
    {
        return mPipelineLayoutPool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<RenderBuffer> RenderDevice::CreateRenderBuffer(const RenderBufferCreateInfo& createInfo)
    {
        return mRenderBufferPool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<Renderer::RenderContext> RenderDevice::CreateRenderContext(const Renderer::RenderContextCreateInfo& createInfo)
    {
        return mRenderContextPool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<Renderer::RenderSurface> RenderDevice::CreateRenderSurface(const Renderer::RenderSurfaceCreateInfo& createInfo)
    {
        return mRenderSurfacePool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<RenderPass> RenderDevice::CreateRenderPass(const RenderPassCreateInfo& createInfo)
    {
        return mRenderPassPool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<Renderer::Sampler> RenderDevice::CreateSampler(const Renderer::SamplerCreateInfo& createInfo)
    {
        return mSamplerPool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<Semaphore> RenderDevice::CreateSemaphore(const SemaphoreCreateInfo& createInfo)
    {
        return mSemaphorePool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<Renderer::Shader> RenderDevice::CreateShader(const Renderer::ShaderCreateInfo& createInfo)
    {
        if (IsFeatureSupported(RenderDeviceFeature::ValidationCache))
        {
            ValidationCache* validationCache = Resolve<ValidationCache>();
            if (validationCache)
                return mShaderPool.Allocate(this, validationCache, createInfo, &mAllocationCallbacks);
        }

        return mShaderPool.Allocate(this, nullptr, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<Renderer::ShaderProgram> RenderDevice::CreateShaderProgram(const Renderer::ShaderProgramCreateInfo& createInfo)
    {
        return mShaderProgramPool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<Swapchain> RenderDevice::CreateSwapchain(const SwapchainCreateInfo& createInfo)
    {
        return mSwapchainPool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<Renderer::Texture> RenderDevice::CreateTexture(const Renderer::TextureCreateInfo& createInfo)
    {
        return mTexturePool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    SharedPtr<Renderer::TextureView> RenderDevice::CreateTextureView(const Renderer::TextureViewCreateInfo& createInfo)
    {
        return mTextureViewPool.Allocate(this, createInfo, &mAllocationCallbacks);
    }

    const QueueFamilyContext& RenderDevice::GetQueueFamilyContext() const
    {
        return *mQueueFamilyContext;
    }

    bool RenderDevice::IsFeatureSupported(RenderDeviceFeature feature) const
    {
        return mSupportedFeatures[feature];
    }

    bool RenderDevice::IsExtensionSupported(Renderer::RenderDeviceExtension extension) const
    {
        return mSupportedExtensions[extension];
    }

    Renderer::TextureUsageFlags RenderDevice::GetTextureFormatSupport(const PixelFormat& format, Renderer::MemoryType memoryType) const
    {
        VkFormatProperties formatProperties;
        vkGetPhysicalDeviceFormatProperties(mPhysicalDevice, ToVkType(format), &formatProperties);

        Renderer::TextureUsageFlags usage;
        VkFormatFeatureFlags formatFeatures = memoryType == Renderer::MemoryType::Static ? formatProperties.optimalTilingFeatures : formatProperties.linearTilingFeatures;

        if (formatFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)
            usage |= Renderer::TextureUsageFlagBits::Sampled;

        if (formatFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT)
            usage |= Renderer::TextureUsageFlagBits::Storage;

        if (format.IsColor())
        {
            if (formatFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT)
                usage |= Renderer::TextureUsageFlagBits::Attachment;
        }
        else
        {
            if (formatFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
                usage |= Renderer::TextureUsageFlagBits::Attachment;
        }

        return usage;
    }

    bool RenderDevice::IsShadingRateSupported(Extent2D<unsigned int> fragmentSize, Renderer::RasterizationSamples samples)
    {
        if (!mSupportedExtensions[Renderer::RenderDeviceExtension::VariableShadingRate])
            return false;

        unsigned int fragmentShadingRateCount = 0;
        vkGetPhysicalDeviceFragmentShadingRatesKHR(mPhysicalDevice, &fragmentShadingRateCount, nullptr);

        VkPhysicalDeviceFragmentShadingRateKHR* fragmentShadingRates = COCKTAIL_STACK_ALLOC(VkPhysicalDeviceFragmentShadingRateKHR, fragmentShadingRateCount);
        vkGetPhysicalDeviceFragmentShadingRatesKHR(mPhysicalDevice, &fragmentShadingRateCount, fragmentShadingRates);

        VkExtent2D vkFragmentSize = ToVkType(fragmentSize);
        VkSampleCountFlagBits vkSamples = ToVkType(samples);
        for (unsigned int i = 0; i < fragmentShadingRateCount; i++)
        {
            const VkPhysicalDeviceFragmentShadingRateKHR& shadingRate = fragmentShadingRates[i];

            if (vkFragmentSize.width != shadingRate.fragmentSize.width)
                continue;

            if (vkFragmentSize.height != shadingRate.fragmentSize.height)
                continue;

            if (!(shadingRate.sampleCounts & vkSamples))
                continue;

            return true;
        }

        return false;
    }

    Signal<LogLevel, Renderer::MessageType, AsciiStringView>& RenderDevice::OnDebugMessage()
    {
        return mOnDebugMessage;
    }

    VkInstance RenderDevice::GetInstanceHandle() const
    {
        return mInstance;
    }

    VkPhysicalDevice RenderDevice::GetPhysicalDeviceHandle() const
    {
        return mPhysicalDevice;
    }

    VkDevice RenderDevice::GetHandle() const
    {
        return mHandle;
    }

    void RenderDevice::CreateInstance(AsciiStringView applicationName, const VersionDescriptor& applicationVersion, VulkanApiVersion apiVersion, bool enableValidationLayer)
    {
        VkApplicationInfo applicationInfo{ VK_STRUCTURE_TYPE_APPLICATION_INFO, nullptr };
        {
            applicationInfo.pApplicationName = applicationName.GetData();
            applicationInfo.applicationVersion = VK_MAKE_API_VERSION(0, applicationVersion.Major, applicationVersion.Minor, applicationVersion.Patch);
            applicationInfo.pEngineName = "CocktailEngine";
            applicationInfo.engineVersion = VK_MAKE_API_VERSION(0, COCKTAIL_MAJOR_VERSION, COCKTAIL_MINOR_VERSION, COCKTAIL_PATCH_VERSION);

            switch (apiVersion)
            {
                case VulkanApiVersion::Version_1_0: applicationInfo.apiVersion = VK_API_VERSION_1_0; break;
                case VulkanApiVersion::Version_1_1: applicationInfo.apiVersion = VK_API_VERSION_1_1; break;
                case VulkanApiVersion::Version_1_2: applicationInfo.apiVersion = VK_API_VERSION_1_2; break;
                case VulkanApiVersion::Version_1_3: applicationInfo.apiVersion = VK_API_VERSION_1_3; break;
                case VulkanApiVersion::Version_1_4: applicationInfo.apiVersion = VK_API_VERSION_1_4; break;
            }
        }

        // Check for supported layers
        constexpr static const AnsiChar* ValidationLayerName = "VK_LAYER_KHRONOS_validation";

        Array<const AnsiChar*> enabledLayerNames;
        if (enableValidationLayer && ExtensionManager::IsLayerSupported(ValidationLayerName))
            enabledLayerNames.Add(ValidationLayerName);

        for (Renderer::RenderDeviceExtension extension : Enum<Renderer::RenderDeviceExtension>::Values)
            mSupportedExtensions[extension] = mExtensionManager.EnableInstanceExtension(extension);

        for (RenderDeviceFeature feature : Enum<RenderDeviceFeature>::Values)
            mSupportedFeatures[feature] = mExtensionManager.EnableInstanceExtension(feature);

        const Array<const AnsiChar*>& enabledExtensionNames = mExtensionManager.GetInstanceExtensions();
        VkInstanceCreateInfo createInfo{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, nullptr };
        {
            createInfo.flags = 0;
            createInfo.pApplicationInfo = &applicationInfo;
            createInfo.enabledLayerCount = enabledLayerNames.GetSize();
            createInfo.ppEnabledLayerNames = enabledLayerNames.GetData();
            createInfo.enabledExtensionCount = enabledExtensionNames.GetSize();
            createInfo.ppEnabledExtensionNames = enabledExtensionNames.GetData();
        }

        COCKTAIL_VK_CHECK(vkCreateInstance(&createInfo, &mAllocationCallbacks, &mInstance));

        App::Resolve<VolkService>()->LoadInstanceOnly(mInstance);
    }

    void RenderDevice::ChoosePhysicalDevice()
    {
        auto rankingFunction = [](VkPhysicalDevice physicalDevice) {
            std::size_t score = 0;

            VkPhysicalDeviceProperties properties;
            vkGetPhysicalDeviceProperties(physicalDevice, &properties);

            VkPhysicalDeviceMemoryProperties memoryProperties;
            vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memoryProperties);

            for (unsigned int i = 0; i < memoryProperties.memoryHeapCount; i++)
            {
                std::size_t heapScore = memoryProperties.memoryHeaps[i].size / (1024llu * 1024llu);
                if (memoryProperties.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
                    heapScore *= 2;

                score += heapScore;
            }

            switch (properties.deviceType)
            {
                case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: score *= 100; break;
                case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: score *= 10; break;
                default: score = 1; break;
            }

            return score;
        };

        unsigned int physicalDeviceCount = 0;
        COCKTAIL_VK_CHECK(vkEnumeratePhysicalDevices(mInstance, &physicalDeviceCount, nullptr));

        Array<VkPhysicalDevice> physicalDevices(physicalDeviceCount);
        COCKTAIL_VK_CHECK(vkEnumeratePhysicalDevices(mInstance, &physicalDeviceCount, physicalDevices.GetData()));

        unsigned int bestScore = 0;
        for (VkPhysicalDevice physicalDevice : physicalDevices)
        {
            unsigned int physicalDeviceScore = rankingFunction(physicalDevice);
            if (physicalDeviceScore > bestScore)
            {
                bestScore = physicalDeviceScore;
                mPhysicalDevice = physicalDevice;
            }
        }

        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(mPhysicalDevice, &properties);
        CK_LOG(VulkanLogCategory, LogLevel::Info, CK_TEXT("Creating Vulkan RenderDevice using adapter %hs"), properties.deviceName);

        mQueueFamilyContext = MakeUnique<QueueFamilyContext>(mPhysicalDevice);
    }

    void RenderDevice::CreateDevice()
    {
        const bool hasPhysicalDeviceFeatures2 = mExtensionManager.IsSupportedInstanceExtension(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);

        const float priorities = 1.f;
        Array<VkDeviceQueueCreateInfo> queueCreateInfos;
        for (unsigned int family : mQueueFamilyContext->FindFamilyIndexes(true))
        {
            VkDeviceQueueCreateInfo queueCreateInfo{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr };
            queueCreateInfo.flags = 0;
            queueCreateInfo.queueFamilyIndex = family;
            queueCreateInfo.queueCount = 1;
            queueCreateInfo.pQueuePriorities = &priorities;

            queueCreateInfos.Add(queueCreateInfo);
        }

        for (Renderer::RenderDeviceExtension extension : Enum<Renderer::RenderDeviceExtension>::Values)
        {
            if (mSupportedExtensions[extension])
                mSupportedExtensions[extension] = mExtensionManager.EnableDeviceExtension(extension, mPhysicalDevice);
        }

        for (RenderDeviceFeature feature : Enum<RenderDeviceFeature>::Values)
        {
            if (mSupportedFeatures[feature])
                mSupportedFeatures[feature] = mExtensionManager.EnableDeviceExtension(feature, mPhysicalDevice);
        }

        VkPhysicalDeviceFeatures2KHR physicalDeviceFeatures{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2_KHR, nullptr };
        VkPhysicalDeviceSynchronization2FeaturesKHR synchronization2Features{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES_KHR, nullptr };
        VkPhysicalDeviceFragmentShadingRateFeaturesKHR fragmentShadingRateFeatures{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADING_RATE_FEATURES_KHR, nullptr };
        VkPhysicalDeviceMemoryPriorityFeaturesEXT memoryPriorityFeatures{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PRIORITY_FEATURES_EXT, nullptr };
        VkPhysicalDeviceLineRasterizationFeaturesKHR lineRasterizationFeatures{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_LINE_RASTERIZATION_FEATURES, nullptr };
        if (hasPhysicalDeviceFeatures2)
        {
            if (mExtensionManager.IsSupportedDeviceExtension(VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME))
                Chain(physicalDeviceFeatures, synchronization2Features);

            if (mExtensionManager.IsSupportedDeviceExtension(VK_KHR_FRAGMENT_SHADING_RATE_EXTENSION_NAME))
                Chain(physicalDeviceFeatures, fragmentShadingRateFeatures);

            if (mExtensionManager.IsSupportedDeviceExtension(VK_EXT_MEMORY_PRIORITY_EXTENSION_NAME))
                Chain(physicalDeviceFeatures, memoryPriorityFeatures);

            if (mExtensionManager.IsSupportedDeviceExtension(VK_KHR_LINE_RASTERIZATION_EXTENSION_NAME))
                Chain(physicalDeviceFeatures, lineRasterizationFeatures);

            vkGetPhysicalDeviceFeatures2KHR(mPhysicalDevice, &physicalDeviceFeatures);

            if (!fragmentShadingRateFeatures.primitiveFragmentShadingRate || !fragmentShadingRateFeatures.attachmentFragmentShadingRate ||
                !fragmentShadingRateFeatures.pipelineFragmentShadingRate)
                mSupportedExtensions[Renderer::RenderDeviceExtension::VariableShadingRate] = false;

            if (synchronization2Features.synchronization2 == VK_FALSE)
                mSupportedFeatures[RenderDeviceFeature::Synchronization2] = false;

            if (memoryPriorityFeatures.memoryPriority == VK_FALSE)
                mSupportedExtensions[Renderer::RenderDeviceExtension::MemoryPriority] = false;

            if (lineRasterizationFeatures.rectangularLines == VK_FALSE)
                mSupportedExtensions[Renderer::RenderDeviceExtension::LineRasterizationMode] = false;

            if (lineRasterizationFeatures.bresenhamLines == VK_FALSE)
                mSupportedExtensions[Renderer::RenderDeviceExtension::LineRasterizationMode] = false;

            if (lineRasterizationFeatures.smoothLines == VK_FALSE)
                mSupportedExtensions[Renderer::RenderDeviceExtension::LineRasterizationMode] = false;

            if (lineRasterizationFeatures.stippledRectangularLines == VK_FALSE)
                mSupportedExtensions[Renderer::RenderDeviceExtension::LineRasterizationMode] = false;

            if (lineRasterizationFeatures.stippledBresenhamLines == VK_FALSE)
                mSupportedExtensions[Renderer::RenderDeviceExtension::LineRasterizationMode] = false;

            if (lineRasterizationFeatures.stippledSmoothLines == VK_FALSE)
                mSupportedExtensions[Renderer::RenderDeviceExtension::LineRasterizationMode] = false;
        }
        else
        {
            VkPhysicalDeviceFeatures features;
            vkGetPhysicalDeviceFeatures(mPhysicalDevice, &features);
            physicalDeviceFeatures.features = features;
        }

        if (physicalDeviceFeatures.features.wideLines == VK_FALSE)
            mSupportedFeatures[RenderDeviceFeature::WideLine] = false;

        const Array<const AnsiChar*>& enabledExtensionNames = mExtensionManager.GetDeviceExtensions();
        VkDeviceCreateInfo createInfo{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, nullptr };
        {
            if (hasPhysicalDeviceFeatures2)
                Chain(createInfo, physicalDeviceFeatures);

            createInfo.flags = 0;
            createInfo.queueCreateInfoCount = queueCreateInfos.GetSize();
            createInfo.pQueueCreateInfos = queueCreateInfos.GetData();
            createInfo.enabledLayerCount = 0;
            createInfo.ppEnabledLayerNames = nullptr;
            createInfo.enabledExtensionCount = enabledExtensionNames.GetSize();
            createInfo.ppEnabledExtensionNames = enabledExtensionNames.GetData();
            createInfo.pEnabledFeatures = hasPhysicalDeviceFeatures2 ? nullptr : &physicalDeviceFeatures.features;
        }

        COCKTAIL_VK_CHECK(vkCreateDevice(mPhysicalDevice, &createInfo, &mAllocationCallbacks, &mHandle));

        App::Resolve<VolkService>()->LoadDevice(mHandle);
    }
}
