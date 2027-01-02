/****************************************************************************
 Copyright (c) 2014-2016 Chukong Technologies Inc.
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include "axmol/audio/AudioEngineImpl.h"
#include "axmol/audio/AudioDecoderManager.h"
#include "axmol/audio/AudioEngine.h"
#include "axmol/platform/FileUtils.h"
#include "axmol/base/Director.h"
#include "axmol/base/Scheduler.h"
#include "axmol/base/Utils.h"
#include "axmol/base/WeakPtr.h"
#include "axmol/base/Profiling.h"

#if AX_TARGET_PLATFORM == AX_PLATFORM_IOS || AX_TARGET_PLATFORM == AX_PLATFORM_MAC
#    import <AVFoundation/AVFoundation.h>
#endif

#if AX_TARGET_PLATFORM == AX_PLATFORM_IOS
#    import <UIKit/UIKit.h>
#endif

#if defined(__APPLE__)
bool __axmolAudioSessionInterrupted = false;
#endif

#if AX_TARGET_PLATFORM == AX_PLATFORM_IOS

#    if TARGET_OS_SIMULATOR
#        define AVAUDIOSESSION_DEFAULT_CATEGORY \
            AVAudioSessionCategoryPlayback  // Fix can't hear sound in ios simulator 16.0
#    else
#        define AVAUDIOSESSION_DEFAULT_CATEGORY AVAudioSessionCategoryAmbient
#    endif

@interface AudioEngineSessionHandler : NSObject {
}

- (id)init;
- (void)handleInterruption:(NSNotification*)notification;

@end

@implementation AudioEngineSessionHandler

- (id)init
{
    if (self = [super init])
    {
        int deviceVer = [[[UIDevice currentDevice] systemVersion] intValue];
        AXLOGD("===> The device version: {}", deviceVer);
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(handleInterruption:)
                                                     name:AVAudioSessionInterruptionNotification
                                                   object:[AVAudioSession sharedInstance]];
        // Fix handphone plugin/unplugin sound session pasued problem
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(handleInterruption:)
                                                     name:AVAudioSessionRouteChangeNotification
                                                   object:[AVAudioSession sharedInstance]];
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(handleInterruption:)
                                                     name:UIApplicationDidBecomeActiveNotification
                                                   object:nil];
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(handleInterruption:)
                                                     name:UIApplicationWillResignActiveNotification
                                                   object:nil];

        BOOL success = [[AVAudioSession sharedInstance] setCategory:AVAUDIOSESSION_DEFAULT_CATEGORY error:nil];
        if (!success)
            AXLOGE("Fail to set audio session.");
    }
    return self;
}

- (void)handleInterruption:(NSNotification*)notification
{
    static bool resumeOnBecomingActive = false;

    if ([notification.name isEqualToString:AVAudioSessionInterruptionNotification])
    {
        NSInteger reason = [[[notification userInfo] objectForKey:AVAudioSessionInterruptionTypeKey] integerValue];
        if (reason == AVAudioSessionInterruptionTypeBegan)
        {
            __axmolAudioSessionInterrupted = true;

            AXLOGD("AVAudioSessionInterruptionTypeBegan, alcMakeContextCurrent(nullptr)");

            // We always pause device when interruption began
            ax::AudioEngineImpl::current->pauseDevice();
        }
        else if (reason == AVAudioSessionInterruptionTypeEnded)
        {
            __axmolAudioSessionInterrupted = false;

            if ([UIApplication sharedApplication].applicationState == UIApplicationStateActive)
            {
                AXLOGD(
                    "AVAudioSessionInterruptionTypeEnded, application == UIApplicationStateActive, "
                    "alcMakeContextCurrent(_context)");
                NSError* error = nil;
                [[AVAudioSession sharedInstance] setActive:YES error:&error];
                ax::AudioEngineImpl::current->resumeDevice();
                if (ax::Director::getInstance()->isPaused())
                {
                    AXLOGD("AVAudioSessionInterruptionTypeEnded, director was paused, try to resume it.");
                    ax::Director::getInstance()->resume();
                }
            }
            else
            {
                AXLOGD(
                    "AVAudioSessionInterruptionTypeEnded, application != UIApplicationStateActive, "
                    "resumeOnBecomingActive = true");
                resumeOnBecomingActive = true;
            }
        }
    }
    else if ([notification.name isEqualToString:UIApplicationWillResignActiveNotification])
    {
        AXLOGD("UIApplicationWillResignActiveNotification");
    }
    else if ([notification.name isEqualToString:UIApplicationDidBecomeActiveNotification])
    {
        AXLOGD("UIApplicationDidBecomeActiveNotification");
        if (resumeOnBecomingActive)
        {
            resumeOnBecomingActive = false;
            if (!__axmolAudioSessionInterrupted)
                ax::AudioEngineImpl::current->pauseDevice();

            AXLOGD("UIApplicationDidBecomeActiveNotification, resume audio device");
            NSError* error = nil;
            BOOL success   = [[AVAudioSession sharedInstance] setCategory:AVAUDIOSESSION_DEFAULT_CATEGORY error:&error];
            if (!success)
            {
                AXLOGE("Fail to set audio session.");
                return;
            }
            [[AVAudioSession sharedInstance] setActive:YES error:&error];

            ax::AudioEngineImpl::current->resumeDevice();
        }
        else if (__axmolAudioSessionInterrupted)
        {
            AXLOGD("Audio session is still interrupted!");
        }
    }
    else if ([notification.name isEqualToString:AVAudioSessionRouteChangeNotification])
    {  // replay
        /*
         If app in background, just record we need resume audio device when app becoming active,
         otherwise, the newer iphone device (at least iphone13) will report follow error:
         AURemoteIO.cpp:1666  AUIOClient_StartIO failed (561015905) 'perm', see issue:
         https://github.com/axmolengine/axmol/issues/2479 Note: older device (e.g iphone7) will not receive route change
         notifiaction when app in background
         */
        if ([UIApplication sharedApplication].applicationState == UIApplicationStateActive)
        {  // older device (e.g iphone7)
            ax::AudioEngineImpl::current->pauseDevice();
            ax::AudioEngineImpl::current->resumeDevice();
        }
        else
        {  // newer device (at least iphone13)
            AXLOGD(
                "AVAudioSessionRouteChangeNotification, application != UIApplicationStateActive, "
                "resumeOnBecomingActive = true");
            resumeOnBecomingActive = true;
        }
    }
}

- (void)dealloc
{
    [[NSNotificationCenter defaultCenter] removeObserver:self name:AVAudioSessionInterruptionNotification object:nil];
    [[NSNotificationCenter defaultCenter] removeObserver:self name:AVAudioSessionRouteChangeNotification object:nil];
    [[NSNotificationCenter defaultCenter] removeObserver:self name:UIApplicationDidBecomeActiveNotification object:nil];
    [[NSNotificationCenter defaultCenter] removeObserver:self
                                                    name:UIApplicationWillResignActiveNotification
                                                  object:nil];
}
@end

static id s_AudioEngineSessionHandler = nullptr;
#endif

#if AX_USE_ALSOFT
#    if !defined(AL_API_NOEXCEPT17)
#        define AL_API_NOEXCEPT17
#    endif

#    if defined(ALC_SOFT_system_events) && (defined(_WIN32) || AX_TARGET_PLATFORM == AX_PLATFORM_MAC)
#        define _AX_USE_ALC_EVENTS 1
static void ALC_APIENTRY _onALCEvent(ALCenum eventType,
                                     ALCenum deviceType,
                                     ALCdevice* device,
                                     ALCsizei length,
                                     const ALCchar* message,
                                     void* userParam) AL_API_NOEXCEPT17
{
    if (eventType == ALC_EVENT_TYPE_DEFAULT_DEVICE_CHANGED_SOFT)
        ax::AudioEngineImpl::current->reopenDevice();
}
#    endif

static void AL_APIENTRY _onALEvent(ALenum eventType,
                                   ALuint object,
                                   ALuint param,
                                   ALsizei length,
                                   const ALchar* message,
                                   void* userParam) AL_API_NOEXCEPT17
{
    if (eventType == AL_EVENT_TYPE_DISCONNECTED_SOFT)
        ax::AudioEngineImpl::current->reopenDevice();
}
#endif

#if defined(__APPLE__) && !AX_USE_ALSOFT
typedef ALvoid (*alSourceNotificationProc)(ALuint sid, ALuint notificationID, ALvoid* userData);
typedef ALenum (*alSourceAddNotificationProcPtr)(ALuint sid,
                                                 ALuint notificationID,
                                                 alSourceNotificationProc notifyProc,
                                                 ALvoid* userData);
static ALenum alSourceAddNotificationExt(ALuint sid,
                                         ALuint notificationID,
                                         alSourceNotificationProc notifyProc,
                                         ALvoid* userData)
{
    static alSourceAddNotificationProcPtr proc = nullptr;

    if (proc == nullptr)
    {
        proc = (alSourceAddNotificationProcPtr)alcGetProcAddress(nullptr, "alSourceAddNotification");
    }

    if (proc)
    {
        return proc(sid, notificationID, notifyProc, userData);
    }
    return AL_INVALID_VALUE;
}

#endif

namespace ax
{
AudioEngineImpl* AudioEngineImpl::current = nullptr;

#if defined(__APPLE__) && !AX_USE_ALSOFT
ALvoid ax::AudioEngineImpl::onAlSourceNotification(ALuint sourceID, ALuint notificationID, ALvoid* userData)
{
    // Currently, we only care about AL_BUFFERS_PROCESSED event
    if (notificationID != AL_BUFFERS_PROCESSED)
        return;

    weakupAudioPlayer(sourceID);
}

void AudioEngineImpl::weakupAudioPlayer(ALuint sourceID)
{
    std::lock_guard<std::recursive_mutex> lck(_threadMutex);
    for (const auto& e : AudioEngineImpl::current->_audioPlayers)
    {
        auto player = e.second;
        if (player->_alSource == sourceID && player->_streamingSource)
        {
            player->wakeupRotateThread();
            break;
        }
    }
}
#endif

AudioEngineImpl::AudioEngineImpl()
{
    _director = Director::getInstance();
    current   = this;
}

AudioEngineImpl::~AudioEngineImpl()
{
    if (_scheduled && _scheduler != nullptr)
    {
        _scheduler->unschedule(AX_SCHEDULE_SELECTOR(AudioEngineImpl::update), this);
    }

    if (_context)
    {
        alDeleteSources(MAX_AUDIOINSTANCES, _alSources);

        _audioCaches.clear();

        alcMakeContextCurrent(nullptr);
        alcDestroyContext(_context);
        _context = nullptr;
    }

    if (_device)
    {
        alcCloseDevice(_device);
        _device = nullptr;
    }

    AudioDecoderManager::destroy();

#if AX_TARGET_PLATFORM == AX_PLATFORM_IOS
    s_AudioEngineSessionHandler = nil;
#endif
    current = nullptr;
}

bool AudioEngineImpl::init(const AudioEngineSettings& settings)
{
    bool ret = false;
    do
    {
#if AX_TARGET_PLATFORM == AX_PLATFORM_IOS
        s_AudioEngineSessionHandler = [[AudioEngineSessionHandler alloc] init];
#endif

        _device = alcOpenDevice(nullptr);

        if (_device)
        {
            ALCint attrs[] = {ALC_HRTF_SOFT, settings.hrtfEnabled ? ALC_TRUE : ALC_FALSE, 0};
            _context       = alcCreateContext(_device, attrs);
            alcMakeContextCurrent(_context);

            alGenSources(settings.maxInstances, _alSources);
            auto alError = alGetError();
            if (alError != AL_NO_ERROR)
            {
                AXLOGE("{}:generating sources failed! error = {:#x}\n", __FUNCTION__, alError);
                break;
            }

            for (int i = 0; i < settings.maxInstances; ++i)
            {
                _unusedSourcesPool.push(_alSources[i]);
#if defined(__APPLE__) && !AX_USE_ALSOFT
                alSourceAddNotificationExt(_alSources[i], AL_BUFFERS_PROCESSED, onAlSourceNotification, this);
#endif
            }

            // fixed #16170: Random crash in alGenBuffers(AudioCache::readDataTask) at startup
            // Please note that, as we know the OpenAL operation is atomic (threadsafe),
            // 'alGenBuffers' may be invoked by different threads. But in current implementation of 'alGenBuffers',
            // When the first time it's invoked, application may crash!!!
            // Why? OpenAL is opensource by Apple and could be found at
            // http://opensource.apple.com/source/OpenAL/OpenAL-48.7/Source/OpenAL/oalImp.cpp .
            /*

            void InitializeBufferMap()
            {
                if (gOALBufferMap == NULL) // Position 1
                {
                    gOALBufferMap = new OALBufferMap ();  // Position 2

                    // Position Gap

                    gBufferMapLock = new CAGuard("OAL:BufferMapLock"); // Position 3
                    gDeadOALBufferMap = new OALBufferMap ();

                    OALBuffer   *newBuffer = new OALBuffer (AL_NONE);
                    gOALBufferMap->Add(AL_NONE, &newBuffer);
                }
            }

            AL_API ALvoid AL_APIENTRY alGenBuffers(ALsizei n, ALuint *bids)
            {
                ...

                try {
                    if (n < 0)
                    throw ((OSStatus) AL_INVALID_VALUE);

                    InitializeBufferMap();
                    if (gOALBufferMap == NULL)
                    throw ((OSStatus) AL_INVALID_OPERATION);

                    CAGuard::Locker locked(*gBufferMapLock);  // Position 4
                ...
                ...
            }

             */
            // 'gBufferMapLock' will be initialized in the 'InitializeBufferMap' function,
            // that's the problem. It means that 'InitializeBufferMap' may be invoked in different threads.
            // It will be very dangerous in multi-threads environment.
            // Imagine there're two threads (Thread A, Thread B), they call 'alGenBuffers' simultaneously.
            // While A goto 'Position Gap', 'gOALBufferMap' was assigned, then B goto 'Position 1' and find
            // that 'gOALBufferMap' isn't NULL, B just jump over 'InitialBufferMap' and goto 'Position 4'.
            // Meanwhile, A is still at 'Position Gap', B will crash at '*gBufferMapLock' since 'gBufferMapLock'
            // is still a null pointer. Oops, how could Apple implemented this method in this fucking way?

            // Workaround is do an unused invocation in the mainthread right after OpenAL is initialized successfully
            // as bellow.
            // ================ Workaround begin ================ //
#if !AX_USE_ALSOFT
            ALuint unusedAlBufferId = 0;
            alGenBuffers(1, &unusedAlBufferId);
            alDeleteBuffers(1, &unusedAlBufferId);
#endif
            // ================ Workaround end ================ //

            _scheduler          = _director->getScheduler();
            ret                 = AudioDecoderManager::init();
            const char* vender  = alGetString(AL_VENDOR);
            const char* version = alGetString(AL_VERSION);

#if AX_USE_ALSOFT
#    if defined(_AX_USE_ALC_EVENTS)
            auto alcEventControlSOFTProc  = (decltype(alcEventControlSOFT)*)alGetProcAddress("alcEventControlSOFT");
            auto alcEventCallbackSOFTProc = (decltype(alcEventCallbackSOFT)*)alGetProcAddress("alcEventCallbackSOFT");
            if (alcEventControlSOFTProc && alcEventCallbackSOFTProc)
            {
                // Enable receiving disconnection events
                ALenum event = ALC_EVENT_TYPE_DEFAULT_DEVICE_CHANGED_SOFT;
                alcEventControlSOFTProc(1, &event, AL_TRUE);
                // Set callback
                alcEventCallbackSOFTProc(_onALCEvent, this);
            }
#    else
            auto alEventControlSOFTProc  = (LPALEVENTCONTROLSOFT)alGetProcAddress("alEventControlSOFT");
            auto alEventCallbackSOFTProc = (LPALEVENTCALLBACKSOFT)alGetProcAddress("alEventCallbackSOFT");
            if (alEventControlSOFTProc && alEventCallbackSOFTProc)
            {
                // Enable receiving disconnection events
                ALenum event = AL_EVENT_TYPE_DISCONNECTED_SOFT;
                alEventControlSOFTProc(1, &event, AL_TRUE);
                // Set callback
                alEventCallbackSOFTProc(_onALEvent, this);
            }
#    endif
            alDisable(AL_STOP_SOURCES_ON_DISCONNECT_SOFT);
#endif

            checkExtensions();

            AXLOGI("OpenAL was initialized successfully, vender:{}, version:{}", vender, version);
        }
    } while (false);

    return ret;
}

bool AudioEngineImpl::setHRTFEnabled(bool enabled)
{
#if AX_USE_ALSOFT
    ALCint attribs[] = {ALC_HRTF_SOFT, enabled ? ALC_TRUE : ALC_FALSE, 0};
    return !!alcResetDeviceSOFT(_device, attribs);
#endif
}

void AudioEngineImpl::pauseDevice()
{
    AXLOGD("{}", "===> pauseDevice");
#if AX_USE_ALSOFT
    alcDevicePauseSOFT(_device);
#else
    if (alcGetCurrentContext())
        alcMakeContextCurrent(nullptr);
#endif
}

void AudioEngineImpl::resumeDevice()
{
    AXLOGD("{}", "===> resumeDevice");
#if AX_USE_ALSOFT
    alcDeviceResumeSOFT(_device);
#else
    if (alcGetCurrentContext())
        alcMakeContextCurrent(nullptr);
    alcMakeContextCurrent(_context);
#endif
}

void AudioEngineImpl::reopenDevice()
{
#if AX_USE_ALSOFT
    _director->postTask([this, weak = WeakPtr<AudioEngineImpl>(this)]() {
        if (!weak)
            return;
        auto alcReopenDeviceSOFTProc =
            (decltype(alcReopenDeviceSOFT)*)alcGetProcAddress(_device, "alcReopenDeviceSOFT");
        if (alcReopenDeviceSOFTProc)
            alcReopenDeviceSOFTProc(_device, nullptr, nullptr);
    }, ax::Director::TaskTiming::FrameBoundary);
#endif
}

AudioCache* AudioEngineImpl::preload(std::string_view filePath, std::function<void(bool)> callback)
{
    AudioCache* audioCache = nullptr;

    auto it = _audioCaches.find(filePath);
    if (it == _audioCaches.end())
    {
        audioCache = new AudioCache();
        _audioCaches.emplace(filePath, std::unique_ptr<AudioCache>(audioCache));
        audioCache->_fileFullPath = FileUtils::getInstance()->fullPathForFilename(filePath);
        unsigned int cacheId      = audioCache->_id;
        auto isCacheDestroyed     = audioCache->_isDestroyed;
        AudioEngine::addTask([audioCache, cacheId, isCacheDestroyed]() {
            if (*isCacheDestroyed)
            {
                AXLOGV("AudioCache (id={}) was destroyed, no need to launch readDataTask.", cacheId);
                audioCache->setSkipReadDataTask(true);
                return;
            }
            audioCache->readDataTask(cacheId);
        });
    }
    else
    {
        audioCache = it->second.get();
    }

    if (audioCache && callback)
    {
        audioCache->addLoadCallback(callback);
    }
    return audioCache;
}

AudioId AudioEngineImpl::play2d(std::string_view filePath, bool loop, float volume, float time)
{
    if (_device == nullptr)
    {
        return AudioEngine::INVALID_AUDIO_ID;
    }

    ALuint alSource = findValidSource();
    if (alSource == AL_INVALID)
    {
        return AudioEngine::INVALID_AUDIO_ID;
    }

    auto player = new AudioPlayer();
    if (player == nullptr)
    {
        return AudioEngine::INVALID_AUDIO_ID;
    }

    player->_alSource = alSource;
    player->_loop     = loop;
    player->_volume   = volume;
    player->_pitch    = 1.0f;
    if (time > 0.0f)
    {
        player->_currTime  = time;
        player->_timeDirty = true;
    }

    auto audioCache = preload(filePath, nullptr);
    if (audioCache == nullptr)
    {
        delete player;
        return AudioEngine::INVALID_AUDIO_ID;
    }

    player->setCache(audioCache);
    _threadMutex.lock();
    _audioPlayers.emplace(++_currentAudioID, player);
    _threadMutex.unlock();

    audioCache->addPlayCallback(std::bind(&AudioEngineImpl::_play2d, this, audioCache, _currentAudioID));

    if (!_scheduled)
    {
        _scheduled = true;
        _scheduler->schedule(AX_SCHEDULE_SELECTOR(AudioEngineImpl::update), this, 0.05f, false);
    }

    return _currentAudioID;
}

int AudioEngineImpl::play3d(std::string_view filePath,
                            const Vec3& position,
                            float distanceScale,
                            bool loop,
                            float volume,
                            float time)
{
    if (_device == nullptr)
    {
        return AudioEngine::INVALID_AUDIO_ID;
    }

    ALuint alSource = findValidSource();
    if (alSource == AL_INVALID)
    {
        return AudioEngine::INVALID_AUDIO_ID;
    }

    auto player = new AudioPlayer;
    if (player == nullptr)
    {
        return AudioEngine::INVALID_AUDIO_ID;
    }

    player->_alSource = alSource;
    player->_loop     = loop;
    player->_volume   = volume;
    player->_pitch    = 1.0f;
    player->_sourcePosition.set(position);
    player->_distanceScale = distanceScale;
    if (time > 0.0f)
    {
        player->_currTime  = time;
        player->_timeDirty = true;
    }

    auto audioCache = preload(filePath, nullptr);
    if (audioCache == nullptr)
    {
        delete player;
        return AudioEngine::INVALID_AUDIO_ID;
    }

    player->setCache(audioCache);
    _threadMutex.lock();
    _audioPlayers.emplace(++_currentAudioID, player);
    _threadMutex.unlock();

    audioCache->addPlayCallback(std::bind(&AudioEngineImpl::_play3d, this, audioCache, _currentAudioID));

    if (!_scheduled)
    {
        _scheduled = true;
        _scheduler->schedule(AX_SCHEDULE_SELECTOR(AudioEngineImpl::update), this, 0.05f, false);
    }

    return _currentAudioID;
}

void AudioEngineImpl::_play2d(AudioCache* cache, AudioId audioID)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioID);
    if (iter == _audioPlayers.end())
        return;
    auto player = iter->second;

    // Note: It maybe in sub thread or main thread :(
    if (!*cache->_isDestroyed && cache->_state == AudioCache::State::READY)
    {
        if (player->play2d())
        {
            _director->postTask([audioID]() {
                if (AudioEngine::_audioIDInfoMap.find(audioID) != AudioEngine::_audioIDInfoMap.end())
                {
                    AudioEngine::_audioIDInfoMap[audioID].state = AudioEngine::AudioState::PLAYING;
                }
            });
        }
    }
    else
    {
        AXLOGD("AudioEngineImpl::_play2d, cache was destroyed or not ready!");
        player->_removeByAudioEngine = true;
    }
}

void AudioEngineImpl::_play3d(AudioCache* cache, int audioID)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioID);
    if (iter == _audioPlayers.end())
        return;
    auto player = iter->second;

    // Note: It maybe in sub thread or main thread :(
    if (!*cache->_isDestroyed && cache->_state == AudioCache::State::READY)
    {
        if (player->play3d())
        {
            _director->postTask([audioID]() {
                if (AudioEngine::_audioIDInfoMap.find(audioID) != AudioEngine::_audioIDInfoMap.end())
                {
                    AudioEngine::_audioIDInfoMap[audioID].state = AudioEngine::AudioState::PLAYING;
                }
            });
        }
    }
    else
    {
        AXLOGD("AudioEngineImpl::_play3d, cache was destroyed or not ready!");
        player->_removeByAudioEngine = true;
    }
}

ALuint AudioEngineImpl::findValidSource()
{
    ALuint sourceId = AL_INVALID;
    if (!_unusedSourcesPool.empty())
    {
        sourceId = _unusedSourcesPool.front();
        _unusedSourcesPool.pop();
        resetSource(sourceId);
    }

    return sourceId;
}

void AudioEngineImpl::resetSource(ALuint sourceId)
{
    alSourcei(sourceId, AL_SOURCE_RELATIVE, AL_FALSE);
    alSource3f(sourceId, AL_POSITION, 0.0f, 0.0f, 0.0f);
    alSource3f(sourceId, AL_VELOCITY, 0.0f, 0.0f, 0.0f);
    alSourcef(sourceId, AL_REFERENCE_DISTANCE, 1.0f);
    alSourcef(sourceId, AL_MAX_DISTANCE, (std::numeric_limits<float>::max)());
    alSourcef(sourceId, AL_ROLLOFF_FACTOR, 1.0f);
    if (_stereoExtension)
    {
        const auto angle            = static_cast<float>(M_PI) / 6.f;
        const float defaultAngles[] = {angle, -angle};
        alSourcefv(sourceId, AL_STEREO_ANGLES, defaultAngles);
    }
}

void AudioEngineImpl::setVolume(AudioId audioID, float volume)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioID);
    if (iter == _audioPlayers.end())
        return;

    auto player = iter->second;
    lck.unlock();

    player->_volume = volume;

    if (player->_ready)
    {
        alSourcef(player->_alSource, AL_GAIN, volume);

        auto error = alGetError();
        if (error != AL_NO_ERROR)
        {
            AXLOGE("{}: audio id = {}, error = {:#x}", __FUNCTION__, audioID, error);
        }
    }
}

void AudioEngineImpl::setPitch(AudioId audioID, float pitch)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioID);
    if (iter == _audioPlayers.end())
        return;

    auto player = iter->second;
    lck.unlock();

    player->_pitch = pitch;

    if (player->_ready)
    {
        alSourcef(player->_alSource, AL_PITCH, pitch);

        auto error = alGetError();
        if (error != AL_NO_ERROR)
        {
            AXLOGE("{}: audio id = {}, error = {:#x}", __FUNCTION__, audioID, error);
        }
    }
}

void AudioEngineImpl::setLoop(AudioId audioID, bool loop)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioID);
    if (iter == _audioPlayers.end())
        return;

    auto player = iter->second;

    lck.unlock();

    if (player->_ready)
    {
        if (player->_streamingSource)
        {
            player->setLoop(loop);
        }
        else
        {
            if (loop)
            {
                alSourcei(player->_alSource, AL_LOOPING, AL_TRUE);
            }
            else
            {
                alSourcei(player->_alSource, AL_LOOPING, AL_FALSE);
            }

            auto error = alGetError();
            if (error != AL_NO_ERROR)
            {
                AXLOGE("{}: audio id = {}, error = {:#x}", __FUNCTION__, audioID, error);
            }
        }
    }
    else
    {
        player->_loop = loop;
    }
}

bool AudioEngineImpl::pause(AudioId audioID)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioID);
    if (iter == _audioPlayers.end())
        return false;

    auto player = iter->second;

    lck.unlock();

    bool ret = true;
    alSourcePause(player->_alSource);

    auto error = alGetError();
    if (error != AL_NO_ERROR)
    {
        ret = false;
        AXLOGE("{}: audio id = {}, error = {:#x}\n", __FUNCTION__, audioID, error);
    }

    return ret;
}

bool AudioEngineImpl::resume(AudioId audioID)
{
    bool ret = true;
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioID);
    if (iter == _audioPlayers.end())
        return false;

    auto player = iter->second;
    lck.unlock();

    alSourcePlay(player->_alSource);

    auto error = alGetError();
    if (error != AL_NO_ERROR)
    {
        ret = false;
        AXLOGE("{}: audio id = {}, error = {:#x}\n", __FUNCTION__, audioID, error);
    }

    return ret;
}

void AudioEngineImpl::stop(AudioId audioID)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioID);
    if (iter == _audioPlayers.end())
        return;

    auto player = iter->second;
    player->stop();

    // Call '_updatePlayersState' method to cleanup immediately since the schedule may be cancelled without any
    // notification.
    _updatePlayers(true);
}

void AudioEngineImpl::stopAll()
{
    std::lock_guard<std::recursive_mutex> lck(_threadMutex);
    for (auto&& player : _audioPlayers)
    {
        player.second->stop();
    }
    // Note: Don't set the flag to false here, it should be set in 'update' function.
    // Otherwise, the state got from alSourceState may be wrong
    //    for(int index = 0; index < MAX_AUDIOINSTANCES; ++index)
    //    {
    //        _alSourceUsed[_alSources[index]] = false;
    //    }

    // Call '_updatePlayers' method to cleanup immediately since the schedule may be cancelled without any notification.
    _updatePlayers(true);
}

float AudioEngineImpl::getDuration(AudioId audioID)
{
    std::lock_guard<std::recursive_mutex> lck(_threadMutex);
    auto it = _audioPlayers.find(audioID);
    if (it != _audioPlayers.end())
    {
        auto player = it->second;
        if (player->_ready)
        {
            return player->_audioCache->_duration;
        }
    }
    return AudioEngine::TIME_UNKNOWN;
}

float AudioEngineImpl::getCurrentTime(AudioId audioID)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto it = _audioPlayers.find(audioID);
    if (it == _audioPlayers.end())
        return 0.0f;

    float ret   = 0.0f;
    auto player = it->second;
    if (player->_ready)
    {
        if (player->_streamingSource)
        {
            ret = player->getTime();
        }
        else
        {
            alGetSourcef(player->_alSource, AL_SEC_OFFSET, &ret);

            auto error = alGetError();
            if (error != AL_NO_ERROR)
            {
                AXLOGE("{}, audio id:{},error code:{:#x}", __FUNCTION__, audioID, error);
            }
        }

        if (ret == 0.0f && player->isFinished())
        {
            ret = player->_audioCache->_duration;
        }
    }

    return ret;
}

bool AudioEngineImpl::setCurrentTime(AudioId audioID, float time)
{
    bool ret = false;
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioID);
    if (iter == _audioPlayers.end())
        return false;

    auto player = iter->second;

    do
    {
        if (!player->_ready)
        {
            break;
        }

        if (player->_streamingSource)
        {
            ret = player->setTime(time);
            break;
        }
        else
        {
            if (player->_audioCache->_framesRead != player->_audioCache->_totalFrames &&
                (time * player->_audioCache->_sampleRate) > player->_audioCache->_framesRead)
            {
                AXLOGE("{}: audio id = {}", __FUNCTION__, audioID);
                break;
            }

            alSourcef(player->_alSource, AL_SEC_OFFSET, time);

            auto error = alGetError();
            if (error != AL_NO_ERROR)
            {
                AXLOGE("{}: audio id = {}, error = {:#x}", __FUNCTION__, audioID, error);
            }
            ret = true;
        }
    } while (0);

    return ret;
}

void AudioEngineImpl::setFinishCallback(AudioId audioID, const std::function<void(AudioId, std::string_view)>& callback)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioID);
    if (iter == _audioPlayers.end())
        return;

    auto player = iter->second;
    lck.unlock();

    player->_finishCallbak = callback;
}

void AudioEngineImpl::update(float /*dt*/)
{
    AX_PROFILER_ZONE_SCOPED;

    std::lock_guard<std::recursive_mutex> lck(_threadMutex);
    _updatePlayers(false);
}

void AudioEngineImpl::setPan(AudioId audioId, float value, float distance)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioId);
    if (iter == _audioPlayers.end())
        return;

    auto player = iter->second;
    lck.unlock();

    player->_sourcePosition.set(value, 0.0f, distance);
    player->_pan = value;

    alSourcei(player->_alSource, AL_SOURCE_RELATIVE, AL_TRUE);  // relative to listener
    alSource3f(player->_alSource, AL_POSITION, value, 0.0f, distance);
    if (_stereoExtension)
    {
        // pan between -60 degrees when fully left (-1) and 60 degrees when fully right (1)
        auto angle = static_cast<float>(M_PI) / 6.f;

        float panAngles[2];
        panAngles[0] = (1.0f - value) * angle;
        panAngles[1] = (1.0f + value) * -angle;

        alSourcefv(player->_alSource, AL_STEREO_ANGLES, panAngles);
    }
}

float AudioEngineImpl::getPan(int audioId)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioId);
    if (iter == _audioPlayers.end())
        return 0.f;

    auto player = iter->second;
    lck.unlock();

    return player->_pan;
}

ax::Vec3 AudioEngineImpl::getSourcePosition(int audioId)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioId);
    if (iter == _audioPlayers.end())
        return {};

    auto player = iter->second;
    lck.unlock();

    return player->_sourcePosition;
}

void AudioEngineImpl::setSourcePosition(int audioId, const ax::Vec3& position)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioId);
    if (iter == _audioPlayers.end())
        return;

    auto player = iter->second;
    lck.unlock();

    player->_sourcePosition.set(position);

    alSource3f(player->_alSource, AL_POSITION, position.x, position.y, position.z);
}

void AudioEngineImpl::setListenerOrientation(const ax::Vec3& forward, const ax::Vec3& up)
{
    const ALfloat orientation[] = {forward.x, forward.y, forward.z, up.x, up.y, up.z};
    alListenerfv(AL_ORIENTATION, orientation);
}

void AudioEngineImpl::setListenerVelocity(const ax::Vec3& velocity)
{
    alListener3f(AL_VELOCITY, velocity.x, velocity.y, velocity.z);
}

void AudioEngineImpl::setSourceVelocity(AudioId audioId, const ax::Vec3& velocity)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioId);
    if (iter == _audioPlayers.end())
        return;

    auto player             = iter->second;
    player->_sourceVelocity = velocity;
    alSource3f(player->_alSource, AL_VELOCITY, velocity.x, velocity.y, velocity.z);
}

void AudioEngineImpl::setSourceAttenuation(AudioId audioId,
                                           float referenceDistance,
                                           float maxDistance,
                                           float rolloffFactor)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioId);
    if (iter == _audioPlayers.end())
        return;

    auto player            = iter->second;
    player->_distanceScale = referenceDistance;
    player->_maxDistance   = maxDistance;
    player->_rolloffFactor = rolloffFactor;
    alSourcef(player->_alSource, AL_REFERENCE_DISTANCE, referenceDistance);
    alSourcef(player->_alSource, AL_MAX_DISTANCE, maxDistance);
    alSourcef(player->_alSource, AL_ROLLOFF_FACTOR, rolloffFactor);
}

void AudioEngineImpl::setListenerPosition(const ax::Vec3& position)
{
    alListener3f(AL_POSITION, position.x, position.y, position.z);
}

ax::Vec3 AudioEngineImpl::getListenerPosition()
{
    Vec3 pos;

    alGetListener3f(AL_POSITION, &pos.x, &pos.y, &pos.z);

    return pos;
}

void AudioEngineImpl::setReverbProperties(AudioId audioId, const ReverbProperties* reverbProperties)
{
    std::unique_lock<std::recursive_mutex> lck(_threadMutex);
    auto iter = _audioPlayers.find(audioId);
    if (iter == _audioPlayers.end())
        return;

    auto player = iter->second;
    lck.unlock();

    player->setReverbProperties(reverbProperties);
}

bool AudioEngineImpl::isExtensionPresent(const char* extensionId)
{
    return alIsExtensionPresent(extensionId);
}

void AudioEngineImpl::checkExtensions()
{
    _stereoExtension = isExtensionPresent("AL_EXT_STEREO_ANGLES");
}

void AudioEngineImpl::_updatePlayers(bool forStop)
{
    AudioId audioID;
    AudioPlayer* player;
    ALuint alSource;

    //    AXLOGV("AudioPlayer count: {}", (int)_audioPlayers.size());
    for (auto it = _audioPlayers.begin(); it != _audioPlayers.end();)
    {
        audioID  = it->first;
        player   = it->second;
        alSource = player->_alSource;

        if (player->_removeByAudioEngine)
        {
            AudioEngine::remove(audioID);

            it = _audioPlayers.erase(it);
            delete player;
            _unusedSourcesPool.push(alSource);
        }
        else if (player->_ready && player->isFinished())
        {

            std::string filePath;
            if (player->_finishCallbak)
            {
                auto& audioInfo = AudioEngine::_audioIDInfoMap[audioID];
                filePath        = audioInfo.filePath;
            }

            AudioEngine::remove(audioID);

            it = _audioPlayers.erase(it);

            if (player->_finishCallbak)
            {
                /// ###IMPORTANT: don't call immidiately, because at callback, user-end may play a new audio
                /// cause _audioPlayers' iterator goan to invalid.
                _finishCallbacks.emplace_back(
                    [finishCallback = std::move(player->_finishCallbak), audioID, filePath = std::move(filePath)]() {
                    finishCallback(audioID, filePath);
                });
            }
            // clear cache when audio player finsihed properly
            player->setCache(nullptr);
            delete player;
            _unusedSourcesPool.push(alSource);
        }
        else
        {
            ++it;
        }
    }

    // don't invoke finish callback when stop/stopAll to avoid stack overflow
    if (AX_LIKELY(!forStop))
    {
        if (!_finishCallbacks.empty())
        {
            for (auto&& finishCallback : _finishCallbacks)
                finishCallback();
            _finishCallbacks.clear();
        }

        if (_audioPlayers.empty())
            _unscheduleUpdate();
    }
    else if (!_audioPlayers.empty() && !_finishCallbacks.empty())
        _unscheduleUpdate();
}

void AudioEngineImpl::_unscheduleUpdate()
{
    if (_scheduled)
    {
        _scheduled = false;
        _scheduler->unschedule(AX_SCHEDULE_SELECTOR(AudioEngineImpl::update), this);
    }
}

void AudioEngineImpl::uncache(std::string_view filePath)
{
    _audioCaches.erase(filePath);
}

void AudioEngineImpl::uncacheAll()
{
    // prevent player hold invalid AudioCache* pointer, since all audio caches purged
    for (auto&& player : _audioPlayers)
        player.second->setCache(nullptr);

    _audioCaches.clear();
}
}  // namespace ax
