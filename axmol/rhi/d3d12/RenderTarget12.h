/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/
#pragma once

#include "axmol/rhi/RenderTarget.h"
#include "axmol/rhi/d3d12/GraphicsDevice12.h"
#include "axmol/rhi/d3d12/Texture12.h"
#include <d3d12.h>
#include <dxgi1_5.h>
#include <optional>

namespace ax::rhi::d3d12
{
static constexpr DXGI_FORMAT DEFAULT_SWAPCHAIN_FORMAT = DXGI_FORMAT_R8G8B8A8_UNORM;

struct RenderTargetFormatDesc
{
    UINT numRenderTargets{0};
    DXGI_FORMAT rtvFormats[D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    DXGI_FORMAT dsvFormat{DXGI_FORMAT_UNKNOWN};
    UINT sampleCount{1};
};

class GraphicsDeviceImpl;

/**
 * @brief A D3D12-based RenderTarget implementation
 */
class RenderTargetImpl : public RenderTarget
{
public:
    using Attachment = TextureImpl*;

    RenderTargetImpl(GraphicsDeviceImpl* driver, bool defaultRenderTarget);
    ~RenderTargetImpl();

    void cleanupResources() override;

    void setColorTexture(Texture* texture, int level = 0, int index = 0) override;

    // Begin a render pass using this target
    void beginRenderPass(ID3D12GraphicsCommandList* cmd,
                         const RenderPassDesc& desc,
                         uint32_t width,
                         uint32_t height,
                         uint32_t imageIndex);

    void endRenderPass(ID3D12GraphicsCommandList* cmd, uint32_t imageIndex);

    /**
     * Resolves the multisampled color buffer into the back buffer. Does nothing without multisampling.
     * @param cmd Specifies the command list to record into.
     * @param imageIndex Specifies the index of the back buffer.
     */
    void resolve(ID3D12GraphicsCommandList* cmd, uint32_t imageIndex);

    Attachment getColorAttachment(int index) const;
    Attachment getDepthStencilAttachment() const;

    bool rebuildSwapchainBuffers(IDXGISwapChain4* swapchain,
                                 uint32_t width,
                                 uint32_t height,
                                 std::optional<UINT> swapchainFlags = std::nullopt);

    void setLastFenceValue(uint64_t fenceValue) { _lastFenceValue = fenceValue; }
    uint64_t getLastFenceValue() const { return _lastFenceValue; }

    const RenderTargetFormatDesc& getFormatDesc() const { return _formatDesc; }

private:
    uint64_t _lastFenceValue{0};
    GraphicsDeviceImpl* _driver{nullptr};

    tlx::inlined_vector<d3d12::DescriptorHandle*, INITIAL_COLOR_CAPACITY> _rtvsDescriptors{};
    DescriptorHandle* _dsvDescriptor{};

    // Current attachment descriptors
    tlx::inlined_vector<D3D12_CPU_DESCRIPTOR_HANDLE, INITIAL_COLOR_CAPACITY> _rtvHandles{};
    D3D12_CPU_DESCRIPTOR_HANDLE _dsvHandle{};

    uint32_t _numRTVs{0};
    RenderTargetFormatDesc _formatDesc{};

    TextureImpl* _msaaColor{nullptr};
    UINT _sampleCount{1};
};

}  // namespace ax::rhi::d3d12
