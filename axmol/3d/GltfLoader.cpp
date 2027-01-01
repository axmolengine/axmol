/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/
#include "axmol/3d/GltfLoader.h"

#include <stdint.h>
#include <string.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "axmol/base/Logging.h"
#include "axmol/base/Utils.h"
#include "axmol/base/json.h"
#include "axmol/platform/FileUtils.h"

namespace ax::GltfLoader
{
namespace
{
using JsonValue = simdjson::dom::element;
using JsonArray = simdjson::dom::array;

constexpr int COMPONENT_BYTE           = 5120;
constexpr int COMPONENT_UNSIGNED_BYTE  = 5121;
constexpr int COMPONENT_SHORT          = 5122;
constexpr int COMPONENT_UNSIGNED_SHORT = 5123;
constexpr int COMPONENT_UNSIGNED_INT   = 5125;
constexpr int COMPONENT_FLOAT          = 5126;

constexpr int64_t PRIMITIVE_MODE_TRIANGLES = 4;

// Must match SKINNING_JOINT_COUNT of the built-in skinning shaders.
constexpr size_t MAX_SKIN_JOINTS = 60;
constexpr int MAX_NODE_DEPTH     = 512;

constexpr std::string_view DEFAULT_MATERIAL_ID = "__gltf_default__";

struct BufferView
{
    const uint8_t* data = nullptr;
    uint64_t size       = 0;
};

struct Accessor
{
    const uint8_t* data = nullptr;
    uint64_t stride     = 0;
    uint64_t count      = 0;
    int componentType   = 0;
    int components      = 0;
    bool normalized     = false;

    const uint8_t* at(uint64_t index) const { return data + index * stride; }
};

struct GltfNode
{
    std::string name;
    int mesh   = -1;
    int skin   = -1;
    int parent = -1;
    std::vector<int> children;

    Vec3 translation;
    Quat rotation;
    Vec3 scale{1.0f, 1.0f, 1.0f};
    Mat4 transform;
};

struct GltfSkin
{
    std::vector<int> joints;
    std::vector<Mat4> inverseBindPoses;
};

struct GltfPrimitive
{
    std::string meshId;
    std::string materialId;
    size_t meshDataIndex   = 0;
    uint32_t maxJointIndex = 0;
    bool skinned           = false;
};

uint32_t readUint32(const uint8_t* data)
{
    return static_cast<uint32_t>(data[0]) | (static_cast<uint32_t>(data[1]) << 8) |
           (static_cast<uint32_t>(data[2]) << 16) | (static_cast<uint32_t>(data[3]) << 24);
}

int componentCount(std::string_view type)
{
    if (type == "SCALAR")
        return 1;
    if (type == "VEC2")
        return 2;
    if (type == "VEC3")
        return 3;
    if (type == "VEC4")
        return 4;
    if (type == "MAT4")
        return 16;
    return 0;
}

int componentSize(int type)
{
    switch (type)
    {
    case COMPONENT_BYTE:
    case COMPONENT_UNSIGNED_BYTE:
        return 1;
    case COMPONENT_SHORT:
    case COMPONENT_UNSIGNED_SHORT:
        return 2;
    case COMPONENT_UNSIGNED_INT:
    case COMPONENT_FLOAT:
        return 4;
    default:
        return 0;
    }
}

template <typename T>
T readRaw(const uint8_t* data)
{
    T value;
    memcpy(&value, data, sizeof(value));
    return value;
}

float readComponent(const uint8_t* data, int type, bool normalized)
{
    switch (type)
    {
    case COMPONENT_BYTE:
    {
        const auto value = static_cast<float>(readRaw<int8_t>(data));
        return normalized ? std::max(-1.0f, value / 127.0f) : value;
    }
    case COMPONENT_UNSIGNED_BYTE:
        return normalized ? static_cast<float>(*data) / 255.0f : static_cast<float>(*data);
    case COMPONENT_SHORT:
    {
        const auto value = static_cast<float>(readRaw<int16_t>(data));
        return normalized ? std::max(-1.0f, value / 32767.0f) : value;
    }
    case COMPONENT_UNSIGNED_SHORT:
    {
        const auto value = static_cast<float>(readRaw<uint16_t>(data));
        return normalized ? value / 65535.0f : value;
    }
    case COMPONENT_UNSIGNED_INT:
        return static_cast<float>(readRaw<uint32_t>(data));
    case COMPONENT_FLOAT:
        return readRaw<float>(data);
    default:
        return 0.0f;
    }
}

void readElement(const Accessor& accessor, uint64_t index, float* values)
{
    const auto* data = accessor.at(index);
    const int size   = componentSize(accessor.componentType);
    for (int component = 0; component < accessor.components; ++component)
        values[component] = readComponent(data + component * size, accessor.componentType, accessor.normalized);
}

uint32_t readIndex(const Accessor& accessor, uint64_t index)
{
    const auto* data = accessor.at(index);
    switch (accessor.componentType)
    {
    case COMPONENT_UNSIGNED_BYTE:
        return *data;
    case COMPONENT_UNSIGNED_SHORT:
        return readRaw<uint16_t>(data);
    default:
        return readRaw<uint32_t>(data);
    }
}

bool isFinite(const float* values, int count)
{
    return std::all_of(values, values + count, [](float value) { return std::isfinite(value); });
}

// utils::urlDecode also turns '+' into a space, which would break file names.
std::string percentDecode(std::string_view uri)
{
    auto hexValue = [](char c) {
        if (c >= '0' && c <= '9')
            return c - '0';
        if (c >= 'a' && c <= 'f')
            return c - 'a' + 10;
        if (c >= 'A' && c <= 'F')
            return c - 'A' + 10;
        return -1;
    };
    std::string result;
    result.reserve(uri.size());
    for (size_t i = 0; i < uri.size(); ++i)
    {
        if (uri[i] == '%' && i + 2 < uri.size())
        {
            const int high = hexValue(uri[i + 1]);
            const int low  = hexValue(uri[i + 2]);
            if (high >= 0 && low >= 0)
            {
                result.push_back(static_cast<char>((high << 4) | low));
                i += 2;
                continue;
            }
        }
        result.push_back(uri[i]);
    }
    return result;
}

bool decodeDataUri(std::string_view uri, std::vector<uint8_t>& output)
{
    const auto comma = uri.find(',');
    if (!uri.starts_with("data:") || comma == std::string_view::npos ||
        uri.substr(0, comma).find(";base64") == std::string_view::npos)
        return false;
    const auto decoded = utils::base64Decode(uri.substr(comma + 1));
    output.assign(decoded.begin(), decoded.end());
    return !output.empty();
}

/** Reads the optional member `key`. Returns false only if the member exists, but has a wrong type. */
template <typename T>
bool readOptional(const JsonValue& object, std::string_view key, T& value)
{
    const auto error = object[key].get(value);
    return error == simdjson::SUCCESS || error == simdjson::NO_SUCH_FIELD;
}

template <typename T>
bool readRequired(const JsonValue& object, std::string_view key, T& value)
{
    return object[key].get(value) == simdjson::SUCCESS;
}

bool hasMember(const JsonValue& object, std::string_view key)
{
    JsonValue value;
    return object[key].get(value) == simdjson::SUCCESS;
}

/** Reads an optional index. `index` stays -1 if there is none, false is returned if it is not in [0, count). */
bool readOptionalIndex(const JsonValue& object, std::string_view key, size_t count, int& index)
{
    index = -1;
    JsonValue member;
    if (object[key].get(member) != simdjson::SUCCESS)
        return true;
    uint64_t value = 0;
    if (member.get(value) != simdjson::SUCCESS || value >= count)
        return false;
    index = static_cast<int>(value);
    return true;
}

/** Reads an optional array with exactly `count` finite numbers. */
bool readOptionalFloats(const JsonValue& object,
                        std::string_view key,
                        float* values,
                        size_t count,
                        bool* found = nullptr)
{
    if (found)
        *found = false;
    JsonValue member;
    if (object[key].get(member) != simdjson::SUCCESS)
        return true;
    JsonArray array;
    if (member.get(array) != simdjson::SUCCESS || array.size() != count)
        return false;
    for (const JsonValue item : array)
    {
        double value = 0.0;
        if (item.get(value) != simdjson::SUCCESS)
            return false;
        *values = static_cast<float>(value);
        if (!std::isfinite(*values++))
            return false;
    }
    if (found)
        *found = true;
    return true;
}

/** The mesh shaders always read a texture. An empty file name is a white one, so the mesh is still visible. */
void addMissingTexture(NMaterialData& material)
{
    if (material.getTextureData(NTextureData::Usage::Diffuse))
        return;
    NTextureData texture;
    texture.type          = NTextureData::Usage::Diffuse;
    texture.wrapS         = rhi::SamplerAddressMode::REPEAT;
    texture.wrapT         = rhi::SamplerAddressMode::REPEAT;
    texture.straightAlpha = true;
    material.textures.emplace_back(std::move(texture));
}

/** The factors of glTF are linear, but the built-in shaders calculate with sRGB values. */
float linearToSrgb(float value)
{
    value = std::clamp(value, 0.0f, 1.0f);
    return value <= 0.0031308f ? value * 12.92f : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f;
}

/** Calculates TANGENT and BINORMAL. They are behind POSITION and NORMAL, TEXCOORD0 is behind them. */
void addTangents(MeshData& mesh, const IndexArray& indexArray)
{
    constexpr int NORMAL = 3, TANGENT = 6, BINORMAL = 9, TEXCOORD = 12;
    const bool use32Bit = indexArray.format() == rhi::IndexFormat::U_INT;
    auto getVertex      = [&](size_t index) {
        const size_t vertex = use32Bit ? reinterpret_cast<const uint32_t*>(indexArray.data())[index]
                                            : reinterpret_cast<const uint16_t*>(indexArray.data())[index];
        return &mesh.vertex[vertex * mesh.vertexSizeInFloat];
    };
    auto add = [](float* target, const Vec3& value) {
        target[0] += value.x;
        target[1] += value.y;
        target[2] += value.z;
    };
    const size_t count = indexArray.size_bytes() / (use32Bit ? sizeof(uint32_t) : sizeof(uint16_t));
    for (size_t index = 0; index + 2 < count; index += 3)
    {
        float* corners[] = {getVertex(index), getVertex(index + 1), getVertex(index + 2)};
        const Vec3 origin(corners[0]);
        const Vec3 edge1 = Vec3(corners[1]) - origin;
        const Vec3 edge2 = Vec3(corners[2]) - origin;
        const float u1   = corners[1][TEXCOORD] - corners[0][TEXCOORD];
        const float v1   = corners[1][TEXCOORD + 1] - corners[0][TEXCOORD + 1];
        const float u2   = corners[2][TEXCOORD] - corners[0][TEXCOORD];
        const float v2   = corners[2][TEXCOORD + 1] - corners[0][TEXCOORD + 1];
        // Only the sign of the area is used, so big triangles count more than small ones.
        const float area = u1 * v2 - u2 * v1;
        if (area == 0.0f)
            continue;
        const float sign    = area < 0.0f ? -1.0f : 1.0f;
        const Vec3 tangent  = (edge1 * v2 - edge2 * v1) * sign;
        const Vec3 binormal = (edge2 * u1 - edge1 * u2) * sign;
        for (float* corner : corners)
        {
            add(corner + TANGENT, tangent);
            add(corner + BINORMAL, binormal);
        }
    }
    for (size_t offset = 0; offset < mesh.vertex.size(); offset += mesh.vertexSizeInFloat)
    {
        float* vertex = &mesh.vertex[offset];
        const Vec3 normal(vertex + NORMAL);
        Vec3 tangent(vertex + TANGENT);
        Vec3 binormal(vertex + BINORMAL);
        tangent = tangent - normal * Vec3::dot(normal, tangent);
        if (tangent.lengthSquared() < 1e-20f)
        {
            // There are no usable texture coordinates, any direction is as good as another.
            Vec3::cross(normal, std::abs(normal.x) < 0.9f ? Vec3::xAxis : Vec3::yAxis, &tangent);
        }
        tangent.normalize();
        Vec3 direction;
        Vec3::cross(normal, tangent, &direction);
        if (Vec3::dot(direction, binormal) < 0.0f)
            direction.scale(-1.0f);
        memcpy(vertex + TANGENT, &tangent.x, 3 * sizeof(float));
        memcpy(vertex + BINORMAL, &direction.x, 3 * sizeof(float));
    }
}

/** A parsed glTF file. The arrays are copied out of the document, because simdjson has no random access to them. */
class GltfAsset
{
public:
    explicit GltfAsset(std::string_view path) : _path(path) {}

    bool open();
    bool readNodes();
    bool readSkins();
    bool readMaterials(MaterialDatas& materials);
    bool readMeshes(MeshDatas& meshes);
    bool buildNodes(MeshDatas& meshes, NodeDatas& result);
    bool readAnimation(Animation3DData& animation, std::string_view animationName);

private:
    template <typename... Args>
    bool fail(fmt::format_string<Args...> format, Args&&... args) const
    {
        AXLOGE("glTF: can't load {}: {}", _path, fmt::format(format, std::forward<Args>(args)...));
        return false;
    }

    bool checkExtensions() const;
    bool readList(std::string_view key, std::vector<JsonValue>& list) const;
    bool readBuffers();
    bool readUri(std::string_view uri, std::vector<uint8_t>& output) const;
    bool getBufferView(int index, BufferView& result, uint64_t* stride = nullptr) const;
    bool getAccessor(int index, Accessor& result) const;
    bool getAttribute(const JsonValue& attributes, std::string_view name, Accessor& result, bool& found) const;
    bool readTexture(const JsonValue& textureInfo, NTextureData::Usage usage, NMaterialData& material) const;
    bool readPrimitive(const JsonValue& source, MeshDatas& meshes, GltfPrimitive& result) const;
    bool checkHierarchy(int node, int depth, std::vector<uint8_t>& visited) const;
    bool readSceneRoots(std::vector<int>& roots) const;
    bool addModels(int node, bool skinned, NodeData* target) const;
    bool addMeshParts(int node, NodeData* target) const;
    bool addSkinnedMesh(int node, NodeDatas& result) const;
    bool addSceneNode(int node, NodeDatas& result, std::vector<NodeData*>& siblings) const;
    bool addBone(int node, bool visible, NodeDatas& result, std::vector<NodeData*>& siblings) const;
    bool addMergedMesh(const std::vector<int>& roots, MeshDatas& meshes, NodeDatas& result, bool& merged) const;

    std::string _path;
    simdjson::dom::parser _parser;
    JsonValue _root;
    Data _file;
    BufferView _glbChunk;

    std::vector<std::vector<uint8_t>> _ownedBuffers;
    std::vector<BufferView> _buffers;
    std::vector<JsonValue> _bufferViews;
    std::vector<JsonValue> _accessors;
    std::vector<JsonValue> _animations;

    std::vector<GltfNode> _nodes;
    std::vector<GltfSkin> _skins;
    std::vector<std::vector<GltfPrimitive>> _meshes;
    std::vector<bool> _isBone;
};

bool GltfAsset::readList(std::string_view key, std::vector<JsonValue>& list) const
{
    list.clear();
    JsonValue member;
    if (_root[key].get(member) != simdjson::SUCCESS)
        return true;
    JsonArray array;
    if (member.get(array) != simdjson::SUCCESS)
        return fail("\"{}\" is not an array", key);
    list.reserve(array.size());
    for (const JsonValue item : array)
    {
        if (!item.is_object())
            return fail("\"{}\" contains an entry which is not an object", key);
        list.emplace_back(item);
    }
    return true;
}

bool GltfAsset::open()
{
    _file = FileUtils::getInstance()->getDataFromFile(_path);
    if (_file.isNull())
        return fail("the file can't be read");

    const auto* bytes              = _file.getBytes();
    const auto fileSize            = static_cast<uint64_t>(_file.getSize());
    std::string_view json          = {reinterpret_cast<const char*>(bytes), static_cast<size_t>(fileSize)};
    constexpr uint64_t HEADER_SIZE = 12;
    if (fileSize >= HEADER_SIZE && memcmp(bytes, "glTF", 4) == 0)
    {
        const uint32_t version = readUint32(bytes + 4);
        const uint64_t length  = readUint32(bytes + 8);
        if (version != 2)
            return fail("GLB version {} is not supported", version);
        if (length > fileSize || length < HEADER_SIZE)
            return fail("the GLB file is truncated");
        json            = {};
        uint64_t offset = HEADER_SIZE;
        while (offset + 8 <= length)
        {
            const uint64_t chunkLength = readUint32(bytes + offset);
            const uint32_t chunkType   = readUint32(bytes + offset + 4);
            offset += 8;
            if (chunkLength > length - offset)
                return fail("the GLB file is truncated");
            if (chunkType == 0x4e4f534a && json.empty())
                json = {reinterpret_cast<const char*>(bytes + offset), static_cast<size_t>(chunkLength)};
            else if (chunkType == 0x004e4942 && !_glbChunk.data)
                _glbChunk = {bytes + offset, chunkLength};
            offset += chunkLength;
        }
    }
    else if (json.starts_with("\xEF\xBB\xBF"))
        json.remove_prefix(3);

    if (json.empty())
        return fail("there is no JSON content");
    if (const auto error = _parser.parse(json.data(), json.size()).get(_root); error != simdjson::SUCCESS)
        return fail("invalid JSON: {}", simdjson::error_message(error));
    if (!_root.is_object())
        return fail("the JSON root is not an object");

    JsonValue asset;
    std::string_view version;
    if (!readRequired(_root, "asset", asset) || !readRequired(asset, "version", version))
        return fail("\"asset.version\" is missing");
    if (!version.starts_with("2."))
        return fail("glTF version {} is not supported", version);

    return checkExtensions() && readList("bufferViews", _bufferViews) && readList("accessors", _accessors) &&
           readList("animations", _animations) && readBuffers();
}

bool GltfAsset::checkExtensions() const
{
    JsonArray required;
    if (_root["extensionsRequired"].get(required) != simdjson::SUCCESS)
        return true;
    for (const JsonValue item : required)
    {
        std::string_view name;
        if (item.get(name) != simdjson::SUCCESS)
            return fail("\"extensionsRequired\" contains an entry which is not a string");
        // The accessors of quantized meshes are converted to floats like all others.
        if (name == "KHR_mesh_quantization")
            continue;
        // These only change the look, the model itself can be loaded.
        if (name.starts_with("KHR_materials_"))
        {
            AXLOGW("glTF: {}: the extension {} is not supported, the materials may look different", _path, name);
            continue;
        }
        return fail("the required extension {} is not supported", name);
    }
    return true;
}

bool GltfAsset::readUri(std::string_view uri, std::vector<uint8_t>& output) const
{
    if (uri.starts_with("data:"))
        return decodeDataUri(uri, output) || fail("invalid data URI");
    const auto file = FileUtils::getPathDirName(_path) + "/" + percentDecode(uri);
    const auto data = FileUtils::getInstance()->getDataFromFile(file);
    if (data.isNull())
        return fail("the file {} can't be read", file);
    output.assign(data.getBytes(), data.getBytes() + data.getSize());
    return true;
}

bool GltfAsset::readBuffers()
{
    std::vector<JsonValue> sources;
    if (!readList("buffers", sources))
        return false;
    _ownedBuffers.reserve(sources.size());
    for (size_t index = 0; index < sources.size(); ++index)
    {
        uint64_t size = 0;
        if (!readRequired(sources[index], "byteLength", size))
            return fail("buffer {} has no valid \"byteLength\"", index);
        BufferView buffer;
        if (hasMember(sources[index], "uri"))
        {
            std::string_view uri;
            if (!readRequired(sources[index], "uri", uri))
                return fail("buffer {} has an invalid \"uri\"", index);
            auto& owned = _ownedBuffers.emplace_back();
            if (!readUri(uri, owned))
                return false;
            buffer = {owned.data(), owned.size()};
        }
        else if (index == 0 && _glbChunk.data)
            buffer = _glbChunk;
        else
            return fail("buffer {} has no data", index);
        if (buffer.size < size)
            return fail("buffer {} is smaller than its \"byteLength\"", index);
        buffer.size = size;
        _buffers.emplace_back(buffer);
    }
    return true;
}

bool GltfAsset::getBufferView(int index, BufferView& result, uint64_t* stride) const
{
    const auto& view = _bufferViews[index];
    uint64_t offset  = 0;
    uint64_t size    = 0;
    int buffer       = -1;
    if (!readOptionalIndex(view, "buffer", _buffers.size(), buffer) || buffer < 0 ||
        !readOptional(view, "byteOffset", offset) || !readRequired(view, "byteLength", size) ||
        (stride && !readOptional(view, "byteStride", *stride)) || offset > _buffers[buffer].size ||
        size > _buffers[buffer].size - offset)
        return fail("bufferView {} is invalid", index);
    result = {_buffers[buffer].data + offset, size};
    return true;
}

bool GltfAsset::getAccessor(int index, Accessor& result) const
{
    const auto& source = _accessors[index];
    if (hasMember(source, "sparse"))
        return fail("accessor {} is sparse, which is not supported", index);
    int viewIndex = -1;
    if (!readOptionalIndex(source, "bufferView", _bufferViews.size(), viewIndex) || viewIndex < 0)
        return fail("accessor {} has no valid \"bufferView\"", index);

    BufferView view;
    uint64_t stride        = 0;
    uint64_t offset        = 0;
    uint64_t componentType = 0;
    std::string_view type;
    if (!getBufferView(viewIndex, view, &stride))
        return false;
    if (!readOptional(source, "byteOffset", offset) || !readRequired(source, "count", result.count) ||
        !readRequired(source, "componentType", componentType) || !readRequired(source, "type", type) ||
        !readOptional(source, "normalized", result.normalized))
        return fail("accessor {} is invalid", index);

    result.componentType       = componentType <= COMPONENT_FLOAT ? static_cast<int>(componentType) : 0;
    result.components          = componentCount(type);
    const uint64_t elementSize = static_cast<uint64_t>(componentSize(result.componentType) * result.components);
    result.stride              = stride ? stride : elementSize;
    if (elementSize == 0 || result.count == 0 || result.stride < elementSize || offset > view.size ||
        elementSize > view.size - offset || (result.count - 1) > (view.size - offset - elementSize) / result.stride)
        return fail("accessor {} is invalid or exceeds its bufferView", index);
    result.data = view.data + offset;
    return true;
}

bool GltfAsset::readNodes()
{
    std::vector<JsonValue> sources;
    std::vector<JsonValue> meshes;
    std::vector<JsonValue> skins;
    if (!readList("nodes", sources) || !readList("meshes", meshes) || !readList("skins", skins))
        return false;

    std::unordered_set<std::string> usedNames;
    _nodes.resize(sources.size());
    for (size_t index = 0; index < sources.size(); ++index)
    {
        const auto& source = sources[index];
        auto& node         = _nodes[index];

        // Nodes, bones and animation curves are matched by name, so every name must be unique.
        std::string_view name;
        if (source["name"].get(name) != simdjson::SUCCESS || name.empty())
            node.name = "gltf_node_" + std::to_string(index);
        else
            node.name = name;
        const std::string baseName = node.name;
        for (int suffix = 1; !usedNames.emplace(node.name).second; ++suffix)
            node.name = baseName + "#" + std::to_string(suffix);

        if (!readOptionalIndex(source, "mesh", meshes.size(), node.mesh) ||
            !readOptionalIndex(source, "skin", skins.size(), node.skin))
            return fail("node {} has an invalid mesh or skin", index);

        bool hasMatrix = false;
        if (!readOptionalFloats(source, "matrix", node.transform.m, 16, &hasMatrix) ||
            !readOptionalFloats(source, "translation", &node.translation.x, 3) ||
            !readOptionalFloats(source, "rotation", &node.rotation.x, 4) ||
            !readOptionalFloats(source, "scale", &node.scale.x, 3))
            return fail("node {} has an invalid transform", index);
        if (hasMatrix)
            node.transform.decompose(&node.scale, &node.rotation, &node.translation);
        else
        {
            node.rotation.normalize();
            Mat4 rotation;
            Mat4 scale;
            Mat4::createTranslation(node.translation, &node.transform);
            Mat4::createRotation(node.rotation, &rotation);
            Mat4::createScale(node.scale, &scale);
            node.transform = node.transform * rotation * scale;
        }

        if (!hasMember(source, "children"))
            continue;
        JsonArray children;
        if (!readRequired(source, "children", children))
            return fail("node {} has invalid children", index);
        for (const JsonValue child : children)
        {
            uint64_t childIndex = 0;
            if (child.get(childIndex) != simdjson::SUCCESS || childIndex >= sources.size())
                return fail("node {} has invalid children", index);
            node.children.emplace_back(static_cast<int>(childIndex));
        }
    }

    for (size_t index = 0; index < _nodes.size(); ++index)
        for (const int child : _nodes[index].children)
        {
            if (_nodes[child].parent >= 0)
                return fail("node {} has more than one parent", child);
            _nodes[child].parent = static_cast<int>(index);
        }

    // Every node has at most one parent, so the nodes which can't be reached from a root form a cycle.
    std::vector<uint8_t> visited(_nodes.size(), 0);
    for (size_t index = 0; index < _nodes.size(); ++index)
        if (_nodes[index].parent < 0 && !checkHierarchy(static_cast<int>(index), 0, visited))
            return fail("the nodes are nested too deeply");
    if (std::find(visited.begin(), visited.end(), 0) != visited.end())
        return fail("the node hierarchy contains a cycle");

    _isBone.assign(_nodes.size(), false);
    return true;
}

bool GltfAsset::checkHierarchy(int node, int depth, std::vector<uint8_t>& visited) const
{
    if (depth > MAX_NODE_DEPTH)
        return false;
    visited[node] = 1;
    return std::all_of(_nodes[node].children.begin(), _nodes[node].children.end(),
                       [&](int child) { return checkHierarchy(child, depth + 1, visited); });
}

bool GltfAsset::readSkins()
{
    std::vector<JsonValue> sources;
    if (!readList("skins", sources))
        return false;
    for (size_t index = 0; index < sources.size(); ++index)
    {
        auto& skin = _skins.emplace_back();
        JsonArray joints;
        if (!readRequired(sources[index], "joints", joints))
            return fail("skin {} has no joints", index);
        for (const JsonValue item : joints)
        {
            uint64_t joint = 0;
            if (item.get(joint) != simdjson::SUCCESS || joint >= _nodes.size())
                return fail("skin {} has an invalid joint", index);
            skin.joints.emplace_back(static_cast<int>(joint));
        }
        if (skin.joints.empty())
            return fail("skin {} has no joints", index);
        if (skin.joints.size() > MAX_SKIN_JOINTS)
            return fail("skin {} has {} joints, only {} are supported", index, skin.joints.size(), MAX_SKIN_JOINTS);

        skin.inverseBindPoses.resize(skin.joints.size());
        int accessorIndex = -1;
        if (!readOptionalIndex(sources[index], "inverseBindMatrices", _accessors.size(), accessorIndex))
            return fail("skin {} has invalid inverse bind matrices", index);
        if (accessorIndex >= 0)
        {
            Accessor matrices;
            if (!getAccessor(accessorIndex, matrices))
                return false;
            if (matrices.componentType != COMPONENT_FLOAT || matrices.components != 16 ||
                matrices.count < skin.joints.size())
                return fail("skin {} has invalid inverse bind matrices", index);
            for (size_t joint = 0; joint < skin.joints.size(); ++joint)
                readElement(matrices, joint, skin.inverseBindPoses[joint].m);
        }

        // The transforms of all ancestors are needed as well, even if they are no joints.
        for (int joint : skin.joints)
            for (; joint >= 0 && !_isBone[joint]; joint = _nodes[joint].parent)
                _isBone[joint] = true;
    }
    return true;
}

bool GltfAsset::readTexture(const JsonValue& textureInfo, NTextureData::Usage usage, NMaterialData& material) const
{
    std::vector<JsonValue> textures;
    std::vector<JsonValue> images;
    std::vector<JsonValue> samplers;
    if (!readList("textures", textures) || !readList("images", images) || !readList("samplers", samplers))
        return false;

    int textureIndex = -1;
    int imageIndex   = -1;
    int samplerIndex = -1;
    if (!readOptionalIndex(textureInfo, "index", textures.size(), textureIndex) || textureIndex < 0)
        return fail("material {} has an invalid texture", material.id);
    if (!readOptionalIndex(textures[textureIndex], "source", images.size(), imageIndex) ||
        !readOptionalIndex(textures[textureIndex], "sampler", samplers.size(), samplerIndex))
        return fail("texture {} is invalid", textureIndex);
    if (imageIndex < 0)
    {
        AXLOGW("glTF: {}: texture {} has no supported image", _path, textureIndex);
        return true;
    }

    NTextureData texture;
    texture.straightAlpha = true;
    // Opaque materials have to ignore alpha.
    texture.ignoreAlpha =
        usage == NTextureData::Usage::Normal || (!material.transparent && material.alphaCutoff <= 0.0f);
    texture.type  = usage;
    texture.wrapS = rhi::SamplerAddressMode::REPEAT;
    texture.wrapT = rhi::SamplerAddressMode::REPEAT;
    if (samplerIndex >= 0)
    {
        auto readWrapMode = [&](std::string_view key, rhi::SamplerAddressMode& mode) {
            uint64_t value = 10497;
            if (!readOptional(samplers[samplerIndex], key, value))
                return false;
            switch (value)
            {
            case 33071:
                mode = rhi::SamplerAddressMode::CLAMP;
                return true;
            case 33648:
                mode = rhi::SamplerAddressMode::MIRROR;
                return true;
            case 10497:
                mode = rhi::SamplerAddressMode::REPEAT;
                return true;
            default:
                return false;
            }
        };
        if (!readWrapMode("wrapS", texture.wrapS) || !readWrapMode("wrapT", texture.wrapT))
            return fail("sampler {} has an invalid wrap mode", samplerIndex);
    }

    const auto& image = images[imageIndex];
    std::string_view uri;
    if (!readOptional(image, "uri", uri))
        return fail("image {} has an invalid \"uri\"", imageIndex);
    if (!uri.empty() && !uri.starts_with("data:"))
        texture.filename = FileUtils::getPathDirName(_path) + "/" + percentDecode(uri);
    else
    {
        texture.filename = _path + "#image" + std::to_string(imageIndex);
        if (!uri.empty())
        {
            std::vector<uint8_t> bytes;
            if (!readUri(uri, bytes))
                return false;
            texture.imageData.copy(bytes.data(), bytes.size());
        }
        else
        {
            int viewIndex = -1;
            BufferView view;
            if (!readOptionalIndex(image, "bufferView", _bufferViews.size(), viewIndex) || viewIndex < 0)
                return fail("image {} has no data", imageIndex);
            if (!getBufferView(viewIndex, view))
                return false;
            texture.imageData.copy(view.data, static_cast<size_t>(view.size));
        }
    }
    material.textures.emplace_back(std::move(texture));
    return true;
}

bool GltfAsset::readMaterials(MaterialDatas& materials)
{
    std::vector<JsonValue> sources;
    if (!readList("materials", sources))
        return false;
    for (size_t index = 0; index < sources.size(); ++index)
    {
        NMaterialData material;
        material.id                = std::to_string(index);
        std::string_view alphaMode = "OPAQUE";
        double alphaCutoff         = 0.5;
        if (!readOptional(sources[index], "alphaMode", alphaMode) ||
            (alphaMode != "OPAQUE" && alphaMode != "MASK" && alphaMode != "BLEND"))
            return fail("material {} has an invalid \"alphaMode\"", index);
        if (!readOptional(sources[index], "alphaCutoff", alphaCutoff) || !(alphaCutoff >= 0.0))
            return fail("material {} has an invalid \"alphaCutoff\"", index);
        if (!readOptional(sources[index], "doubleSided", material.doubleSided))
            return fail("material {} has an invalid \"doubleSided\"", index);

        JsonValue pbr;
        JsonValue texture;
        std::array<float, 4> color{1.0f, 1.0f, 1.0f, 1.0f};
        if (sources[index]["pbrMetallicRoughness"].get(pbr) == simdjson::SUCCESS &&
            !readOptionalFloats(pbr, "baseColorFactor", color.data(), color.size()))
            return fail("material {} has an invalid \"baseColorFactor\"", index);
        material.baseColor.set(linearToSrgb(color[0]), linearToSrgb(color[1]), linearToSrgb(color[2]), 1.0f);
        const float alpha = std::clamp(color[3], 0.0f, 1.0f);
        if (alphaMode == "BLEND")
        {
            material.transparent = true;
            material.baseColor.w = alpha;
        }
        else if (alphaMode == "MASK")
        {
            // The shader compares only the alpha of the texture. 2 hides everything.
            material.alphaCutoff = alpha > 0.0f ? static_cast<float>(std::min(alphaCutoff / alpha, 2.0)) : 2.0f;
            if (alphaCutoff <= 0.0)
                material.alphaCutoff = 0.0f;
        }

        if (sources[index]["pbrMetallicRoughness"].get(pbr) == simdjson::SUCCESS &&
            pbr["baseColorTexture"].get(texture) == simdjson::SUCCESS &&
            !readTexture(texture, NTextureData::Usage::Diffuse, material))
            return false;
        if (sources[index]["normalTexture"].get(texture) == simdjson::SUCCESS &&
            !readTexture(texture, NTextureData::Usage::Normal, material))
            return false;
        addMissingTexture(material);
        materials.materials.emplace_back(std::move(material));
    }

    NMaterialData defaultMaterial;
    defaultMaterial.id = DEFAULT_MATERIAL_ID;
    addMissingTexture(defaultMaterial);
    materials.materials.emplace_back(std::move(defaultMaterial));
    return true;
}

bool GltfAsset::getAttribute(const JsonValue& attributes, std::string_view name, Accessor& result, bool& found) const
{
    int index = -1;
    if (!readOptionalIndex(attributes, name, _accessors.size(), index))
        return fail("the attribute {} has no valid accessor", name);
    found = index >= 0;
    return !found || getAccessor(index, result);
}

bool GltfAsset::readPrimitive(const JsonValue& source, MeshDatas& meshes, GltfPrimitive& result) const
{
    JsonValue attributes;
    if (!readRequired(source, "attributes", attributes))
        return fail("a primitive has no attributes");

    Accessor position, normal, tangent, texCoord, joints, weights, indices;
    bool hasPosition = false, hasNormal = false, hasTangent = false, hasTexCoord = false, hasJoints = false,
         hasWeights = false;
    if (!getAttribute(attributes, "POSITION", position, hasPosition) ||
        !getAttribute(attributes, "NORMAL", normal, hasNormal) ||
        !getAttribute(attributes, "TANGENT", tangent, hasTangent) ||
        !getAttribute(attributes, "TEXCOORD_0", texCoord, hasTexCoord) ||
        !getAttribute(attributes, "JOINTS_0", joints, hasJoints) ||
        !getAttribute(attributes, "WEIGHTS_0", weights, hasWeights))
        return false;
    if (!hasPosition || position.components != 3)
        return fail("a primitive has no valid POSITION attribute");
    if (hasNormal && (normal.components != 3 || normal.count != position.count))
        return fail("a primitive has an invalid NORMAL attribute");
    if (hasTangent && (tangent.components != 4 || tangent.count != position.count))
        return fail("a primitive has an invalid TANGENT attribute");
    if (hasTexCoord && (texCoord.components != 2 || texCoord.count != position.count))
        return fail("a primitive has an invalid TEXCOORD_0 attribute");
    if (hasJoints != hasWeights || (hasJoints && (joints.components != 4 || joints.count != position.count ||
                                                  weights.components != 4 || weights.count != position.count ||
                                                  (joints.componentType != COMPONENT_UNSIGNED_BYTE &&
                                                   joints.componentType != COMPONENT_UNSIGNED_SHORT))))
        return fail("a primitive has invalid JOINTS_0 or WEIGHTS_0 attributes");

    int indicesIndex  = -1;
    int materialIndex = -1;
    std::vector<JsonValue> materials;
    if (!readList("materials", materials))
        return false;
    if (!readOptionalIndex(source, "indices", _accessors.size(), indicesIndex) ||
        !readOptionalIndex(source, "material", materials.size(), materialIndex))
        return fail("a primitive has invalid indices or an invalid material");
    if (indicesIndex >= 0)
    {
        if (!getAccessor(indicesIndex, indices))
            return false;
        if (indices.components != 1 ||
            (indices.componentType != COMPONENT_UNSIGNED_BYTE && indices.componentType != COMPONENT_UNSIGNED_SHORT &&
             indices.componentType != COMPONENT_UNSIGNED_INT))
            return fail("a primitive has invalid indices");
    }
    if (position.count > UINT32_MAX)
        return fail("a primitive has too many vertices");

    // The tangent space selects the shader with a normal map.
    const bool hasNormalMap =
        hasNormal && hasTexCoord && materialIndex >= 0 && hasMember(materials[materialIndex], "normalTexture");

    auto mesh      = std::make_unique<MeshData>();
    auto addAttrib = [&](MeshVertexAttribute attribute, rhi::VertexElementType type) {
        MeshVertexAttrib value;
        value.vertexAttrib = attribute;
        value.type         = type;
        mesh->attribs.emplace_back(value);
    };
    addAttrib(MeshVertexAttribute::POSITION, rhi::VertexElementType::FLOAT3);
    if (hasNormal)
        addAttrib(MeshVertexAttribute::NORMAL, rhi::VertexElementType::FLOAT3);
    if (hasNormalMap)
    {
        addAttrib(MeshVertexAttribute::TANGENT, rhi::VertexElementType::FLOAT3);
        addAttrib(MeshVertexAttribute::BINORMAL, rhi::VertexElementType::FLOAT3);
    }
    // All built-in mesh shaders need texture coordinates, even those which don't use a texture.
    addAttrib(MeshVertexAttribute::TEXCOORD0, rhi::VertexElementType::FLOAT2);
    if (hasJoints)
    {
        addAttrib(MeshVertexAttribute::BLENDINDICES, rhi::VertexElementType::FLOAT4);
        addAttrib(MeshVertexAttribute::BLENDWEIGHT, rhi::VertexElementType::FLOAT4);
    }
    mesh->attribCount       = static_cast<int>(mesh->attribs.size());
    mesh->vertexSizeInFloat = 3 + (hasNormal ? 3 : 0) + (hasNormalMap ? 6 : 0) + 2 + (hasJoints ? 8 : 0);
    mesh->vertex.reserve(static_cast<size_t>(position.count) * mesh->vertexSizeInFloat);

    for (uint64_t vertex = 0; vertex < position.count; ++vertex)
    {
        std::array<float, 4> values{};
        readElement(position, vertex, values.data());
        mesh->vertex.insert(mesh->vertex.end(), values.begin(), values.begin() + 3);
        if (hasNormal)
        {
            readElement(normal, vertex, values.data());
            mesh->vertex.insert(mesh->vertex.end(), values.begin(), values.begin() + 3);
        }
        if (hasNormalMap)
        {
            const Vec3 direction(values.data());
            Vec3 tangentValue, binormal;
            if (hasTangent)
            {
                readElement(tangent, vertex, values.data());
                tangentValue.set(values.data());
                Vec3::cross(direction, tangentValue, &binormal);
                binormal.scale(values[3] < 0.0f ? -1.0f : 1.0f);
            }
            mesh->vertex.insert(mesh->vertex.end(),
                                {tangentValue.x, tangentValue.y, tangentValue.z, binormal.x, binormal.y, binormal.z});
        }
        // The mesh shaders flip V back.
        values = {};
        if (hasTexCoord)
            readElement(texCoord, vertex, values.data());
        mesh->vertex.emplace_back(values[0]);
        mesh->vertex.emplace_back(1.0f - values[1]);
        if (hasJoints)
        {
            std::array<float, 4> jointValues{};
            std::array<float, 4> weightValues{};
            readElement(joints, vertex, jointValues.data());
            readElement(weights, vertex, weightValues.data());
            // The skinning shaders stop at the first weight of zero.
            for (int first = 0; first < 4; ++first)
                for (int second = first + 1; second < 4; ++second)
                    if (weightValues[first] <= 0.0f && weightValues[second] > 0.0f)
                    {
                        std::swap(weightValues[first], weightValues[second]);
                        std::swap(jointValues[first], jointValues[second]);
                    }
            for (int i = 0; i < 4; ++i)
            {
                if (weightValues[i] <= 0.0f)
                    jointValues[i] = 0.0f;
                result.maxJointIndex = std::max(result.maxJointIndex, static_cast<uint32_t>(jointValues[i]));
            }
            mesh->vertex.insert(mesh->vertex.end(), jointValues.begin(), jointValues.end());
            mesh->vertex.insert(mesh->vertex.end(), weightValues.begin(), weightValues.end());
        }
    }

    const uint64_t indexCount = indicesIndex >= 0 ? indices.count : position.count;
    const bool use32Bit       = position.count > UINT16_MAX;
    IndexArray indexArray(use32Bit ? rhi::IndexFormat::U_INT : rhi::IndexFormat::U_SHORT);
    for (uint64_t index = 0; index < indexCount; ++index)
    {
        const uint32_t value = indicesIndex >= 0 ? readIndex(indices, index) : static_cast<uint32_t>(index);
        if (value >= position.count)
            return fail("a primitive has an index which is out of range");
        if (use32Bit)
            indexArray.emplace_back<uint32_t>(value);
        else
            indexArray.emplace_back<uint16_t>(static_cast<uint16_t>(value));
    }

    if (hasNormalMap && !hasTangent)
        addTangents(*mesh, indexArray);

    result.skinned       = hasJoints;
    result.meshDataIndex = meshes.meshDatas.size();
    result.meshId        = std::to_string(result.meshDataIndex);
    result.materialId    = materialIndex >= 0 ? std::to_string(materialIndex) : std::string(DEFAULT_MATERIAL_ID);
    mesh->numIndex       = static_cast<int>(indexCount);
    mesh->subMeshIndices.emplace_back(std::move(indexArray));
    mesh->subMeshIds.emplace_back(result.meshId);
    meshes.meshDatas.emplace_back(mesh.release());
    return true;
}

bool GltfAsset::readMeshes(MeshDatas& meshes)
{
    std::vector<JsonValue> sources;
    if (!readList("meshes", sources))
        return false;
    for (size_t index = 0; index < sources.size(); ++index)
    {
        auto& primitives = _meshes.emplace_back();
        JsonArray list;
        if (!readRequired(sources[index], "primitives", list))
            return fail("mesh {} has no primitives", index);
        for (const JsonValue source : list)
        {
            int64_t mode = PRIMITIVE_MODE_TRIANGLES;
            if (!readOptional(source, "mode", mode))
                return fail("mesh {} has an invalid primitive mode", index);
            if (mode != PRIMITIVE_MODE_TRIANGLES)
            {
                AXLOGW("glTF: {}: mesh {} has a primitive which is no triangle list, it is skipped", _path, index);
                continue;
            }
            GltfPrimitive primitive;
            if (!readPrimitive(source, meshes, primitive))
                return false;
            primitives.emplace_back(std::move(primitive));
        }
    }
    return !meshes.meshDatas.empty() || fail("there is no mesh which can be displayed");
}

bool GltfAsset::readSceneRoots(std::vector<int>& roots) const
{
    std::vector<JsonValue> scenes;
    if (!readList("scenes", scenes))
        return false;
    if (scenes.empty())
    {
        for (size_t index = 0; index < _nodes.size(); ++index)
            if (_nodes[index].parent < 0)
                roots.emplace_back(static_cast<int>(index));
        return true;
    }

    int sceneIndex = -1;
    if (!readOptionalIndex(_root, "scene", scenes.size(), sceneIndex))
        return fail("the default scene is invalid");
    const auto& scene = scenes[std::max(sceneIndex, 0)];
    if (!hasMember(scene, "nodes"))
        return true;
    JsonArray nodes;
    if (!readRequired(scene, "nodes", nodes))
        return fail("the scene has invalid nodes");
    for (const JsonValue item : nodes)
    {
        uint64_t node = 0;
        if (item.get(node) != simdjson::SUCCESS || node >= _nodes.size() || _nodes[node].parent >= 0 ||
            std::find(roots.begin(), roots.end(), static_cast<int>(node)) != roots.end())
            return fail("the scene has invalid nodes");
        roots.emplace_back(static_cast<int>(node));
    }
    return true;
}

/** Adds the primitives of the node's mesh to `target`. */
bool GltfAsset::addModels(int nodeIndex, bool skinned, NodeData* target) const
{
    const auto& node = _nodes[nodeIndex];
    for (const auto& primitive : _meshes[node.mesh])
    {
        auto* model = new ModelData();
        target->modelNodeDatas.emplace_back(model);
        model->subMeshId  = primitive.meshId;
        model->materialId = primitive.materialId;
        if (!skinned)
            continue;
        const auto& skin = _skins[node.skin];
        if (!primitive.skinned || primitive.maxJointIndex >= skin.joints.size())
            return fail("the mesh of node {} doesn't match its skin", node.name);
        for (const int joint : skin.joints)
            model->bones.emplace_back(_nodes[joint].name);
        model->invBindPose = skin.inverseBindPoses;
    }
    return true;
}

/** Adds the mesh of a node without a skin, so that it moves with `target`. */
bool GltfAsset::addMeshParts(int nodeIndex, NodeData* target) const
{
    NodeData models;
    if (!addModels(nodeIndex, false, &models))
        return false;
    if (models.modelNodeDatas.size() == 1)
        target->modelNodeDatas.swap(models.modelNodeDatas);
    else
    {
        // Only one renderer can have the name of the node, so an animation could move only one of the parts.
        for (size_t index = 0; index < models.modelNodeDatas.size(); ++index)
        {
            auto* part = new NodeData();
            part->id   = _nodes[nodeIndex].name + ".primitive" + std::to_string(index);
            part->modelNodeDatas.emplace_back(models.modelNodeDatas[index]);
            target->children.emplace_back(part);
        }
        models.modelNodeDatas.clear();
    }
    return true;
}

/** The position of a skinned mesh depends only on its joints, so it doesn't belong to the node hierarchy. */
bool GltfAsset::addSkinnedMesh(int nodeIndex, NodeDatas& result) const
{
    auto* mesh = new NodeData();
    result.nodes.emplace_back(mesh);
    mesh->id = _nodes[nodeIndex].name;
    return addModels(nodeIndex, true, mesh);
}

bool GltfAsset::addSceneNode(int nodeIndex, NodeDatas& result, std::vector<NodeData*>& siblings) const
{
    const auto& source = _nodes[nodeIndex];
    auto* node         = new NodeData();
    siblings.emplace_back(node);
    node->id        = source.name;
    node->transform = source.transform;
    if (source.mesh >= 0 && !(source.skin >= 0 ? addSkinnedMesh(nodeIndex, result) : addMeshParts(nodeIndex, node)))
        return false;
    // The ancestors of a bone are bones too, so a bone can't be a child of this node.
    return std::all_of(source.children.begin(), source.children.end(),
                       [&](int child) { return addSceneNode(child, result, node->children); });
}

bool GltfAsset::addBone(int nodeIndex, bool visible, NodeDatas& result, std::vector<NodeData*>& siblings) const
{
    const auto& source = _nodes[nodeIndex];
    auto* bone         = new NodeData();
    siblings.emplace_back(bone);
    bone->id        = source.name;
    bone->transform = source.transform;
    if (visible && source.mesh >= 0)
    {
        if (source.skin >= 0)
        {
            if (!addSkinnedMesh(nodeIndex, result))
                return false;
        }
        else
        {
            auto* mesh = new NodeData();
            bone->attachedNodes.emplace_back(mesh);
            mesh->id = source.name + ".mesh";
            if (!addMeshParts(nodeIndex, mesh))
                return false;
        }
    }
    for (const int child : source.children)
    {
        if (_isBone[child])
        {
            if (!addBone(child, visible, result, bone->children))
                return false;
        }
        else if (visible && !addSceneNode(child, result, bone->attachedNodes))
            return false;
    }
    return true;
}

/**
 * A scene which consists only of one mesh becomes one MeshRenderer like an .obj file, so setTexture(), setMaterial()
 * and so on work on it. The transforms are applied to the vertices, because the transform of this MeshRenderer
 * belongs to the application.
 */
bool GltfAsset::addMergedMesh(const std::vector<int>& roots, MeshDatas& meshes, NodeDatas& result, bool& merged) const
{
    merged = false;
    if (roots.size() != 1 || !_skins.empty() || !_animations.empty())
        return true;
    int nodeIndex = roots[0];
    Mat4 world    = _nodes[nodeIndex].transform;
    while (_nodes[nodeIndex].mesh < 0 && _nodes[nodeIndex].children.size() == 1)
    {
        nodeIndex = _nodes[nodeIndex].children[0];
        world     = world * _nodes[nodeIndex].transform;
    }
    const auto& node = _nodes[nodeIndex];
    if (node.mesh < 0 || !node.children.empty() || _meshes[node.mesh].empty())
        return true;

    merged            = true;
    auto* data        = new NodeData();
    data->id          = node.name;
    const bool mirror = world.determinant() < 0.0f;
    Mat4 normalMatrix = world.getInversed();
    normalMatrix.transpose();
    result.nodes.emplace_back(data);
    for (const auto& primitive : _meshes[node.mesh])
    {
        auto* mesh        = meshes.meshDatas[primitive.meshDataIndex];
        const bool normal = mesh->attribs.size() > 1 && mesh->attribs[1].vertexAttrib == MeshVertexAttribute::NORMAL;
        for (size_t offset = 0; offset < mesh->vertex.size(); offset += mesh->vertexSizeInFloat)
        {
            auto* values = &mesh->vertex[offset];
            Vec3 position(values);
            world.transformPoint(&position);
            memcpy(values, &position.x, 3 * sizeof(float));
            if (!normal)
                continue;
            Vec3 direction(values + 3);
            normalMatrix.transformVector(&direction);
            direction.normalize();
            memcpy(values + 3, &direction.x, 3 * sizeof(float));
            if (mesh->attribs[2].vertexAttrib != MeshVertexAttribute::TANGENT)
                continue;
            for (auto* value : {values + 6, values + 9})
            {
                Vec3 vector(value);
                world.transformVector(&vector);
                vector.normalize();
                memcpy(value, &vector.x, 3 * sizeof(float));
            }
        }
        if (mirror)
        {
            auto flip = [](auto* indices, size_t count) {
                for (size_t index = 0; index + 2 < count; index += 3)
                    std::swap(indices[index + 1], indices[index + 2]);
            };
            auto& indices = mesh->subMeshIndices[0];
            if (indices.format() == rhi::IndexFormat::U_INT)
                flip(reinterpret_cast<uint32_t*>(indices.data()), indices.size_bytes() / sizeof(uint32_t));
            else
                flip(reinterpret_cast<uint16_t*>(indices.data()), indices.size_bytes() / sizeof(uint16_t));
        }
    }
    return addModels(nodeIndex, false, data);
}

bool GltfAsset::buildNodes(MeshDatas& meshes, NodeDatas& result)
{
    std::vector<int> roots;
    bool merged = false;
    if (!readSceneRoots(roots) || !addMergedMesh(roots, meshes, result, merged))
        return false;
    if (merged)
        return true;

    result.keepHierarchy = true;
    for (size_t index = 0; index < _nodes.size(); ++index)
    {
        const bool isRoot  = _nodes[index].parent < 0;
        const bool visible = std::find(roots.begin(), roots.end(), static_cast<int>(index)) != roots.end();
        if (isRoot && _isBone[index] && !addBone(static_cast<int>(index), visible, result, result.skeleton))
            return false;
    }
    return std::all_of(roots.begin(), roots.end(),
                       [&](int root) { return _isBone[root] || addSceneNode(root, result, result.nodes); });
}

bool GltfAsset::readAnimation(Animation3DData& animation, std::string_view animationName)
{
    const JsonValue* source = nullptr;
    for (const auto& candidate : _animations)
    {
        std::string_view name;
        if (animationName.empty() || (candidate["name"].get(name) == simdjson::SUCCESS && name == animationName))
        {
            source = &candidate;
            break;
        }
    }
    if (!source)
        return animationName.empty() ? fail("there is no animation")
                                     : fail("there is no animation with the name {}", animationName);

    JsonArray channels;
    JsonArray samplerArray;
    if (!readRequired(*source, "channels", channels) || !readRequired(*source, "samplers", samplerArray))
        return fail("the animation has no channels or samplers");
    std::vector<JsonValue> samplers;
    for (const JsonValue sampler : samplerArray)
        samplers.emplace_back(sampler);

    std::vector<bool> animated(_nodes.size(), false);
    for (const JsonValue channel : channels)
    {
        int samplerIndex = -1;
        int nodeIndex    = -1;
        JsonValue target;
        std::string_view path;
        if (!readOptionalIndex(channel, "sampler", samplers.size(), samplerIndex) || samplerIndex < 0 ||
            !readRequired(channel, "target", target) || !readRequired(target, "path", path) ||
            !readOptionalIndex(target, "node", _nodes.size(), nodeIndex))
            return fail("the animation has an invalid channel");
        if (nodeIndex < 0)
            continue;  // Only extensions can define what is animated here.
        const bool isTranslation = path == "translation";
        const bool isRotation    = path == "rotation";
        const bool isScale       = path == "scale";
        if (!isTranslation && !isRotation && !isScale)
        {
            AXLOGW("glTF: {}: the animation of \"{}\" is not supported, it is skipped", _path, path);
            continue;
        }

        std::string_view interpolation = "LINEAR";
        int inputIndex                 = -1;
        int outputIndex                = -1;
        if (!readOptional(samplers[samplerIndex], "interpolation", interpolation) ||
            !readOptionalIndex(samplers[samplerIndex], "input", _accessors.size(), inputIndex) || inputIndex < 0 ||
            !readOptionalIndex(samplers[samplerIndex], "output", _accessors.size(), outputIndex) || outputIndex < 0)
            return fail("animation sampler {} is invalid", samplerIndex);
        const bool isStep = interpolation == "STEP";
        if (!isStep && interpolation != "LINEAR")
            return fail("the animation interpolation {} is not supported", interpolation);

        Accessor input;
        Accessor output;
        if (!getAccessor(inputIndex, input) || !getAccessor(outputIndex, output))
            return false;
        const bool validOutput = output.componentType == COMPONENT_FLOAT ||
                                 (isRotation && output.normalized && output.componentType != COMPONENT_UNSIGNED_INT);
        if (input.componentType != COMPONENT_FLOAT || input.components != 1 || !validOutput ||
            output.components != (isRotation ? 4 : 3) || input.count != output.count)
            return fail("animation sampler {} is invalid", samplerIndex);

        const auto& name    = _nodes[nodeIndex].name;
        animated[nodeIndex] = true;
        float previousTime  = -1.0f;
        Quat previousRotation;
        for (uint64_t key = 0; key < input.count; ++key)
        {
            float time = 0.0f;
            std::array<float, 4> values{};
            readElement(input, key, &time);
            readElement(output, key, values.data());
            if (!std::isfinite(time) || time < 0.0f || time <= previousTime || !isFinite(values.data(), 4))
                return fail("animation sampler {} has invalid keys", samplerIndex);
            previousTime         = time;
            animation._totalTime = std::max(animation._totalTime, time);
            if (isRotation)
            {
                Quat rotation(values.data());
                rotation.normalize();
                // Both signs are the same rotation, use the one which is the shorter way.
                if (key > 0 && rotation.x * previousRotation.x + rotation.y * previousRotation.y +
                                       rotation.z * previousRotation.z + rotation.w * previousRotation.w <
                                   0.0f)
                    rotation.set(-rotation.x, -rotation.y, -rotation.z, -rotation.w);
                previousRotation = rotation;
                animation._rotationKeys[name].emplace_back(time, rotation);
            }
            else
                (isTranslation ? animation._translationKeys : animation._scaleKeys)[name].emplace_back(
                    time, Vec3(values.data()));
        }
        if (isStep)
            (isTranslation ? animation._translationStep
             : isRotation  ? animation._rotationStep
                           : animation._scaleStep)[name] = true;
    }

    if (std::find(animated.begin(), animated.end(), true) == animated.end())
        return fail("the animation has no supported channel");

    // A pose with a single key still needs a duration.
    if (animation._totalTime <= 0.0f)
        animation._totalTime = 1.0f / 60.0f;

    // Bones need a complete transform, so the channels which are not animated keep the rest pose.
    for (size_t index = 0; index < _nodes.size(); ++index)
    {
        if (!animated[index])
            continue;
        const auto& node = _nodes[index];
        if (auto& keys = animation._translationKeys[node.name]; keys.empty())
            keys.emplace_back(0.0f, node.translation);
        if (auto& keys = animation._rotationKeys[node.name]; keys.empty())
            keys.emplace_back(0.0f, node.rotation);
        if (auto& keys = animation._scaleKeys[node.name]; keys.empty())
            keys.emplace_back(0.0f, node.scale);
    }

    auto normalizeTimes = [&](auto& curves) {
        for (auto& curve : curves)
            for (auto& key : curve.second)
                key._time /= animation._totalTime;
    };
    normalizeTimes(animation._translationKeys);
    normalizeTimes(animation._rotationKeys);
    normalizeTimes(animation._scaleKeys);
    animation._absoluteNodeTransforms = true;
    return true;
}
}  // namespace

bool load(MeshDatas& meshes, MaterialDatas& materials, NodeDatas& nodes, std::string_view path)
{
    GltfAsset asset(path);
    return asset.open() && asset.readNodes() && asset.readSkins() && asset.readMaterials(materials) &&
           asset.readMeshes(meshes) && asset.buildNodes(meshes, nodes);
}

bool loadAnimationData(Animation3DData& animation, std::string_view path, std::string_view animationName)
{
    animation.resetData();
    GltfAsset asset(path);
    return asset.open() && asset.readNodes() && asset.readAnimation(animation, animationName);
}
}  // namespace ax::GltfLoader
