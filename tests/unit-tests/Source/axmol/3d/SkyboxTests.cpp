/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include <doctest.h>

#include <string>
#include <vector>

#include "axmol/3d/Skybox.h"
#include "axmol/platform/FileUtils.h"
#include "axmol/platform/Image.h"
#include "axmol/renderer/TextureCube.h"

using namespace ax;

namespace
{
std::string writeFaceImage(std::string_view name, int width, int height)
{
    std::vector<uint8_t> pixels(static_cast<size_t>(width * height * 4), 255);

    auto path = FileUtils::getInstance()->getWritablePath();
    path += name;

    Image image;
    REQUIRE(image.initWithRawData(pixels.data(), static_cast<ssize_t>(pixels.size()), width, height, 8));
    REQUIRE(image.saveToFile(path));
    return path;
}
}  // namespace

// The unit tests have no graphics device, so these only cover what happens before one is needed
TEST_SUITE("3d/Skybox")
{
    TEST_CASE("create_with_unusable_images")
    {
        const auto face    = writeFaceImage("skybox-face.png", 4, 4);
        const auto missing = std::string("skybox-missing.png");

        CHECK(TextureCube::create(missing, face, face, face, face, face) == nullptr);
        CHECK(TextureCube::create(face, face, face, face, face, missing) == nullptr);
        CHECK(Skybox::create(missing, face, face, face, face, face) == nullptr);
        CHECK(Skybox::create(face, face, face, face, face, missing) == nullptr);

#if !defined(_AX_DEBUG) || _AX_DEBUG == 0
        // These assert in debug builds
        const auto small     = writeFaceImage("skybox-small.png", 2, 2);
        const auto notSquare = writeFaceImage("skybox-not-square.png", 4, 2);
        CHECK(Skybox::create(face, face, face, face, face, small) == nullptr);
        CHECK(Skybox::create(face, face, face, face, face, notSquare) == nullptr);
#endif
    }

    TEST_CASE("destroy_without_texture")
    {
        auto skybox = new Skybox();
        CHECK(skybox->getReferenceCount() == 1);
        skybox->release();
    }
}
