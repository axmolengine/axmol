/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/
#pragma once

#include "axmol/rhi/GraphicsContext.h"
#include "axmol/rhi/d3d11/GraphicsDevice11.h"
#include "axmol/rhi/DXUtils.h"

namespace ax::rhi::d3d11
{
/**
 * @addtogroup _d3d11
 * @{
 */

class BufferImpl;
class DepthStencilStateImpl;
class GraphicsPipelineImpl;
class RenderTargetImpl;

enum class RenderStateFlag : uint32_t
{
    None        = 0,
    RasterDesc  = 1,
    Viewport    = 1 << 1,
    ScissorRect = 1 << 2,
};
AX_ENABLE_BITMASK_OPS(RenderStateFlag);

struct alignas(4) RasterStateDesc
{
    CullMode cullMode{CullMode::BACK};
    Winding winding{Winding::CLOCK_WISE};
    bool scissorEnable{false};
    bool wireframe{false};
};
static_assert(sizeof(RasterStateDesc) == sizeof(uint32_t), "RasterStateDesc size must be 4 bytes");

/**
 * @brief A D3D11-based GraphicsContext implementation
 *
 */
class GraphicsContextImpl : public GraphicsContext
{
public:
    /* The max vertex attribs, it's not how many device supports which may be lower. */
    static constexpr uint32_t MAX_VERTEX_ATTRIBS = 16;

    static constexpr uint32_t VI_BINDING_INDEX            = 0;
    static constexpr uint32_t VI_INSTANCING_BINDING_INDEX = 1;

    // match axmol shaders
    static constexpr uint32_t VS_UBO_BINDING_INDEX = 0;
    static constexpr uint32_t FS_UBO_BINDING_INDEX = 1;

    /// @name Constructor, Destructor and Initializers
    /**
     * @param driver The device for which d3d11GraphicsDeviceImpl object was created.
     * @param surface hwnd or IUnkown*(SwapChainPanel)
     */
    GraphicsContextImpl(GraphicsDeviceImpl* driver, SurfaceHandle surface);
    ~GraphicsContextImpl() override;

    RenderTarget* getScreenRenderTarget() const override { return (RenderTarget*)_screenRT; }

    bool updateSurface(SurfaceHandle surface, uint32_t width, uint32_t height) override;

    void setDepthStencilState(DepthStencilState* depthStencilState) override;

    void setGraphicsPipeline(GraphicsPipeline* graphicsPipeline) override;

    bool beginFrame() override;

    void beginRenderPass(RenderTarget* renderTarget, const RenderPassDesc& descriptor) override;

    void updateDepthStencilState(const DepthStencilDesc& descriptor) override;

    void updatePipelineState(const RenderTarget* rt,
                             const PipelineDesc& descriptor,
                             PrimitiveType primitiveType) override;

    void setViewport(int x, int y, unsigned int w, unsigned int h) override;

    void setCullMode(CullMode mode) override;

    void setWinding(Winding winding) override;

    void setVertexBuffer(Buffer* buffer) override;

    void setIndexBuffer(Buffer* buffer) override;

    void setInstanceBuffer(Buffer* buffer) override;

    void drawArrays(size_t start, size_t count, bool wireframe) override;
    void drawArraysInstanced(size_t start, size_t count, int instanceCount, bool wireframe = false) override;

    void drawElements(IndexFormat indexType, size_t count, size_t offset, bool wireframe) override;

    void drawElementsInstanced(IndexFormat indexType,
                               size_t count,
                               size_t offset,
                               int instanceCount,
                               bool wireframe = false) override;

    void endRenderPass() override;

    void endFrame() override;
    void submitCurrentFrameCommands(bool waitForCompletion) override;

    void setScissorRect(bool enabled, float x, float y, float width, float height) override;

    void readPixels(RenderTarget* rt, std::function<void(const PixelBufferDesc&)> callback) override;

    bool copyTexture(RenderTarget* src, Texture* dst) override;
    bool copyTexture(Texture* src, Texture* dst) override;

    bool dispatch(const ComputeDispatchDesc& desc) override;

protected:
    void readPixels(RenderTarget* rt, UINT x, UINT y, UINT width, UINT height, PixelBufferDesc& pbd);

    void applyRenderStates();

    void prepareDrawing(bool wireframe);

    GraphicsDeviceImpl* _driver{nullptr};
    ID3D11DeviceContext* _d3d11Context{nullptr};

    RenderTargetImpl* _screenRT{nullptr};
    IDXGISwapChain* _swapChain{nullptr};
    ID3D11Texture2D* _depthStencilTexture{nullptr};
    RasterStateDesc _rasterDesc{};
    D3D11_RECT _scissorRect{};
    D3D11_VIEWPORT _viewport{.MinDepth = 0.0f, .MaxDepth = 1.0f};
    BufferImpl* _vertexBuffer{nullptr};
    BufferImpl* _indexBuffer{nullptr};
    BufferImpl* _instanceBuffer{nullptr};
    DepthStencilStateImpl* _depthStencilState{nullptr};
    GraphicsPipelineImpl* _graphicsPipeline{nullptr};
    UINT _renderTargetWidth{0};
    UINT _renderTargetHeight{0};
    UINT _screenWidth{0};
    UINT _screenHeight{0};
    RenderPassDesc _renderPassDesc{};

    tlx::pod_vector<ID3D11ShaderResourceView*> _nullSRVs;
    UINT _textureBounds{0};
    UINT _storageSrvMaxSlot{0};

    UINT _swapChainFlags{0};
    UINT _syncInterval{0};
    UINT _presentFlags{0};
    BOOL _allowTearing{FALSE};
    HRESULT _lastPresentError{S_OK};

    tlx::hash_map<uint32_t, ComPtr<ID3D11RasterizerState>> _rasterStateCache;

    // Initialize with RenderStateFlag::RasterDesc to ensure a rasterizer state is created and bound at
    // least once before the first draw.
    RenderStateFlag _dirtyStateFlags{RenderStateFlag::RasterDesc};

    RenderScaleMode _renderScaleMode{};
};

/** @} */

}  // namespace ax::rhi::d3d11
