/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/
#include "axmol/rhi/d3d12/GraphicsPipeline12.h"
#include "axmol/rhi/d3d12/VertexLayout12.h"
#include "axmol/rhi/d3d12/DepthStencilState12.h"
#include "axmol/rhi/d3d12/Program12.h"
#include "axmol/rhi/d3d12/GraphicsContext12.h"
#include "axmol/rhi/d3d12/GraphicsDevice12.h"
#include "axmol/rhi/d3d12/RenderTarget12.h"
#include "axmol/rhi/ProgramState.h"
#include "axmol/base/Logging.h"
#include "axmol/tlx/hash.hpp"

namespace ax::rhi::d3d12
{

static constexpr uint32_t kBuiltinSamplerCount = 22;

static constexpr D3D12_BLEND kBlendFactorMap[] = {
    D3D12_BLEND_ZERO,              // ZERO
    D3D12_BLEND_ONE,               // ONE
    D3D12_BLEND_SRC_COLOR,         // SRC_COLOR
    D3D12_BLEND_INV_SRC_COLOR,     // ONE_MINUS_SRC_COLOR
    D3D12_BLEND_SRC_ALPHA,         // SRC_ALPHA
    D3D12_BLEND_INV_SRC_ALPHA,     // ONE_MINUS_SRC_ALPHA
    D3D12_BLEND_DEST_COLOR,        // DST_COLOR
    D3D12_BLEND_INV_DEST_COLOR,    // ONE_MINUS_DST_COLOR
    D3D12_BLEND_DEST_ALPHA,        // DST_ALPHA
    D3D12_BLEND_INV_DEST_ALPHA,    // ONE_MINUS_DST_ALPHA
    D3D12_BLEND_BLEND_FACTOR,      // CONSTANT_ALPHA
    D3D12_BLEND_SRC_ALPHA_SAT,     // SRC_ALPHA_SATURATE
    D3D12_BLEND_INV_BLEND_FACTOR,  // ONE_MINUS_CONSTANT_ALPHA
    D3D12_BLEND_BLEND_FACTOR       // BLEND_COLOR
};

static const D3D12_BLEND_OP kBlendOpMap[] = {
    D3D12_BLEND_OP_ADD,          // ADD
    D3D12_BLEND_OP_SUBTRACT,     // SUBTRACT
    D3D12_BLEND_OP_REV_SUBTRACT  // REVERSE_SUBTRACT
};

static constexpr bool kBlendFactorColorValid[] = {true, true, true, true, true, true, true,
                                                  true, true, true, true, true, true, true};

static constexpr bool kBlendFactorAlphaValid[] = {true,  true, false, false, true,  true, false,
                                                  false, true, true,  true,  false, true, true};

// Map BlendOp to D3D12_BLEND_OP
static inline D3D12_BLEND_OP toD3DBlendOp(BlendOp op)
{
    auto idx = static_cast<size_t>(op);
    return kBlendOpMap[idx];
}

// For COLOR channels
static inline D3D12_BLEND toD3DBlendFactorColor(BlendFactor f)
{
    auto idx = static_cast<size_t>(f);
    return kBlendFactorColorValid[idx] ? kBlendFactorMap[idx] : D3D12_BLEND_ONE;
}

// For ALPHA channels
static inline D3D12_BLEND toD3DBlendFactorAlpha(BlendFactor f)
{
    auto idx = static_cast<size_t>(f);
    return kBlendFactorAlphaValid[idx] ? kBlendFactorMap[idx] : D3D12_BLEND_ONE;
}

static inline uintptr_t makePSOKey(const rhi::BlendDesc& blendDesc,
                                   const RenderTargetFormatDesc& rtFormats,
                                   const DepthStencilStateImpl* dsState,
                                   uint64_t programId,
                                   uint32_t vlHash,
                                   const D3D12_RASTERIZER_DESC& rs,
                                   PrimitiveGroup primitiveGroup)
{
    struct HashMe
    {
        rhi::BlendDesc blend;
        RenderTargetFormatDesc rtFormats;
        uintptr_t dsHash;
        uint64_t progId;
        uint32_t vlHash;
        uint32_t rasterComp;
    };

    HashMe hashMe;
    std::memset(&hashMe, 0, sizeof(hashMe));
    hashMe.blend      = blendDesc;
    hashMe.rtFormats  = rtFormats;
    hashMe.dsHash     = dsState->getHash();
    hashMe.progId     = programId;
    hashMe.vlHash     = vlHash;
    hashMe.rasterComp = ((uint32_t)primitiveGroup << 16) | (rs.CullMode << 8) |
                        (rs.FillMode == D3D12_FILL_MODE_WIREFRAME ? 2u : 0u) | (rs.FrontCounterClockwise ? 1u : 0u);

    return tlx::hash_bytes(&hashMe, sizeof(hashMe), 0);
}

GraphicsPipelineImpl::GraphicsPipelineImpl(GraphicsDeviceImpl* driver) : _driver(driver)
{
    initializePipelineDefaults();
}

GraphicsPipelineImpl::~GraphicsPipelineImpl()
{
    _driver->waitForGPU();

    _activePSO.Reset();
    _activeRootSignature = nullptr;

    _psoCache.clear();
    _rootSigCache.clear();
}

void GraphicsPipelineImpl::initializePipelineDefaults()
{
    // Blend
    _blendDesc                        = {};
    _blendDesc.AlphaToCoverageEnable  = FALSE;
    _blendDesc.IndependentBlendEnable = FALSE;
    auto& rt                          = _blendDesc.RenderTarget[0];
    rt.BlendEnable                    = FALSE;
    rt.RenderTargetWriteMask          = D3D12_COLOR_WRITE_ENABLE_ALL;

    // Rasterizer
    _rasterDesc                       = {};
    _rasterDesc.FillMode              = D3D12_FILL_MODE_SOLID;
    _rasterDesc.CullMode              = D3D12_CULL_MODE_BACK;
    _rasterDesc.FrontCounterClockwise = TRUE;
    _rasterDesc.DepthClipEnable       = TRUE;
}

void GraphicsPipelineImpl::update(const RenderTarget* rt, const PipelineDesc& desc)
{
    if (!desc.programState || !desc.vertexLayout)
    {
        AXASSERT(false, "GraphicsPipelineImpl::update: invalid inputs");
        _activePSO.Reset();
        return;
    }

    auto program = static_cast<ProgramImpl*>(desc.programState->getProgram());

    updateBlendState(desc.blendDesc);
    updateRootSignature(program);
    if (!_activeRootSignature || !_activeRootSignature->rootSig)
    {
        _activePSO.Reset();
        return;
    }
    updateGraphicsPipeline(rt, desc, program);
}

void GraphicsPipelineImpl::updateBlendState(const BlendDesc& blendDesc)
{
    auto& rt = _blendDesc.RenderTarget[0];

    rt.BlendEnable           = blendDesc.blendEnabled ? TRUE : FALSE;
    rt.RenderTargetWriteMask = static_cast<UINT>(blendDesc.writeMask);

    // Color blend factors
    rt.SrcBlend  = toD3DBlendFactorColor(blendDesc.sourceRGBBlendFactor);
    rt.DestBlend = toD3DBlendFactorColor(blendDesc.destinationRGBBlendFactor);
    rt.BlendOp   = toD3DBlendOp(blendDesc.rgbBlendOp);

    // Alpha blend factors
    rt.SrcBlendAlpha  = toD3DBlendFactorAlpha(blendDesc.sourceAlphaBlendFactor);
    rt.DestBlendAlpha = toD3DBlendFactorAlpha(blendDesc.destinationAlphaBlendFactor);
    rt.BlendOpAlpha   = toD3DBlendOp(blendDesc.alphaBlendOp);

    // LogicOp
    rt.LogicOpEnable = FALSE;
    rt.LogicOp       = D3D12_LOGIC_OP_NOOP;
}

void GraphicsPipelineImpl::updateRootSignature(ProgramImpl* program)
{
    auto progId = program->getProgramId();
    if (auto it = _rootSigCache.find(progId); it != _rootSigCache.end())
    {
        _activeRootSignature = &it->second;
        return;
    }

    RootSignatureEntry entry;

    tlx::pod_vector<D3D12_ROOT_PARAMETER> rootParams;
    rootParams.reserve(4);  // VS UBO, FS UBO, FS SRV table, FS Sampler table

    // Graphics CBVs occupy the first root parameters in active block order (see prepareDrawing).
    for (const auto& uboInfo : program->getActiveUniformBlockInfos())
    {
        D3D12_ROOT_PARAMETER& param     = rootParams.emplace_back();
        param.ParameterType             = D3D12_ROOT_PARAMETER_TYPE_CBV;
        param.Descriptor.ShaderRegister = uboInfo.binding;
        param.Descriptor.RegisterSpace  = SET_INDEX_UBO;  // map Vulkan set -> D3D12 space
        param.ShaderVisibility =
            uboInfo.stage == ShaderStage::VERTEX ? D3D12_SHADER_VISIBILITY_VERTEX : D3D12_SHADER_VISIBILITY_PIXEL;
    }

    UINT rootIndex = static_cast<UINT>(rootParams.size());

    // --- FS SRVs (textures) + storage buffers -> descriptor table, space = SET_INDEX_SRV ---
    tlx::pod_vector<D3D12_DESCRIPTOR_RANGE> srvRanges;
    tlx::pod_vector<D3D12_DESCRIPTOR_RANGE> customSamplerRanges;

    // --- Sampler descriptor table (global heap) ---
    D3D12_DESCRIPTOR_RANGE samplerRange{};
    uint32_t customSamplerCount = 0;

    // Storage buffers (read by the GPU render VS/PS) become SRVs in the table
    // first, matching the unified logical resource slot sequence.
    for (const auto& sb : program->getActiveStorageBufferInfos())
    {
        D3D12_DESCRIPTOR_RANGE& r           = srvRanges.emplace_back();
        r.RangeType                         = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        r.NumDescriptors                    = 1;
        r.BaseShaderRegister                = sb.binding;
        r.RegisterSpace                     = SET_INDEX_SRV;
        r.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
    }

    auto& fsSamplers = program->getActiveTextureInfos();
    if (!fsSamplers.empty())
    {
        samplerRange.RangeType                         = D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
        samplerRange.BaseShaderRegister                = 0;
        samplerRange.RegisterSpace                     = SET_INDEX_SAMPLER;
        samplerRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

        D3D12_ROOT_PARAMETER& samplerParam               = rootParams.emplace_back();
        samplerParam.ParameterType                       = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        samplerParam.DescriptorTable.NumDescriptorRanges = 1;
        samplerParam.DescriptorTable.pDescriptorRanges   = &samplerRange;
        samplerParam.ShaderVisibility                    = D3D12_SHADER_VISIBILITY_PIXEL;
        entry.samplerRootIndex                           = rootIndex++;

        for (auto& [_, smp] : fsSamplers)
        {
            // In Vulkan, sampler2D is a combined image sampler.
            // In D3D12 we only process texture, sampler is in global heap
            // --- SRV range (texture part) ---
            D3D12_DESCRIPTOR_RANGE& srvRange           = srvRanges.emplace_back();
            srvRange.RangeType                         = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
            srvRange.NumDescriptors                    = smp->count;     // number of textures
            srvRange.BaseShaderRegister                = smp->location;  // t#
            srvRange.RegisterSpace                     = SET_INDEX_SRV;  // match Vulkan set
            srvRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
        }

        samplerRange.NumDescriptors = kBuiltinSamplerCount;

        // --- Custom sampler descriptor table (space2, Program-local) ---
        customSamplerCount = 0;
        for (const auto& smp : program->getActiveSamplerInfos())
        {
            if (smp.presetIndex < 0)
                customSamplerCount += smp.count;
        }

        if (customSamplerCount > 0)
        {
            customSamplerRanges.reserve(program->getActiveSamplerInfos().size());
            for (const auto& sampler : program->getActiveSamplerInfos())
            {
                if (sampler.presetIndex >= 0)
                    continue;
                auto& range                             = customSamplerRanges.emplace_back();
                range.RangeType                         = D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
                range.NumDescriptors                    = sampler.count;
                range.BaseShaderRegister                = sampler.binding;
                range.RegisterSpace                     = SET_INDEX_CUSTOM_SAMPLER;
                range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
            }

            D3D12_ROOT_PARAMETER& customSamplerParam               = rootParams.emplace_back();
            customSamplerParam.ParameterType                       = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
            customSamplerParam.DescriptorTable.NumDescriptorRanges = static_cast<UINT>(customSamplerRanges.size());
            customSamplerParam.DescriptorTable.pDescriptorRanges   = customSamplerRanges.data();
            customSamplerParam.ShaderVisibility                    = D3D12_SHADER_VISIBILITY_PIXEL;
            entry.customSamplerRootIndex                           = rootIndex++;
        }
    }

    // Add SRV descriptor table root parameter (textures + storage buffers).
    if (!srvRanges.empty())
    {
        D3D12_ROOT_PARAMETER& srvParam               = rootParams.emplace_back();
        srvParam.ParameterType                       = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        srvParam.DescriptorTable.NumDescriptorRanges = static_cast<UINT>(srvRanges.size());
        srvParam.DescriptorTable.pDescriptorRanges   = srvRanges.data();
        srvParam.ShaderVisibility                    = D3D12_SHADER_VISIBILITY_ALL;
        entry.srvRootIndex                           = rootIndex++;
    }

    // --- finalize root signature ---
    D3D12_ROOT_SIGNATURE_DESC rsDesc{};
    rsDesc.NumParameters = static_cast<UINT>(rootParams.size());
    rsDesc.pParameters   = rootParams.data();
    rsDesc.Flags         = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    Microsoft::WRL::ComPtr<ID3DBlob> sigBlob;
    Microsoft::WRL::ComPtr<ID3DBlob> errBlob;
    HRESULT hr = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &errBlob);
    if (FAILED(hr) || !sigBlob)
    {
        std::string_view errText =
            errBlob ? std::string_view(static_cast<const char*>(errBlob->GetBufferPointer()), errBlob->GetBufferSize())
                    : "unknown error"sv;
        AXLOGE("D3D12: Failed to serialize root signature, hr=0x{:08X}: {}", static_cast<uint32_t>(hr), errText);
        AXASSERT(false, "Failed to serialize root signature");
        _activeRootSignature = nullptr;
        return;
    }

    Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSig;
    hr = _driver->getDevice()->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(),
                                                   IID_PPV_ARGS(&rootSig));
    if (FAILED(hr) || !rootSig)
    {
        AXLOGE("D3D12: Failed to create root signature, hr=0x{:08X}", static_cast<uint32_t>(hr));
        AXASSERT(false, "Failed to create root signature");
        _activeRootSignature = nullptr;
        return;
    }

    entry.rootSig = std::move(rootSig);

    entry.customSamplerBatches.initialize(_driver, customSamplerCount);

    _activeRootSignature = &_rootSigCache.emplace(progId, std::move(entry)).first->second;
}

const DescriptorHandle* GraphicsPipelineImpl::getCustomSamplerBatch(const ::ax::rhi::ProgramState* programState)
{
    return _activeRootSignature ? _activeRootSignature->customSamplerBatches.get(programState) : nullptr;
}

void GraphicsPipelineImpl::updateGraphicsPipeline(const RenderTarget* rt,
                                                  const PipelineDesc& desc,
                                                  ProgramImpl* program)
{
    static constexpr RenderTargetFormatDesc kDefaultRTFormats{
        1, {DEFAULT_SWAPCHAIN_FORMAT}, DXGI_FORMAT_D24_UNORM_S8_UINT};
    const auto progId     = program->getProgramId();
    const auto& rtFormats = rt ? static_cast<const RenderTargetImpl*>(rt)->getFormatDesc() : kDefaultRTFormats;
    auto key = makePSOKey(desc.blendDesc, rtFormats, _dsState, progId, desc.vertexLayout->getHash(), _rasterDesc,
                          _primitiveGroup);
    auto it  = _psoCache.find(key);
    if (it != _psoCache.end())
    {
        _activePSO = it->second;
        return;
    }

    static constexpr D3D12_PRIMITIVE_TOPOLOGY_TYPE kPrimitiveTopologyTypes[] = {D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT,
                                                                                D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE,
                                                                                D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE};
    auto vsBlob                                                              = program->getVSBlob();
    auto psBlob                                                              = program->getPSBlob();

    auto& vi = static_cast<VertexLayoutImpl*>(desc.vertexLayout)->getD3D12InputLayout();

    D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
    psoDesc.pRootSignature        = _activeRootSignature->rootSig.Get();
    psoDesc.VS                    = {vsBlob.data(), vsBlob.size()};
    psoDesc.PS                    = {psBlob.data(), psBlob.size()};
    psoDesc.BlendState            = _blendDesc;
    psoDesc.RasterizerState       = _rasterDesc;
    psoDesc.DepthStencilState     = _dsState->getD3D12DepthStencilDesc();
    psoDesc.InputLayout           = vi;
    psoDesc.PrimitiveTopologyType = kPrimitiveTopologyTypes[(uint32_t)_primitiveGroup];
    psoDesc.NumRenderTargets      = rtFormats.numRenderTargets;
    for (UINT i = 0; i < rtFormats.numRenderTargets; ++i)
        psoDesc.RTVFormats[i] = rtFormats.rtvFormats[i];
    psoDesc.DSVFormat = rtFormats.dsvFormat;
    if (psoDesc.DSVFormat == DXGI_FORMAT_UNKNOWN)
    {
        psoDesc.DepthStencilState.DepthEnable   = FALSE;
        psoDesc.DepthStencilState.StencilEnable = FALSE;
    }
    psoDesc.SampleDesc.Count = 1;
    psoDesc.SampleMask       = UINT_MAX;

    Microsoft::WRL::ComPtr<ID3D12PipelineState> pso;
    HRESULT hr = _driver->getDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&pso));
    if (FAILED(hr) || !pso)
    {
        AXLOGE("D3D12: Failed to create PSO, hr=0x{:08X} (numRTVs={}, rtv0={}, dsv={})", static_cast<uint32_t>(hr),
               psoDesc.NumRenderTargets, static_cast<int>(psoDesc.RTVFormats[0]), static_cast<int>(psoDesc.DSVFormat));
        AXASSERT(false, "Failed to create PSO");
        _activePSO.Reset();
        return;
    }

    _activePSO = pso;
    _psoCache.emplace(key, pso);
    _programToPSOMap.emplace(progId, key);
}

void GraphicsPipelineImpl::removeCachedObjects(Program* key)
{
    auto progId = key->getProgramId();
    _rootSigCache.erase(progId);

    auto range = _programToPSOMap.equal_range(progId);
    if (range.first != range.second)
    {
        for (auto it = range.first; it != range.second; ++it)
        {
            auto pipelineKey = it->second;
            auto pipelineIt  = _psoCache.find(pipelineKey);
            if (pipelineIt != _psoCache.end())
            {
                _psoCache.erase(pipelineIt);
            }
        }
        _programToPSOMap.erase(range.first, range.second);
    }
}

}  // namespace ax::rhi::d3d12
