/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include <doctest.h>

#include "axmol/base/Config.h"

#if defined(AX_ENABLE_PHYSICS_3D)

#    include <array>

#    include "axmol/physics/physics-3d.h"
#    include "axmol/scene/Node.h"
#    include "axmol/scene/Scene.h"

using namespace ax;

TEST_SUITE("physics/3d/Collider3D")
{
    // This has to be the first test that uses 3D physics, since it checks what happens before any physics world exists
    TEST_CASE("create_before_any_physics_world")
    {
        const std::array<Vec3, 4> points{Vec3(0.0f, 0.0f, 0.0f), Vec3(1.0f, 0.0f, 0.0f), Vec3(0.0f, 1.0f, 0.0f),
                                         Vec3(0.0f, 0.0f, 1.0f)};
        const std::array<Vec3, 3> triangle{Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f, 0.0f, 1.0f), Vec3(1.0f, 0.0f, 0.0f)};
        const std::array<float, 16> heights{};

        auto box    = BoxCollider3D::create(Vec3(10.0f, 1.0f, 10.0f));
        auto sphere = SphereCollider3D::create(0.5f);
        CHECK(box != nullptr);
        CHECK(sphere != nullptr);
        CHECK(CylinderCollider3D::create(0.5f, 1.0f) != nullptr);
        CHECK(CapsuleCollider3D::create(0.5f, 1.0f) != nullptr);
        CHECK(ConvexCollider3D::create(points) != nullptr);
        CHECK(MeshCollider3D::create(triangle) != nullptr);
        CHECK(HeightFieldCollider3D::create(4, 4, heights, 1.0f, 0.0f, 1.0f, false, false) != nullptr);
        CHECK(CompoundCollider3D::create({{sphere, Mat4::identity}}) != nullptr);

        // They must also work in a world that is created later
        auto floor = Node::create();
        floor->addComponent(box);
        auto ball = Node::create();
        ball->setPosition3D(Vec3(0.0f, 3.0f, 0.0f));
        auto body = Rigidbody3D::create(sphere, 1.0f);
        ball->addComponent(body);

        auto scene = Scene::createWithPhysics();
        REQUIRE(scene != nullptr);
        scene->retain();
        scene->addChild(floor);
        scene->addChild(ball);
        scene->onEnter();
        REQUIRE(body->isAttached());

        for (int step = 0; step < 180; ++step)
            scene->getPhysicsWorld3D()->stepSimulation(1.0f / 60.0f);

        // The ball falls, and comes to rest on top of the floor
        CHECK(body->getPosition().y == doctest::Approx(1.0f).epsilon(0.05));

        scene->onExit();
        scene->release();
    }
}

#endif  // defined(AX_ENABLE_PHYSICS_3D)
