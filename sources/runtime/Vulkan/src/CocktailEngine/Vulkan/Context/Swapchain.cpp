#include <algorithm>

#include <CocktailEngine/Vulkan/Context/RenderSurface.hpp>
#include <CocktailEngine/Vulkan/Context/Swapchain.hpp>
#include <CocktailEngine/Vulkan/RenderDevice.hpp>
#include <CocktailEngine/Vulkan/Texture/SwapchainTexture.hpp>
#include <CocktailEngine/Vulkan/VulkanUtils.hpp>
#include <CocktailEngine/Vulkan/WSI/WSI.hpp>

namespace Ck::Vulkan
{
    Swapchain::Swapchain(RenderDevice* renderDevice, const SwapchainCreateInfo& createInfo, const VkAllocationCallbacks* allocationCallbacks) :
        mRenderDevice(renderDevice),
        mAllocationCallbacks(allocationCallbacks),
        mHandle(VK_NULL_HANDLE)
    {
        VkPhysicalDevice physicalDevice = mRenderDevice->GetPhysicalDeviceHandle();

        const QueueFamilyContext& queueFamilyContext = mRenderDevice->GetQueueFamilyContext();
        QueueFamilyIndexList presentationFamilyQueueIndexes = queueFamilyContext.FindFamilyIndexes([&](const QueueFamily& queueFamily) {
            return WSI::GetPhysicalDevicePresentationSupport(physicalDevice, queueFamily.GetIndex());
        });

        Swapchain* old = createInfo.Old;

        VkSwapchainCreateInfoKHR vkCreateInfo{ VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, nullptr };
        {
            vkCreateInfo.flags = 0;
            vkCreateInfo.surface = createInfo.Surface->GetHandle();
            vkCreateInfo.minImageCount = createInfo.MinImageCount;
            vkCreateInfo.imageFormat = ToVkType(createInfo.Format);
            vkCreateInfo.imageColorSpace = ToVkType(createInfo.ColorSpace);
            vkCreateInfo.imageExtent = ToVkType(createInfo.Size);
            vkCreateInfo.imageArrayLayers = 1;
            vkCreateInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

            if (queueFamilyContext.IsUnified() || presentationFamilyQueueIndexes.GetSize() == 1)
            {
                vkCreateInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
                vkCreateInfo.queueFamilyIndexCount = 0;
                vkCreateInfo.pQueueFamilyIndices = nullptr;
            }
            else
            {
                vkCreateInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
                vkCreateInfo.queueFamilyIndexCount = presentationFamilyQueueIndexes.GetSize();
                vkCreateInfo.pQueueFamilyIndices = presentationFamilyQueueIndexes.GetData();
            }

            vkCreateInfo.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
            vkCreateInfo.presentMode = createInfo.PresentMode;
            vkCreateInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
            vkCreateInfo.clipped = VK_FALSE;
            vkCreateInfo.oldSwapchain = old ? old->GetHandle() : VK_NULL_HANDLE;
        }

        COCKTAIL_VK_CHECK(vkCreateSwapchainKHR(mRenderDevice->GetHandle(), &vkCreateInfo, allocationCallbacks, &mHandle));

        unsigned int swapchainImageCount;
        COCKTAIL_VK_CHECK(vkGetSwapchainImagesKHR(mRenderDevice->GetHandle(), mHandle, &swapchainImageCount, nullptr));

        // The driver is free to create more images than requested, and every one of them can be returned by
        // vkAcquireNextImageKHR, so there is no way to work with a subset of them
        if (swapchainImageCount > MaxSwapchainTexture)
        {
            vkDestroySwapchainKHR(mRenderDevice->GetHandle(), mHandle, mAllocationCallbacks);
            mHandle = VK_NULL_HANDLE;

            throw std::runtime_error("Swapchain has been created with more images than the engine supports");
        }

        VkImage swapchainImages[MaxSwapchainTexture];
        COCKTAIL_VK_CHECK(vkGetSwapchainImagesKHR(mRenderDevice->GetHandle(), mHandle, &swapchainImageCount, swapchainImages));

        // The image count bounds of a surface can change with the present mode, so the new swapchain does
        // not necessarily hold as many images as the one it replaces. Textures of the previous swapchain
        // are recycled as far as they go, the remaining ones are created from scratch.
        const unsigned int recycledTextureCount = old ? std::min(swapchainImageCount, old->GetTextureCount()) : 0;

        mTextureCount = swapchainImageCount;
        for (unsigned int i = 0; i < recycledTextureCount; i++)
        {
            mTextures[i] = Move(old->mTextures[i]);
            mTextures[i]->Recycle(createInfo.Format, createInfo.Size, swapchainImages[i]);
        }

        for (unsigned int i = recycledTextureCount; i < mTextureCount; i++)
            mTextures[i] = MakeShared<SwapchainTexture>(mRenderDevice, createInfo.Format, createInfo.Size, swapchainImages[i]);

        mSize = createInfo.Size;
    }

    Swapchain::~Swapchain()
    {
        vkDestroySwapchainKHR(mRenderDevice->GetHandle(), mHandle, mAllocationCallbacks);
    }

    void Swapchain::SetObjectName(const char* name) const
    {
        VkDebugUtilsObjectNameInfoEXT objectNameInfo{ VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT, nullptr };
        {
            objectNameInfo.objectType = VK_OBJECT_TYPE_SWAPCHAIN_KHR;
            objectNameInfo.objectHandle = reinterpret_cast<Uint64>(GetHandle());
            objectNameInfo.pObjectName = name;
        }

        COCKTAIL_VK_CHECK(vkSetDebugUtilsObjectNameEXT(mRenderDevice->GetHandle(), &objectNameInfo));
    }

    Renderer::RenderDevice* Swapchain::GetRenderDevice() const
    {
        return mRenderDevice;
    }

    Extent2D<unsigned int> Swapchain::GetSize() const
    {
        return mSize;
    }

    unsigned int Swapchain::GetTextureCount() const
    {
        return mTextureCount;
    }

    SharedPtr<SwapchainTexture> Swapchain::GetTexture(unsigned int index) const
    {
        if (index >= mTextureCount)
            return nullptr;

        return mTextures[index];
    }

    VkSwapchainKHR Swapchain::GetHandle() const
    {
        return mHandle;
    }
}
