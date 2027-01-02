/****************************************************************************
 Copyright (c) 2012 cocos2d-x.org
 Copyright (c) 2013-2016 Chukong Technologies Inc.
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include <doctest.h>

#include "../../../../common/GltfTestModels.h"

#include "axmol/3d/Animate3D.h"
#include "axmol/3d/Animation3D.h"
#include "axmol/3d/GltfLoader.h"
#include "axmol/scene/Node.h"

using namespace ax;

namespace
{
struct Model
{
    MeshDatas meshes;
    MaterialDatas materials;
    NodeDatas nodes;
    bool load(std::string_view path) { return GltfLoader::load(meshes, materials, nodes, path); }
};

bool loadText(std::string_view content)
{
    Model model;
    return model.load(GltfTestModel::writeFile("gltf_broken.gltf", content));
}

void checkNear(const Vec3& actual, const Vec3& expected)
{
    CHECK(actual.distance(expected) == doctest::Approx(0.0f).epsilon(0.001f));
}

void addNodes(Node* parent, const NodeData& data)
{
    auto* node = Node::create();
    Vec3 position, scale;
    Quat rotation;
    data.transform.decompose(&scale, &rotation, &position);
    node->setName(data.id);
    node->setPosition3D(position);
    node->setRotationQuat(rotation);
    parent->addChild(node);
    for (const auto* child : data.children)
        addNodes(node, *child);
}

Vec3 worldPosition(Node* root, std::string_view name)
{
    Node* found = nullptr;
    root->enumerateChildren("//" + std::string(name), [&](Node* node) {
        found = node;
        return true;
    });
    REQUIRE(found);
    Vec3 position;
    found->getNodeToWorldTransform().transformPoint(&position);
    return position;
}
}  // namespace

TEST_CASE("glTF: a scene with one mesh becomes one renderer with the transforms of all parents")
{
    Model model;
    REQUIRE(model.load(GltfTestModel::writeStaticModel()));
    CHECK_FALSE(model.nodes.keepHierarchy);
    REQUIRE(model.nodes.nodes.size() == 1);
    CHECK(model.nodes.nodes[0]->id == "box");
    REQUIRE(model.meshes.meshDatas.size() == 1);

    const auto& mesh = *model.meshes.meshDatas[0];
    AABB aabb;
    for (size_t i = 0; i < mesh.vertex.size(); i += mesh.vertexSizeInFloat)
    {
        Vec3 position(&mesh.vertex[i]);
        aabb.updateMinMax(&position, 1);
    }
    checkNear(aabb._min, Vec3(9, 4, -1));
    checkNear(aabb._max, Vec3(11, 6, 1));

    // The last one is the default material.
    REQUIRE(model.materials.materials.size() == 2);
    const auto* texture = model.materials.materials[0].getTextureData(NTextureData::Usage::Diffuse);
    REQUIRE(texture);
    CHECK(texture->filename.ends_with("/gltf test texture.png"));
    CHECK(texture->wrapS == rhi::SamplerAddressMode::CLAMP);
    CHECK(texture->wrapT == rhi::SamplerAddressMode::MIRROR);
}

TEST_CASE("glTF: node animation")
{
    const auto path = GltfTestModel::writeNodeAnimation();
    Animation3DData data;
    REQUIRE(GltfLoader::loadAnimationData(data, path, "work"));
    CHECK(data._totalTime == doctest::Approx(2.0f));
    CHECK(data._translationStep.contains("hook"));
    CHECK_FALSE(data._rotationStep.contains("arm"));
    // The channels which are not animated keep the rest pose.
    REQUIRE(data._translationKeys["arm"].size() == 1);
    checkNear(data._translationKeys["arm"][0]._key, Vec3(0, 2, 0));

    CHECK_FALSE(GltfLoader::loadAnimationData(data, path, "unknown"));
    CHECK_FALSE(GltfLoader::loadAnimationData(data, GltfTestModel::writeNodeAnimation("CUBICSPLINE")));

    // The unit tests have no graphics device, so the nodes are created without their meshes.
    Model model;
    REQUIRE(model.load(GltfTestModel::writeNodeAnimation()));
    CHECK(model.nodes.keepHierarchy);
    auto* root = Node::create();
    for (const auto* node : model.nodes.nodes)
        addNodes(root, *node);
    checkNear(worldPosition(root, "hook"), Vec3(3, 2, 0));

    auto* animation = Animation3D::create(path);
    REQUIRE(animation);
    auto* animate = Animate3D::create(animation);
    animate->setQuality(Animate3DQuality::QUALITY_HIGH);
    animate->startWithTarget(root);
    animate->update(0.0f);
    checkNear(worldPosition(root, "arm"), Vec3(0, 2, 0));
    checkNear(worldPosition(root, "hook"), Vec3(3, 2, 0));
    animate->update(0.25f);
    checkNear(worldPosition(root, "hook"), Vec3(3 * sqrtf(0.5f), 2 + 3 * sqrtf(0.5f), 0));
    animate->update(0.5f);
    checkNear(worldPosition(root, "hook"), Vec3(0, 3, 0));
    animate->stop();
}

TEST_CASE("glTF: skinned mesh with a node which is attached to a joint")
{
    const auto path = GltfTestModel::writeSkinnedModel();
    Model model;
    REQUIRE(model.load(path));
    REQUIRE(model.nodes.nodes.size() == 1);
    REQUIRE(model.nodes.nodes[0]->modelNodeDatas.size() == 1);
    CHECK(model.nodes.nodes[0]->modelNodeDatas[0]->bones == std::vector<std::string>{"shoulder", "elbow"});
    // The mesh shaders need texture coordinates and a texture, even if the model has none.
    CHECK(model.meshes.meshDatas[0]->vertexSizeInFloat == 16);
    CHECK(model.meshes.meshDatas[1]->vertexSizeInFloat == 8);
    const auto* material = model.materials.getMaterialData(model.nodes.nodes[0]->modelNodeDatas[0]->materialId);
    REQUIRE(material);
    CHECK(material->getTextureData(NTextureData::Usage::Diffuse));
    REQUIRE(model.nodes.skeleton.size() == 1);
    const auto* armature = model.nodes.skeleton[0];
    CHECK(armature->id == "armature");
    REQUIRE(armature->children.size() == 1);
    REQUIRE(armature->children[0]->children.size() == 1);
    REQUIRE(armature->children[0]->children[0]->attachedNodes.size() == 1);
    CHECK(armature->children[0]->children[0]->attachedNodes[0]->id == "sword");
}

TEST_CASE("glTF: materials")
{
    auto load = [](Model& model, std::string_view material) {
        REQUIRE(model.load(GltfTestModel::writeMaterial("gltf_material.gltf", material)));
        REQUIRE(model.materials.materials.size() == 2);
        return model.materials.materials[0];
    };
    const std::string holes = "\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0},";

    SUBCASE("opaque materials ignore alpha")
    {
        Model model;
        const auto material = load(model, holes + "\"baseColorFactor\":[1,0.5,0,0.3]}");
        // The factors are linear.
        CHECK(material.baseColor.x == doctest::Approx(1.0f));
        CHECK(material.baseColor.y == doctest::Approx(0.7354f).epsilon(0.001f));
        CHECK(material.baseColor.z == doctest::Approx(0.0f));
        CHECK(material.baseColor.w == 1.0f);
        CHECK_FALSE(material.transparent);
        CHECK_FALSE(material.doubleSided);
        CHECK(material.alphaCutoff == 0.0f);
        const auto* texture = material.getTextureData(NTextureData::Usage::Diffuse);
        REQUIRE(texture);
        CHECK(texture->straightAlpha);
        CHECK(texture->ignoreAlpha);
        // Position, normal, texture coordinates.
        CHECK(model.meshes.meshDatas[0]->vertexSizeInFloat == 8);
    }
    SUBCASE("blend")
    {
        Model model;
        const auto material =
            load(model, holes + "\"baseColorFactor\":[1,1,1,0.3]},\"alphaMode\":\"BLEND\",\"doubleSided\":true");
        CHECK(material.transparent);
        CHECK(material.doubleSided);
        CHECK(material.baseColor.w == doctest::Approx(0.3f));
        CHECK_FALSE(material.getTextureData(NTextureData::Usage::Diffuse)->ignoreAlpha);
    }
    SUBCASE("mask")
    {
        Model model;
        const auto material =
            load(model, holes + "\"baseColorFactor\":[1,1,1,0.5]},\"alphaMode\":\"MASK\",\"alphaCutoff\":0.4");
        CHECK_FALSE(material.transparent);
        CHECK(material.baseColor.w == 1.0f);
        CHECK(material.alphaCutoff == doctest::Approx(0.8f));
        CHECK_FALSE(material.getTextureData(NTextureData::Usage::Diffuse)->ignoreAlpha);
    }
    SUBCASE("normal map")
    {
        Model model;
        const auto material = load(model, "\"normalTexture\":{\"index\":1}");
        CHECK(material.getTextureData(NTextureData::Usage::Normal));
        const auto& mesh = *model.meshes.meshDatas[0];
        REQUIRE(mesh.vertexSizeInFloat == 14);
        REQUIRE(mesh.attribs.size() == 5);
        CHECK(mesh.attribs[2].vertexAttrib == MeshVertexAttribute::TANGENT);
        CHECK(mesh.attribs[3].vertexAttrib == MeshVertexAttribute::BINORMAL);
        for (size_t i = 0; i < mesh.vertex.size(); i += mesh.vertexSizeInFloat)
        {
            checkNear(Vec3(&mesh.vertex[i + 6]), Vec3(1, 0, 0));
            checkNear(Vec3(&mesh.vertex[i + 9]), Vec3(0, 1, 0));
        }
    }
    SUBCASE("invalid values")
    {
        Model model;
        for (const char* material : {"\"alphaMode\":\"GLASS\"", "\"alphaCutoff\":-1", "\"doubleSided\":1",
                                     "\"pbrMetallicRoughness\":{\"baseColorFactor\":[1,1,1]}"})
            CHECK_FALSE(model.load(GltfTestModel::writeMaterial("gltf_material.gltf", material)));
    }
}

TEST_CASE("glTF: invalid and unsupported files are rejected")
{
    CHECK_FALSE(loadText("not json"));
    CHECK_FALSE(loadText("{}"));
    CHECK_FALSE(loadText(R"({"asset":{"version":"1.0"}})"));
    CHECK_FALSE(loadText(R"({"asset":{"version":"2.0"},"extensionsRequired":["KHR_draco_mesh_compression"]})"));
    CHECK_FALSE(loadText("glTF\x02"));

    GltfTestModel box;
    box.addBox({0, 0, 0}, {1, 1, 1});
    const auto meshes = "\"meshes\":[{\"primitives\":[" + box.takePrimitive() + "]}],";
    auto loadBox      = [&](std::string_view content) {
        Model model;
        return model.load(box.write("gltf_box.gltf", meshes + std::string(content)));
    };
    CHECK(loadBox(R"("nodes":[{"mesh":0}])"));
    CHECK_FALSE(loadBox(R"("nodes":[{"mesh":1}])"));
    CHECK_FALSE(loadBox(R"("nodes":[{"mesh":0,"translation":["a",0,0]}])"));
    CHECK_FALSE(loadBox(R"("nodes":[{"mesh":0,"children":[1]},{"children":[0]}])"));
    CHECK_FALSE(loadBox(R"("nodes":[{"mesh":0,"children":[0]}])"));
    CHECK_FALSE(loadBox(R"("nodes":[{"children":[2]},{"children":[2]},{"mesh":0}])"));
    CHECK_FALSE(loadBox(R"("nodes":[{"mesh":0}],"scenes":[{"nodes":[1]}])"));
    CHECK_FALSE(loadBox(R"("nodes":[{"mesh":0,"skin":0}],"skins":[{"joints":[0]}])"));

    std::string nodes  = R"("nodes":[{"mesh":0})";
    std::string joints = "0";
    for (int i = 1; i <= 60; ++i)
    {
        nodes += ",{}";
        joints += "," + std::to_string(i);
    }
    CHECK_FALSE(loadBox(nodes + "],\"skins\":[{\"joints\":[" + joints + "]}]"));

    GltfTestModel outOfRange;
    const auto position = std::to_string(outOfRange.addFloats({0, 0, 0, 1, 0, 0, 0, 1, 0}, "VEC3", 3));
    const auto indices  = std::to_string(outOfRange.addShorts({0, 1, 3}, "SCALAR", 1));
    Model model;
    CHECK_FALSE(
        model.load(outOfRange.write("gltf_range.gltf",
                                    "\"meshes\":[{\"primitives\":[{\"attributes\":{"
                                    "\"POSITION\":" +
                                        position + "},\"indices\":" + indices + "}]}],\"nodes\":[{\"mesh\":0}]")));
}
