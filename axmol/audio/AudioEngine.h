/****************************************************************************
 Copyright (c) 2014-2016 Chukong Technologies Inc.
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#pragma once
#include "axmol/platform/PlatformMacros.h"
#include "axmol/audio/AudioMacros.h"
#include "axmol/audio/AudioEffects.h"
#include "axmol/math/Vec3.h"
#include <functional>
#include <list>
#include <string>
#include <unordered_map>

#ifdef ERROR
#    undef ERROR
#endif  // ERROR

/**
 * @addtogroup audio
 * @{
 */

namespace ax
{

/// AudioEngineSettings: instance limits, enabled state, and feature toggles.
struct AudioEngineSettings
{
    unsigned int maxInstances{MAX_AUDIOINSTANCES};
    bool enabled{true};
    bool hrtfEnabled{false};
};

/**
 * @struct AudioPlayerSettings
 *
 * @brief
 */
struct AX_DLL AudioPlayerSettings
{
    bool loop    = false;        // Whether audio instance loop or not.
    float volume = 1.0f;         // Volume value (range from 0.0 to 1.0).
    float time   = 0.0f;         // The initial time offset when play audio
    Vec3 position{};             // position of audio in 3d space relative to listener
    static float distanceScale;  // scale used for distance calculations. Must be greater than 0, and defaults to 1.0f.
};

/**
 * @class AudioProfile
 *
 * @brief
 */
class AX_DLL AudioProfile
{
public:
    // Profile name can't be empty.
    std::string name;
    // The maximum number of simultaneous audio instance.
    unsigned int maxInstances;

    /* Minimum delay in between sounds */
    double minDelay;

    /**
     * Default constructor
     *
     * @lua new
     */
    AudioProfile() : maxInstances(0), minDelay(0.0) {}
};

class AudioEngineImpl;

/**
 * @class AudioEngine
 *
 * @brief Offers a interface to play audio.
 *
 * @note Make sure to call AudioEngine::end() when the audio engine is not needed anymore to release resources.
 */

class AX_DLL AudioEngine
{
public:
    /** AudioState enum,all possible states of an audio instance.*/
    enum class AudioState
    {
        ERROR = -1,
        INITIALIZING,
        PLAYING,
        PAUSED
    };

    static constexpr int INVALID_AUDIO_ID = -1;
    static constexpr float TIME_UNKNOWN   = -1.0f;

    static bool lazyInit();

    /**
     * Release objects relating to AudioEngine.
     *
     * @warning It must be called before the application exit.
     * @lua endToLua
     */
    static void end();

    /**
     * Gets the default profile of audio instances.
     *
     * @return The default profile of audio instances.
     */
    static AudioProfile* getDefaultProfile();

    /**
     * Play 2d sound.
     *
     * @param filePath The path of an audio file.
     * @param loop Whether audio instance loop or not.
     * @param volume Volume value (range from 0.0 to 1.0).
     * @param profile A profile for audio instance. When profile is not specified, default profile will be used.
     * @return An audio ID. It allows you to dynamically change the behavior of an audio instance on the fly.
     *
     * @see `AudioProfile`
     */
    static AudioId play2d(std::string_view filePath,
                          bool loop                   = false,
                          float volume                = 1.0f,
                          const AudioProfile* profile = nullptr);

    /**
     * Play 2d sound.
     *
     * @param filePath The path of an audio file.
     * @param settings The player settings for audio.
     * @param profile A profile for audio instance. When profile is not specified, default profile will be used.
     * @return An audio ID. It allows you to dynamically change the behavior of an audio instance on the fly.
     *
     * @see `AudioProfile`, `AudioPlayerSettings`
     */
    static AudioId play2d(std::string_view filePath,
                          const AudioPlayerSettings& settings,
                          const AudioProfile* profile = nullptr);

    /**
     * Play sound in 3d space.
     *
     * @param filePath The path of an audio file.
     * @param position Position of audio source relative to listener
     * @param loop Whether audio instance loop or not.
     * @param volume Volume value (range from 0.0 to 1.0).
     * @param profile A profile for audio instance. When profile is not specified, default profile will be used.
     * @return An audio ID. It allows you to dynamically change the behavior of an audio instance on the fly.
     *
     * @see `AudioProfile`
     */
    static AudioId play3d(std::string_view filePath,
                          const Vec3& position,
                          bool loop                   = false,
                          float volume                = 1.0f,
                          const AudioProfile* profile = nullptr);

    /**
     * Play sound in 3d space.
     *
     * @param filePath The path of an audio file.
     * @param settings The player settings for audio.
     * @param profile A profile for audio instance. When profile is not specified, default profile will be used.
     * @return An audio ID. It allows you to dynamically change the behavior of an audio instance on the fly.
     *
     * @see `AudioProfile`, `AudioPlayerSettings`
     */
    static AudioId play3d(std::string_view filePath,
                          const AudioPlayerSettings& settings,
                          const AudioProfile* profile = nullptr);

    /**
     * Sets whether an audio instance loop or not.
     *
     * @param audioID An audioID returned by the play2d function.
     * @param loop Whether audio instance loop or not.
     */
    static void setLoop(AudioId audioID, bool loop);

    /**
     * Checks whether an audio instance is loop.
     *
     * @param audioID An audioID returned by the play2d function.
     * @return Whether or not an audio instance is loop.
     */
    static bool isLoop(AudioId audioID);

    /**
     * Sets volume for an audio instance.
     *
     * @param audioID An audioID returned by the play2d function.
     * @param volume Volume value (range from 0.0 to 1.0).
     */
    static void setVolume(AudioId audioID, float volume);

    /**
     * Gets the volume value of an audio instance.
     *
     * @param audioID An audioID returned by the play2d function.
     * @return Volume value (range from 0.0 to 1.0).
     */
    static float getVolume(AudioId audioID);

    /**
     * Sets pitch for an audio instance.
     *
     * @param audioID An audioID returned by the play2d function.
     * @param pitch Volume value (range from 0.5 to 2.0).
     */
    static void setPitch(AudioId audioID, float pitch);

    /**
     * Gets the volume value of an audio instance.
     *
     * @param audioID An audioID returned by the play2d function.
     * @return pitch value (range from 0.5 to 2.0).
     */
    static float getPitch(AudioId audioID);

    /**
     * Pause an audio instance.
     *
     * @param audioID An audioID returned by the play2d function.
     */
    static void pause(AudioId audioID);

    /** Pause all playing audio instances. */
    static void pauseAll();

    /**
     * Resume an audio instance.
     *
     * @param audioID An audioID returned by the play2d function.
     */
    static void resume(AudioId audioID);

    /** Resume all suspended audio instances. */
    static void resumeAll();

    /**
     * Stop an audio instance.
     *
     * @param audioID An audioID returned by the play2d function.
     */
    static void stop(AudioId audioID);

    /** Stop all audio instances. */
    static void stopAll();

    /**
     * Sets the current playback position of an audio instance.
     *
     * @param audioID   An audioID returned by the play2d function.
     * @param sec       The offset in seconds from the start to seek to.
     * @return
     */
    static bool setCurrentTime(AudioId audioID, float sec);

    /**
     * Gets the current playback position of an audio instance.
     *
     * @param audioID An audioID returned by the play2d function.
     * @return The current playback position of an audio instance.
     */
    static float getCurrentTime(AudioId audioID);

    /**
     * Gets the duration of an audio instance.
     *
     * @param audioID An audioID returned by the play2d function.
     * @return The duration of an audio instance.
     */
    static float getDuration(AudioId audioID);

    /**
     * Returns the state of an audio instance.
     *
     * @param audioID An audioID returned by the play2d function.
     * @return The status of an audio instance.
     */
    static AudioState getState(AudioId audioID);

    /**
     * Register a callback to be invoked when an audio instance has completed playing.
     *
     * @param audioID An audioID returned by the play2d function.
     * @param callback
     */
    static void setFinishCallback(AudioId audioID, const std::function<void(AudioId, std::string_view)>& callback);

    /**
     * Gets the maximum number of simultaneous audio instance of AudioEngine.
     */
    static int getMaxAudioInstance() { return _settings.maxInstances; }

    /**
     * Sets the maximum number of simultaneous audio instance for AudioEngine.
     *
     * @param maxInstances The maximum number of simultaneous audio instance.
     */
    static bool setMaxAudioInstance(int maxInstances);

    /**
     * Uncache the audio data from internal buffer.
     * AudioEngine cache audio data on ios,mac, and win32 platform.
     *
     * @warning This can lead to stop related audio first.
     * @param filePath Audio file path.
     */
    static void uncache(std::string_view filePath);

    /**
     * Uncache all audio data from internal buffer.
     *
     * @warning All audio will be stopped first.
     */
    static void uncacheAll();

    /**
     * Gets the audio profile by id of audio instance.
     *
     * @param audioID An audioID returned by the play2d function.
     * @return The audio profile.
     */
    static AudioProfile* getProfile(AudioId audioID);

    /**
     * Gets an audio profile by name.
     *
     * @param profileName A name of audio profile.
     * @return The audio profile.
     */
    static AudioProfile* getProfile(std::string_view profileName);

    /**
     * Preload audio file.
     * @param filePath The file path of an audio.
     */
    static void preload(std::string_view filePath) { preload(filePath, nullptr); }

    /**
     * Preload audio file.
     * @param filePath The file path of an audio.
     * @param callback A callback which will be called after loading is finished.
     */
    static void preload(std::string_view filePath, std::function<void(bool isSuccess)> callback);

    /**
     * Gets playing audio count.
     */
    static int getPlayingAudioCount();

    /**
     * Whether to enable playing audios
     * @note If it's disabled, current playing audios will be stopped and the later 'preload', 'play2d' methods will
     * take no effects.
     */
    static void setEnabled(bool isEnabled);
    /**
     * Check whether AudioEngine is enabled.
     */
    static bool isEnabled();

    /**
     * Sets the pan of an audio instance.
     *
     * @param audioId   An audioID returned by the play2d function.
     * @param value     Panning value, from -1.f to +1.f, representing -60 degrees to +60 degrees
     * @param distance  Distance from source, with -0.5f being the default
     * @return
     */
    static void setPan(AudioId audioId, float value, float distance = -0.5f);

    /**
     * Gets the pan of an audio instance.
     *
     * @param audioId   An audioID returned by the play2d function.
     * @return pan value as a float between -1.0f to +1.0f
     */
    static float getPan(AudioId audioId);

    /**
     * Gets the position of the audio source.
     *
     * @param audioId   An audioID returned by the play2d function.
     * @return Vec3 position of source
     */
    static ax::Vec3 getSourcePosition(AudioId audioId);

    /**
     * Sets the position of the audio source.
     *
     * @param audioId   An audioID returned by the play2d function.
     * @param position position of source
     */
    static void setSourcePosition(AudioId audioId, const ax::Vec3& position);

    /**
     * Sets the position of the listener.
     *
     * @param position position of listener
     */
    static void setListenerPosition(const ax::Vec3& position);

    /**
     * Sets the direction in which the listener looks.
     *
     * @param forward The direction in front of the listener. Default is (0, 0, -1).
     * @param up The direction above the listener. Default is (0, 1, 0). Must not be parallel to forward.
     */
    static void setListenerOrientation(const ax::Vec3& forward, const ax::Vec3& up);

    /**
     * Sets the velocity of the listener, which is used for the Doppler effect. It does not move the listener.
     *
     * @param velocity Velocity of the listener in units per second. Default is (0, 0, 0).
     */
    static void setListenerVelocity(const ax::Vec3& velocity);

    /**
     * Sets the velocity of the audio source, which is used for the Doppler effect. It does not move the source.
     *
     * @param audioId An audioID returned by the play3d function.
     * @param velocity Velocity of the source in units per second. Default is (0, 0, 0).
     */
    static void setSourceVelocity(AudioId audioId, const ax::Vec3& velocity);

    /**
     * Sets how the volume of the audio source decreases with the distance to the listener.
     *
     * @param audioId An audioID returned by the play3d function.
     * @param referenceDistance The distance up to which the source has its full volume. Default is the distance scale
     * at the time the source was played.
     * @param maxDistance The distance beyond which the volume does not decrease any further. Default is unlimited.
     * @param rolloffFactor How fast the volume decreases beyond the reference distance. Default is 1.0f, and 0.0f
     * keeps the full volume at any distance.
     *
     * @see `setDistanceScale`
     */
    static void setSourceAttenuation(AudioId audioId, float referenceDistance, float maxDistance, float rolloffFactor);

    /**
     * Gets the position of the listener.
     *
     * @return Vec3 position of listener
     */
    static ax::Vec3 getListenerPosition();

    /**
     * Sets the distance scale
     *
     * @param scale used for 3D audio source to listener calculations. Default is 1.0f, and must be greater than 0.f.
     */
    static void setDistanceScale(float scale);

    /**
     * Gets the distance scale
     *
     * @return float distance used for 3D audio source to listener calculations
     */
    static float getDistanceScale();

    /**
     * Sets and enables reverb for an audio track.
     *
     * @param audioId        An audioID returned by the play2d function.
     * @param reverbProperties The pointer to reverb effect settings. If this is nullptr, then reverb effect will be
     * disabled.
     */
    static void setReverbProperties(AudioId audioId, const ReverbProperties* reverbProperties);

    /**
     * @brief Enable or disable HRTF.
     *
     * Controls whether Head-Related Transfer Function is used
     * for spatial audio. Default is disabled.
     *
     * @param enabled true to enable, false to disable.
     *
     * @note This API only has effect when using openal-soft.
     *       On WebAssembly builds it is a no-op.
     */
    static void setHRTFEnabled(bool enabled);

    /**
     * @brief Check if HRTF is enabled.
     *
     * @return true if enabled, false otherwise.
     */
    static bool isHRTFEnabled();

protected:
    static void addTask(const std::function<void()>& task);
    static void remove(AudioId audioID);

    struct ProfileHelper
    {
        AudioProfile profile;

        std::list<AudioId> audioIDs;

        double lastPlayTime;

        ProfileHelper() : lastPlayTime(0.0) {}
    };

    struct AudioInfo
    {
        std::string filePath;
        ProfileHelper* profileHelper;

        float volume;
        float pitch;
        bool loop;
        float duration;
        AudioState state;

        AudioInfo();
        ~AudioInfo();

    private:
        AudioInfo(const AudioInfo& info);
        AudioInfo(AudioInfo&& info);
        AudioInfo& operator=(const AudioInfo& info);
        AudioInfo& operator=(AudioInfo&& info);
    };

    // audioID,audioAttribute
    static std::unordered_map<AudioId, AudioInfo> _audioIDInfoMap;

    // audio file path,audio IDs
    static tlx::string_map<std::list<AudioId>> _audioPathIDMap;

    // profileName,ProfileHelper
    static tlx::string_map<ProfileHelper> _audioPathProfileHelperMap;

    static AudioEngineSettings _settings;

    static ProfileHelper* _defaultProfileHelper;

    static AudioEngineImpl* _audioEngineImpl;

    friend class AudioEngineImpl;
};

}  // namespace ax

// end group
/// @}
