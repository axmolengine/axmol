/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/
#include "axmol/rhi/d3d11/VertexLayout11.h"
#include "axmol/rhi/d3d11/Program11.h"
#include "axmol/rhi/d3d11/GraphicsDevice11.h"
#include "axmol/rhi/d3d11/GraphicsContext11.h"

namespace ax::rhi::d3d11
{

static DXGI_FORMAT toDXGIFormat(VertexElementType format, bool unorm)
{
    switch (format)
    {
    case VertexElementType::FLOAT4:
        return DXGI_FORMAT_R32G32B32A32_FLOAT;
    case VertexElementType::FLOAT3:
        return DXGI_FORMAT_R32G32B32_FLOAT;
    case VertexElementType::FLOAT2:
        return DXGI_FORMAT_R32G32_FLOAT;
    case VertexElementType::FLOAT:
        return DXGI_FORMAT_R32_FLOAT;

    case VertexElementType::INT4:
        return DXGI_FORMAT_R32G32B32A32_SINT;
    case VertexElementType::INT3:
        return DXGI_FORMAT_R32G32B32_SINT;
    case VertexElementType::INT2:
        return DXGI_FORMAT_R32G32_SINT;
    case VertexElementType::INT:
        return DXGI_FORMAT_R32_SINT;

    case VertexElementType::USHORT4:
        return unorm ? DXGI_FORMAT_R16G16B16A16_UNORM : DXGI_FORMAT_R16G16B16A16_UINT;
    case VertexElementType::USHORT2:
        return unorm ? DXGI_FORMAT_R16G16_UNORM : DXGI_FORMAT_R16G16_UINT;

    case VertexElementType::UBYTE4:
        return unorm ? DXGI_FORMAT_R8G8B8A8_UNORM : DXGI_FORMAT_R8G8B8A8_UINT;

    case VertexElementType::MAT4:
        return DXGI_FORMAT_R32G32B32A32_FLOAT;

    default:
        return DXGI_FORMAT_UNKNOWN;
    }
}

VertexLayoutImpl::VertexLayoutImpl(VertexLayoutDesc&& desc) : VertexLayout(std::move(desc)) {}

VertexLayoutImpl::~VertexLayoutImpl()
{
    for (const auto& [_, d3dVL] : _d3dVLs)
    {
        if (d3dVL)
            d3dVL->Release();
    }
}

void VertexLayoutImpl::apply(ID3D11DeviceContext* context, Program* program) const
{
    auto progImpl = static_cast<ProgramImpl*>(program);
    auto& d3dVL   = _d3dVLs[progImpl->getVSHash()];
    if (!d3dVL)
    {
        auto device = static_cast<GraphicsDeviceImpl*>(axdrv)->getDevice();

        tlx::pod_vector<D3D11_INPUT_ELEMENT_DESC> inputElements;

        auto& bindings = getBindings();
        inputElements.reserve(bindings.size());

        auto appendElement = [&inputElements](const InputBindingDesc& inputDesc) {
            const auto inputSlot = inputDesc.instanceStepRate ? GraphicsContextImpl::VI_INSTANCING_BINDING_INDEX
                                                              : GraphicsContextImpl::VI_BINDING_INDEX;
            const auto inputSlotClass =
                inputDesc.instanceStepRate ? D3D11_INPUT_PER_INSTANCE_DATA : D3D11_INPUT_PER_VERTEX_DATA;
            if (inputDesc.format != VertexElementType::MAT4)
            {
                D3D11_INPUT_ELEMENT_DESC desc{};

                desc.SemanticName         = inputDesc.semantic;
                desc.SemanticIndex        = inputDesc.index;
                desc.Format               = toDXGIFormat(inputDesc.format, inputDesc.needToBeNormallized);
                desc.InputSlot            = inputSlot;
                desc.AlignedByteOffset    = inputDesc.offset;
                desc.InputSlotClass       = inputSlotClass;
                desc.InstanceDataStepRate = inputDesc.instanceStepRate;

                inputElements.push_back(desc);
            }
            else
            {
                for (UINT i = 0; i < 4; ++i)
                {
                    D3D11_INPUT_ELEMENT_DESC desc{};
                    desc.SemanticName         = inputDesc.semantic;
                    desc.SemanticIndex        = inputDesc.index + i;
                    desc.Format               = DXGI_FORMAT_R32G32B32A32_FLOAT;
                    desc.InputSlot            = inputSlot;
                    desc.AlignedByteOffset    = inputDesc.offset + sizeof(float) * 4 * i;
                    desc.InputSlotClass       = inputSlotClass;
                    desc.InstanceDataStepRate = inputDesc.instanceStepRate;

                    inputElements.push_back(desc);
                }
            }
        };

        for (auto& inputDesc : bindings)
            appendElement(inputDesc);

        auto vsBlob = progImpl->getVSBlob();
        HRESULT hr  = device->CreateInputLayout(inputElements.data(), static_cast<UINT>(inputElements.size()),
                                                vsBlob.data(), vsBlob.size(), &d3dVL);

        if (FAILED(hr) || !d3dVL)
        {
            AXLOGE("Create input layout fail");
            return;
        }
    }

    context->IASetInputLayout(d3dVL);
}

}  // namespace ax::rhi::d3d11
