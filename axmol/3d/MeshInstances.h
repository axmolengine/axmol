/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#pragma once

#include <unordered_map>
#include <vector>

#include "axmol/base/Object.h"
#include "axmol/math/Math.h"

namespace ax
{

class Node;

namespace rhi
{
class Buffer;
}

/**
 * The copies of an instanced model: where they are, what else the shader gets for each of them, and the buffer with
 * both for the GPU. All meshes of a model share one.
 */
class AX_DLL MeshInstances : public Object
{
public:
    /** Vec4 values each copy can have besides its transform, at TEXCOORD5, TEXCOORD6 and TEXCOORD7 */
    static constexpr int MAX_DATA_COUNT = 3;

    ~MeshInstances() override;

    /** Copies to make room for. There is always more room if it is needed. */
    void reserve(int count);
    /** Adds a copy. @return false if the node is a copy already */
    bool add(Node* node);
    /** Removes a copy. The last one takes its place. @return false if the node is not a copy */
    bool remove(Node* node);
    /** Removes all copies */
    void clear();
    /** Whether the node is a copy */
    bool contains(const Node* node) const { return _indices.contains(node); }
    /** How many copies there are, seen by the camera or not */
    int getCount() const { return static_cast<int>(_nodes.size()); }
    /** The nodes of all copies, in the order of the buffer */
    const std::vector<Node*>& getNodes() const { return _nodes; }

    /** How many Vec4 values each copy has, from 0 to MAX_DATA_COUNT. Sets all of them to zero. */
    void setDataCount(int count);
    /** How many Vec4 values each copy has */
    int getDataCount() const { return _dataCount; }
    /** Sets one value of a copy. Does nothing if the node is not a copy. */
    void setData(const Node* node, int index, const Vec4& value);

    /** Whether the transforms are read again every frame */
    void setDynamic(bool dynamic) { _dynamic = dynamic; }
    /** Reads the transforms again before the next draw */
    void setDirty() { ++_version; }

    /** Leaves out copies that the camera cannot see */
    void setCulling(bool culling);
    /** The space one copy takes up, before its transform */
    void setBounds(const AABB& bounds);

    /**
     * Fills the buffer for one view. Does nothing if that has been done already, so every mesh can call it.
     */
    void prepare(const Mat4& viewProjection, const Mat4& transform);

    /** The buffer for the view of the last prepare(), or null if nothing has been drawn yet */
    rhi::Buffer* getBuffer() const { return _current ? _current->buffer : nullptr; }
    /** How many copies there are to draw after prepare() */
    int getDrawCount() const { return _current ? _current->count : 0; }

private:
    // Commands run after all views have been visited, so views of the same frame must not share a buffer
    struct Slot
    {
        rhi::Buffer* buffer = nullptr;
        int capacity        = 0;
        int count           = 0;
        uint64_t version    = 0;
        Mat4 view;
    };

    int fill(const Mat4& view);

    std::vector<Node*> _nodes;
    std::unordered_map<const Node*, int> _indices;
    std::vector<Vec4> _data;
    std::vector<float> _cache;
    std::vector<Slot> _slots;
    Slot* _current      = nullptr;
    size_t _used        = 0;
    unsigned int _frame = 0;
    uint64_t _version   = 1;
    int _reserved       = 0;
    int _dataCount      = 0;
    bool _dynamic       = false;
    bool _culling       = false;
    Vec3 _center;
    float _radius = 0.0f;
};

}  // namespace ax
