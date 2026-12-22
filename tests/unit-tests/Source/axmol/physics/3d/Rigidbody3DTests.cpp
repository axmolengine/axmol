/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include <doctest.h>

#include "axmol/base/Config.h"

#if defined(AX_ENABLE_PHYSICS_3D)

#    include <chrono>
#    include <cmath>
#    include <functional>
#    include <future>
#    include <memory>
#    include <thread>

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
    const float dot =
        actual.x * expected.x + actual.y * expected.y + actual.z * expected.z + actual.w * expected.w;
    CHECK(std::abs(dot) == doctest::Approx(1.0f));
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
}

#endif  // defined(AX_ENABLE_PHYSICS_3D)
