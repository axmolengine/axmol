/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include <doctest.h>

#include <vector>

#include "axmol/3d/MeshInstances.h"
#include "axmol/3d/MeshRenderer.h"
#include "axmol/base/RefPtr.h"
#include "axmol/rhi/GraphicsCore.h"
#include "axmol/scene/Node.h"

using namespace ax;

namespace
{
RefPtr<Node> makeCopy(float x = 0.0f)
{
    RefPtr<Node> node(Node::create());
    node->setPosition3D(Vec3(x, 0.0f, 0.0f));
    return node;
}

RefPtr<MeshRenderer> makeModel()
{
    RefPtr<MeshRenderer> model(MeshRenderer::create());
    model->enableInstancing(4);
    return model;
}
}  // namespace

TEST_SUITE("3d/MeshInstances")
{
    TEST_CASE("a_node_is_a_copy_only_once")
    {
        auto model = makeModel();
        auto copy  = makeCopy();

        model->addInstanceChild(copy.get());
        model->addInstanceChild(copy.get());
        CHECK_EQ(1, model->getInstanceChildCount());
        CHECK(copy->getParent() == model.get());

        model->removeInstanceChild(copy.get());
        model->removeInstanceChild(copy.get());
        CHECK_EQ(0, model->getInstanceChildCount());
        CHECK(copy->getParent() == nullptr);

        model->addInstanceChild(copy.get());
        CHECK_EQ(1, model->getInstanceChildCount());
    }

    TEST_CASE("active_copies_are_children_too")
    {
        auto model = makeModel();
        auto copy  = makeCopy();

        model->addInstanceChild(copy.get(), true);
        CHECK_EQ(1, model->getChildrenCount());

        model->removeInstanceChild(copy.get());
        CHECK_EQ(0, model->getChildrenCount());
        CHECK_EQ(0, model->getInstanceChildCount());
        CHECK(copy->getParent() == nullptr);
    }

    TEST_CASE("copies_outlive_their_model")
    {
        auto passive = makeCopy();
        auto active  = makeCopy();
        {
            RefPtr<MeshRenderer> model(new MeshRenderer(), tlx::adopt_object);
            model->enableInstancing(4);
            model->addInstanceChild(passive.get());
            model->addInstanceChild(active.get(), true);
        }
        CHECK(passive->getParent() == nullptr);
        CHECK(active->getParent() == nullptr);
    }

    TEST_CASE("removing_keeps_the_others")
    {
        RefPtr<MeshInstances> instances(new MeshInstances(), tlx::adopt_object);
        std::vector<RefPtr<Node>> nodes;
        for (int i = 0; i < 4; ++i)
        {
            nodes.push_back(makeCopy());
            CHECK(instances->add(nodes.back().get()));
        }

        CHECK(instances->remove(nodes[1].get()));
        CHECK_FALSE(instances->remove(nodes[1].get()));
        CHECK_EQ(3, instances->getCount());
        CHECK(instances->contains(nodes[0].get()));
        CHECK_FALSE(instances->contains(nodes[1].get()));
        CHECK(instances->contains(nodes[2].get()));
        CHECK(instances->contains(nodes[3].get()));

        // the last one has moved, and has to be found where it is now
        CHECK(instances->remove(nodes[3].get()));
        CHECK(instances->remove(nodes[0].get()));
        CHECK(instances->remove(nodes[2].get()));
        CHECK_EQ(0, instances->getCount());
    }

    TEST_CASE("copies_outside_of_the_view_are_left_out")
    {
        if (!rhi::GraphicsCore::device())
        {
            WARN("The buffers of the copies require an active RHI driver; skipping this environment.");
            return;
        }

        RefPtr<MeshInstances> instances(new MeshInstances(), tlx::adopt_object);
        instances->setBounds(AABB(Vec3(-0.1f, -0.1f, -0.1f), Vec3(0.1f, 0.1f, 0.1f)));
        auto inside  = makeCopy(0.0f);
        auto edge    = makeCopy(1.05f);
        auto outside = makeCopy(2.0f);
        for (auto* node : {inside.get(), edge.get(), outside.get()})
            instances->add(node);

        // with an identity matrix, the view goes from -1 to 1
        instances->prepare(Mat4::identity, Mat4::identity);
        CHECK_EQ(3, instances->getDrawCount());

        instances->setCulling(true);
        instances->prepare(Mat4::identity, Mat4::identity);
        CHECK_EQ(2, instances->getDrawCount());

        // another view of the same frame has its own buffer
        auto* buffer = instances->getBuffer();
        Mat4 other;
        Mat4::createTranslation(Vec3(-2.0f, 0.0f, 0.0f), &other);
        instances->prepare(other, Mat4::identity);
        CHECK_EQ(2, instances->getDrawCount());
        CHECK(instances->getBuffer() != buffer);

        Mat4::createTranslation(Vec3(50.0f, 0.0f, 0.0f), &other);
        instances->prepare(other, Mat4::identity);
        CHECK_EQ(0, instances->getDrawCount());

        instances->prepare(Mat4::identity, Mat4::identity);
        CHECK_EQ(2, instances->getDrawCount());
        CHECK(instances->getBuffer() == buffer);
    }

    TEST_CASE("there_is_room_for_more_after_shrinking_to_nothing")
    {
        auto model = makeModel();
        model->shrinkToFitInstances();
        std::vector<RefPtr<Node>> nodes;
        for (int i = 0; i < 10; ++i)
        {
            nodes.push_back(makeCopy());
            model->addInstanceChild(nodes.back().get());
        }
        CHECK_EQ(10, model->getInstanceChildCount());

        model->removeAllInstanceChildren();
        CHECK_EQ(0, model->getInstanceChildCount());
        for (const auto& node : nodes)
            CHECK(node->getParent() == nullptr);
    }
}
