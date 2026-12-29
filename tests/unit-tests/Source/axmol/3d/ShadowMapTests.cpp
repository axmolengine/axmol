#include <doctest.h>

#include <cmath>
#include <vector>

#include "axmol/2d/Light.h"
#include "axmol/3d/Mesh.h"
#include "axmol/3d/MeshMaterial.h"
#include "axmol/3d/MeshRenderer.h"
#include "axmol/3d/ShadowMap.h"
#include "axmol/rhi/GraphicsCore.h"
#include "axmol/scene/Camera.h"

using namespace ax;

namespace
{
SceneViewData makeView(const Vec3& position, const Vec3& target)
{
    auto camera = Camera::create();
    camera->configurePerspective(60.0f, 16.0f / 9.0f, 0.5f, 1000.0f);
    camera->setPosition3D(position);
    camera->lookAt(target);
    return SceneViewData::fromCamera(*camera);
}

Vec3 toShadow(const ShadowMap& shadow, const Vec3& p)
{
    Vec3 r;
    shadow.getWorldToShadow().transformPoint(p, &r);
    return r;
}

bool isInside(const Vec3& p)
{
    return p.x >= 0 && p.x <= 1 && p.y >= 0 && p.y <= 1 && p.z >= 0 && p.z <= 1;
}

MeshRenderer* makeTriangle()
{
    const std::vector<float> positions{0, 0, 0, 1, 0, 0, 0, 1, 0};
    const std::vector<float> normals{0, 0, 1, 0, 0, 1, 0, 0, 1};
    const std::vector<float> texCoords{0, 0, 1, 0, 0, 1};
    IndexArray indices;
    for (unsigned short i = 0; i < 3; ++i)
        indices.emplace_back(i);
    auto renderer = MeshRenderer::create();
    auto mesh     = Mesh::create(positions, normals, texCoords, indices);
    renderer->addMesh(mesh);
    renderer->setMaterial(MeshMaterial::createBuiltInMaterial(MeshMaterial::MaterialType::DIFFUSE, false));
    return renderer;
}
}  // namespace

TEST_CASE("Shadow map covers the view up to the shadow distance")
{
    const Vec3 lights[] = {{0, -1, 0}, {1, -1, 0.5f}, {-0.3f, -1, -2}, {1, 0, 0}};
    for (const auto& light : lights)
    {
        for (const auto& target : {Vec3(0, 0, 0), Vec3(20, 0, 20), Vec3(10, 30, 0)})
        {
            const Vec3 eye(10, 8, 20);
            ShadowMap shadow;
            shadow.setDistance(30);
            shadow.fit(makeView(eye, target), light);
            shadow.finishFit(-1000);

            Vec3 forward = target - eye;
            forward.normalize();
            for (const float depth : {0.5f, 10.0f, 29.9f})
                CHECK(isInside(toShadow(shadow, eye + forward * depth)));
            CHECK_FALSE(isInside(toShadow(shadow, eye + forward * 200)));
        }
    }
}

TEST_CASE("Shadow map depth grows along the light")
{
    ShadowMap shadow;
    shadow.fit(makeView({0, 5, 10}, {0, 0, 0}), {1, -2, 0});
    shadow.finishFit(-1000);
    const auto a = toShadow(shadow, {0, 0, 0});
    const auto b = toShadow(shadow, {1, -2, 0});
    CHECK(b.z > a.z);
    CHECK(b.x == doctest::Approx(a.x));
    CHECK(b.y == doctest::Approx(a.y));
}

TEST_CASE("Shadow map moves in whole texels and keeps its scale")
{
    ShadowMap shadow;
    shadow.setSize(1024);
    const Vec3 light(0.4f, -1, 0.3f);
    const Vec3 fixed(1, 0, -3);
    const Vec3 other(3, 0, -5);

    shadow.fit(makeView({0, 5, 10}, {0, 0, 0}), light);
    shadow.finishFit(-1000);
    const auto first  = toShadow(shadow, fixed);
    const auto extent = toShadow(shadow, other) - first;

    for (int i = 1; i < 20; ++i)
    {
        const Vec3 shift(0.037f * i, 0.011f * i, -0.053f * i);
        shadow.fit(makeView(Vec3(0, 5, 10) + shift, Vec3(0.2f * i, 0, 0) + shift), light);
        shadow.finishFit(-1000);
        const auto now = toShadow(shadow, fixed);
        for (const float texels : {(now.x - first.x) * 1024, (now.y - first.y) * 1024})
            CHECK(std::fabs(texels - std::round(texels)) < 0.05f);
        const auto size = toShadow(shadow, other) - now;
        CHECK(size.x == doctest::Approx(extent.x).epsilon(0.001));
        CHECK(size.y == doctest::Approx(extent.y).epsilon(0.001));
    }
}

TEST_CASE("Shadow map finds the casters between the light and the view")
{
    ShadowMap shadow;
    shadow.setDistance(20);
    shadow.fit(makeView({0, 2, 10}, {0, 0, 0}), {0, -1, 0});

    float nearest = 0;
    CHECK(shadow.canCastInto({0, 0, 0}, 1, &nearest));
    CHECK_FALSE(shadow.canCastInto({200, 0, 0}, 1, nullptr));
    CHECK(shadow.canCastInto({200, 0, 0}, 190, nullptr));
    CHECK_FALSE(shadow.canCastInto({0, -300, 0}, 1, nullptr));

    // High above, far outside of the view, but the shadow falls into it
    const Vec3 tower(0, 300, 0);
    REQUIRE(shadow.canCastInto(tower, 1, &nearest));
    shadow.finishFit(nearest);
    CHECK(isInside(toShadow(shadow, tower)));
    CHECK(isInside(toShadow(shadow, {0, 0, 0})));
}

TEST_CASE("Shadows are off by default and their settings are limited")
{
    auto light = DirectionLight::create({0, -1, 0}, Color32::white);
    CHECK_FALSE(light->isShadowEnabled());
    light->setShadowEnabled(true);
    CHECK(light->isShadowEnabled());

    auto shadow = light->getShadowMap();
    REQUIRE(shadow != nullptr);
    CHECK(light->getShadowMap() == shadow);
    shadow->setStrength(3);
    CHECK(shadow->getStrength() == 1.0f);
    shadow->setSize(0);
    CHECK(shadow->getSize() > 0);
    shadow->setDistance(-5);
    CHECK(shadow->getDistance() > 0.0f);
    CHECK(shadow->getTexture() == nullptr);
}

TEST_CASE("Only visible opaque meshes cast shadows")
{
    if (!rhi::GraphicsCore::device())
    {
        WARN("Mesh GPU resources require an active RHI driver; skipping this environment.");
        return;
    }

    auto renderer = makeTriangle();
    CHECK(renderer->isCastShadow());
    CHECK(renderer->isReceiveShadow());

    auto mesh = renderer->getMesh();
    CHECK(mesh->canCastShadow());
    mesh->setVisible(false);
    CHECK_FALSE(mesh->canCastShadow());
    mesh->setVisible(true);
    mesh->getMaterial()->setTransparent(true);
    CHECK_FALSE(mesh->canCastShadow());
    mesh->getMaterial()->setTransparent(false);
    mesh->enableInstancing(true, 1);
    CHECK_FALSE(mesh->canCastShadow());
}
