/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include <doctest.h>

#include "axmol/base/Config.h"

#if defined(AX_ENABLE_PHYSICS_3D)

#    include <algorithm>
#    include <cmath>

#    include "axmol/math/MathUtil.h"
#    include "axmol/physics/physics-3d.h"
#    include "axmol/scene/Node.h"
#    include "axmol/scene/Scene.h"

using namespace ax;

namespace
{
// Hangs a body from a fixed point with a cone-twist joint, swings it with the given angular velocity and returns the
// largest angle in degrees between the body and its rest direction
float swingAgainstCone(const TwistLimits& limits, const Vec3& angularVelocity)
{
    const Vec3 anchor(3.0f, 5.0f, -2.0f);

    auto scene = Scene::createWithPhysics();
    scene->retain();

    auto node = Node::create();
    node->setPosition3D(anchor + Vec3(0.0f, -1.0f, 0.0f));
    auto body = Rigidbody3D::create(SphereCollider3D::create(0.25f), 1.0f);
    body->setGravityScale(0.0f);
    body->setLinearVelocity(Vec3(angularVelocity.z, 0.0f, -angularVelocity.x));
    body->setAngularVelocity(angularVelocity);
    node->addComponent(body);
    auto joint = ConeTwistJoint3D::createInWorldSpace(anchor, Vec3(0.0f, -1.0f, 0.0f));
    joint->setLimits(limits);
    node->addComponent(joint);
    scene->addChild(node);
    scene->onEnter();
    REQUIRE(body->isAttached());

    // Small steps, a body overshoots the limit by up to the angle it covers in a few steps
    float largest = 0.0f;
    for (int step = 0; step < 480; ++step)
    {
        // Reaching the limit used to raise a floating point exception on a physics thread, which ends the process
        scene->getPhysicsWorld3D()->stepSimulation(1.0f / 240.0f);

        const Vec3 arm = body->getPosition() - anchor;
        REQUIRE(std::isfinite(arm.length()));
        CHECK(arm.length() == doctest::Approx(1.0f).epsilon(0.05));
        largest = std::max(largest, MathUtil::degrees(std::acos(std::clamp(-arm.y / arm.length(), -1.0f, 1.0f))));
    }

    scene->onExit();
    scene->release();
    return largest;
}
}  // namespace

TEST_SUITE("physics/3d/Joint3D")
{
    TEST_CASE("cone_twist_joint_stops_at_swing_limit")
    {
        const TwistLimits limits{30.0f, 30.0f, 40.0f};

        // Around each swing axis alone and around both at once
        for (const Vec3& velocity : {Vec3(3.0f, 0.0f, 0.0f), Vec3(0.0f, 0.0f, -3.0f), Vec3(2.0f, 0.0f, 2.0f)})
        {
            CAPTURE(velocity.x);
            CAPTURE(velocity.z);
            const float angle = swingAgainstCone(limits, velocity);
            CHECK(angle > 28.0f);
            CHECK(angle < 32.0f);
        }
    }

    TEST_CASE("cone_twist_joint_stops_at_unequal_swing_limits")
    {
        const float angle = swingAgainstCone(TwistLimits{15.0f, 45.0f, 40.0f}, Vec3(2.0f, 0.0f, 2.0f));
        CHECK(angle > 14.0f);
        CHECK(angle < 47.0f);
    }
}

#endif
