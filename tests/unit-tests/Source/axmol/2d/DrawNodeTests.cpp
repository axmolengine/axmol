/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include <doctest.h>
#include <cmath>
#include <vector>
#include "axmol/2d/DrawNode.h"

using namespace ax;

namespace
{
// gives access to the generated geometry
class TestDrawNode : public DrawNode
{
public:
    // the area which is covered by the triangles
    float filledArea() const
    {
        float area = 0.0f;
        for (size_t i = 0; i + 2 < _triangles.size(); i += 3)
        {
            const auto a = _triangles[i + 1].position - _triangles[i].position;
            const auto b = _triangles[i + 2].position - _triangles[i].position;
            area += std::fabs(a.x * b.y - a.y * b.x) * 0.5f;
        }
        return area;
    }
};

float solidPolyArea(const std::vector<Vec2>& points)
{
    TestDrawNode node;
    node.drawSolidPoly(points.data(), static_cast<unsigned int>(points.size()), Color(1.0f, 1.0f, 1.0f, 1.0f));
    return node.filledArea();
}
}  // namespace

TEST_SUITE("2d/DrawNode")
{
    // concave polygons are triangulated by poly2tri, which throws an exception for an edge without length;
    // duplicates can also hide the concave corner, then the polygon is filled like a convex one
    TEST_CASE("solid_poly_with_duplicate_points")
    {
        // an L: 20 x 20 without its upper right quarter; a triangle fan around its first point does not fill it
        // correctly
        const Vec2 a(20, 10), b(10, 10), c(10, 20), d(0, 20), e(0, 0), f(20, 0);

        SUBCASE("without_duplicates")
        {
            CHECK_EQ(solidPolyArea({a, b, c, d, e, f}), doctest::Approx(300.0f));
        }
        SUBCASE("closed_by_the_caller")
        {
            CHECK_EQ(solidPolyArea({a, b, c, d, e, f, a}), doctest::Approx(300.0f));
        }
        SUBCASE("in_the_middle")
        {
            CHECK_EQ(solidPolyArea({a, b, c, c, d, e, f}), doctest::Approx(300.0f));
        }
        SUBCASE("three_times")
        {
            CHECK_EQ(solidPolyArea({a, b, b, b, c, d, e, f}), doctest::Approx(300.0f));
        }
        SUBCASE("at_the_start")
        {
            CHECK_EQ(solidPolyArea({a, a, b, c, d, e, f}), doctest::Approx(300.0f));
        }
        SUBCASE("at_the_end")
        {
            CHECK_EQ(solidPolyArea({a, b, c, d, e, f, f}), doctest::Approx(300.0f));
        }
        SUBCASE("closed_twice_by_the_caller")
        {
            CHECK_EQ(solidPolyArea({a, b, c, d, e, f, a, a}), doctest::Approx(300.0f));
        }
        SUBCASE("every_point_twice")
        {
            CHECK_EQ(solidPolyArea({a, a, b, b, c, c, d, d, e, e, f, f}), doctest::Approx(300.0f));
        }
    }
}
