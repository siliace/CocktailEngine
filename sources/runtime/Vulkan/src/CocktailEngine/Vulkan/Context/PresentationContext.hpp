#ifndef COCKTAILENGINE_VULKAN_CONTEXT_PRESENTATIONCONTEXT_HPP
#define COCKTAILENGINE_VULKAN_CONTEXT_PRESENTATIONCONTEXT_HPP

#include <CocktailEngine/Core/Array.hpp>
#include <CocktailEngine/Core/Memory/SharedPtr.hpp>
#include <CocktailEngine/Core/System/Monitor/VideoMode.hpp>

#include <CocktailEngine/Renderer/PixelFormat.hpp>

#include <CocktailEngine/Vulkan/Volk.hpp>

namespace Ck::Vulkan
{
    class RenderDevice;
    class RenderSurface;
    class Swapchain;

    /**
     * \brief
     */
    class PresentationContext
    {
    public:

        /**
         * \brief
         * \param renderDevice
         * \param surface
         * \param bufferCount
         * \param colorDepth
         * \param alphaDepth
         * \param colorSpace
         */
        PresentationContext(RenderDevice* renderDevice, RenderSurface* surface, unsigned int bufferCount, DisplayColorDepth colorDepth, DisplayAlphaDepth alphaDepth,
                            Renderer::ColorSpace colorSpace);

        /**
         * \brief
         * \param size
         * \param presentMode
         * \param old
         * \return
         */
        SharedPtr<Swapchain> CreateSwapchain(const Extent2D<unsigned int>& size, VkPresentModeKHR presentMode, Swapchain* old);

        /**
         * \brief
         * \param presentMode
         * \return
         */
        bool IsPresentationModeSupported(VkPresentModeKHR presentMode) const;

        /**
         * \brief
         * \return
         */
        PixelFormat GetSurfaceFormat() const;

        /**
         * \brief
         * \return
         */
        Renderer::ColorSpace GetSurfaceColorSpace() const;

        /**
         * \brief Compute the number of swapchain images that would be used with a given present mode
         * The surface image count bounds can differ from one present mode to another, so this can
         * return a different value than the one requested at construction, and than the value
         * returned for another present mode.
         * \param presentMode The present mode to resolve the image count for
         * \return The number of swapchain images
         */
        unsigned int GetBufferCount(VkPresentModeKHR presentMode) const;

        /**
         * \brief Get the number of images of the last swapchain created by this context
         * \return The number of swapchain images
         */
        unsigned int GetBufferCount() const;

    private:

        /**
         * \brief Query the surface capabilities that apply to every present mode
         * \return The surface capabilities
         */
        VkSurfaceCapabilitiesKHR GetSurfaceCapabilities() const;

        /**
         * \brief Query the surface capabilities for a given present mode
         * When the RenderDeviceFeature::SurfaceMaintenance1 feature is unsupported, the present
         * mode is ignored and the capabilities common to every present mode are returned instead.
         * \param presentMode The present mode to query the capabilities for, which must be supported
         * \return The surface capabilities
         */
        VkSurfaceCapabilitiesKHR GetSurfaceCapabilities(VkPresentModeKHR presentMode) const;

        RenderDevice* mRenderDevice;
        RenderSurface* mSurface;
        unsigned int mRequestedBufferCount;
        unsigned int mBufferCount;
        PixelFormat mSurfaceFormat;
        Renderer::ColorSpace mSurfaceColorSpace;
        Array<VkPresentModeKHR> mPresentModes;
    };
}

#endif // COCKTAILENGINE_VULKAN_CONTEXT_PRESENTATIONCONTEXT_HPP
