/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/
#include "axmol/rhi/d3d11/RenderTarget11.h"
#include "axmol/rhi/d3d11/Texture11.h"
#include "axmol/rhi/d3d11/GraphicsDevice11.h"
#include "axmol/rhi/DXUtils.h"
#include "axmol/platform/Application.h"

namespace ax::rhi::d3d11
{
RenderTargetImpl::RenderTargetImpl(GraphicsDeviceImpl* driver, bool defaultRenderTarget)
    : _driver(driver), _device(driver->getDevice()), RenderTarget(defaultRenderTarget)
{}

RenderTargetImpl::~RenderTargetImpl() {}

void RenderTargetImpl::cleanupResources()
{
    for (auto& rtv : _rtvs)
        SafeRelease(rtv);
    _rtvs.clear();
    SafeRelease(_dsv);
    _backBuffer.Reset();

    RenderTarget::cleanupResources();
}

void RenderTargetImpl::setColorTexture(Texture* texture, int level, int index)
{
    RenderTarget::setColorTexture(texture, level, index);
    for (size_t i = _color.size(); i < _rtvs.size(); ++i)
        SafeRelease(_rtvs[i]);
    _rtvs.resize(_color.size());
}

void RenderTargetImpl::beginRenderPass(ID3D11DeviceContext* context)
{
    if (_dirtyFlags != TargetBufferFlags::NONE) [[unlikely]]
    {
        if (_defaultRenderTarget)
        {
            if (bitmask::any(_dirtyFlags, TargetBufferFlags::COLOR))
            {
                SafeRelease(_rtvs[0]);

                ID3D11Resource* resource = static_cast<TextureImpl*>(_color[0].texture)->internalHandle();
                _AXASSERT_HR(_device->CreateRenderTargetView(resource, nullptr, &_rtvs[0]));
            }

            if (bitmask::any(_dirtyFlags, TargetBufferFlags::DEPTH_AND_STENCIL))
            {
                SafeRelease(_dsv);

                if (_depthStencil)
                {
                    auto resource = static_cast<TextureImpl*>(_depthStencil.texture)->internalHandle();
                    _AXASSERT_HR(_device->CreateDepthStencilView(resource, nullptr, &_dsv));
                }
            }
        }
        else
        {
            if (bitmask::any(_dirtyFlags, TargetBufferFlags::COLOR_ALL))
            {  // color attachments
                const auto colorCount = _color.size();
                for (size_t i = 0; i < colorCount; ++i)
                {
                    if (bitmask::any(_dirtyFlags, getMRTColorFlag(i)))
                    {
                        auto textureInfo = _color[i];
                        SafeRelease(_rtvs[i]);
                        if (textureInfo.texture)
                        {
                            auto texture = static_cast<TextureImpl*>(textureInfo.texture);
                            auto fmtInfo = dxutils::toDxgiFormatInfo(texture->getPixelFormat());
                            auto handle  = texture->internalHandle();
                            D3D11_TEXTURE2D_DESC texDesc{};
                            static_cast<ID3D11Texture2D*>(handle.resource)->GetDesc(&texDesc);

                            D3D11_RENDER_TARGET_VIEW_DESC rtvDesc{};
                            // The texture created by openxr will be: DXGI_FORMAT_R8G8B8A8_TYPELESS
                            // so we need map to DXGI_FORMAT_R8G8B8A8_UNORM, otherwise, CreateRenderTargetView
                            // will failed with E_INVALARG
                            rtvDesc.Format = fmtInfo->format;

                            if (texDesc.SampleDesc.Count > 1)
                            {
                                rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DMS;
                            }
                            else
                            {
                                rtvDesc.ViewDimension      = D3D11_RTV_DIMENSION_TEXTURE2D;
                                rtvDesc.Texture2D.MipSlice = textureInfo.level;
                            }

                            auto hr = _device->CreateRenderTargetView(handle.resource, &rtvDesc, &_rtvs[i]);
                            _AXASSERT_HR(hr);
                        }
                    }
                }
            }

            if (bitmask::any(_dirtyFlags, TargetBufferFlags::DEPTH_AND_STENCIL))
            {
                SafeRelease(_dsv);
                if (_depthStencil)
                {
                    auto fmtInfo = dxutils::toDxgiFormatInfo(_depthStencil.texture->getPixelFormat());
                    D3D11_DEPTH_STENCIL_VIEW_DESC desc{};
                    desc.Format        = fmtInfo->fmtDsv;
                    desc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
                    auto textureImpl   = static_cast<TextureImpl*>(_depthStencil.texture);
                    // textureImpl->updateData()
                    auto hr = _device->CreateDepthStencilView(
                        static_cast<TextureImpl*>(_depthStencil.texture)->internalHandle(), &desc, &_dsv);
                    _AXASSERT_HR(hr);
                }
            }
        }

        _dirtyFlags = TargetBufferFlags::NONE;
    }

    context->OMSetRenderTargets(static_cast<UINT>(_rtvs.size()), _rtvs.data(), _dsv);
}

bool RenderTargetImpl::rebuildSwapchainBuffers(IDXGISwapChain* swapchain,
                                               uint32_t width,
                                               uint32_t height,
                                               std::optional<UINT> swapchainFlags)
{
    cleanupResources();

    if (swapchainFlags)
    {
        HRESULT hr = swapchain->ResizeBuffers(0, width, height, DEFAULT_SWAPCHAIN_FORMAT, swapchainFlags.value());
        if (FAILED(hr))
        {
            AXLOGE("D3D11: swapchain ResizeBuffers failed: {}", hr);
            return false;
        }
    }

    _color.resize(1);
    _rtvs.resize(1);

    /// rebuild color attachment: texture
    ComPtr<ID3D11Texture2D> backBuffer;
    _AXASSERT_HR(swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)backBuffer.GetAddressOf()));

    DXGI_SAMPLE_DESC sampleDesc{1, 0};
    for (UINT count = static_cast<UINT>((std::max)(Application::getContextAttrs().multisamplingCount, 1)); count > 1;
         --count)
    {
        UINT colorLevels = 0;
        UINT depthLevels = 0;
        _device->CheckMultisampleQualityLevels(DEFAULT_SWAPCHAIN_FORMAT, count, &colorLevels);
        _device->CheckMultisampleQualityLevels(DXGI_FORMAT_D24_UNORM_S8_UINT, count, &depthLevels);
        if (colorLevels > 0 && depthLevels > 0)
        {
            sampleDesc.Count = count;
            break;
        }
    }

    if (sampleDesc.Count > 1)
    {
        D3D11_TEXTURE2D_DESC colorDesc{};
        backBuffer->GetDesc(&colorDesc);
        colorDesc.SampleDesc = sampleDesc;
        colorDesc.BindFlags  = D3D11_BIND_RENDER_TARGET;
        colorDesc.MiscFlags  = 0;
        ComPtr<ID3D11Texture2D> colorTexture;
        _AXASSERT_HR(_device->CreateTexture2D(&colorDesc, nullptr, colorTexture.GetAddressOf()));
        _color[0].texture = new TextureImpl(_device, colorTexture.Get());
        _backBuffer       = backBuffer;
    }
    else
    {
        _color[0].texture = new TextureImpl(_device, backBuffer.Get());
    }

    UINT fmtSupport = 0;
    _device->CheckFormatSupport(DXGI_FORMAT_D24_UNORM_S8_UINT, &fmtSupport);
    assert(fmtSupport & D3D11_FORMAT_SUPPORT_DEPTH_STENCIL);

    /// rebuild depth-stencil attachment: texture
    D3D11_TEXTURE2D_DESC depthDesc = {};
    depthDesc.Width                = width;
    depthDesc.Height               = height;
    depthDesc.MipLevels            = 1;
    depthDesc.ArraySize            = 1;
    depthDesc.Format               = DXGI_FORMAT_D24_UNORM_S8_UINT;  // 24-bit depth, 8-bit stencil
    depthDesc.Usage                = D3D11_USAGE_DEFAULT;
    depthDesc.BindFlags            = D3D11_BIND_DEPTH_STENCIL;
    depthDesc.SampleDesc           = sampleDesc;

    ComPtr<ID3D11Texture2D> depthStencilTexture;
    _AXASSERT_HR(_device->CreateTexture2D(&depthDesc, nullptr, depthStencilTexture.GetAddressOf()));
    _depthStencil.texture = new TextureImpl(_device, depthStencilTexture.Get());

    _dirtyFlags = TargetBufferFlags::ALL;

    return true;
}

void RenderTargetImpl::resolve(ID3D11DeviceContext* context)
{
    if (_backBuffer)
        context->ResolveSubresource(_backBuffer.Get(), 0, getColorAttachment(0).texure, 0, DEFAULT_SWAPCHAIN_FORMAT);
}

ID3D11Texture2D* RenderTargetImpl::getReadableColor() const
{
    return _backBuffer ? _backBuffer.Get() : getColorAttachment(0).texure;
}

RenderTargetImpl::Attachment RenderTargetImpl::getColorAttachment(int index) const
{
    auto textureImpl = static_cast<TextureImpl*>(_defaultRenderTarget ? _color[0].texture : _color[index].texture);
    return textureImpl
               ? RenderTargetImpl::Attachment{static_cast<ID3D11Texture2D*>(textureImpl->internalHandle().resource),
                                              textureImpl->getDesc()}
               : RenderTargetImpl::Attachment{};
}

RenderTargetImpl::Attachment RenderTargetImpl::getDepthStencilAttachment() const
{
    auto textureImpl = static_cast<TextureImpl*>(_depthStencil.texture);

    return textureImpl
               ? RenderTargetImpl::Attachment{static_cast<ID3D11Texture2D*>(textureImpl->internalHandle().resource),
                                              textureImpl->getDesc()}
               : RenderTargetImpl::Attachment{};
}

}  // namespace ax::rhi::d3d11
