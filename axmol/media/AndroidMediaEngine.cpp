/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#if defined(__ANDROID__)
#    include "axmol/media/AndroidMediaEngine.h"
#    include "axmol/platform/android/jni/JniHelper.h"

extern "C" {
JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolMediaPlayer_nativeFireEvent(JNIEnv* env, jclass, jlong pME, int arg1)
{
    auto mediaEngine = (ax::AndroidMediaEngine*)((uintptr_t)pME);
    if (!mediaEngine)
        return;

    mediaEngine->_fireMediaEvent((ax::MEMediaEventType)arg1);
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolMediaPlayer_nativeSetDuration(JNIEnv* env,
                                                                             jclass,
                                                                             jlong pME,
                                                                             double duration)
{
    auto mediaEngine = (ax::AndroidMediaEngine*)((uintptr_t)pME);
    if (!mediaEngine)
        return;

    mediaEngine->_setDuration(duration);
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolMediaPlayer_nativeSetVideoMeta(JNIEnv* env,
                                                                              jclass,
                                                                              jlong pME,
                                                                              int outputX,
                                                                              int outputY,
                                                                              int videoX,
                                                                              int videoY,
                                                                              int cbcrOffset,
                                                                              int rotation,
                                                                              int videoPF)
{
    auto mediaEngine = (ax::AndroidMediaEngine*)((uintptr_t)pME);
    if (!mediaEngine)
        return;

    mediaEngine->_setVideoMeta(outputX, outputY, videoX, videoY, cbcrOffset, rotation, videoPF);
}

JNIEXPORT void JNICALL Java_dev_axmol_lib_AxmolMediaPlayer_nativeProcessVideoFrame(JNIEnv* env,
                                                                                   jclass,
                                                                                   jlong pME,
                                                                                   jobject sampleBuffer,
                                                                                   int sampleOffset,
                                                                                   int sampleLen,
                                                                                   jlong presentationTimeUs)
{
    auto mediaEngine = (ax::AndroidMediaEngine*)((uintptr_t)pME);
    if (!mediaEngine || !sampleBuffer || sampleOffset < 0 || sampleLen <= 0)
        return;

    const jlong capacity = env->GetDirectBufferCapacity(sampleBuffer);
    auto sampleData      = static_cast<uint8_t*>(env->GetDirectBufferAddress(sampleBuffer));
    if (sampleData != nullptr && capacity >= static_cast<jlong>(sampleOffset) + sampleLen)
        mediaEngine->_processVideoFrame(sampleData + sampleOffset, static_cast<size_t>(sampleLen), presentationTimeUs);
}
}

namespace ax
{

static const char* className = "dev.axmol.lib.AxmolMediaPlayer";

AndroidMediaEngine::AndroidMediaEngine()
{
    // Create Java MediaPlayer and take ownership of the global reference.
    // Note: JniHelper::callStaticObjectMethod returns a jobject that has been
    // promoted to a GlobalRef (via NewGlobalRef). Do NOT call NewGlobalRef again;
    // ensure DeleteGlobalRef(_mediaPlayer) is called during native teardown.
    _mediaPlayer = JniHelper::callStaticObjectMethod(className, "createMediaPlayer", (jlong)(uintptr_t)this);
}
AndroidMediaEngine::~AndroidMediaEngine()
{
    if (_mediaPlayer)
    {
        // clear callback
        JniHelper::callVoidMethod(className, "dispose", _mediaPlayer);
        JniHelper::getEnv()->DeleteGlobalRef(_mediaPlayer);
        _mediaPlayer = nullptr;
    }
}

void AndroidMediaEngine::setAutoPlay(bool bAutoPlay)
{
    if (_mediaPlayer)
        JniHelper::callVoidMethod(className, "setAutoPlay", _mediaPlayer, bAutoPlay);
}
bool AndroidMediaEngine::open(std::string_view sourceUri)
{
    return _mediaPlayer && JniHelper::callBooleanMethod(className, "open", _mediaPlayer, sourceUri);
}
bool AndroidMediaEngine::close()
{
    return _mediaPlayer && JniHelper::callBooleanMethod(className, "close", _mediaPlayer);
}
bool AndroidMediaEngine::setLoop(bool bLooping)
{
    return _mediaPlayer && JniHelper::callBooleanMethod(className, "setLoop", _mediaPlayer, bLooping);
}
bool AndroidMediaEngine::setRate(double fRate)
{
    return _mediaPlayer && JniHelper::callBooleanMethod(className, "setRate", _mediaPlayer, fRate);
}
bool AndroidMediaEngine::setVolume(double volume)
{
    if (!_mediaPlayer || !JniHelper::callBooleanMethod(className, "setVolume", _mediaPlayer, volume))
        return false;

    _volume = volume;
    return true;
}
double AndroidMediaEngine::getVolume() const
{
    return _volume;
}
bool AndroidMediaEngine::setCurrentTime(double fSeekTimeInSec)
{
    return _mediaPlayer && JniHelper::callBooleanMethod(className, "setCurrentTime", _mediaPlayer, fSeekTimeInSec);
}
bool AndroidMediaEngine::play()
{
    return _mediaPlayer && JniHelper::callBooleanMethod(className, "play", _mediaPlayer);
}
bool AndroidMediaEngine::pause()
{
    return _mediaPlayer && JniHelper::callBooleanMethod(className, "pause", _mediaPlayer);
}
bool AndroidMediaEngine::stop()
{
    return _mediaPlayer && JniHelper::callBooleanMethod(className, "stop", _mediaPlayer);
}
bool AndroidMediaEngine::isPlaybackEnded() const
{
    return _mediaPlayer && JniHelper::callBooleanMethod(className, "isPlaybackEnded", _mediaPlayer);
}
MEMediaState AndroidMediaEngine::getState() const
{
    return _mediaPlayer ? (MEMediaState)JniHelper::callIntMethod(className, "getState", _mediaPlayer)
                        : MEMediaState::Closed;
}

bool AndroidMediaEngine::transferVideoFrame()
{
    if (_mediaPlayer)
    {
        std::unique_lock<std::mutex> lck(_frameBuffer1Mtx);
        if (!_frameBuffer1.empty())
        {
            _frameBuffer2.swap(_frameBuffer1);
            auto& buffer          = _frameBuffer2;
            const auto outputDim  = _outputDim;
            const auto videoDim   = _videoDim;
            const auto cbcrOffset = _cbcrOffset;
            const auto rotation    = _videoRotation;
            const auto pf          = static_cast<ax::MEVideoPixelFormat>(_videoPF);
            const auto metaVersion = _metaVersion;
            lck.unlock();  // Upload without holding the producer lock.

            const auto layout = resolveYuv420FrameLayout({pf, outputDim, videoDim, cbcrOffset, buffer.size()});
            if (!layout.valid)
            {
                if (_lastLoggedSkipVersion != metaVersion)
                {
                    _lastLoggedSkipVersion = metaVersion;
                    AXLOGW(
                        "AndroidMediaEngine: skipping video frame (pf={}, bufferSize={}, outputDim={}x{}, "
                        "videoDim={}x{}, cbcrOffset={}, required={})",
                        static_cast<int>(pf), buffer.size(), outputDim.x, outputDim.y, videoDim.x, videoDim.y,
                        cbcrOffset, layout.requiredBytes);
                }
                buffer.clear();
                return false;
            }

            ax::MEVideoFrame frame{buffer.data(), buffer.data() + layout.cbcrOffset, buffer.size(),
                                   ax::MEVideoPixelDesc{pf, layout.resolvedDim}, layout.resolvedVideoDim};
            frame._vpd._rotation = rotation;
            _onVideoFrame(frame);
            _frameBuffer2.clear();
            return true;
        }
    }
    return false;
}

void AndroidMediaEngine::_setVideoMeta(int outputX,
                                       int outputY,
                                       int videoX,
                                       int videoY,
                                       int cbcrOffset,
                                       int rotation,
                                       int videoPF)
{
    std::lock_guard<std::mutex> lock(_frameBuffer1Mtx);
    _outputDim.set(outputX, outputY);
    _videoDim.set(videoX, videoY);
    _cbcrOffset           = cbcrOffset;
    _videoRotation        = rotation;
    _videoPF       = videoPF;
    ++_metaVersion;
}

void AndroidMediaEngine::_processVideoFrame(const uint8_t* sampleData, size_t sampleLen, int64_t presentationTimeUs)
{
    _currentTime.store(presentationTimeUs / 1000000.0, std::memory_order_relaxed);

    std::unique_lock<std::mutex> lck(_frameBuffer1Mtx);
    _frameBuffer1.assign(sampleData, sampleData + sampleLen);
}

}  // namespace ax

#endif
