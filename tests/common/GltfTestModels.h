/****************************************************************************
 Copyright (c) 2012 cocos2d-x.org
 Copyright (c) 2013-2016 Chukong Technologies Inc.
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/
 
#pragma once

#include <math.h>
#include <stdint.h>
#include <string.h>
#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "axmol/base/Data.h"
#include "axmol/base/Utils.h"
#include "axmol/platform/FileUtils.h"
#include "axmol/platform/Image.h"

/// Writes small glTF models into the writable path, so the tests don't depend on asset files.
class GltfTestModel
{
public:
    /// Adds an accessor with its own bufferView and returns its index.
    int addFloats(const std::vector<float>& values, std::string_view type, int components)
    {
        return addAccessor(values.data(), values.size() * sizeof(float), 5126, values.size() / components, type);
    }
    int addShorts(const std::vector<uint16_t>& values, std::string_view type, int components)
    {
        return addAccessor(values.data(), values.size() * sizeof(uint16_t), 5123, values.size() / components, type);
    }

    /// Adds an axis aligned box from `low` to `high`. All vertices belong to `joint` if it is not negative.
    void addBox(const ax::Vec3& low, const ax::Vec3& high, int joint = -1)
    {
        static constexpr float faces[6][3][3] = {
            {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}},
            {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}, {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
            {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}}, {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}};
        static constexpr float corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        const ax::Vec3 center                = (low + high) * 0.5f;
        const ax::Vec3 size                  = (high - low) * 0.5f;
        for (const auto& face : faces)
        {
            const auto first = static_cast<uint16_t>(_positions.size() / 3);
            for (const auto& corner : corners)
            {
                float position[3];
                for (int axis = 0; axis < 3; ++axis)
                    position[axis] = face[0][axis] + corner[0] * face[1][axis] + corner[1] * face[2][axis];
                _positions.insert(_positions.end(), {center.x + position[0] * size.x, center.y + position[1] * size.y,
                                                     center.z + position[2] * size.z});
                _normals.insert(_normals.end(), {face[0][0], face[0][1], face[0][2]});
                _texCoords.insert(_texCoords.end(), {(corner[0] + 1) * 0.5f, (1 - corner[1]) * 0.5f});
                if (joint >= 0)
                {
                    _joints.insert(_joints.end(), {static_cast<uint16_t>(joint), 0, 0, 0});
                    _weights.insert(_weights.end(), {1, 0, 0, 0});
                }
            }
            for (const int index : {0, 1, 2, 0, 2, 3})
                _indices.emplace_back(static_cast<uint16_t>(first + index));
        }
    }

    /// Adds a square with the size 2 which faces +Z. The other side has no triangles.
    void addSquare()
    {
        const auto first = static_cast<uint16_t>(_positions.size() / 3);
        _positions.insert(_positions.end(), {-1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0});
        _normals.insert(_normals.end(), {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1});
        _texCoords.insert(_texCoords.end(), {0, 1, 1, 1, 1, 0, 0, 0});
        for (const int index : {0, 1, 2, 0, 2, 3})
            _indices.emplace_back(static_cast<uint16_t>(first + index));
    }

    /// Creates a primitive from the boxes which were added since the last call.
    std::string takePrimitive(int material = -1, bool withTexCoords = true)
    {
        std::string result = "{\"attributes\":{\"POSITION\":" + std::to_string(addFloats(_positions, "VEC3", 3)) +
                             ",\"NORMAL\":" + std::to_string(addFloats(_normals, "VEC3", 3));
        if (withTexCoords)
            result += ",\"TEXCOORD_0\":" + std::to_string(addFloats(_texCoords, "VEC2", 2));
        if (!_joints.empty())
            result += ",\"JOINTS_0\":" + std::to_string(addShorts(_joints, "VEC4", 4)) +
                      ",\"WEIGHTS_0\":" + std::to_string(addFloats(_weights, "VEC4", 4));
        result += "},\"indices\":" + std::to_string(addShorts(_indices, "SCALAR", 1));
        if (material >= 0)
            result += ",\"material\":" + std::to_string(material);
        _positions.clear();
        _normals.clear();
        _texCoords.clear();
        _joints.clear();
        _weights.clear();
        _indices.clear();
        return result + "}";
    }

    /// `content` are the members of the root object, except for asset, buffers, bufferViews and accessors.
    std::string write(std::string_view name, std::string_view content, bool binary = false) const
    {
        std::string json = "{\"asset\":{\"version\":\"2.0\"},";
        json += content;
        json += ",\"bufferViews\":[" + _bufferViews + "],\"accessors\":[" + _accessors +
                "],\"buffers\":[{\"byteLength\":" + std::to_string(_buffer.size());
        if (!binary)
            json += ",\"uri\":\"data:application/octet-stream;base64," +
                    ax::utils::base64Encode(_buffer.data(), _buffer.size()) + "\"";
        json += "}]}";
        if (!binary)
            return writeFile(name, json);

        while (json.size() % 4)
            json += ' ';
        std::string glb = "glTF";
        auto append     = [&](size_t value) {
            for (int shift = 0; shift < 32; shift += 8)
                glb += static_cast<char>((value >> shift) & 0xff);
        };
        append(2);
        append(12 + 8 + json.size() + 8 + _buffer.size());
        append(json.size());
        glb += "JSON" + json;
        append(_buffer.size());
        glb.append("BIN\0", 4);
        glb.append(reinterpret_cast<const char*>(_buffer.data()), _buffer.size());
        return writeFile(name, glb);
    }

    static std::string writeFile(std::string_view name, std::string_view content)
    {
        auto* fileUtils = ax::FileUtils::getInstance();
        ax::Data data;
        data.copy(reinterpret_cast<const uint8_t*>(content.data()), content.size());
        const auto path = fileUtils->getWritablePath() + std::string(name);
        return fileUtils->writeDataToFile(data, path) ? path : "";
    }

    /// Writes a texture with a different color in every corner: red, green / blue, yellow.
    static bool writeTexture(std::string_view name)
    {
        constexpr int size                    = 64;
        static constexpr uint8_t colors[4][3] = {{230, 60, 50}, {70, 190, 80}, {60, 110, 230}, {240, 200, 60}};
        std::vector<uint8_t> pixels;
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
            {
                const auto& color = colors[(y >= size / 2 ? 2 : 0) + (x >= size / 2 ? 1 : 0)];
                pixels.insert(pixels.end(), {color[0], color[1], color[2], 255});
            }
        ax::Image image;
        return image.initWithRawData(pixels.data(), static_cast<ssize_t>(pixels.size()), size, size, 8) &&
               image.saveToFile(ax::FileUtils::getInstance()->getWritablePath() + std::string(name));
    }

    /// Writes a green texture with four round holes (alpha 0), the holes are red.
    static bool writeHoleTexture(std::string_view name)
    {
        return writePixels(name, [](float x, float y) -> std::array<float, 4> {
            return x * x + y * y < 0.36f ? std::array<float, 4>{1, 0, 0, 0} : std::array<float, 4>{0.2f, 0.8f, 0.3f, 1};
        });
    }

    /// Writes a normal map with four half spheres which stick out.
    static bool writeBumpTexture(std::string_view name)
    {
        return writePixels(name, [](float x, float y) -> std::array<float, 4> {
            const float squared = x * x + y * y;
            if (squared > 0.64f)
                return {0.5f, 0.5f, 1, 1};
            return {x * 0.5f + 0.5f, y * 0.5f + 0.5f, sqrtf(1 - squared) * 0.5f + 0.5f, 1};
        });
    }

    /// A square with one material. `turned` shows its back side.
    /// Texture 0 has holes, texture 1 is a normal map.
    static std::string writeMaterial(std::string_view name, std::string_view material, bool turned = false)
    {
        writeHoleTexture("gltf_holes.png");
        writeBumpTexture("gltf_bumps.png");
        GltfTestModel model;
        model.addSquare();
        return model.write(name, "\"meshes\":[{\"primitives\":[" + model.takePrimitive(0) + "]}],\"materials\":[{" +
                                     std::string(material) +
                                     "}],\"textures\":[{\"source\":0},{\"source\":1}],"
                                     "\"images\":[{\"uri\":\"gltf_holes.png\"},{\"uri\":\"gltf_bumps.png\"}],"
                                     "\"nodes\":[{\"name\":\"square\",\"mesh\":0" +
                                     (turned ? ",\"rotation\":[0,1,0,0]" : "") + "}],\"scenes\":[{\"nodes\":[0]}]");
    }

    /// A textured box with the size 2 below two parents. Its center is at (10, 5, 0).
    static std::string writeStaticModel()
    {
        writeTexture("gltf test texture.png");
        GltfTestModel model;
        model.addBox({-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f});
        return model.write("gltf_static.gltf",
                           "\"meshes\":[{\"primitives\":[" + model.takePrimitive(0) +
                               "]}],\"materials\":[{\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0}}}],"
                               "\"textures\":[{\"source\":0,\"sampler\":0}],"
                               "\"samplers\":[{\"wrapS\":33071,\"wrapT\":33648}],"
                               "\"images\":[{\"uri\":\"gltf%20test%20texture.png\"}],"
                               "\"nodes\":[{\"name\":\"root\",\"translation\":[10,0,0],\"children\":[1]},"
                               "{\"name\":\"scaled\",\"scale\":[2,2,2],\"children\":[2]},"
                               "{\"name\":\"box\",\"translation\":[0,2.5,0],\"mesh\":0}],\"scenes\":[{\"nodes\":[0]}]");
    }

    /// A crane: "arm" turns by 90 degrees and back (LINEAR), "hook" jumps from (3, 0, 0) to (1, 0, 0) (STEP).
    static std::string writeNodeAnimation(std::string_view interpolation = "STEP")
    {
        GltfTestModel model;
        model.addBox({-0.4f, 0, -0.4f}, {0.4f, 2, 0.4f});
        const auto tower = model.takePrimitive();
        model.addBox({0, -0.2f, -0.2f}, {3.5f, 0.2f, 0.2f});
        const auto arm = model.takePrimitive();
        model.addBox({-0.3f, -0.8f, -0.3f}, {0.3f, 0, 0.3f});
        const auto hook  = model.takePrimitive();
        const auto times = std::to_string(model.addFloats({0, 1, 2}, "SCALAR", 1));
        const float half = sqrtf(0.5f);
        const auto turn  = std::to_string(model.addFloats({0, 0, 0, 1, 0, 0, half, half, 0, 0, 0, 1}, "VEC4", 4));
        const auto jump  = std::to_string(model.addFloats({3, 0, 0, 1, 0, 0, 3, 0, 0}, "VEC3", 3));
        return model.write("gltf_nodes.gltf",
                           "\"meshes\":[{\"primitives\":[" + tower + "]},{\"primitives\":[" + arm +
                               "]},{\"primitives\":[" + hook +
                               "]}],\"nodes\":[{\"name\":\"tower\",\"mesh\":0,\"children\":[1]},"
                               "{\"name\":\"arm\",\"translation\":[0,2,0],\"mesh\":1,\"children\":[2]},"
                               "{\"name\":\"hook\",\"translation\":[3,0,0],\"mesh\":2}],\"scenes\":[{\"nodes\":[0]}],"
                               "\"animations\":[{\"name\":\"work\",\"samplers\":[{\"input\":" +
                               times + ",\"output\":" + turn + "},{\"input\":" + times + ",\"output\":" + jump +
                               ",\"interpolation\":\"" + std::string(interpolation) +
                               "\"}],\"channels\":[{\"sampler\":0,\"target\":{\"node\":1,\"path\":\"rotation\"}},"
                               "{\"sampler\":1,\"target\":{\"node\":2,\"path\":\"translation\"}}]}]");
    }

    /// A skinned arm with a sword: "elbow" at (0, 2, 0) turns by 90 degrees and back. "sword" is a normal node below
    /// it.
    static std::string writeSkinnedModel()
    {
        GltfTestModel model;
        model.addBox({-0.3f, 0, -0.3f}, {0.3f, 1.9f, 0.3f}, 0);
        model.addBox({-0.3f, 2.1f, -0.3f}, {0.3f, 4, 0.3f}, 1);
        const auto arm = model.takePrimitive(-1, false);
        model.addBox({0, -0.1f, -0.1f}, {2.5f, 0.1f, 0.1f});
        const auto sword = model.takePrimitive(-1, false);
        const auto bind  = std::to_string(model.addFloats(
            {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -2, 0, 1}, "MAT4",
            16));
        const auto times = std::to_string(model.addFloats({0, 1, 2}, "SCALAR", 1));
        const float half = sqrtf(0.5f);
        const auto turn  = std::to_string(model.addFloats({0, 0, 0, 1, 0, 0, half, half, 0, 0, 0, 1}, "VEC4", 4));
        return model.write("gltf_skinned.glb",
                           "\"meshes\":[{\"primitives\":[" + arm + "]},{\"primitives\":[" + sword +
                               "]}],\"nodes\":[{\"name\":\"armature\",\"children\":[1,4]},"
                               "{\"name\":\"shoulder\",\"children\":[2]},"
                               "{\"name\":\"elbow\",\"translation\":[0,2,0],\"children\":[3]},"
                               "{\"name\":\"sword\",\"translation\":[0,2,0],\"mesh\":1},"
                               "{\"name\":\"arm\",\"mesh\":0,\"skin\":0}],\"scenes\":[{\"nodes\":[0]}],"
                               "\"skins\":[{\"joints\":[1,2],\"inverseBindMatrices\":" +
                               bind + "}],\"animations\":[{\"name\":\"bend\",\"samplers\":[{\"input\":" + times +
                               ",\"output\":" + turn +
                               "}],\"channels\":[{\"sampler\":0,\"target\":{\"node\":2,\"path\":\"rotation\"}}]}]",
                           true);
    }

private:
    /// Calls `getColor` with x and y (up) from -1 to 1 for every quarter of the image.
    template <typename Function>
    static bool writePixels(std::string_view name, Function getColor)
    {
        constexpr int size = 128;
        constexpr int half = size / 2;
        std::vector<uint8_t> pixels;
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                for (const float value : getColor((x % half + 0.5f) / half * 2 - 1, 1 - (y % half + 0.5f) / half * 2))
                    pixels.emplace_back(static_cast<uint8_t>(value * 255 + 0.5f));
        ax::Image image;
        return image.initWithRawData(pixels.data(), static_cast<ssize_t>(pixels.size()), size, size, 8) &&
               image.saveToFile(ax::FileUtils::getInstance()->getWritablePath() + std::string(name), false);
    }

    int addAccessor(const void* data, size_t size, int componentType, size_t count, std::string_view type)
    {
        const auto offset = _buffer.size();
        _buffer.resize(offset + (size + 3) / 4 * 4);
        memcpy(&_buffer[offset], data, size);
        const std::string separator = _accessorCount ? "," : "";
        _bufferViews += separator + "{\"buffer\":0,\"byteOffset\":" + std::to_string(offset) +
                        ",\"byteLength\":" + std::to_string(size) + "}";
        _accessors += separator + "{\"bufferView\":" + std::to_string(_accessorCount) +
                      ",\"componentType\":" + std::to_string(componentType) + ",\"count\":" + std::to_string(count) +
                      ",\"type\":\"" + std::string(type) + "\"}";
        return _accessorCount++;
    }

    std::vector<uint8_t> _buffer;
    std::string _bufferViews;
    std::string _accessors;
    int _accessorCount = 0;

    std::vector<float> _positions;
    std::vector<float> _normals;
    std::vector<float> _texCoords;
    std::vector<uint16_t> _joints;
    std::vector<float> _weights;
    std::vector<uint16_t> _indices;
};
