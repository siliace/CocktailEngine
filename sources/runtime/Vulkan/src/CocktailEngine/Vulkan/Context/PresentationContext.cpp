#include <algorithm>

#include <CocktailEngine/Renderer/Format.hpp>

#include <CocktailEngine/Vulkan/Context/PresentationContext.hpp>
#include <CocktailEngine/Vulkan/Context/RenderSurface.hpp>
#include <CocktailEngine/Vulkan/Context/Swapchain.hpp>
#include <CocktailEngine/Vulkan/Queue/QueueFamilyContext.hpp>
#include <CocktailEngine/Vulkan/RenderDevice.hpp>
#include <CocktailEngine/Vulkan/VulkanUtils.hpp>

namespace Ck::Vulkan
{
    namespace
    {
        PixelFormat ChooseSurfaceFormat(VkPhysicalDevice physicalDevice, VkSurfaceKHR surface, DisplayColorDepth colorDepth, DisplayAlphaDepth alphaDepth,
                                        Renderer::ColorSpace colorSpace)
        {
            unsigned int surfaceFormatCount;
            COCKTAIL_VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice, surface, &surfaceFormatCount, nullptr));

            Array<VkSurfaceFormatKHR> surfaceFormats(surfaceFormatCount);
            COCKTAIL_VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice, surface, &surfaceFormatCount, surfaceFormats.GetData()));

            for (const VkSurfaceFormatKHR& surfaceFormat : surfaceFormats)
            {
                PixelFormat format = FromVkType(surfaceFormat.format);

                if (Renderer::FormatToColorDepth(format) != colorDepth)
                    continue;

                if (Renderer::FormatToAlphaDepth(format) != alphaDepth)
                    continue;

                if (colorSpace != Renderer::ColorSpace::Hdr10)
                {
                    Renderer::ColorSpace formatColorSpace = Renderer::FormatToColorSpace(format);
                    if (formatColorSpace != Renderer::ColorSpace::Linear && formatColorSpace != colorSpace)
                        continue;

                    if (FromVkType(surfaceFormat.colorSpace) != Renderer::ColorSpace::Srgb)
                        continue;
                }
                else
                {
                    if (FromVkType(surfaceFormat.colorSpace) != colorSpace)
                        continue;
                }

                return format;
            }

            throw RuntimeException(CK_TEXT("Failed to find compatible format for RenderSurface"));
        }

        unsigned int ChooseBufferCount(const VkSurfaceCapabilitiesKHR& capabilities, unsigned int requestedBufferCount)
        {
            // A maxImageCount of 0 means that there is no limit besides memory, so fall back on the engine limit
            unsigned int maxImageCount = capabilities.maxImageCount != 0 ? capabilities.maxImageCount : Swapchain::MaxSwapchainTexture;
            maxImageCount = std::min(maxImageCount, Swapchain::MaxSwapchainTexture);

            if (capabilities.minImageCount > maxImageCount)
                throw RuntimeException(CK_TEXT("Surface requires more swapchain images than the engine supports"));

            return std::clamp(requestedBufferCount, capabilities.minImageCount, maxImageCount);
        }

        Extent2D<unsigned int> ChooseSwapchainExtent(const Extent2D<unsigned int>& windowSize, const VkSurfaceCapabilitiesKHR& capabilities)
        {
            if (capabilities.currentExtent.width != std::numeric_limits<uint32_t>::max())
                return MakeExtent(capabilities.currentExtent.width, capabilities.currentExtent.height);

            Extent2D<unsigned int> actualExtent;
            actualExtent.Width = std::clamp(windowSize.Width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width);
            actualExtent.Height = std::clamp(windowSize.Height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height);

            return actualExtent;
        }
    }

    PresentationContext::PresentationContext(RenderDevice* renderDevice, RenderSurface* surface, unsigned int bufferCount, DisplayColorDepth colorDepth,
                                             DisplayAlphaDepth alphaDepth, Renderer::ColorSpace colorSpace) :
        mRenderDevice(renderDevice),
        mSurface(surface),
        mRequestedBufferCount(bufferCount),
        mBufferCount(0),
        mSurfaceColorSpace(colorSpace)
    {
        VkPhysicalDevice physicalDevice = mRenderDevice->GetPhysicalDeviceHandle();

        VkBool32 supported;
        const QueueFamilyContext& queueFamilyContext = mRenderDevice->GetQueueFamilyContext();
        unsigned int graphicQueueFamillyIndex = queueFamilyContext.GetFamily(Renderer::CommandQueueType::Graphic).GetIndex();
        COCKTAIL_VK_CHECK(vkGetPhysicalDeviceSurfaceSupportKHR(physicalDevice, graphicQueueFamillyIndex, mSurface->GetHandle(), &supported));
        if (supported == VK_FALSE)
            throw RuntimeException(CK_TEXT("Surface not supported by physical device"));

        unsigned int presentModeCount;
        vkGetPhysicalDeviceSurfacePresentModesKHR(physicalDevice, mSurface->GetHandle(), &presentModeCount, nullptr);

        mPresentModes.Resize(presentModeCount);
        vkGetPhysicalDeviceSurfacePresentModesKHR(physicalDevice, mSurface->GetHandle(), &presentModeCount, mPresentModes.GetData());

        mSurfaceFormat = ChooseSurfaceFormat(physicalDevice, mSurface->GetHandle(), colorDepth, alphaDepth, mSurfaceColorSpace);
    }

    SharedPtr<Swapchain> PresentationContext::CreateSwapchain(const Extent2D<unsigned int>& size, VkPresentModeKHR presentMode, Swapchain* old)
    {
        if (!IsPresentationModeSupported(presentMode))
            throw InvalidParameterException(CK_TEXT("PresentMode not supported by the PresentationContext"));

        // The valid range of the image extent is the one of the capabilities common to every present mode,
        // while the valid range of the image count is the one of the capabilities of the present mode the
        // swapchain is created with
        VkSurfaceCapabilitiesKHR surfaceCapabilities = GetSurfaceCapabilities();
        VkSurfaceCapabilitiesKHR presentModeCapabilities = GetSurfaceCapabilities(presentMode);

        SwapchainCreateInfo createInfo;
        createInfo.Surface = mSurface;
        createInfo.MinImageCount = ChooseBufferCount(presentModeCapabilities, mRequestedBufferCount);
        createInfo.Format = mSurfaceFormat;
        createInfo.ColorSpace = mSurfaceColorSpace;
        createInfo.Size = ChooseSwapchainExtent(size, surfaceCapabilities);
        createInfo.PresentMode = presentMode;
        createInfo.Old = old;

        SharedPtr<Swapchain> swapchain = mRenderDevice->CreateSwapchain(createInfo);
        mBufferCount = swapchain->GetTextureCount();

        return swapchain;
    }

    VkSurfaceCapabilitiesKHR PresentationContext::GetSurfaceCapabilities() const
    {
        VkSurfaceCapabilitiesKHR surfaceCapabilities;
        COCKTAIL_VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(mRenderDevice->GetPhysicalDeviceHandle(), mSurface->GetHandle(), &surfaceCapabilities));

        return surfaceCapabilities;
    }

    VkSurfaceCapabilitiesKHR PresentationContext::GetSurfaceCapabilities(VkPresentModeKHR presentMode) const
    {
        // Without VK_EXT_surface_maintenance1 the capabilities cannot be queried per present mode, the
        // bounds returned by vkGetPhysicalDeviceSurfaceCapabilitiesKHR then apply to every present mode
        if (!mRenderDevice->IsFeatureSupported(RenderDeviceFeature::SurfaceMaintenance1))
            return GetSurfaceCapabilities();

        VkSurfacePresentModeEXT surfacePresentMode{ VK_STRUCTURE_TYPE_SURFACE_PRESENT_MODE_EXT, nullptr };
        surfacePresentMode.presentMode = presentMode;

        VkPhysicalDeviceSurfaceInfo2KHR surfaceInfo{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SURFACE_INFO_2_KHR, nullptr };
        surfaceInfo.surface = mSurface->GetHandle();
        Chain(surfaceInfo, surfacePresentMode);

        VkSurfaceCapabilities2KHR surfaceCapabilities{ VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_2_KHR, nullptr };
        COCKTAIL_VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilities2KHR(mRenderDevice->GetPhysicalDeviceHandle(), &surfaceInfo, &surfaceCapabilities));

        return surfaceCapabilities.surfaceCapabilities;
    }

    bool PresentationContext::IsPresentationModeSupported(VkPresentModeKHR presentMode) const
    {
        return mPresentModes.Contains(presentMode);
    }

    PixelFormat PresentationContext::GetSurfaceFormat() const
    {
        return mSurfaceFormat;
    }

    Renderer::ColorSpace PresentationContext::GetSurfaceColorSpace() const
    {
        return mSurfaceColorSpace;
    }

    unsigned int PresentationContext::GetBufferCount(VkPresentModeKHR presentMode) const
    {
        if (!IsPresentationModeSupported(presentMode))
            throw InvalidParameterException(CK_TEXT("PresentMode not supported by the PresentationContext"));

        return ChooseBufferCount(GetSurfaceCapabilities(presentMode), mRequestedBufferCount);
    }

    unsigned int PresentationContext::GetBufferCount() const
    {
        return mBufferCount;
    }
}
