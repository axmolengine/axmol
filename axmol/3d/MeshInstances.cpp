/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include "axmol/3d/MeshInstances.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "axmol/base/Director.h"
#include "axmol/rhi/Buffer.h"
#include "axmol/rhi/GraphicsCore.h"
#include "axmol/rhi/GraphicsDevice.h"
#include "axmol/scene/Node.h"

namespace ax
{

MeshInstances::~MeshInstances()
{
    clear();
    for (auto& slot : _slots)
        AX_SAFE_RELEASE(slot.buffer);
}

void MeshInstances::reserve(int count)
{
    _reserved = count;
    _nodes.reserve(count);
}

bool MeshInstances::add(Node* node)
{
    AXASSERT(node, "Invalid node");
    if (!_indices.emplace(node, getCount()).second)
        return false;
    node->retain();
    _nodes.push_back(node);
    _data.resize(_nodes.size() * _dataCount);
    setDirty();
    return true;
}

bool MeshInstances::remove(Node* node)
{
    auto found = _indices.find(node);
    if (found == _indices.end())
        return false;

    const int index = found->second;
    const int last  = getCount() - 1;
    _indices.erase(found);
    if (index != last)
    {
        _nodes[index]           = _nodes[last];
        _indices[_nodes[index]] = index;
        std::copy_n(_data.begin() + last * _dataCount, _dataCount, _data.begin() + index * _dataCount);
    }
    _nodes.pop_back();
    _data.resize(_nodes.size() * _dataCount);
    setDirty();
    node->release();
    return true;
}

void MeshInstances::clear()
{
    auto nodes = std::move(_nodes);
    _nodes.clear();
    _indices.clear();
    _data.clear();
    setDirty();
    for (auto* node : nodes)
        node->release();
}

void MeshInstances::setDataCount(int count)
{
    AXASSERT(count >= 0 && count <= MAX_DATA_COUNT, "Too many values for each copy");
    _dataCount = count;
    _data.assign(_nodes.size() * count, Vec4());
    setDirty();
}

void MeshInstances::setData(const Node* node, int index, const Vec4& value)
{
    AXASSERT(index >= 0 && index < _dataCount, "Call setInstanceDataCount first");
    const auto found = _indices.find(node);
    if (found == _indices.end())
        return;
    auto& data = _data[found->second * _dataCount + index];
    if (data != value)
    {
        data = value;
        setDirty();
    }
}

void MeshInstances::setCulling(bool culling)
{
    _culling = culling;
    setDirty();
}

void MeshInstances::setBounds(const AABB& bounds)
{
    const Vec3 center  = (bounds._min + bounds._max) * 0.5f;
    const float radius = (bounds._max - bounds._min).length() * 0.5f;
    if (center == _center && radius == _radius)
        return;
    _center = center;
    _radius = radius;
    if (_culling)
        setDirty();
}

void MeshInstances::prepare(const Mat4& viewProjection, const Mat4& transform)
{
    const auto frame = Director::getInstance()->getTotalFrames();
    if (frame != _frame)
    {
        _frame = frame;
        _used  = 0;
        if (_dynamic)
            setDirty();
    }

    const Mat4 view = _culling ? viewProjection * transform : Mat4::identity;
    const auto fits = [&](const Slot& slot) {
        return slot.version == _version && std::memcmp(slot.view.m, view.m, sizeof(view.m)) == 0;
    };
    for (size_t i = 0; i < _used; ++i)
    {
        if (fits(_slots[i]))
        {
            _current = &_slots[i];
            return;
        }
    }

    if (_used == _slots.size())
        _slots.emplace_back();
    auto& slot = _slots[_used++];
    _current   = &slot;
    if (fits(slot))
        return;  // still right from an earlier frame

    slot.version = _version;
    slot.view    = view;
    slot.count   = fill(view);
    if (slot.count == 0)
        return;

    const size_t stride = sizeof(Mat4) + sizeof(Vec4) * _dataCount;
    if (slot.capacity < slot.count * static_cast<int>(stride))
    {
        const int copies = (std::max)({slot.count, _reserved, slot.capacity / static_cast<int>(stride) * 2});
        AX_SAFE_RELEASE(slot.buffer);
        slot.capacity = copies * static_cast<int>(stride);
        slot.buffer   = axdrv->createBuffer(slot.capacity, rhi::BufferType::VERTEX, rhi::BufferUsage::DYNAMIC);
    }
    slot.buffer->updateData(_cache.data(), slot.count * stride);
}

int MeshInstances::fill(const Mat4& view)
{
    // The sides of what the camera sees, in the space of the copies. A point is inside if x * p.x + y * p.y + z * p.z
    // + p.w is not negative. The depth goes from 0 or from -w to w, depending on the driver, and this fits both.
    Vec4 planes[6];
    if (_culling)
    {
        const auto row = [&view](int i) { return Vec4(view.m[i], view.m[4 + i], view.m[8 + i], view.m[12 + i]); };
        for (int i = 0; i < 3; ++i)
        {
            planes[i * 2]     = row(3) + row(i);
            planes[i * 2 + 1] = row(3) - row(i);
        }
        for (auto& p : planes)
        {
            const float length = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
            if (length > 0.0f)
                p = p * (1.0f / length);
        }
    }

    const size_t floats = 16 + 4 * _dataCount;
    _cache.resize(_nodes.size() * floats);
    float* out = _cache.data();
    int count  = 0;
    for (size_t i = 0; i < _nodes.size(); ++i)
    {
        const Mat4& mat = _nodes[i]->getNodeToParentTransform();
        if (_culling)
        {
            const float* m = mat.m;
            const float x  = m[0] * _center.x + m[4] * _center.y + m[8] * _center.z + m[12];
            const float y  = m[1] * _center.x + m[5] * _center.y + m[9] * _center.z + m[13];
            const float z  = m[2] * _center.x + m[6] * _center.y + m[10] * _center.z + m[14];
            const float scale =
                std::sqrt((std::max)({m[0] * m[0] + m[1] * m[1] + m[2] * m[2], m[4] * m[4] + m[5] * m[5] + m[6] * m[6],
                                      m[8] * m[8] + m[9] * m[9] + m[10] * m[10]}));
            const float reach  = -_radius * scale;
            const bool outside = std::any_of(std::begin(planes), std::end(planes),
                                             [&](const Vec4& p) { return p.x * x + p.y * y + p.z * z + p.w < reach; });
            if (outside)
                continue;
        }
        std::memcpy(out, mat.m, sizeof(mat.m));
        if (_dataCount)
            std::memcpy(out + 16, &_data[i * _dataCount], sizeof(Vec4) * _dataCount);
        out += floats;
        ++count;
    }
    return count;
}

}  // namespace ax
