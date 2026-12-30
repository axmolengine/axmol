/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/
#include "axmol/rhi/vulkan/GraphicsContextVK.h"
#include "axmol/rhi/vulkan/RenderTargetVK.h"
#include "axmol/rhi/vulkan/GraphicsPipelineVK.h"
#include "axmol/rhi/vulkan/DepthStencilStateVK.h"
#include "axmol/rhi/vulkan/VertexLayoutVK.h"
#include "axmol/rhi/vulkan/ProgramVK.h"
#include "axmol/rhi/vulkan/BufferVK.h"
#include "axmol/rhi/vulkan/TextureVK.h"
#include "axmol/rhi/vulkan/UtilsVK.h"
#include "axmol/rhi/vulkan/GraphicsDeviceVK.h"
#include "axmol/rhi/vulkan/ComputePipelineVK.h"
#include "axmol/rhi/vulkan/SemaphorePoolVK.h"
#include "axmol/rhi/GraphicsCore.h"
#include "axmol/rhi/RHIUtils.h"
#include "axmol/rhi/SamplerRegistry.h"
#include "axmol/base/Logging.h"
#include "axmol/math/MathUtil.h"

#include <glad/vulkan.h>
#include <assert.h>
#include <string.h>
#include <algorithm>

namespace ax::rhi::vk
{

static constexpr uint32_t kPreferredSwapchainImageCount = 3;

/*
 * Helper: map PrimitiveType to VkPrimitiveTopology
 *
 * In the current Axmol Vulkan backend, LINE_LOOP is not supported in order
 * to reduce the number of PSOs (Pipeline State Objects). Vulkan does not
 * provide a native LINE_LOOP topology; it must be emulated using LINE_STRIP
 * with primitiveRestartEnable, which requires additional pipeline variants.
 *
 * If future contributors need LINE_LOOP support, they can:
 *   1. Extend this mapping to include LINE_LOOP → LINE_STRIP,
 *   2. Create additional pipelines with primitiveRestart enabled,
 *   3. Or contact the Axmol maintainers to discuss adding official support.
 *
 * By default, Axmol relies on TRIANGLE_LIST and other common topologies,
 * which cover the majority of rendering scenarios.
 */

static constexpr VkPrimitiveTopology kPrimitiveTopologyMap[] = {
    VK_PRIMITIVE_TOPOLOGY_POINT_LIST,     // POINT
    VK_PRIMITIVE_TOPOLOGY_LINE_LIST,      // LINE
    VK_PRIMITIVE_TOPOLOGY_LINE_STRIP,     // LINE_LOOP (Not present in Vulkan, LINE_STRIP)
    VK_PRIMITIVE_TOPOLOGY_LINE_STRIP,     // LINE_STRIP
    VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,  // TRIANGLE
    VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP  // TRIANGLE_STRIP
};

static VkPrimitiveTopology toVkPrimitiveTopology(PrimitiveType type)
{
    if (type == PrimitiveType::LINE_LOOP) [[unlikely]]
    {
        AXLOGE("axmol-vulkan RHI doesn't support LINE_LOOP");
    }
    return kPrimitiveTopologyMap[(size_t)type];
}

// Helper: map IndexFormat to VkIndexType
static VkIndexType toVkIndexType(IndexFormat fmt)
{
    switch (fmt)
    {
    case IndexFormat::U_SHORT:
        return VK_INDEX_TYPE_UINT16;
    case IndexFormat::U_INT:
        return VK_INDEX_TYPE_UINT32;
    default:
        return VK_INDEX_TYPE_UINT32;
    }
}

inline bool operator==(const VkViewport& a, const VkViewport& b)
{
    return MathUtil::fuzzyEquals(a.x, b.x) && MathUtil::fuzzyEquals(a.y, b.y) &&
           MathUtil::fuzzyEquals(a.width, b.width) && MathUtil::fuzzyEquals(a.height, b.height);
}

inline bool operator==(const VkRect2D& a, const VkRect2D& b)
{
    return a.offset.x == b.offset.x && a.offset.y == b.offset.y && a.extent.width == b.extent.width &&
           a.extent.height == b.extent.height;
}

static void destroySemphores(tlx::pod_vector<VkSemaphore>& semaphores, VkDevice device)
{
    for (auto semaphore : semaphores)
        vkDestroySemaphore(device, semaphore, nullptr);
    semaphores.clear();
}

// NOTE: This implementation assumes the existence of a Vulkan driver context that owns device, queues,
// swapchain, render pass, and descriptor management. Adapt integration points to your driver as needed.

GraphicsContextImpl::GraphicsContextImpl(GraphicsDeviceImpl* driver, SurfaceHandle surface)
{
    _driver        = driver;
    _surface       = static_cast<VkSurfaceKHR>(surface);
    _graphicsQueue = driver->getGraphicsQueue();
    _presentQueue  = driver->getPresentQueue();
    _device        = driver->getDevice();

    // Create a command pool for allocating command buffers
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = driver->getGraphicsQueueFamily();
    poolInfo.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    VkResult vr               = vkCreateCommandPool(_device, &poolInfo, nullptr, &_commandPool);
    AXASSERT(vr == VK_SUCCESS, "vkCreateCommandPool failed");

    auto& extent  = driver->getSurfaceInitialExtent();
    _screenWidth  = extent.width;
    _screenHeight = extent.height;

    _screenRT = new RenderTargetImpl(_driver, true);

    createCommandBuffers();
    recreateSwapchain();

    // create frame fence objects
    constexpr VkFenceCreateInfo fenceInfo{.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
                                          .flags = VK_FENCE_CREATE_SIGNALED_BIT};

    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++)
    {
        if (vkCreateFence(_device, &fenceInfo, nullptr, &_inFlightFences[i]) != VK_SUCCESS)
        {
            AXASSERT(false, "failed to create synchronization objects for a frame!");
        }
    }

    // reserve descriptor sets
    _descriptorWritesPerFrame.reserve(16);
    _descriptorImageInfosPerFrame.reserve(16);

    // Create per-frame uniform ring buffers (capacity can be tuned)
    // Match the D3D12 per-frame budget. Effekseer's default GPU particle
    // settings can consume over 1 MB of aligned uniform slices on their own.
    createUniformRingBuffers(4 * 1024 * 1024);  // 4 MB per frame
}

GraphicsContextImpl::~GraphicsContextImpl()
{
    vkDeviceWaitIdle(_device);
    vkQueueWaitIdle(_presentQueue);

    for (auto& descriptorStates : _inFlightDescriptorStates)
    {
        _graphicsPipeline->recycleDescriptorStates(descriptorStates, false);
        descriptorStates.clear();
    }
    for (auto& computeDescriptorStates : _inFlightComputeDescriptorStates)
    {
        for (auto& entry : computeDescriptorStates)
        {
            auto descriptorState = entry.descriptorState;
            if (descriptorState && descriptorState->pool)
                descriptorState->pool->getAllocator()->freeDescriptorSets(descriptorState);
        }
        computeDescriptorStates.clear();
    }

    AX_SAFE_RELEASE_NULL(_screenRT);
    _driver->destroyStaleResources();
    AX_SAFE_RELEASE_NULL(_graphicsPipeline);

    destroyUniformRingBuffers();

    destroySemphores(_renderFinishedSemaphores, _device);
    destroySemphores(_presentCompleteSemaphores, _device);

    for (auto fence : _inFlightFences)
        vkDestroyFence(_device, fence, nullptr);
    _inFlightFences.fill({});
    vkFreeCommandBuffers(_device, _commandPool, static_cast<uint32_t>(_commandBuffers.size()), _commandBuffers.data());
    _commandBuffers.fill(VK_NULL_HANDLE);

    if (_commandPool)
    {
        vkDestroyCommandPool(_device, _commandPool, nullptr);
        _commandPool = VK_NULL_HANDLE;
    }

    if (_swapchain != VK_NULL_HANDLE)
        vkDestroySwapchainKHR(_device, _swapchain, nullptr);

    _swapchainImages.clear();
}

// Create per-frame uniform ring buffers with persistent mapping
void GraphicsContextImpl::createUniformRingBuffers(size_t capacityBytes)
{
    // Query minUniformBufferOffsetAlignment from physical device limits

    auto device = _driver->getDevice();

    VkMemoryPriorityAllocateInfoEXT priorityInfo = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_PRIORITY_ALLOCATE_INFO_EXT, .pNext = nullptr, .priority = 1.0f};

    VkMemoryAllocateInfo mai{.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    if (_driver->isMemoryPrioritySupported())
        mai.pNext = &priorityInfo;

    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(_driver->getPhysical(), &props);
    size_t devAlign = std::max<size_t>(1, props.limits.minUniformBufferOffsetAlignment);

    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
    {
        UniformRingBuffer& ring = _uniformRings[i];
        ring.capacity           = capacityBytes;
        ring.align              = devAlign;

        // Create buffer
        VkBufferCreateInfo bci{};
        bci.sType       = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size        = ring.capacity;
        bci.usage       = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;  // descriptor updates will use (buffer, offset, range)
        bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VkResult br     = vkCreateBuffer(device, &bci, nullptr, &ring.buffer);
        AXASSERT(br == VK_SUCCESS, "vkCreateBuffer (uniform ring) failed");

        // Allocate memory (HOST_VISIBLE | prefer COHERENT)
        VkMemoryRequirements memReq{};
        vkGetBufferMemoryRequirements(device, ring.buffer, &memReq);

        uint32_t typeIndex = _driver->findMemoryType(
            memReq.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

        mai.allocationSize  = memReq.size;
        mai.memoryTypeIndex = typeIndex;

        VkResult ar = vkAllocateMemory(device, &mai, nullptr, &ring.memory);
        AXASSERT(ar == VK_SUCCESS, "vkAllocateMemory (uniform ring) failed");

        VkResult brm = vkBindBufferMemory(device, ring.buffer, ring.memory, 0);
        AXASSERT(brm == VK_SUCCESS, "vkBindBufferMemory (uniform ring) failed");

        // Persistently map
        void* mapped = nullptr;
        VkResult mr  = vkMapMemory(device, ring.memory, 0, ring.capacity, 0, &mapped);
        AXASSERT(mr == VK_SUCCESS, "vkMapMemory (uniform ring) failed");
        ring.mapped     = static_cast<uint8_t*>(mapped);
        ring.writeHead  = 0;
        ring.isCoherent = true;  // we requested COHERENT, keep hint for flush decisions
    }
}

// Destroy per-frame uniform ring buffers
void GraphicsContextImpl::destroyUniformRingBuffers()
{
    auto device = _device;
    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
    {
        UniformRingBuffer& ring = _uniformRings[i];
        if (ring.mapped)
        {
            vkUnmapMemory(device, ring.memory);
            ring.mapped = nullptr;
        }
        if (ring.buffer != VK_NULL_HANDLE)
        {
            vkDestroyBuffer(device, ring.buffer, nullptr);
            ring.buffer = VK_NULL_HANDLE;
        }
        if (ring.memory != VK_NULL_HANDLE)
        {
            vkFreeMemory(device, ring.memory, nullptr);
            ring.memory = VK_NULL_HANDLE;
        }
    }
}

// Reset current frame ring buffer write head after its fence is signaled
void GraphicsContextImpl::resetUniformRingForCurrentFrame()
{
    UniformRingBuffer& ring = _uniformRings[_frameIndex];
    ring.writeHead          = 0;
}

// Allocate aligned slice from current frame's ring buffer
GraphicsContextImpl::UniformSlice GraphicsContextImpl::allocateUniformSlice(size_t size)
{
    UniformRingBuffer& ring = _uniformRings[_frameIndex];

    // Align allocation size to device requirement
    size_t aligned = (size + ring.align - 1) & ~(ring.align - 1);

    // Simple overflow check (can be replaced by grow or fallback)
    AXASSERT(ring.writeHead + aligned <= ring.capacity, "Uniform ring buffer overflow");

    UniformSlice s{};
    s.offset = ring.writeHead;
    s.size   = size;
    s.cpuPtr = ring.mapped + s.offset;

    ring.writeHead += aligned;
    return s;
}

void GraphicsContextImpl::createCommandBuffers()
{
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool        = _commandPool;
    allocInfo.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = MAX_FRAMES_IN_FLIGHT;  // allocate all at once

    auto result = vkAllocateCommandBuffers(_device, &allocInfo, _commandBuffers.data());
    AXASSERT(result == VK_SUCCESS, "vkAllocateCommandBuffers failed");
}

bool GraphicsContextImpl::updateSurface(SurfaceHandle surface, uint32_t width, uint32_t height)
{
    if (width == _screenWidth && height == _screenHeight && surface == _surface)
        return true;

    _surface        = static_cast<VkSurfaceKHR>(surface);
    _screenWidth    = width;
    _screenHeight   = height;
    _swapchainDirty = true;
    return true;
}

void GraphicsContextImpl::recreateSwapchain()
{
    auto physical = _driver->getPhysical();

    // Query supported surface formats
    uint32_t formatCount;
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical, _surface, &formatCount, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical, _surface, &formatCount, formats.data());

    // Choose suitable surface format
    VkSurfaceFormatKHR surfaceFormat{.format = VK_FORMAT_UNDEFINED};
    PixelFormat pixelFormat{};
    int bestScore = -1;
    for (auto& sf : formats)
    {
        int score = 0;

        PixelFormat pf{};
        if (sf.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
        {
            if (sf.format == VK_FORMAT_R8G8B8A8_UNORM)
            {
                pf    = PixelFormat::RGBA8;
                score = 2;
            }
            else if (sf.format == VK_FORMAT_B8G8R8A8_UNORM)
            {
                pf    = PixelFormat::BGRA8;
                score = 1;
            }
        }

        if (score > bestScore)
        {
            bestScore     = score;
            surfaceFormat = sf;
            pixelFormat   = pf;
        }
    }

    if (surfaceFormat.format == VK_FORMAT_UNDEFINED)
    {
        throw std::runtime_error(
            "No suitable surface format found (need R8G8B8A8_UNORM or B8G8R8A8_UNORM with SRGB nonlinear).");
    }

    // Query supported present modes
    uint32_t presentModeCount;
    vkGetPhysicalDeviceSurfacePresentModesKHR(physical, _surface, &presentModeCount, nullptr);
    std::vector<VkPresentModeKHR> presentModes(presentModeCount);
    vkGetPhysicalDeviceSurfacePresentModesKHR(physical, _surface, &presentModeCount, presentModes.data());

    VkPresentModeKHR chosenPresentMode = VK_PRESENT_MODE_FIFO_KHR;  // guaranteed

#if !defined(__ANDROID__)
    auto& contextAttrs = Application::getContextAttrs();
    if (!contextAttrs.vsync)
    {
        for (auto& pm : presentModes)
        {
            if (pm == VK_PRESENT_MODE_MAILBOX_KHR)
            {
                chosenPresentMode = pm;
                break;
            }
        }
    }
#endif

    // Query surface capabilities
    VkSurfaceCapabilitiesKHR caps;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, _surface, &caps);

    VkSurfaceTransformFlagBitsKHR preTransform = caps.currentTransform;
#if defined(__ANDROID__)
    if (caps.currentTransform & VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR ||
        caps.currentTransform & VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR)
    {
        preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    }
#endif

    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX)
    {
        extent.width  = _screenWidth;
        extent.height = _screenHeight;
    }
    if (extent.width == 0 || extent.height == 0)
    {
        return;
    }

    const auto maxImageCount = caps.maxImageCount == 0 ? (std::numeric_limits<uint32_t>::max)() : caps.maxImageCount;
    auto preferredImageCount = std::clamp(kPreferredSwapchainImageCount, caps.minImageCount, maxImageCount);
    AXLOGI("Creating swapchain: {}x{}, format={}, presentMode={}, preferredImageCount={}", extent.width, extent.height,
           static_cast<int>(surfaceFormat.format), static_cast<int>(chosenPresentMode), preferredImageCount);

    // Destroy old swapchain and swapchain images if exists
    if (_swapchain != VK_NULL_HANDLE)
    {
        vkQueueWaitIdle(_presentQueue);

        // destroy semaphores
        if (!_renderFinishedSemaphores.empty())
            destroySemphores(_renderFinishedSemaphores, _device);
        if (!_presentCompleteSemaphores.empty())
            destroySemphores(_presentCompleteSemaphores, _device);

        // destroy imageviews, pipelines and other resources
        _screenRT->cleanupResources();
        _driver->destroyStaleResources();

        // destroy swapchain
        vkDestroySwapchainKHR(_device, _swapchain, nullptr);
        _swapchain = VK_NULL_HANDLE;

        _swapchainImages.clear();
    }

    // Create new swapchain
    VkSwapchainCreateInfoKHR scInfo{};
    scInfo.sType            = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    scInfo.surface          = _surface;
    scInfo.minImageCount    = preferredImageCount;
    scInfo.imageFormat      = surfaceFormat.format;
    scInfo.imageColorSpace  = surfaceFormat.colorSpace;
    scInfo.imageExtent      = extent;
    scInfo.imageArrayLayers = 1;
    // VK_IMAGE_USAGE_TRANSFER_SRC_BIT: Allows use as a blit source (for readPixels)
    scInfo.imageUsage       = SWAPCHAIN_IMAGE_USAGE_FLAGS;
    scInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    scInfo.preTransform     = preTransform;
    scInfo.compositeAlpha   = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    scInfo.presentMode      = chosenPresentMode;
    scInfo.clipped          = VK_TRUE;
    scInfo.oldSwapchain     = VK_NULL_HANDLE;

    VkResult vr = vkCreateSwapchainKHR(_device, &scInfo, nullptr, &_swapchain);
    if (vr != VK_SUCCESS)
    {
        AXLOGE("Failed to create swapchain: {}", (unsigned)vr);
        _swapchain = VK_NULL_HANDLE;
        _lastError = vr;
        return;
    }

    // Retrieve swapchain images
    uint32_t swapImageCount{1};
    vkGetSwapchainImagesKHR(_device, _swapchain, &swapImageCount, nullptr);
    AXLOGI("vkGetSwapchainImagesKHR returned {} images", swapImageCount);

    _swapchainImages.resize(swapImageCount);
    vkGetSwapchainImagesKHR(_device, _swapchain, &swapImageCount, _swapchainImages.data());

    _screenRT->rebuildSwapchainAttachments(_swapchainImages, extent, pixelFormat, surfaceFormat.format);

    VkSemaphoreCreateInfo sci{};
    sci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    _renderFinishedSemaphores.resize(swapImageCount, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < swapImageCount; ++i)
    {
        VkResult r = vkCreateSemaphore(_device, &sci, nullptr, &_renderFinishedSemaphores[i]);
        VK_REQUIRE(r, "vkCreateSemaphore failed");
    }

    _presentCompleteSemaphores.resize(MAX_FRAMES_IN_FLIGHT, VK_NULL_HANDLE);
    for (size_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++)
    {
        auto r = vkCreateSemaphore(_device, &sci, nullptr, &_presentCompleteSemaphores[i]);
        VK_REQUIRE(r, "vkCreateSemaphore failed");
    }

    // Sync screen size
    if (_screenWidth != extent.width || _screenHeight != extent.height)
    {
        _screenWidth  = extent.width;
        _screenHeight = extent.height;
    }

    // Resets some state
    _frameIndex     = 0;
    _imageIndex     = 0;
    _lastError      = VK_SUCCESS;
    _suboptimal     = false;
    _swapchainDirty = false;
}

void GraphicsContextImpl::setDepthStencilState(DepthStencilState* depthStencilState)
{
    _depthStencilState = static_cast<DepthStencilStateImpl*>(depthStencilState);
}

void GraphicsContextImpl::setGraphicsPipeline(GraphicsPipeline* graphicsPipeline)
{
    Object::assign(_graphicsPipeline, static_cast<GraphicsPipelineImpl*>(graphicsPipeline));
}

uint64_t GraphicsContextImpl::getCompletedFenceValue() const
{
    return _completedFenceValue;
}

bool GraphicsContextImpl::beginFrame()
{
    if (_swapchainDirty) [[unlikely]]
    {
        vkDeviceWaitIdle(_device);
        recreateSwapchain();
        if (_swapchainDirty)
            return false;
    }

    if (_lastError)
        return false;  // if error not cleared, skip frame

    // wait for previous frame to finish
    auto& currentFence = _inFlightFences[_frameIndex];
    vkWaitForFences(_device, 1, &currentFence, VK_TRUE, UINT64_MAX);

    _completedFenceValue = currentFence.fenceValue;
    _driver->processDisposalQueue(_completedFenceValue);

    // Reset uniform ring write head for this frame
    resetUniformRingForCurrentFrame();

    const auto maxImageIndex = static_cast<uint32_t>(_swapchainImages.size());

    VkResult result = vkAcquireNextImageKHR(_device, _swapchain, UINT64_MAX, _presentCompleteSemaphores[_frameIndex],
                                            VK_NULL_HANDLE, &_imageIndex);
    if (!handleSwapchainResult(result, SwapchainOp::Acquire, _frameIndex))
        return false;

    AXASSERT(_imageIndex < maxImageIndex, "swapchain image index out of range!");

    // An out-of-date swapchain skips submission. Keep the fence signaled until
    // acquisition succeeds so a skipped frame cannot deadlock a later fence wait.
    vkResetFences(_device, 1, &currentFence);
    currentFence.fenceValue = ++_frameFenceValue;

    _inFrame                       = true;
    _frameAcquireSemaphoreConsumed = false;

    _currentCmdBuffer = _commandBuffers[_frameIndex];
    vkResetCommandBuffer(_currentCmdBuffer, 0);

    auto& descriptorStates = _inFlightDescriptorStates[_frameIndex];
    _graphicsPipeline->recycleDescriptorStates(descriptorStates, true);
    descriptorStates.clear();

    auto& computeDescriptorStates = _inFlightComputeDescriptorStates[_frameIndex];
    for (auto& entry : computeDescriptorStates)
    {
        auto descriptorState = entry.descriptorState;
        if (!descriptorState)
            continue;
        if (entry.pipeline)
            entry.pipeline->recycleDescriptorState(descriptorState);
        else if (descriptorState->pool)
            descriptorState->pool->getAllocator()->freeDescriptorSets(descriptorState);
    }
    computeDescriptorStates.clear();

    VkCommandBufferBeginInfo const binfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    VkResult vr = vkBeginCommandBuffer(_currentCmdBuffer, &binfo);
    AXASSERT(vr == VK_SUCCESS, "vkBeginCommandBuffer failed");

    return true;
}

void GraphicsContextImpl::beginRenderPass(RenderTarget* renderTarget, const RenderPassDesc& renderPassDesc)
{
    assert(_inFrame);
    auto rtImpl = static_cast<RenderTargetImpl*>(renderTarget);

    _currentRT = renderTarget;

    // Cache target size from first color attachment
    auto colorAttachment = rtImpl->getColorAttachment(0);
    _renderTargetWidth   = colorAttachment->getDesc().width;
    _renderTargetHeight  = colorAttachment->getDesc().height;

    // Delegate to RenderTargetImplVK: it will select/create VkRenderPass and VkFramebuffer
    rtImpl->beginRenderPass(_currentCmdBuffer, renderPassDesc, _renderTargetWidth, _renderTargetHeight, _imageIndex);
}

void GraphicsContextImpl::endRenderPass()
{
    auto rtImpl = static_cast<RenderTargetImpl*>(_currentRT);
    rtImpl->endRenderPass(_currentCmdBuffer);
    if (rtImpl->isDefaultRenderTarget())
    {
        auto colorAttachment = rtImpl->getColorAttachment(_imageIndex);
        if (colorAttachment)
            colorAttachment->setKnownLayout(VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    }

    // Reset state cache
    _programState  = nullptr;
    _vertexLayout  = nullptr;
    _boundPipeline = VK_NULL_HANDLE;

    AX_SAFE_RELEASE_NULL(_indexBuffer);
    AX_SAFE_RELEASE_NULL(_vertexBuffer);
    AX_SAFE_RELEASE_NULL(_instanceBuffer);
}

void GraphicsContextImpl::endFrame()
{
    VkResult vr = vkEndCommandBuffer(_currentCmdBuffer);
    AXASSERT(vr == VK_SUCCESS, "vkEndCommandBuffer failed");

    // If non-coherent, flush written uniform range before submit (optional)
    {
        UniformRingBuffer& ring = _uniformRings[_frameIndex];
        if (!ring.isCoherent && ring.writeHead > 0)
        {
            VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
            range.memory = ring.memory;
            range.offset = 0;
            range.size   = ring.writeHead;
            vkFlushMappedMemoryRanges(_device, 1, &range);
        }
    }

    const VkPipelineStageFlags waitDestinationStageMask{VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};

    // New render-finished semaphore from pool
    VkSemaphore submissionSemaphore = _renderFinishedSemaphores[_imageIndex];

    VkSubmitInfo submitInfo{};
    submitInfo.sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers    = &_currentCmdBuffer;
    submitInfo.waitSemaphoreCount = _frameAcquireSemaphoreConsumed ? 0 : 1;
    submitInfo.pWaitSemaphores    = _frameAcquireSemaphoreConsumed ? nullptr : &_presentCompleteSemaphores[_frameIndex];
    submitInfo.pWaitDstStageMask  = _frameAcquireSemaphoreConsumed ? nullptr : &waitDestinationStageMask;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores    = &submissionSemaphore;

    vr = vkQueueSubmit(_graphicsQueue, 1, &submitInfo, _inFlightFences[_frameIndex]);
    AXASSERT(vr == VK_SUCCESS, "vkQueueSubmit failed");

    if (!_postFrameOps.empty())
    {
        for (auto& op : _postFrameOps)
            op();

        _postFrameOps.clear();
    }

    // Present: wait on render-finished semaphore
    VkPresentInfoKHR presentInfo{};
    presentInfo.sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores    = &submissionSemaphore;
    presentInfo.swapchainCount     = 1;
    presentInfo.pSwapchains        = &_swapchain;
    presentInfo.pImageIndices      = &_imageIndex;

    vr = vkQueuePresentKHR(_presentQueue, &presentInfo);
    handleSwapchainResult(vr, SwapchainOp::Present, 0);

    // Advance frame index for multi-frame-in-flight
    _frameIndex = (_frameIndex + 1) % MAX_FRAMES_IN_FLIGHT;

    _driver->setFrameIndex(_frameIndex);

    _inFrame = false;
}

void GraphicsContextImpl::submitCurrentFrameCommands(bool /*waitForCompletion*/)
{
    if (!_inFrame || _currentCmdBuffer == VK_NULL_HANDLE)
        return;

    VkResult vr = vkEndCommandBuffer(_currentCmdBuffer);
    AXASSERT(vr == VK_SUCCESS, "vkEndCommandBuffer failed");

    UniformRingBuffer& ring = _uniformRings[_frameIndex];
    if (!ring.isCoherent && ring.writeHead > 0)
    {
        VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
        range.memory = ring.memory;
        range.offset = 0;
        range.size   = ring.writeHead;
        vkFlushMappedMemoryRanges(_device, 1, &range);
    }

    const VkPipelineStageFlags waitDestinationStageMask{VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
    auto& currentFence = _inFlightFences[_frameIndex];

    VkSubmitInfo submitInfo{};
    submitInfo.sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers    = &_currentCmdBuffer;
    if (!_frameAcquireSemaphoreConsumed)
    {
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores    = &_presentCompleteSemaphores[_frameIndex];
        submitInfo.pWaitDstStageMask  = &waitDestinationStageMask;
    }

    vr = vkQueueSubmit(_graphicsQueue, 1, &submitInfo, currentFence);
    AXASSERT(vr == VK_SUCCESS, "vkQueueSubmit failed");

    vkWaitForFences(_device, 1, &currentFence, VK_TRUE, UINT64_MAX);
    _completedFenceValue = currentFence.fenceValue;
    _driver->processDisposalQueue(_completedFenceValue);

    vkResetFences(_device, 1, &currentFence);
    currentFence.fenceValue = ++_frameFenceValue;

    _frameAcquireSemaphoreConsumed = true;

    vkResetCommandBuffer(_currentCmdBuffer, 0);
    VkCommandBufferBeginInfo const binfo{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    vr = vkBeginCommandBuffer(_currentCmdBuffer, &binfo);
    AXASSERT(vr == VK_SUCCESS, "vkBeginCommandBuffer failed");

    bitmask::set(_inFlightDynamicDirtyBits[_frameIndex], PIPELINE_ALL_DYNAMIC_BITS);
    markExtendedDynamicStateDirty(PIPELINE_ALL_EXTENDED_DYNAMIC_BITS);
    _boundPipeline = VK_NULL_HANDLE;
}

bool GraphicsContextImpl::handleSwapchainResult(VkResult result, SwapchainOp op, uint32_t frameIndex)
{
    if (result == VK_SUCCESS)
        return true;

    switch (result)
    {
    case VK_SUBOPTIMAL_KHR:
        if (!_suboptimal)
        {
            _suboptimal = true;
            if (op == SwapchainOp::Present)
                AXLOGW("axmol: vkQueuePresentKHR suboptimal swap chain.");
            else
                AXLOGW("axmol: vkAcquireNextImageKHR suboptimal swap chain.");
        }
        return true;

    case VK_ERROR_OUT_OF_DATE_KHR:
        if (op == SwapchainOp::Present)
        {
            AXLOGI("vkQueuePresentKHR: swapchain out of date when present");
        }
        else
        {
            AXLOGI("vkAcquireNextImageKHR: swapchain out of date");
        }
        _swapchainDirty = true;
        break;

    case VK_ERROR_SURFACE_LOST_KHR:
        if (op == SwapchainOp::Present)
        {
            AXLOGI("vkQueuePresentKHR: surface lost");
        }
        else
        {
            AXLOGI("vkAcquireNextImageKHR: surface lost");
        }
        _swapchainDirty = true;
        break;

    default:
        if (op == SwapchainOp::Present)
        {
            AXLOGE("axmol: vkQueuePresentKHR fail: {}", (unsigned int)result);
            AXASSERT(result && false, "vkQueuePresentKHR failed");
        }
        else
        {
            AXLOGE("axmol: vkAcquireNextImageKHR fail: {}", (unsigned int)result);
            AXASSERT(false, "vkAcquireNextImageKHR failed");
        }
        break;
    }
    _lastError = result;

    return false;
}

void GraphicsContextImpl::updateDepthStencilState(const DepthStencilDesc& desc)
{
    AXASSERT(_depthStencilState, "DepthStencilStateImpl not set");
    _depthStencilState->update(desc);
}

void GraphicsContextImpl::setViewport(int x, int y, unsigned int w, unsigned int h)
{
    if (w == 0 || h == 0)
        return;

    VkViewport vp{.minDepth = 0.0f, .maxDepth = 1.0f};

    vp.x      = static_cast<float>(x);
    vp.y      = static_cast<float>(y + h);
    vp.width  = static_cast<float>(w);
    vp.height = -static_cast<float>(h);

    if (vp != _cachedViewport)
    {
        _cachedViewport = vp;
        markDynamicStateDirty(DynamicStateBits::Viewport);
    }
}

void GraphicsContextImpl::setScissorRect(bool enabled, float x, float y, float width, float height)
{
    VkRect2D rect{};
    if (enabled)
    {
        const float rtW = static_cast<float>(_renderTargetWidth);
        const float rtH = static_cast<float>(_renderTargetHeight);

        // Clamp and normalize coordinates
        const int32_t minX = static_cast<int32_t>(std::clamp(x, 0.f, rtW));
        const int32_t minY = static_cast<int32_t>(std::clamp(y, 0.f, rtH));
        const int32_t maxX = static_cast<int32_t>(std::clamp(x + width, 0.f, rtW));
        const int32_t maxY = static_cast<int32_t>(std::clamp(y + height, 0.f, rtH));

        rect.offset.x      = minX;
        rect.offset.y      = static_cast<int32_t>(rtH) - maxY;  // filp Y
        rect.extent.width  = static_cast<uint32_t>((std::max)(0, maxX - minX));
        rect.extent.height = static_cast<uint32_t>((std::max)(0, maxY - minY));
    }
    else
    {
        rect.offset = {0, 0};
        rect.extent = {_renderTargetWidth, _renderTargetHeight};
    }

    if (_cachedScissor != rect)
    {
        _cachedScissor = rect;
        markDynamicStateDirty(DynamicStateBits::Scissor);
    }
}

void GraphicsContextImpl::setStencilReferenceValue(uint32_t value)
{
    if (value != _stencilReferenceValue)
    {
        GraphicsContext::setStencilReferenceValue(value);
        markDynamicStateDirty(DynamicStateBits::StencilRef);
    }
}

void GraphicsContextImpl::setCullMode(CullMode mode)
{
    VkCullModeFlags nativeMode{0};
    switch (mode)
    {
    case CullMode::NONE:
        nativeMode = VK_CULL_MODE_NONE;
        break;
    case CullMode::BACK:
        nativeMode = VK_CULL_MODE_BACK_BIT;
        break;
    case CullMode::FRONT:
        nativeMode = VK_CULL_MODE_FRONT_BIT;
        break;
    }

    if (_extendedDynamicState.cullMode != nativeMode)
    {
        _extendedDynamicState.cullMode = nativeMode;
        markExtendedDynamicStateDirty(ExtendedDynamicStateBits::CullMode);
    }
}

void GraphicsContextImpl::setWinding(Winding winding)
{
    VkFrontFace frontFace = VkFrontFace::VK_FRONT_FACE_MAX_ENUM;
    switch (winding)
    {
    case Winding::CLOCK_WISE:
        frontFace = VK_FRONT_FACE_CLOCKWISE;
        break;
    case Winding::COUNTER_CLOCK_WISE:
        frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        break;
    }

    if (_extendedDynamicState.frontFace != frontFace)
    {
        _extendedDynamicState.frontFace = frontFace;
        markExtendedDynamicStateDirty(ExtendedDynamicStateBits::FrontFace);
    }
}

void GraphicsContextImpl::markExtendedDynamicStateDirty(ExtendedDynamicStateBits bits) noexcept
{
    if (_driver->isExtendedDynamicStateSupported())
    {
        auto&& apply = [this, bits]<size_t... _Idx>(std::index_sequence<_Idx...>) {
            (bitmask::set(_inFlightExtendedDynamicDirtyBits[_Idx], bits), ...);
        };
        apply(std::make_index_sequence<MAX_FRAMES_IN_FLIGHT>{});
    }
}

void GraphicsContextImpl::setVertexBuffer(Buffer* buffer)
{
    if (!buffer || _vertexBuffer == buffer)
        return;
    buffer->retain();
    AX_SAFE_RELEASE(_vertexBuffer);
    _vertexBuffer = static_cast<BufferImpl*>(buffer);
}

void GraphicsContextImpl::setIndexBuffer(Buffer* buffer)
{
    if (!buffer || _indexBuffer == buffer)
        return;
    buffer->retain();
    AX_SAFE_RELEASE(_indexBuffer);
    _indexBuffer = static_cast<BufferImpl*>(buffer);
}

void GraphicsContextImpl::setInstanceBuffer(Buffer* buffer)
{
    if (!buffer)
    {
        AX_SAFE_RELEASE_NULL(_instanceBuffer);
        return;
    }
    if (_instanceBuffer == buffer)
        return;
    buffer->retain();
    AX_SAFE_RELEASE(_instanceBuffer);
    _instanceBuffer = static_cast<BufferImpl*>(buffer);
}

void GraphicsContextImpl::updatePipelineState(const RenderTarget* rt,
                                              const PipelineDesc& desc,
                                              PrimitiveType primitiveType)
{
    auto primitiveTopology = toVkPrimitiveTopology(primitiveType);
    if (_extendedDynamicState.primitiveTopology != primitiveTopology)
    {
        _extendedDynamicState.primitiveTopology = primitiveTopology;
        markExtendedDynamicStateDirty(ExtendedDynamicStateBits::PrimitiveTopology);
    }

    GraphicsContext::updatePipelineState(rt, desc, primitiveType);
    _pipelineRT   = rt;
    _pipelineDesc = desc;
    bindPipeline(false);
}

void GraphicsContextImpl::bindPipeline(bool wireframe)
{
    AXASSERT(_graphicsPipeline, "GraphicsPipelineImpl not set");
    _boundWireframe = wireframe;
    _graphicsPipeline->prepareUpdate(_depthStencilState, wireframe);
    _graphicsPipeline->update(_pipelineRT, _pipelineDesc, _extendedDynamicState);

    // Bind pipeline
    auto pipeline = _graphicsPipeline->getVkPipeline();
    if (_boundPipeline != pipeline)
    {
        vkCmdBindPipeline(_currentCmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        _boundPipeline = pipeline;
        bitmask::set(_inFlightDynamicDirtyBits[_frameIndex], PIPELINE_ALL_DYNAMIC_BITS);

        if (_driver->isExtendedDynamicStateSupported())
            bitmask::set(_inFlightExtendedDynamicDirtyBits[_frameIndex], PIPELINE_ALL_EXTENDED_DYNAMIC_BITS);
    }
}

void GraphicsContextImpl::applyPendingDynamicStates()
{
    // Viewport
    if (bitmask::any(_inFlightDynamicDirtyBits[_frameIndex], DynamicStateBits::Viewport))
    {
        vkCmdSetViewport(_currentCmdBuffer, 0, 1, &_cachedViewport);
        bitmask::clear(_inFlightDynamicDirtyBits[_frameIndex], DynamicStateBits::Viewport);
    }

    // Scissor
    if (bitmask::any(_inFlightDynamicDirtyBits[_frameIndex], DynamicStateBits::Scissor))
    {
        vkCmdSetScissor(_currentCmdBuffer, 0, 1, &_cachedScissor);
        bitmask::clear(_inFlightDynamicDirtyBits[_frameIndex], DynamicStateBits::Scissor);
    }

    // Stencil reference if used
    if (bitmask::any(_inFlightDynamicDirtyBits[_frameIndex], DynamicStateBits::StencilRef))
    {
        vkCmdSetStencilReference(_currentCmdBuffer, VK_STENCIL_FRONT_AND_BACK, _stencilReferenceValue);
        bitmask::clear(_inFlightDynamicDirtyBits[_frameIndex], DynamicStateBits::StencilRef);
    }

    if (_driver->isExtendedDynamicStateSupported())
    {
        // CullMode and FrontFace via EXT dynamic state if available
        if (bitmask::any(_inFlightExtendedDynamicDirtyBits[_frameIndex], ExtendedDynamicStateBits::CullMode))
        {
            vkCmdSetCullModeEXT(_currentCmdBuffer, _extendedDynamicState.cullMode);
            bitmask::clear(_inFlightExtendedDynamicDirtyBits[_frameIndex], ExtendedDynamicStateBits::CullMode);
        }
        if (bitmask::any(_inFlightExtendedDynamicDirtyBits[_frameIndex], ExtendedDynamicStateBits::FrontFace))
        {
            vkCmdSetFrontFaceEXT(_currentCmdBuffer, _extendedDynamicState.frontFace);
            bitmask::clear(_inFlightExtendedDynamicDirtyBits[_frameIndex], ExtendedDynamicStateBits::FrontFace);
        }

        if (bitmask::any(_inFlightExtendedDynamicDirtyBits[_frameIndex], ExtendedDynamicStateBits::PrimitiveTopology))
        {
            vkCmdSetPrimitiveTopologyEXT(_currentCmdBuffer, _extendedDynamicState.primitiveTopology);
            bitmask::clear(_inFlightExtendedDynamicDirtyBits[_frameIndex], ExtendedDynamicStateBits::PrimitiveTopology);
        }
    }
}

void GraphicsContextImpl::removeCachedPipelineObjects(VkRenderPass key)
{
    if (_graphicsPipeline)
        _graphicsPipeline->removeCachedObjects(key);
}

void GraphicsContextImpl::removeCachedPipelineObjects(Program* key)
{
    if (_graphicsPipeline)
        _graphicsPipeline->removeCachedObjects(key);
}

void GraphicsContextImpl::prepareDrawing(bool wireframe)
{
    AXASSERT(_programState, "ProgramState must be set before drawing");
    AXASSERT(_graphicsPipeline, "GraphicsPipelineImpl must be set before drawing");
    AXASSERT(_boundPipeline, "boundPipeline must be set before drawing");

    // drawn filled when the device has no fillModeNonSolid feature
    wireframe = wireframe && _driver->isFillModeNonSolidSupported();
    if (_boundWireframe != wireframe)
        bindPipeline(wireframe);

    applyPendingDynamicStates();

    // Populate CPU-side uniforms via callbacks
    for (auto& cb : _programState->getCallbackUniforms())
        cb.second(_programState, cb.first);

    // Acquire descriptor state, matching current pipeline layout
    auto descriptorState = _graphicsPipeline->acquireDescriptorState();
    _inFlightDescriptorStates[_frameIndex].emplace_back(descriptorState);
    auto& descriptorSets = descriptorState->sets;

    assert(descriptorSets[SET_INDEX_UBO]);
    if (descriptorState->imageDescriptorCount || descriptorState->combinedDescriptorCount ||
        descriptorState->storageDescriptorCount)
        assert(descriptorSets[SET_INDEX_RESOURCE]);
    if (descriptorState->samplerDescriptorCount)
        assert(descriptorSets[SET_INDEX_RESOURCE]);
    const auto& activeSamplerInfos = _programState->getProgram()->getActiveSamplerInfos();
    if (std::any_of(activeSamplerInfos.begin(), activeSamplerInfos.end(),
                    [](const SamplerBindingInfo& sampler) { return sampler.presetIndex < 0; }))
        assert(descriptorSets[SET_INDEX_CUSTOM_SAMPLER]);

    // Descriptor writes keep pointers into the buffer/image info vectors.
    // Reserve the complete reflected count up front so those pointers remain stable.
    auto& writes = _descriptorWritesPerFrame;
    writes.clear();
    writes.reserve(descriptorState->uniformDescriptorCount + descriptorState->imageDescriptorCount +
                   descriptorState->samplerDescriptorCount + descriptorState->combinedDescriptorCount +
                   descriptorState->storageDescriptorCount);

    _descriptorBufferInfos.clear();
    _descriptorBufferInfos.reserve(descriptorState->uniformDescriptorCount + descriptorState->storageDescriptorCount);

    auto& cpuBuffer = _programState->getUniformBuffer();
    if (!cpuBuffer.empty())
    {
        auto bufferPtr = cpuBuffer.data();
        for (auto& uboInfo : _programState->getActiveUniformBlockInfos())
        {
            UniformSlice s = allocateUniformSlice(uboInfo.sizeBytes);
            ::memcpy(s.cpuPtr, bufferPtr + uboInfo.cpuOffset, uboInfo.sizeBytes);

            VkWriteDescriptorSet& write        = writes.emplace_back();
            VkDescriptorBufferInfo& bufferInfo = _descriptorBufferInfos.emplace_back();

            bufferInfo.buffer = _uniformRings[_frameIndex].buffer;
            bufferInfo.offset = static_cast<VkDeviceSize>(s.offset);
            bufferInfo.range  = static_cast<VkDeviceSize>(uboInfo.sizeBytes);

            write.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet          = descriptorSets[SET_INDEX_UBO];  // renamed index
            write.dstBinding      = uboInfo.binding;
            write.descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            write.descriptorCount = 1;
            write.pBufferInfo     = &bufferInfo;
        }
    }

    // Storage buffers (read by the GPU render VS/PS) -> set 1, STORAGE_BUFFER.
    for (const auto& [binding, bindingSet] : _programState->getStorageBufferBindingSets())
    {
        if (!bindingSet.buffer)
            continue;
        auto bufferImpl = static_cast<BufferImpl*>(bindingSet.buffer);
        bufferImpl->setLastFenceValue(_frameFenceValue);

        VkWriteDescriptorSet& write        = writes.emplace_back();
        VkDescriptorBufferInfo& bufferInfo = _descriptorBufferInfos.emplace_back();
        bufferInfo.buffer                  = bufferImpl->internalHandle();
        bufferInfo.offset                  = 0;
        bufferInfo.range                   = VK_WHOLE_SIZE;

        write.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet          = descriptorSets[SET_INDEX_RESOURCE];
        write.dstBinding      = static_cast<uint32_t>(binding);
        write.descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.descriptorCount = 1;
        write.pBufferInfo     = &bufferInfo;
    }

    const bool separateSamplers = !activeSamplerInfos.empty();

    // --- Sampled images / combined image samplers (set=1, binding=N) ---
    auto& imageInfos = _descriptorImageInfosPerFrame;
    imageInfos.clear();
    imageInfos.reserve(descriptorState->imageDescriptorCount + descriptorState->samplerDescriptorCount +
                       descriptorState->combinedDescriptorCount);

    for (const auto& [bindingIndex, bindingSet] : _programState->getTextureBindingSets())
    {
        const auto& texs = bindingSet.texs;
        if (texs.empty())
            continue;

        // Remember current offset in imageInfos before appending
        const size_t offset = imageInfos.size();

        if (texs.size() == 1)
        {
            auto textureImpl      = static_cast<TextureImpl*>(texs[0]);
            auto& imageInfo       = imageInfos.emplace_back();
            imageInfo.sampler     = separateSamplers ? VK_NULL_HANDLE : textureImpl->getSampler();
            imageInfo.imageView   = textureImpl->internalHandle().view;
            imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

            textureImpl->setLastFenceValue(_frameFenceValue);
        }
        else
        {
            for (auto tex : texs)
            {
                auto textureImpl      = static_cast<TextureImpl*>(tex);
                auto& imageInfo       = imageInfos.emplace_back();
                imageInfo.sampler     = separateSamplers ? VK_NULL_HANDLE : textureImpl->getSampler();
                imageInfo.imageView   = textureImpl->internalHandle().view;
                imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

                textureImpl->setLastFenceValue(_frameFenceValue);
            }
        }

        VkWriteDescriptorSet& write = writes.emplace_back();
        write.sType                 = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet                = descriptorSets[SET_INDEX_RESOURCE];
        write.dstBinding            = bindingIndex;
        write.descriptorType =
            separateSamplers ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.descriptorCount = static_cast<uint32_t>(texs.size());
        write.pImageInfo      = imageInfos.data() + offset;
    }

    if (separateSamplers)
    {
        for (const auto& samplerInfo : activeSamplerInfos)
        {
            const size_t offset = imageInfos.size();
            if (!samplerInfo.samplerId)
                continue;

            auto samplerId = samplerInfo.samplerId;
            if (samplerInfo.presetIndex < 0)
            {
                if (auto overrideId = _programState->getSamplerOverride(samplerInfo.binding))
                    samplerId = overrideId;
            }

            auto samplerHandle = SamplerRegistry::getInstance()->getSampler(samplerId);
            if (!samplerHandle)
                continue;

            auto sampler = static_cast<VkSampler>(samplerHandle);

            for (uint16_t i = 0; i < samplerInfo.count; ++i)
            {
                auto& imageInfo   = imageInfos.emplace_back();
                imageInfo.sampler = sampler;
            }

            if (imageInfos.size() == offset)
                continue;

            // Preset samplers in set 1, custom samplers in set 2.
            // Both have DXC-shifted bindings from SPIR-V.
            auto dstSet = samplerInfo.presetIndex >= 0 ? descriptorSets[SET_INDEX_RESOURCE]
                                                       : descriptorSets[SET_INDEX_CUSTOM_SAMPLER];
            if (!dstSet)
            {
                AXASSERT(false, "Missing Vulkan sampler descriptor set");
                continue;
            }

            VkWriteDescriptorSet& write = writes.emplace_back();
            write.sType                 = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet                = dstSet;
            write.dstBinding            = samplerInfo.binding;
            write.descriptorType        = VK_DESCRIPTOR_TYPE_SAMPLER;
            write.descriptorCount       = static_cast<uint32_t>(imageInfos.size() - offset);
            write.pImageInfo            = imageInfos.data() + offset;
        }
    }

    // Commit descriptor writes
    if (!writes.empty())
        vkUpdateDescriptorSets(_device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);

    // Bind descriptor sets: bind only the sets that exist
    auto layoutState = _graphicsPipeline->getPipelineLayoutState();
    vkCmdBindDescriptorSets(_currentCmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, layoutState->layout, 0,
                            layoutState->descriptorSetLayoutCount, descriptorSets.data(), 0, nullptr);

    // Bind vertex buffers
    _vertexBuffer->setLastFenceValue(_frameFenceValue);
    if (!_instanceBuffer)
    {
        VkBuffer buffers[]     = {_vertexBuffer->internalHandle()};
        VkDeviceSize offsets[] = {0};
        vkCmdBindVertexBuffers(_currentCmdBuffer, 0, 1, buffers, offsets);
    }
    else
    {
        _instanceBuffer->setLastFenceValue(_frameFenceValue);
        VkBuffer buffers[]     = {_vertexBuffer->internalHandle(), _instanceBuffer->internalHandle()};
        VkDeviceSize offsets[] = {0, 0};
        vkCmdBindVertexBuffers(_currentCmdBuffer, 0, 2, buffers, offsets);
    }
}

void GraphicsContextImpl::drawArrays(size_t start, size_t count, bool wireframe)
{
    prepareDrawing(wireframe);
    vkCmdDraw(_currentCmdBuffer, static_cast<uint32_t>(count), 1, static_cast<uint32_t>(start), 0);
}

bool GraphicsContextImpl::dispatch(const ComputeDispatchDesc& desc)
{
    if (!desc.programState || !desc.pipeline)
        return false;

    auto* pipelineProgram = desc.pipeline->getProgram();
    if (!pipelineProgram || pipelineProgram != desc.programState->getProgram())
    {
        AXASSERT(false, "ComputePipeline and ProgramState program mismatch");
        return false;
    }

    auto program = static_cast<ProgramImpl*>(pipelineProgram);
    if (!program || !program->getCSModule())
        return false;

    const auto& storageBindings = desc.programState->getStorageBufferBindingSets();
    for (const auto& storageInfo : program->getActiveStorageBufferInfos())
    {
        auto binding = storageBindings.find(storageInfo.binding);
        if (binding == storageBindings.end() || !binding->second.buffer)
        {
            AXLOGE("Missing Vulkan compute storage buffer binding {} ({})", storageInfo.binding, storageInfo.name);
            AXASSERT(false, "Missing Vulkan compute storage buffer binding");
            return false;
        }
        if (binding->second.access != storageInfo.access)
        {
            AXLOGE("Vulkan compute storage buffer binding {} has incompatible access", storageInfo.binding);
            AXASSERT(false, "Vulkan compute storage buffer access mismatch");
            return false;
        }

        auto bufferImpl = static_cast<BufferImpl*>(binding->second.buffer);
        if (storageInfo.access == BufferAccess::READ_WRITE)
            bufferImpl->updateIndex();
        if (bufferImpl->internalHandle() == VK_NULL_HANDLE)
        {
            AXLOGE("Vulkan compute storage buffer binding {} has no native buffer", storageInfo.binding);
            AXASSERT(false, "Vulkan compute storage buffer has no native buffer");
            return false;
        }
        if (storageInfo.sizeBytes != 0 && bufferImpl->getSize() < storageInfo.sizeBytes)
        {
            AXLOGE("Vulkan compute storage buffer binding {} is smaller than reflected size {}", storageInfo.binding,
                   storageInfo.sizeBytes);
            AXASSERT(false, "Vulkan compute storage buffer is too small");
            return false;
        }
    }

    auto* computePipeline = static_cast<ComputePipelineImpl*>(desc.pipeline);
    if (computePipeline->getPipeline() == VK_NULL_HANDLE)
        return false;

    _programState = desc.programState;

    // A particle buffer is read by the render VS and written again by compute
    // on the next frame. Order that read-to-write transition explicitly; the
    // post-dispatch barrier below handles compute writes consumed later.
    tlx::pod_vector<VkBufferMemoryBarrier> preBarriers;
    for (const auto& [binding, bindingSet] : storageBindings)
    {
        if (!bindingSet.buffer || bindingSet.access != BufferAccess::READ_WRITE)
            continue;
        auto bufferImpl                = static_cast<BufferImpl*>(bindingSet.buffer);
        VkBufferMemoryBarrier& barrier = preBarriers.emplace_back();
        barrier.sType                  = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
        barrier.srcAccessMask          = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask          = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        barrier.srcQueueFamilyIndex    = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex    = VK_QUEUE_FAMILY_IGNORED;
        barrier.buffer                 = bufferImpl->internalHandle();
        barrier.offset                 = 0;
        barrier.size                   = VK_WHOLE_SIZE;
    }
    if (!preBarriers.empty())
    {
        vkCmdPipelineBarrier(_currentCmdBuffer,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
                                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr,
                             static_cast<uint32_t>(preBarriers.size()), preBarriers.data(), 0, nullptr);
    }

    auto descriptorState = computePipeline->acquireDescriptorState();
    _inFlightComputeDescriptorStates[_frameIndex].emplace_back(
        InFlightComputeDescriptorState{RefPtr<ComputePipelineImpl>(computePipeline), descriptorState});
    auto& descriptorSets = descriptorState->sets;

    if (descriptorState->uniformDescriptorCount)
        AXASSERT(descriptorSets[SET_INDEX_UBO], "Missing Vulkan compute uniform descriptor set");
    if (descriptorState->imageDescriptorCount || descriptorState->combinedDescriptorCount ||
        descriptorState->storageDescriptorCount)
        AXASSERT(descriptorSets[SET_INDEX_RESOURCE], "Missing Vulkan compute resource descriptor set");
    const auto& computeSamplerInfos = program->getActiveSamplerInfos();
    if (std::any_of(computeSamplerInfos.begin(), computeSamplerInfos.end(),
                    [](const SamplerBindingInfo& sampler) { return sampler.presetIndex < 0; }))
        AXASSERT(descriptorSets[SET_INDEX_CUSTOM_SAMPLER], "Missing Vulkan compute custom sampler descriptor set");

    _descriptorWritesPerFrame.clear();
    _descriptorWritesPerFrame.reserve(descriptorState->uniformDescriptorCount + descriptorState->imageDescriptorCount +
                                      descriptorState->samplerDescriptorCount +
                                      descriptorState->combinedDescriptorCount +
                                      descriptorState->storageDescriptorCount);
    _descriptorBufferInfos.clear();
    _descriptorBufferInfos.reserve(descriptorState->uniformDescriptorCount + descriptorState->storageDescriptorCount);
    auto& writes = _descriptorWritesPerFrame;

    // UBOs from the uniform ring buffer.
    auto& cpuBuffer = desc.programState->getUniformBuffer();
    if (!cpuBuffer.empty())
    {
        auto bufferPtr = cpuBuffer.data();
        for (auto& uboInfo : desc.programState->getActiveUniformBlockInfos())
        {
            UniformSlice s = allocateUniformSlice(uboInfo.sizeBytes);
            ::memcpy(s.cpuPtr, bufferPtr + uboInfo.cpuOffset, uboInfo.sizeBytes);

            VkWriteDescriptorSet& write        = writes.emplace_back();
            VkDescriptorBufferInfo& bufferInfo = _descriptorBufferInfos.emplace_back();
            bufferInfo.buffer                  = _uniformRings[_frameIndex].buffer;
            bufferInfo.offset                  = static_cast<VkDeviceSize>(s.offset);
            bufferInfo.range                   = static_cast<VkDeviceSize>(uboInfo.sizeBytes);

            write.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet          = descriptorSets[SET_INDEX_UBO];
            write.dstBinding      = uboInfo.binding;
            write.descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            write.descriptorCount = 1;
            write.pBufferInfo     = &bufferInfo;
        }
    }

    // Storage buffers -> set 1, STORAGE_BUFFER.
    for (const auto& [binding, bindingSet] : desc.programState->getStorageBufferBindingSets())
    {
        if (!bindingSet.buffer)
            continue;
        auto bufferImpl = static_cast<BufferImpl*>(bindingSet.buffer);
        bufferImpl->setLastFenceValue(_frameFenceValue);

        VkWriteDescriptorSet& write        = writes.emplace_back();
        VkDescriptorBufferInfo& bufferInfo = _descriptorBufferInfos.emplace_back();
        bufferInfo.buffer                  = bufferImpl->internalHandle();
        bufferInfo.offset                  = 0;
        bufferInfo.range                   = VK_WHOLE_SIZE;

        write.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet          = descriptorSets[SET_INDEX_RESOURCE];
        write.dstBinding      = static_cast<uint32_t>(binding);
        write.descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.descriptorCount = 1;
        write.pBufferInfo     = &bufferInfo;
    }

    // Textures -> set 1, SAMPLED_IMAGE / COMBINED_IMAGE_SAMPLER.
    const auto& activeSamplerInfos = computeSamplerInfos;
    const bool separateSamplers    = !activeSamplerInfos.empty();
    auto& imageInfos               = _descriptorImageInfosPerFrame;
    imageInfos.clear();
    imageInfos.reserve(descriptorState->imageDescriptorCount + descriptorState->samplerDescriptorCount +
                       descriptorState->combinedDescriptorCount);

    for (const auto& [bindingIndex, bindingSet] : desc.programState->getTextureBindingSets())
    {
        const auto& texs = bindingSet.texs;
        if (texs.empty())
            continue;

        const size_t offset = imageInfos.size();
        for (auto tex : texs)
        {
            auto textureImpl      = static_cast<TextureImpl*>(tex);
            auto& imageInfo       = imageInfos.emplace_back();
            imageInfo.sampler     = separateSamplers ? VK_NULL_HANDLE : textureImpl->getSampler();
            imageInfo.imageView   = textureImpl->internalHandle().view;
            imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            textureImpl->setLastFenceValue(_frameFenceValue);
        }

        VkWriteDescriptorSet& write = writes.emplace_back();
        write.sType                 = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet                = descriptorSets[SET_INDEX_RESOURCE];
        write.dstBinding            = bindingIndex;
        write.descriptorType =
            separateSamplers ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.descriptorCount = static_cast<uint32_t>(texs.size());
        write.pImageInfo      = imageInfos.data() + offset;
    }

    // Samplers.
    if (separateSamplers)
    {
        for (const auto& samplerInfo : activeSamplerInfos)
        {
            if (!samplerInfo.samplerId)
                continue;

            auto samplerId = samplerInfo.samplerId;
            if (samplerInfo.presetIndex < 0)
            {
                if (auto overrideId = _programState->getSamplerOverride(samplerInfo.binding))
                    samplerId = overrideId;
            }

            auto samplerHandle = SamplerRegistry::getInstance()->getSampler(samplerId);
            if (!samplerHandle)
                continue;
            auto sampler = static_cast<VkSampler>(samplerHandle);

            const size_t offset = imageInfos.size();
            for (uint16_t i = 0; i < samplerInfo.count; ++i)
            {
                auto& imageInfo   = imageInfos.emplace_back();
                imageInfo.sampler = sampler;
            }

            auto dstSet = samplerInfo.presetIndex >= 0 ? descriptorSets[SET_INDEX_RESOURCE]
                                                       : descriptorSets[SET_INDEX_CUSTOM_SAMPLER];
            if (!dstSet)
                continue;

            VkWriteDescriptorSet& write = writes.emplace_back();
            write.sType                 = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet                = dstSet;
            write.dstBinding            = samplerInfo.binding;
            write.descriptorType        = VK_DESCRIPTOR_TYPE_SAMPLER;
            write.descriptorCount       = static_cast<uint32_t>(samplerInfo.count);
            write.pImageInfo            = imageInfos.data() + offset;
        }
    }

    if (!writes.empty())
        vkUpdateDescriptorSets(_device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);

    vkCmdBindPipeline(_currentCmdBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, computePipeline->getPipeline());
    // Compute uses the same command buffer: invalidate the graphics pipeline
    // cache so a later draw re-binds its graphics pipeline.
    _boundPipeline   = VK_NULL_HANDLE;
    auto layoutState = computePipeline->getLayoutState();
    vkCmdBindDescriptorSets(_currentCmdBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, layoutState->layout, 0,
                            layoutState->descriptorSetLayoutCount, descriptorSets.data(), 0, nullptr);

    vkCmdDispatch(_currentCmdBuffer, desc.groupCountX, desc.groupCountY, desc.groupCountZ);

    // Make compute writes visible to subsequent compute/vertex/fragment reads.
    tlx::pod_vector<VkBufferMemoryBarrier> barriers;
    for (const auto& [binding, bindingSet] : desc.programState->getStorageBufferBindingSets())
    {
        if (!bindingSet.buffer || bindingSet.access != BufferAccess::READ_WRITE)
            continue;
        auto bufferImpl                = static_cast<BufferImpl*>(bindingSet.buffer);
        VkBufferMemoryBarrier& barrier = barriers.emplace_back();
        barrier.sType                  = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
        barrier.srcAccessMask          = VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask          = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        barrier.srcQueueFamilyIndex    = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex    = VK_QUEUE_FAMILY_IGNORED;
        barrier.buffer                 = bufferImpl->internalHandle();
        barrier.offset                 = 0;
        barrier.size                   = VK_WHOLE_SIZE;
    }
    if (!barriers.empty())
    {
        vkCmdPipelineBarrier(_currentCmdBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
                                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, static_cast<uint32_t>(barriers.size()), barriers.data(), 0, nullptr);
    }

    _programState = nullptr;
    return true;
}

void GraphicsContextImpl::drawArraysInstanced(size_t start, size_t count, int instanceCount, bool wireframe)
{
    prepareDrawing(wireframe);
    vkCmdDraw(_currentCmdBuffer, static_cast<uint32_t>(count), static_cast<uint32_t>(instanceCount),
              static_cast<uint32_t>(start), 0);
}

void GraphicsContextImpl::drawElements(IndexFormat indexType, size_t count, size_t offset, bool wireframe)
{
    prepareDrawing(wireframe);

    AXASSERT(_indexBuffer, "Index buffer must be set for drawElements");
    _indexBuffer->setLastFenceValue(_frameFenceValue);
    VkIndexType vkIndexType = toVkIndexType(indexType);
    vkCmdBindIndexBuffer(_currentCmdBuffer, _indexBuffer->internalHandle(), 0, vkIndexType);
    vkCmdDrawIndexed(_currentCmdBuffer, static_cast<uint32_t>(count), 1,
                     static_cast<uint32_t>(offset / (indexType == IndexFormat::U_SHORT ? 2u : 4u)), 0, 0);
}

void GraphicsContextImpl::drawElementsInstanced(IndexFormat indexType,
                                                size_t count,
                                                size_t offset,
                                                int instanceCount,
                                                bool wireframe)
{
    prepareDrawing(wireframe);

    AXASSERT(_indexBuffer, "Index buffer must be set for drawElementsInstanced");
    _indexBuffer->setLastFenceValue(_frameFenceValue);
    VkIndexType vkIndexType = toVkIndexType(indexType);
    vkCmdBindIndexBuffer(_currentCmdBuffer, _indexBuffer->internalHandle(), 0, vkIndexType);
    vkCmdDrawIndexed(_currentCmdBuffer, static_cast<uint32_t>(count), static_cast<uint32_t>(instanceCount),
                     static_cast<uint32_t>(offset / (indexType == IndexFormat::U_SHORT ? 2u : 4u)), 0, 0);
}

void GraphicsContextImpl::readPixels(RenderTarget* rt, std::function<void(const PixelBufferDesc&)> callback)
{
    if (!rt)
    {
        callback({});
        return;
    }
    rt->retain();

    _postFrameOps.emplace_back([this, rt, callback = std::move(callback)]() mutable {
        doReadPixels(rt, callback);
        rt->release();
    });
}

void GraphicsContextImpl::doReadPixels(RenderTarget* rt, std::function<void(const PixelBufferDesc&)>& callback)
{
    PixelBufferDesc pbd{};
    auto* rtImpl = static_cast<RenderTargetImpl*>(rt);

    const bool isDefaultRT = rtImpl->isDefaultRenderTarget();
    const auto imageIndex  = isDefaultRT ? _imageIndex : 0;
    auto colorAttachment   = rtImpl->getColorAttachment(imageIndex);
    if (!colorAttachment)
    {
        callback(pbd);
        return;
    }

    const auto& colorDesc = colorAttachment->getDesc();
    const uint32_t width  = colorDesc.width;
    const uint32_t height = colorDesc.height;
    if (width == 0 || height == 0)
    {
        callback(pbd);
        return;
    }

    if (colorDesc.pixelFormat != PixelFormat::RGBA8 && colorDesc.pixelFormat != PixelFormat::BGRA8)
    {
        AXLOGE("Unsupported pixel format {} for readPixels", static_cast<int>(colorDesc.pixelFormat));
        callback(pbd);
        return;
    }

    const VkImage srcImage = colorAttachment->internalHandle().image;
    if (srcImage == VK_NULL_HANDLE || !(colorAttachment->getUsageFlags() & VK_IMAGE_USAGE_TRANSFER_SRC_BIT))
    {
        AXLOGE("Color attachment is not readable (missing image or VK_IMAGE_USAGE_TRANSFER_SRC_BIT)");
        callback(pbd);
        return;
    }

    // Read the true current layout from tracker.
    VkImageLayout currentLayout = colorAttachment->getCurrentLayout();
    if (isDefaultRT && currentLayout == VK_IMAGE_LAYOUT_UNDEFINED)
    {
        callback(pbd);
        return;
    }

    // Basic stride for 32-bit RGBA8/BGRA8
    constexpr uint32_t pixelStride = 4;
    const VkDeviceSize bufferSize  = static_cast<VkDeviceSize>(width) * static_cast<VkDeviceSize>(height) * pixelStride;

    // Create host-visible (preferring cached) persistently mapped staging buffer using VMA
    VkBuffer stagingBuf        = VK_NULL_HANDLE;
    VmaAllocation stagingAlloc = VK_NULL_HANDLE;
    VmaAllocationInfo allocResult{};
    VmaAllocationCreateInfo allocInfo{};
    allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    allocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

    VkBufferCreateInfo bufInfo{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bufInfo.size        = bufferSize;
    bufInfo.usage       = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bufInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    auto allocator = _driver->getVmaAllocator();
    auto res       = vmaCreateBuffer(allocator, &bufInfo, &allocInfo, &stagingBuf, &stagingAlloc, &allocResult);
    VK_REQUIRE(res, "vmaCreateBuffer failed");

    auto submission = _driver->startIsolateSubmission();

    // Transition to TRANSFER_SRC_OPTIMAL using TextureImpl
    colorAttachment->transitionLayout(submission, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

    // Copy image -> buffer
    VkBufferImageCopy copyRegion{};
    copyRegion.bufferOffset                    = 0;
    copyRegion.bufferRowLength                 = 0;  // tightly packed
    copyRegion.bufferImageHeight               = 0;
    copyRegion.imageSubresource.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
    copyRegion.imageSubresource.mipLevel       = 0;
    copyRegion.imageSubresource.baseArrayLayer = 0;
    copyRegion.imageSubresource.layerCount     = 1;
    copyRegion.imageOffset                     = {0, 0, 0};
    copyRegion.imageExtent                     = {width, height, 1};

    vkCmdCopyImageToBuffer(submission, srcImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, stagingBuf, 1, &copyRegion);

    // Restore to original layout using TextureImpl
    colorAttachment->transitionLayout(submission, currentLayout);

    // Submit and wait
    _driver->finishIsolateSubmission(submission);

    // Ensure GPU writes are visible to CPU if staging memory is non-coherent cached
    res = vmaInvalidateAllocation(allocator, stagingAlloc, 0, VK_WHOLE_SIZE);
    if (res != VK_SUCCESS || !allocResult.pMappedData)
    {
        AXLOGE("Failed to read staging buffer for readPixels, ret={}", static_cast<int>(res));
        vmaDestroyBuffer(allocator, stagingBuf, stagingAlloc);
        callback(pbd);
        return;
    }

    const auto byteSize = static_cast<size_t>(bufferSize);
    uint8_t* dst        = pbd._data.resize(byteSize);
    if (dst)
    {
        const auto* src = static_cast<const uint8_t*>(allocResult.pMappedData);
        if (colorDesc.pixelFormat == PixelFormat::BGRA8)
            RHIUtils::convertBGRA8ToRGBA8(src, byteSize, dst);
        else
            memcpy(dst, src, byteSize);

        pbd._width  = static_cast<int>(width);
        pbd._height = static_cast<int>(height);
    }

    // Cleanup
    vmaDestroyBuffer(allocator, stagingBuf, stagingAlloc);

    callback(pbd);
}

bool GraphicsContextImpl::copyTexture(Texture* src, Texture* dst)
{
    if (!validateTextureCopy(src, dst) || !_inFrame || _currentCmdBuffer == VK_NULL_HANDLE)
        return false;

    auto* srcImpl = static_cast<TextureImpl*>(src);
    auto* dstImpl = static_cast<TextureImpl*>(dst);

    if (!srcImpl->internalHandle().image)
        return false;

    if (!dstImpl->internalHandle().image)
        dstImpl->updateData(nullptr, dst->getWidth(), dst->getHeight(), 0, 0);

    if (!dstImpl->internalHandle().image || srcImpl->internalHandle().image == dstImpl->internalHandle().image ||
        !(srcImpl->getUsageFlags() & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) ||
        !(dstImpl->getUsageFlags() & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
        return false;

    const auto& srcDesc  = srcImpl->getDesc();
    const auto& dstDesc  = dstImpl->getDesc();
    const auto srcFormat = UtilsVK::toVkFormat(srcDesc.pixelFormat, srcDesc.colorSpace == ColorSpace::Srgb);
    const auto dstFormat = UtilsVK::toVkFormat(dstDesc.pixelFormat, dstDesc.colorSpace == ColorSpace::Srgb);
    if (srcFormat == VK_FORMAT_UNDEFINED || srcFormat != dstFormat)
        return false;

    const auto srcLayout    = srcImpl->getCurrentLayout();
    const auto oldDstLayout = dstImpl->getCurrentLayout();
    if (srcLayout == VK_IMAGE_LAYOUT_UNDEFINED)
        return false;

    const auto finalDstLayout = oldDstLayout != VK_IMAGE_LAYOUT_UNDEFINED
                                    ? oldDstLayout
                                    : (dstImpl->canUseShaderReadOnlyLayout() ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                                                                             : VK_IMAGE_LAYOUT_GENERAL);

    srcImpl->transitionLayout(_currentCmdBuffer, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    dstImpl->transitionLayout(_currentCmdBuffer, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    VkImageCopy region{};
    region.srcSubresource.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
    region.srcSubresource.mipLevel       = 0;
    region.srcSubresource.baseArrayLayer = 0;
    region.srcSubresource.layerCount     = 1;
    region.dstSubresource                = region.srcSubresource;
    region.extent = {static_cast<uint32_t>(src->getWidth()), static_cast<uint32_t>(src->getHeight()), 1};

    vkCmdCopyImage(_currentCmdBuffer, srcImpl->internalHandle().image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   dstImpl->internalHandle().image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    srcImpl->transitionLayout(_currentCmdBuffer, srcLayout);
    dstImpl->transitionLayout(_currentCmdBuffer, finalDstLayout);
    srcImpl->setLastFenceValue(_frameFenceValue);
    dstImpl->setLastFenceValue(_frameFenceValue);
    return true;
}

bool GraphicsContextImpl::copyTexture(RenderTarget* src, Texture* dst)
{
    if (!src || !dst)
        return false;

    const size_t colorIndex = src->isDefaultRenderTarget() ? _imageIndex : 0;
    if (colorIndex >= src->_color.size() || src->_color[colorIndex].level != 0 || !src->_color[colorIndex].texture)
        return false;

    auto* color = static_cast<TextureImpl*>(src->_color[colorIndex].texture);
    if (src->isDefaultRenderTarget() && color->getCurrentLayout() == VK_IMAGE_LAYOUT_UNDEFINED)
        return false;

    return copyTexture(color, dst);
}

}  // namespace ax::rhi::vk
