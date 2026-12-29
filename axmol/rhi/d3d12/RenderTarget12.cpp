/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/
#include "axmol/rhi/d3d12/RenderTarget12.h"
#include "axmol/rhi/d3d12/GraphicsContext12.h"
#include "axmol/base/Logging.h"
#include "axmol/platform/Application.h"
#include <algorithm>

namespace ax::rhi::d3d12
{

RenderTargetImpl::RenderTargetImpl(GraphicsDeviceImpl* driver, bool defaultRenderTarget)
    : RenderTarget(defaultRenderTarget), _driver(driver)
{
    if (_defaultRenderTarget)
        _dirtyFlags = TargetBufferFlags::ALL;
}

static UINT chooseSampleCount(ID3D12Device* device)
{
    for (UINT count = static_cast<UINT>((std::max)(Application::getContextAttrs().multisamplingCount, 1)); count > 1;
         --count)
    {
        const auto isSupported = [device, count](DXGI_FORMAT format) {
            D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS levels{};
            levels.Format      = format;
            levels.SampleCount = count;
            return SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS, &levels,
                                                         sizeof(levels))) &&
                   levels.NumQualityLevels > 0;
        };
        if (isSupported(DEFAULT_SWAPCHAIN_FORMAT) && isSupported(DXGI_FORMAT_D24_UNORM_S8_UINT))
            return count;
    }
    return 1;
}

static TextureImpl* createMultisampledTexture(GraphicsDeviceImpl* driver,
                                              DXGI_FORMAT format,
                                              D3D12_RESOURCE_FLAGS flags,
                                              uint32_t width,
                                              uint32_t height,
                                              UINT sampleCount)
{
    D3D12_HEAP_PROPERTIES heapProps{};
    heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

    D3D12_RESOURCE_DESC desc{};
    desc.Dimension        = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width            = width;
    desc.Height           = height;
    desc.DepthOrArraySize = 1;
    desc.MipLevels        = 1;
    desc.Format           = format;
    desc.SampleDesc.Count = sampleCount;
    desc.Flags            = flags;

    D3D12_CLEAR_VALUE clearValue{};
    clearValue.Format             = format;
    clearValue.DepthStencil.Depth = 1.0f;

    Microsoft::WRL::ComPtr<ID3D12Resource> resource;
    const HRESULT hr = driver->getDevice()->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &desc,
                                                                    D3D12_RESOURCE_STATE_COMMON, &clearValue,
                                                                    IID_PPV_ARGS(&resource));
    if (FAILED(hr))
    {
        AXLOGE("D3D12: failed to create a multisampled texture, hr=0x{:08X}", static_cast<uint32_t>(hr));
        return nullptr;
    }
    return new TextureImpl(driver, resource);
}

RenderTargetImpl::~RenderTargetImpl()
{
    AX_SAFE_RELEASE_NULL(_msaaColor);
}

void RenderTargetImpl::cleanupResources()
{
    _driver->waitForGPU();
    // RTVs
    for (auto i = 0; i < _rtvsDescriptors.size(); ++i)
    {
        if (_rtvsDescriptors[i])  // rtv already reset in render pass
            _driver->queueDisposal(_rtvsDescriptors[i], DisposableResource::Type::RenderTargetView, _lastFenceValue);
    }
    _rtvsDescriptors.clear();

    // DSV
    if (_dsvDescriptor)
    {
        _driver->queueDisposal(_dsvDescriptor, DisposableResource::Type::DepthStencilView, _lastFenceValue);
        _dsvDescriptor = nullptr;
        _dsvHandle.ptr = 0;
    }

    _numRTVs    = 0;
    _formatDesc = {};

    AX_SAFE_RELEASE_NULL(_msaaColor);
    _sampleCount = 1;

    RenderTarget::cleanupResources();
}

void RenderTargetImpl::setColorTexture(Texture* texture, int level, int index)
{
    RenderTarget::setColorTexture(texture, level, index);
    for (size_t i = _color.size(); i < _rtvsDescriptors.size(); ++i)
    {
        if (_rtvsDescriptors[i])
            _driver->queueDisposal(_rtvsDescriptors[i], DisposableResource::Type::RenderTargetView, _lastFenceValue);
    }
    _rtvsDescriptors.resize(_color.size());
    _rtvHandles.resize(_color.size());
}

void RenderTargetImpl::beginRenderPass(ID3D12GraphicsCommandList* cmd,
                                       const RenderPassDesc& renderPassDesc,
                                       uint32_t width,
                                       uint32_t height,
                                       uint32_t imageIndex)
{
    const auto colorCount = _color.size();

    if (_dirtyFlags != TargetBufferFlags::NONE)
    {
        auto device = _driver->getDevice();

        // --- Handle user-defined render targets (MRT) ---
        for (size_t i = 0; i < colorCount; ++i)
        {
            if (!bitmask::any(_dirtyFlags, getMRTColorFlag(i)))
                continue;

            if (_rtvsDescriptors[i])
                _driver->queueDisposal(_rtvsDescriptors[i], DisposableResource::Type::RenderTargetView,
                                       _lastFenceValue);

            if (_color[i].texture)
            {
                auto texImpl        = _msaaColor ? _msaaColor : static_cast<TextureImpl*>(_color[i].texture);
                _rtvsDescriptors[i] = _driver->allocateDescriptor(DisposableResource::Type::RenderTargetView);
                auto fmtInfo        = dxutils::toDxgiFormatInfo(texImpl->getPixelFormat());
                D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
                rtvDesc.Format        = fmtInfo->format;
                rtvDesc.ViewDimension = _msaaColor ? D3D12_RTV_DIMENSION_TEXTURE2DMS : D3D12_RTV_DIMENSION_TEXTURE2D;
                device->CreateRenderTargetView(texImpl->internalHandle().resource.Get(), &rtvDesc,
                                               _rtvsDescriptors[i]->cpu);

                _rtvHandles[i] = _rtvsDescriptors[i]->cpu;
            }
            else
            {
                _rtvsDescriptors[i] = nullptr;
                _rtvHandles[i].ptr  = 0;
            }
        }

        if (bitmask::any(_dirtyFlags, TargetBufferFlags::DEPTH_AND_STENCIL))
        {
            if (_dsvDescriptor)
                _driver->queueDisposal(_dsvDescriptor, DisposableResource::Type::DepthStencilView, _lastFenceValue);

            if (_depthStencil.texture)
            {
                auto texImpl   = static_cast<TextureImpl*>(_depthStencil.texture);
                _dsvDescriptor = _driver->allocateDescriptor(DisposableResource::Type::DepthStencilView);

                D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
                dsvDesc.Format        = DXGI_FORMAT_D24_UNORM_S8_UINT;
                dsvDesc.ViewDimension = _msaaColor ? D3D12_DSV_DIMENSION_TEXTURE2DMS : D3D12_DSV_DIMENSION_TEXTURE2D;
                device->CreateDepthStencilView(texImpl->internalHandle().resource.Get(), &dsvDesc, _dsvDescriptor->cpu);

                _dsvHandle = _dsvDescriptor->cpu;
            }
            else
            {
                _dsvDescriptor = nullptr;
                _dsvHandle.ptr = 0;
            }
        }

        _formatDesc = {};
        if (_defaultRenderTarget)
        {
            _numRTVs                     = 1;
            _formatDesc.numRenderTargets = 1;
            auto fmtInfo                 = (!_color.empty() && _color[0])
                                               ? dxutils::toDxgiFormatInfo(_color[0].texture->getPixelFormat())
                                               : nullptr;
            _formatDesc.rtvFormats[0] =
                (fmtInfo && fmtInfo->format != DXGI_FORMAT_UNKNOWN) ? fmtInfo->format : DEFAULT_SWAPCHAIN_FORMAT;
        }
        else
        {
            // Count active color attachments
            _numRTVs = 0;
            const size_t maxColors =
                (std::min)(colorCount, static_cast<size_t>(D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT));
            for (size_t i = 0; i < maxColors; ++i)
            {
                if (!_color[i])
                    break;
                auto fmtInfo              = dxutils::toDxgiFormatInfo(_color[i].texture->getPixelFormat());
                _formatDesc.rtvFormats[i] = fmtInfo ? fmtInfo->format : DXGI_FORMAT_UNKNOWN;
                ++_numRTVs;
            }
            _formatDesc.numRenderTargets = _numRTVs;
        }
        _formatDesc.dsvFormat   = _depthStencil ? DXGI_FORMAT_D24_UNORM_S8_UINT : DXGI_FORMAT_UNKNOWN;
        _formatDesc.sampleCount = _sampleCount;

        // Reset dirty flags after binding
        _dirtyFlags = TargetBufferFlags::NONE;
    }

    D3D12_CPU_DESCRIPTOR_HANDLE* pRTVs{nullptr};
    D3D12_CPU_DESCRIPTOR_HANDLE* pDSV{nullptr};

    // Transition attachments to render target state if not default
    if (_defaultRenderTarget)
    {
        pRTVs = &_rtvHandles[imageIndex];

        auto texImpl = _msaaColor ? _msaaColor : static_cast<TextureImpl*>(_color[imageIndex].texture);
        texImpl->transitionState(cmd, D3D12_RESOURCE_STATE_RENDER_TARGET);

        // Clear color attachments if requested
        if (bitmask::any(renderPassDesc.flags.clear, getMRTColorFlag(imageIndex)))
        {
            FLOAT clearColor[4] = {renderPassDesc.clearColorValue[0], renderPassDesc.clearColorValue[1],
                                   renderPassDesc.clearColorValue[2], renderPassDesc.clearColorValue[3]};
            cmd->ClearRenderTargetView(_rtvHandles[imageIndex], clearColor, 0, nullptr);
        }

        if (_depthStencil)
        {
            pDSV = &_dsvHandle;

            if (bitmask::any(renderPassDesc.flags.clear, TargetBufferFlags::DEPTH_AND_STENCIL))
            {
                cmd->ClearDepthStencilView(_dsvHandle, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL,
                                           renderPassDesc.clearDepthValue,
                                           static_cast<UINT8>(renderPassDesc.clearStencilValue), 0, nullptr);
            }
        }
    }
    else
    {
        pRTVs = _rtvHandles.data();

        // Clear color attachments if requested
        for (auto i = 0; i < colorCount; ++i)
        {
            TextureImpl* texImpl = static_cast<TextureImpl*>(_color[i].texture);
            if (!texImpl)
                break;
            texImpl->transitionState(cmd, D3D12_RESOURCE_STATE_RENDER_TARGET);
            if (bitmask::any(renderPassDesc.flags.clear, getMRTColorFlag(i)))
            {
                FLOAT clearColor[4] = {renderPassDesc.clearColorValue[0], renderPassDesc.clearColorValue[1],
                                       renderPassDesc.clearColorValue[2], renderPassDesc.clearColorValue[3]};
                cmd->ClearRenderTargetView(_rtvHandles[i], clearColor, 0, nullptr);
            }
        }
        if (_depthStencil)
        {
            pDSV = &_dsvHandle;
            if (bitmask::any(renderPassDesc.flags.clear, TargetBufferFlags::DEPTH_AND_STENCIL))
            {
                cmd->ClearDepthStencilView(_dsvHandle, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL,
                                           renderPassDesc.clearDepthValue,
                                           static_cast<UINT8>(renderPassDesc.clearStencilValue), 0, nullptr);
            }
        }
    }

    cmd->OMSetRenderTargets(_numRTVs, pRTVs, FALSE, pDSV);
}

void RenderTargetImpl::endRenderPass(ID3D12GraphicsCommandList* cmd, uint32_t imageIndex)
{
    if (_msaaColor)
        return;

    if (_defaultRenderTarget)
    {
        auto texImpl = static_cast<TextureImpl*>(_color[imageIndex].texture);
        texImpl->transitionState(cmd, D3D12_RESOURCE_STATE_PRESENT);
    }
    else
    {
        for (auto& color : _color)
        {
            TextureImpl* texImpl = static_cast<TextureImpl*>(color.texture);
            if (!texImpl)
                break;

            texImpl->transitionState(cmd, texImpl->getRenderTargetFinalState());
        }
    }
}

void RenderTargetImpl::resolve(ID3D12GraphicsCommandList* cmd, uint32_t imageIndex)
{
    if (!_msaaColor)
        return;

    auto backBuffer = static_cast<TextureImpl*>(_color[imageIndex].texture);
    _msaaColor->transitionState(cmd, D3D12_RESOURCE_STATE_RESOLVE_SOURCE);
    backBuffer->transitionState(cmd, D3D12_RESOURCE_STATE_RESOLVE_DEST);
    cmd->ResolveSubresource(backBuffer->internalHandle().resource.Get(), 0, _msaaColor->internalHandle().resource.Get(),
                            0, DEFAULT_SWAPCHAIN_FORMAT);
    backBuffer->transitionState(cmd, D3D12_RESOURCE_STATE_PRESENT);
    _msaaColor->setLastFenceValue(_lastFenceValue);
}

bool RenderTargetImpl::rebuildSwapchainBuffers(IDXGISwapChain4* swapchain,
                                               uint32_t width,
                                               uint32_t height,
                                               std::optional<UINT> swapchainFlags)
{
    if (!_defaultRenderTarget)
    {
        AXLOGW("Attempted to rebuild swapchain attachments on a non-default render target.");
        return false;
    }

    static_assert(INITIAL_COLOR_CAPACITY >= GraphicsContextImpl::SWAPCHAIN_BUFFER_COUNT,
                  "RenderTargetImpl color attachment array too small for swapchain buffers");

    // Release references to the swapchain back buffer for we can ResizeBuffers
    cleanupResources();

    if (swapchainFlags)
    {
        _driver->destroyStaleResources();
        auto hr = swapchain->ResizeBuffers(GraphicsContextImpl::SWAPCHAIN_BUFFER_COUNT, width, height,
                                           DEFAULT_SWAPCHAIN_FORMAT, swapchainFlags.value());
        if (FAILED(hr))
        {
            AXLOGE("D3D12: swapchain ResizeBuffers failed: {}", hr);
            return false;
        }
    }

    // Create color attachments wrapping swapchain buffers
    const UINT colorAttachmentCount = GraphicsContextImpl::SWAPCHAIN_BUFFER_COUNT;
    _color.resize(colorAttachmentCount);
    _rtvsDescriptors.resize(colorAttachmentCount);
    _rtvHandles.resize(colorAttachmentCount);

    for (UINT i = 0; i < colorAttachmentCount; ++i)
    {
        Microsoft::WRL::ComPtr<ID3D12Resource> backBuffer;
        HRESULT hr = swapchain->GetBuffer(i, IID_PPV_ARGS(&backBuffer));
        AXASSERT(SUCCEEDED(hr), "SwapChain GetBuffer failed");

        _color[i].texture = new TextureImpl(_driver, backBuffer);
        _color[i].level   = 0;
    }

    // Create depth-stencil attachment
    // Create a D24S8 texture as default depth-stencil
    TextureDesc depthDesc{};
    depthDesc.textureType  = TextureType::TEXTURE_2D;
    depthDesc.width        = static_cast<uint16_t>(width);
    depthDesc.height       = static_cast<uint16_t>(height);
    depthDesc.arraySize    = 1;
    depthDesc.mipLevels    = 1;
    depthDesc.pixelFormat  = PixelFormat::D24S8;
    depthDesc.textureUsage = TextureUsage::RENDER_TARGET;

    TextureImpl* tex = nullptr;
    _sampleCount     = chooseSampleCount(_driver->getDevice());
    if (_sampleCount > 1)
    {
        _msaaColor = createMultisampledTexture(_driver, DEFAULT_SWAPCHAIN_FORMAT,
                                               D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, width, height, _sampleCount);
        tex        = createMultisampledTexture(_driver, DXGI_FORMAT_D24_UNORM_S8_UINT,
                                               D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, width, height, _sampleCount);
        if (tex)
            tex->setKnownState(D3D12_RESOURCE_STATE_DEPTH_WRITE);
        if (!_msaaColor || !tex)
        {
            AX_SAFE_RELEASE_NULL(_msaaColor);
            AX_SAFE_RELEASE_NULL(tex);
            _sampleCount = 1;
        }
    }
    if (!tex)
    {
        tex = new TextureImpl(_driver, depthDesc);
        tex->updateData(nullptr, width, height, 0);  // initialize resource
    }

    // Create DSV in DSV heap
    D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
    dsvDesc.Format        = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
    dsvDesc.Flags         = D3D12_DSV_FLAG_NONE;
    _depthStencil.texture = tex;
    _depthStencil.level   = 0;

    _dirtyFlags = TargetBufferFlags::ALL;

    return true;
}

RenderTargetImpl::Attachment RenderTargetImpl::getColorAttachment(int index) const
{
    return static_cast<TextureImpl*>(_color[index].texture);
}

RenderTargetImpl::Attachment RenderTargetImpl::getDepthStencilAttachment() const
{
    return static_cast<TextureImpl*>(_depthStencil.texture);
}

}  // namespace ax::rhi::d3d12
