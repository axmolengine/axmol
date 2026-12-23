/****************************************************************************
 Copyright (c) 2019-present Axmol Engine contributors (see AUTHORS.md).

 https://axmol.dev/

 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in
 all copies or substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 THE SOFTWARE.
 ****************************************************************************/

#include "MediaEngine.h"

#include <algorithm>
#include <cstdint>

#if defined(WINAPI_FAMILY)
#    if WINAPI_FAMILY == WINAPI_FAMILY_DESKTOP_APP && !defined(AXME_USE_IMFME)
#        include "media/WmfMediaEngine.h"
#    else
#        include "media/MfMediaEngine.h"
#    endif
#elif defined(__APPLE__)
#    include "media/AvfMediaEngine.h"
#elif defined(__ANDROID__)
#    include "media/AndroidMediaEngine.h"
#endif

#if defined(AX_ENABLE_VLC_MEDIA)
#    include "media/VlcMediaEngine.h"
#endif

namespace axstd
{
// static_pointer_cast overload for std::shared_ptr
using std::static_pointer_cast;

// static_pointer_cast overload for std::unique_ptr
template <class T, class U>
std::unique_ptr<T> static_pointer_cast(std::unique_ptr<U>&& r)
{
    (void)static_cast<T*>(static_cast<U*>(0));

    typedef typename std::unique_ptr<T>::element_type E;

    return std::unique_ptr<T>(static_cast<E*>(r.release()));
}

}  // namespace axstd

namespace ax
{

MEYuv420LayoutResult resolveYuv420FrameLayout(const MEYuv420LayoutInput& input)
{
    MEYuv420LayoutResult result;
    if ((input.pixelFormat != MEVideoPixelFormat::NV12 && input.pixelFormat != MEVideoPixelFormat::I420) ||
        input.cbcrOffset < 0)
        return result;

    auto calcRequired = [](int w, int h, int64_t cbcrOff, MEVideoPixelFormat pf) -> int64_t {
        if (w < 2 || h < 2 || w > 32768 || h > 32768 || cbcrOff < 0)
            return -1;
        const int64_t yBytes      = int64_t{w} * h;
        const int64_t chromaPlane = int64_t{w / 2} * (h / 2);
        // MediaPlayer starts I420's V plane at CbCr + yBytes/4; NV12 reads interleaved UV.
        const int64_t uvBytes = chromaPlane + (pf == MEVideoPixelFormat::I420 ? (yBytes >> 2) : chromaPlane);
        return (std::max)(yBytes, cbcrOff + uvBytes);
    };

    auto tryCandidate = [&](int w, int h, int64_t cbcrOff, int64_t* outReq = nullptr) -> bool {
        const int64_t req = calcRequired(w, h, cbcrOff, input.pixelFormat);
        if (outReq)
            *outReq = req;
        if (req <= 0 || static_cast<int64_t>(input.bufferSize) < req)
            return false;

        result.valid = true;
        result.resolvedDim.set(w, h);
        result.cbcrOffset    = cbcrOff;
        result.requiredBytes = req;

        const int vidW = input.videoDim.x > 0 ? std::clamp(input.videoDim.x, 1, w) : w;
        const int vidH = input.videoDim.y > 0 ? std::clamp(input.videoDim.y, 1, h) : h;
        result.resolvedVideoDim.set(vidW, vidH);
        return true;
    };

    // 0. I420 full-sliceHeight exact match so MediaPlayer's V-plane offset ((w * h) >> 2) aligns.
    if (input.pixelFormat == MEVideoPixelFormat::I420 && input.outputDim.x >= 2 && input.cbcrOffset > 0 &&
        (input.cbcrOffset % input.outputDim.x) == 0)
    {
        const int64_t sliceH64 = input.cbcrOffset / input.outputDim.x;
        if (sliceH64 > input.outputDim.y && sliceH64 <= 32768)
        {
            if (tryCandidate(input.outputDim.x, static_cast<int>(sliceH64), input.cbcrOffset))
                return result;
        }
    }

    // 1. Nominal (outputDim.x, outputDim.y, cbcrOffset).
    int64_t nominalReq = -1;
    if (tryCandidate(input.outputDim.x, input.outputDim.y, input.cbcrOffset, &nominalReq))
        return result;

    // 2. Padded KEY_HEIGHT where UV plane only carries videoDim.y / 2 rows.
    if (input.videoDim.y >= 2 && input.videoDim.y < input.outputDim.y)
    {
        if (tryCandidate(input.outputDim.x, input.videoDim.y, input.cbcrOffset))
            return result;
    }

    result.requiredBytes = nominalReq > 0 ? nominalReq : 0;
    return result;
}

std::unique_ptr<MediaEngineFactory> MediaEngineFactory::create()
{
#if defined(WINAPI_FAMILY)
#    if WINAPI_FAMILY == WINAPI_FAMILY_DESKTOP_APP && !defined(AXME_USE_IMFME)
#        if defined(AX_ENABLE_MFMEDIA)
    return axstd::static_pointer_cast<MediaEngineFactory>(std::make_unique<WmfMediaEngineFactory>());
#        elif defined(AX_ENABLE_VLC_MEDIA)
    return axstd::static_pointer_cast<MediaEngineFactory>(std::make_unique<VlcMediaEngineFactory>());
#        endif
#    else
    return axstd::static_pointer_cast<MediaEngineFactory>(std::make_unique<MfMediaEngineFactory>());
#    endif
#elif defined(__APPLE__)
    return axstd::static_pointer_cast<MediaEngineFactory>(std::make_unique<AvfMediaEngineFactory>());
#elif defined(__ANDROID__)
    return axstd::static_pointer_cast<MediaEngineFactory>(std::make_unique<AndroidMediaEngineFactory>());
#elif defined(__linux__) && defined(AX_ENABLE_VLC_MEDIA)
    return axstd::static_pointer_cast<MediaEngineFactory>(std::make_unique<VlcMediaEngineFactory>());
#else
    return nullptr;
#endif
}

}
