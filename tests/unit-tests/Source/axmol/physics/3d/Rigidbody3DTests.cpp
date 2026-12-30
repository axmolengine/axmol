/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include <doctest.h>

#include "axmol/base/Config.h"

#if defined(AX_ENABLE_PHYSICS_3D)

#    include <algorithm>
#    include <chrono>
#    include <cmath>
#    include <functional>
#    include <future>
#    include <memory>
#    include <thread>
#    include <vector>

#    include "axmol/physics/physics-3d.h"
#    include "axmol/scene/Node.h"
#    include "axmol/scene/Scene.h"

using namespace ax;

namespace
{
// Runs fn on a worker thread and reports whether it returned in time, so a self-deadlock shows up as a
// failed check instead of hanging the whole test run. fn must not capture locals by reference.
bool returnsInTime(std::function<void()> fn)
{
    auto done   = std::make_shared<std::promise<void>>();
    auto future = done->get_future();
    std::thread([done, fn = std::move(fn)] {
        fn();
        done->set_value();
    }).detach();
    return future.wait_for(std::chrono::seconds(5)) == std::future_status::ready;
}

bool isBodyActive(const Rigidbody3D* body)
{
    return body->getWorld()->internalHandle().GetBodyInterface().IsActive(body->internalHandle());
}

void checkPosition(const Rigidbody3D* body, const Vec3& expected)
{
    const auto actual = body->getPosition();
    CHECK(actual.x == doctest::Approx(expected.x));
    CHECK(actual.y == doctest::Approx(expected.y));
    CHECK(actual.z == doctest::Approx(expected.z));
}

void checkRotation(const Rigidbody3D* body, const Quat& expected)
{
    // q and -q describe the same rotation
    const auto actual = body->getRotation();
    const float dot   = actual.x * expected.x + actual.y * expected.y + actual.z * expected.z + actual.w * expected.w;
    CHECK(std::abs(dot) == doctest::Approx(1.0f));
}

// Rolls a ball along a flat mesh made of square tiles with internal edge removal enabled, either before or after the
// body is attached to the world, and returns how far it rises above the surface
float rollOverFlatMesh(bool enableWhenAttached)
{
    constexpr float radius = 0.4f;
    constexpr float speed  = 5.0f;

    std::vector<Vec3> triangles;
    for (int i = 0; i < 10; ++i)
    {
        const float left = i * 2.0f - 1.0f, right = left + 2.0f;
        const Vec3 farLeft(left, 0.0f, -1.0f), farRight(right, 0.0f, -1.0f);
        const Vec3 nearLeft(left, 0.0f, 1.0f), nearRight(right, 0.0f, 1.0f);
        triangles.insert(triangles.end(), {farLeft, nearLeft, nearRight, farLeft, nearRight, farRight});
    }

    auto scene = Scene::createWithPhysics();
    scene->retain();

    auto floor = Node::create();
    floor->addComponent(MeshCollider3D::create(triangles));
    scene->addChild(floor);

    auto ball = Node::create();
    ball->setPosition3D(Vec3(0.0f, radius, 0.0f));
    auto body = Rigidbody3D::create(SphereCollider3D::create(radius), 1.0f);
    body->setInternalEdgeRemovalEnabled(!enableWhenAttached);
    body->setLinearVelocity(Vec3(speed, 0.0f, 0.0f));
    body->setAngularVelocity(Vec3(0.0f, 0.0f, -speed / radius));
    ball->addComponent(body);
    scene->addChild(ball);
    scene->onEnter();
    REQUIRE(body->isAttached());
    if (enableWhenAttached)
        body->setInternalEdgeRemovalEnabled(true);

    float highest = 0.0f;
    for (int step = 0; step < 180; ++step)
    {
        scene->getPhysicsWorld3D()->stepSimulation(1.0f / 60.0f);
        highest = std::max(highest, body->getPosition().y - radius);
    }

    // It must have crossed several tiles, without falling off the end
    const auto position = body->getPosition();
    CHECK(position.x > 10.0f);
    CHECK(position.x < 19.0f);

    scene->onExit();
    scene->release();
    return highest;
}
}  // namespace

TEST_SUITE("physics/3d/Rigidbody3D")
{
    TEST_CASE("set_position_and_rotation_on_attached_body")
    {
        const Vec3 startPos(1.0f, 2.0f, 3.0f);
        const Vec3 newPos(-4.0f, 5.0f, 6.0f);
        const Quat startRot(Vec3(0.0f, 1.0f, 0.0f), 0.5f);
        const Quat newRot(Vec3(1.0f, 0.0f, 0.0f), 1.0f);

        auto scene = Scene::createWithPhysics();
        REQUIRE(scene != nullptr);
        // Released at the end only: after a deadlock the body stays locked and must not be destroyed.
        scene->retain();

        auto node = Node::create();
        node->setPosition3D(startPos);
        node->setRotationQuat(startRot);
        auto body = Rigidbody3D::create(BoxCollider3D::create(Vec3(1.0f, 1.0f, 1.0f)), 1.0f);
        node->addComponent(body);
        scene->addChild(node);
        scene->onEnter();

        REQUIRE(body->isAttached());
        checkPosition(body, startPos);
        checkRotation(body, startRot);

        // Each setter must return and keep the other half of the transform.
        REQUIRE(returnsInTime([body, newPos] { body->setPosition(newPos); }));
        checkPosition(body, newPos);
        checkRotation(body, startRot);

        REQUIRE(returnsInTime([body, newRot] { body->setRotation(newRot); }));
        checkPosition(body, newPos);
        checkRotation(body, newRot);

        // Only a teleport wakes up a sleeping body.
        body->setActive(false);
        REQUIRE_FALSE(isBodyActive(body));
        REQUIRE(returnsInTime([body, startPos] { body->setPosition(startPos, false); }));
        REQUIRE(returnsInTime([body, startRot] { body->setRotation(startRot, false); }));
        CHECK_FALSE(isBodyActive(body));

        REQUIRE(returnsInTime([body, newPos] { body->setPosition(newPos, true); }));
        CHECK(isBodyActive(body));

        body->setActive(false);
        REQUIRE(returnsInTime([body, newRot] { body->setRotation(newRot, true); }));
        CHECK(isBodyActive(body));
        checkPosition(body, newPos);
        checkRotation(body, newRot);

        scene->onExit();
        scene->release();
    }

    TEST_CASE("internal_edge_removal_is_off_by_default")
    {
        auto scene = Scene::createWithPhysics();
        REQUIRE(scene != nullptr);
        scene->retain();

        auto body = Rigidbody3D::create(SphereCollider3D::create(0.5f), 1.0f);
        CHECK_FALSE(body->isInternalEdgeRemovalEnabled());

        body->setInternalEdgeRemovalEnabled(true);
        CHECK(body->isInternalEdgeRemovalEnabled());

        body->setInternalEdgeRemovalEnabled(false);
        CHECK_FALSE(body->isInternalEdgeRemovalEnabled());

        scene->release();
    }

    TEST_CASE("internal_edge_removal_on_flat_mesh")
    {
        SUBCASE("enabled before the body is attached")
        {
            CHECK(rollOverFlatMesh(false) < 0.001f);
        }

        SUBCASE("enabled while the body is attached")
        {
            CHECK(rollOverFlatMesh(true) < 0.001f);
        }
    }
}

#endif  // defined(AX_ENABLE_PHYSICS_3D)
