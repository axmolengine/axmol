/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/
#pragma once

#include "axmol/rhi/VertexLayout.h"
#include "axmol/rhi/RHITypes.h"
#include "axmol/tlx/hlookup.hpp"
#include <d3d11.h>

namespace ax::rhi::d3d11
{
/**
 * @addtogroup _d3d11
 * @{
 */

/**
 * @brief A D3D11-based VertexLayout implementation
 *
 */
class VertexLayoutImpl : public VertexLayout
{
public:
    explicit VertexLayoutImpl(VertexLayoutDesc&&);
    ~VertexLayoutImpl() override;

    /**
     * @brief apply vertex layout
     *
     * @param context
     * @param program
     */
    void apply(ID3D11DeviceContext* context, Program* program) const;

private:
    // An input layout is only valid for vertex shaders with the same input signature, so each one has its own.
    mutable tlx::hash_map<uint64_t, ID3D11InputLayout*> _d3dVLs;
};

/** @} */

}  // namespace ax::rhi::d3d11
