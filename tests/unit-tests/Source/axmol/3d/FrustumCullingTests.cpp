#include <doctest.h>

#include <vector>

#include "axmol/3d/Bundle3DData.h"
#include "axmol/3d/Mesh.h"
#include "axmol/3d/MeshSkin.h"
#include "axmol/3d/Skeleton3D.h"
#include "axmol/rhi/GraphicsCore.h"
#include "axmol/scene/Camera.h"
#include "axmol/scene/Node.h"

using namespace ax;

namespace
{
// at the origin, looking along -z, 90 degrees in both directions
SceneViewData makeView()
{
    Mat4 projection;
    Mat4::createPerspective(90.0f, 1.0f, 1.0f, 100.0f, &projection);
    return SceneViewData::fromMatrices(Mat4::identity, projection, Vec3::zero);
}

Mat4 at(float x, float y, float z)
{
    Mat4 m;
    Mat4::createTranslation(x, y, z, &m);
    return m;
}

const AABB kUnitBox(Vec3(-1, -1, -1), Vec3(1, 1, 1));
}  // namespace

TEST_CASE("Frustum culling tests boxes against every side of the view")
{
    const auto view = makeView();

    CHECK(view.isVisible(at(0, 0, -10), kUnitBox));
    CHECK_FALSE(view.isVisible(at(-20, 0, -10), kUnitBox));
    CHECK_FALSE(view.isVisible(at(20, 0, -10), kUnitBox));
    CHECK_FALSE(view.isVisible(at(0, -20, -10), kUnitBox));
    CHECK_FALSE(view.isVisible(at(0, 20, -10), kUnitBox));
    CHECK_FALSE(view.isVisible(at(0, 0, 10), kUnitBox));
    CHECK_FALSE(view.isVisible(at(0, 0, -110), kUnitBox));

    // partly inside, and around the camera
    CHECK(view.isVisible(at(10.5f, 0, -10), kUnitBox));
    CHECK(view.isVisible(at(0, 0, 0), AABB(Vec3(-500, -500, -500), Vec3(500, 500, 500))));
}

TEST_CASE("Frustum culling respects rotation and scale of the model")
{
    const auto view = makeView();
    const AABB beam(Vec3(-10, -0.1f, -0.1f), Vec3(10, 0.1f, 0.1f));

    CHECK(view.isVisible(at(18, 0, -10), beam));

    Mat4 upright = at(18, 0, -10);
    upright.rotateZ(MATH_DEG_TO_RAD(90.0f));
    CHECK_FALSE(view.isVisible(upright, beam));

    Mat4 big = at(20, 0, -10);
    big.scale(15.0f);
    CHECK(view.isVisible(big, kUnitBox));
}

TEST_CASE("Frustum culling never hides a mesh with unknown bounds")
{
    CHECK(makeView().isVisible(at(0, 0, 50), AABB()));
}

TEST_CASE("Frustum culling follows the pose of a skinned mesh")
{
    NodeData root;
    root.id = "root";
    NodeData arm;
    arm.id        = "arm";
    auto skeleton = Skeleton3D::create({&root, &arm});
    skeleton->updateBoneMatrix();
    auto skin = MeshSkin::create(skeleton, {"root", "arm"}, {Mat4::identity, Mat4::identity});

    const auto bind = skin->getPosedBounds(kUnitBox);
    CHECK(bind._min.x == doctest::Approx(-1.0f));
    CHECK(bind._max.x == doctest::Approx(1.0f));

    // the arm reaches far to the right, the root stays
    float reach[] = {15.0f, 0.0f, 0.0f};
    float turn[]  = {0.0f, 0.0f, 0.0f, 1.0f};
    float scale[] = {1.0f, 1.0f, 1.0f};
    skeleton->getBoneByName("arm")->setAnimationValue(reach, turn, scale);
    skeleton->updateBoneMatrix();

    const auto posed = skin->getPosedBounds(kUnitBox);
    CHECK(posed._min.x == doctest::Approx(-1.0f));
    CHECK(posed._max.x == doctest::Approx(16.0f));

    // left of the view in bind pose, but the arm reaches into it
    const auto view = makeView();
    CHECK_FALSE(view.isVisible(at(-20, 0, -10), kUnitBox));
    CHECK(view.isVisible(at(-20, 0, -10), posed));
}

TEST_CASE("Camera updates its frustum when the projection matrix is replaced")
{
    auto camera = Camera::create();
    camera->configurePerspective(90.0f, 1.0f, 1.0f, 100.0f);
    const AABB box(Vec3(7, -1, -11), Vec3(9, 1, -9));
    CHECK(camera->isVisibleInFrustum(&box));

    Mat4 narrow;
    Mat4::createPerspective(30.0f, 1.0f, 1.0f, 100.0f, &narrow);
    camera->setProjectionMatrix(narrow);
    CHECK_FALSE(camera->isVisibleInFrustum(&box));
}

TEST_CASE("Camera updates its frustum when it moves")
{
    auto camera = Camera::create();
    camera->configurePerspective(90.0f, 1.0f, 1.0f, 100.0f);
    const AABB box(Vec3(-1, -1, -11), Vec3(1, 1, -9));
    CHECK(camera->isVisibleInFrustum(&box));

    camera->setPosition3D(Vec3(50, 0, 0));
    CHECK_FALSE(camera->isVisibleInFrustum(&box));
}

TEST_CASE("Mesh is tested against the view of the render state")
{
    if (!rhi::GraphicsCore::device())
    {
        WARN("Mesh GPU resources require an active RHI driver; skipping this environment.");
        return;
    }

    IndexArray indices{rhi::IndexFormat::U_SHORT};
    for (uint16_t i : {0, 1, 2})
        indices.emplace_back(i);
    auto mesh = Mesh::create({-1, -1, 0, 1, -1, 0, 0, 1, 0}, {0, 0, 1, 0, 0, 1, 0, 0, 1}, {}, indices);
    REQUIRE(mesh);

    const SceneRenderState state(nullptr, nullptr, makeView());
    CHECK(mesh->isInsideView(state, at(0, 0, -10)));
    CHECK_FALSE(mesh->isInsideView(state, at(0, 0, 10)));

    // without a camera there is no view to test against
    CHECK(mesh->isInsideView(SceneRenderState{}, at(0, 0, 10)));
}
