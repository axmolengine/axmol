/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include <doctest.h>
#include "axmol/media/MediaEngine.h"

using namespace ax;

TEST_SUITE("media/MediaEngine")
{
    TEST_CASE("Tightly-packed odd-chroma 614x818 NV12 and I420")
    {
        for (auto pf : {MEVideoPixelFormat::NV12, MEVideoPixelFormat::I420})
        {
            const auto res = resolveYuv420FrameLayout({
                .pixelFormat = pf,
                .outputDim   = {614, 818},
                .videoDim    = {614, 818},
                .cbcrOffset  = 614 * 818,
                .bufferSize  = 753378,
            });
            CHECK(res.valid);
            CHECK_EQ(res.resolvedDim.x, 614);
            CHECK_EQ(res.resolvedDim.y, 818);
            CHECK_EQ(res.resolvedVideoDim.x, 614);
            CHECK_EQ(res.resolvedVideoDim.y, 818);
            CHECK_EQ(res.requiredBytes, 753378);
        }
    }

    TEST_CASE("Full-padded Exynos 614x818 (stride=640, sliceHeight=832)")
    {
        // NV12 uses raw height (818) with cbcrOffset=640*832=532480
        const auto nv12 = resolveYuv420FrameLayout({
            .pixelFormat = MEVideoPixelFormat::NV12,
            .outputDim   = {640, 818},
            .videoDim    = {614, 818},
            .cbcrOffset  = 640 * 832,
            .bufferSize  = 798720,
        });
        CHECK(nv12.valid);
        CHECK_EQ(nv12.resolvedDim.x, 640);
        CHECK_EQ(nv12.resolvedDim.y, 818);
        CHECK_EQ(nv12.resolvedVideoDim.x, 614);
        CHECK_EQ(nv12.resolvedVideoDim.y, 818);

        // I420 promotes resolvedDim.y to sliceHeight (832) so V-plane offset ((w*h)>>2) matches
        const auto i420 = resolveYuv420FrameLayout({
            .pixelFormat = MEVideoPixelFormat::I420,
            .outputDim   = {640, 818},
            .videoDim    = {614, 818},
            .cbcrOffset  = 640 * 832,
            .bufferSize  = 798720,
        });
        CHECK(i420.valid);
        CHECK_EQ(i420.resolvedDim.x, 640);
        CHECK_EQ(i420.resolvedDim.y, 832);
        CHECK_EQ(i420.resolvedVideoDim.x, 614);
        CHECK_EQ(i420.resolvedVideoDim.y, 818);
    }

    TEST_CASE("Exynos UV unpadded height/2 rows (bufferSize=794240)")
    {
        for (auto pf : {MEVideoPixelFormat::NV12, MEVideoPixelFormat::I420})
        {
            const auto nominal = resolveYuv420FrameLayout({
                .pixelFormat = pf,
                .outputDim   = {640, 818},
                .videoDim    = {614, 818},
                .cbcrOffset  = 640 * 832,
                .bufferSize  = 794240,
            });
            CHECK(nominal.valid);
            CHECK_EQ(nominal.resolvedDim.x, 640);
            CHECK_EQ(nominal.resolvedDim.y, 818);

            const auto paddedKeyHeight = resolveYuv420FrameLayout({
                .pixelFormat = pf,
                .outputDim   = {640, 832},
                .videoDim    = {614, 818},
                .cbcrOffset  = 640 * 832,
                .bufferSize  = 794240,
            });
            CHECK(paddedKeyHeight.valid);
            CHECK_EQ(paddedKeyHeight.resolvedDim.x, 640);
            CHECK_EQ(paddedKeyHeight.resolvedDim.y, 818);
        }
    }

    TEST_CASE("Reject ambiguous shorter buffers instead of guessing stride or cbcrOffset")
    {
        const auto shorterThanNominal = resolveYuv420FrameLayout({
            .pixelFormat = MEVideoPixelFormat::NV12,
            .outputDim   = {640, 818},
            .videoDim    = {614, 818},
            .cbcrOffset  = 640 * 832,
            .bufferSize  = 785280,
        });
        CHECK_FALSE(shorterThanNominal.valid);
        CHECK_EQ(shorterThanNominal.requiredBytes, 794240);

        const auto compactSizeWithPaddedMeta = resolveYuv420FrameLayout({
            .pixelFormat = MEVideoPixelFormat::NV12,
            .outputDim   = {640, 818},
            .videoDim    = {614, 818},
            .cbcrOffset  = 640 * 832,
            .bufferSize  = 753378,
        });
        CHECK_FALSE(compactSizeWithPaddedMeta.valid);
        CHECK_EQ(compactSizeWithPaddedMeta.requiredBytes, 794240);
    }

    TEST_CASE("Qualcomm HEVC 1920x1088 cropped to 1912x1080")
    {
        const auto res = resolveYuv420FrameLayout({
            .pixelFormat = MEVideoPixelFormat::NV12,
            .outputDim   = {1920, 1088},
            .videoDim    = {1912, 1080},
            .cbcrOffset  = 1920 * 1088,
            .bufferSize  = 3133440,
        });
        CHECK(res.valid);
        CHECK_EQ(res.resolvedDim.x, 1920);
        CHECK_EQ(res.resolvedDim.y, 1088);
        CHECK_EQ(res.resolvedVideoDim.x, 1912);
        CHECK_EQ(res.resolvedVideoDim.y, 1080);
    }

    TEST_CASE("Invalid, detached-surface, and truncated buffers")
    {
        // Detached surface 1-byte placeholder
        const auto detached = resolveYuv420FrameLayout({
            .pixelFormat = MEVideoPixelFormat::NV12,
            .outputDim   = {1920, 1088},
            .videoDim    = {1912, 1080},
            .cbcrOffset  = 1920 * 1088,
            .bufferSize  = 1,
        });
        CHECK_FALSE(detached.valid);
        CHECK_EQ(detached.requiredBytes, 3133440);

        // 0-byte buffer
        CHECK_FALSE(resolveYuv420FrameLayout({
                                                 .pixelFormat = MEVideoPixelFormat::NV12,
                                                 .outputDim   = {640, 818},
                                                 .videoDim    = {614, 818},
                                                 .cbcrOffset  = 640 * 832,
                                                 .bufferSize  = 0,
                                             })
                        .valid);

        // Half-frame truncated buffer
        CHECK_FALSE(resolveYuv420FrameLayout({
                                                 .pixelFormat = MEVideoPixelFormat::NV12,
                                                 .outputDim   = {640, 818},
                                                 .videoDim    = {614, 818},
                                                 .cbcrOffset  = 640 * 832,
                                                 .bufferSize  = 500000,
                                             })
                        .valid);

        // Negative cbcrOffset
        CHECK_FALSE(resolveYuv420FrameLayout({
                                                 .pixelFormat = MEVideoPixelFormat::NV12,
                                                 .outputDim   = {614, 818},
                                                 .videoDim    = {614, 818},
                                                 .cbcrOffset  = -1,
                                                 .bufferSize  = 753378,
                                             })
                        .valid);

        // Unsupported pixel formats
        CHECK_FALSE(resolveYuv420FrameLayout({
                                                 .pixelFormat = MEVideoPixelFormat::INVALID,
                                                 .outputDim   = {640, 480},
                                                 .videoDim    = {640, 480},
                                                 .cbcrOffset  = 640 * 480,
                                                 .bufferSize  = 640 * 480 * 3 / 2,
                                             })
                        .valid);
        CHECK_FALSE(resolveYuv420FrameLayout({
                                                 .pixelFormat = MEVideoPixelFormat::RGB32,
                                                 .outputDim   = {640, 480},
                                                 .videoDim    = {640, 480},
                                                 .cbcrOffset  = 640 * 480,
                                                 .bufferSize  = 640 * 480 * 4,
                                             })
                        .valid);

        // Dimensions < 2
        CHECK_FALSE(resolveYuv420FrameLayout({
                                                 .pixelFormat = MEVideoPixelFormat::NV12,
                                                 .outputDim   = {1, 818},
                                                 .videoDim    = {1, 818},
                                                 .cbcrOffset  = 818,
                                                 .bufferSize  = 4096,
                                             })
                        .valid);
        CHECK_FALSE(resolveYuv420FrameLayout({
                                                 .pixelFormat = MEVideoPixelFormat::NV12,
                                                 .outputDim   = {614, 1},
                                                 .videoDim    = {614, 1},
                                                 .cbcrOffset  = 614,
                                                 .bufferSize  = 4096,
                                             })
                        .valid);

        // videoDim > resolvedDim is clamped
        const auto clamped = resolveYuv420FrameLayout({
            .pixelFormat = MEVideoPixelFormat::NV12,
            .outputDim   = {640, 818},
            .videoDim    = {999, 999},
            .cbcrOffset  = 640 * 818,
            .bufferSize  = 785280,
        });
        CHECK(clamped.valid);
        CHECK_EQ(clamped.resolvedVideoDim.x, 640);
        CHECK_EQ(clamped.resolvedVideoDim.y, 818);
    }
}
