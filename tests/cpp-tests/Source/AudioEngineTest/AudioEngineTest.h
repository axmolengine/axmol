/****************************************************************************
 Copyright (c) 2014-2016 Chukong Technologies Inc.
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include "axmol/platform/PlatformConfig.h"

#ifndef __NEWAUDIOENGINE_TEST_H_
#    define __NEWAUDIOENGINE_TEST_H_

#    include "axmol/axmol.h"
#    include "../BaseTest.h"

#    include "axmol/audio/AudioEngine.h"

DEFINE_TEST_SUITE(AudioEngineTests);

class AudioEngineTestDemo : public TestCase
{
public:
    AudioEngineTestDemo();

    std::string title() const override;
    void onExit() override;

    void onBackCallback(ax::Object* sender) override;

protected:
    std::shared_ptr<bool> _isDestroyed;
};

class AudioControlTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioControlTest);

    virtual ~AudioControlTest();

    bool init() override;

    void update(float dt) override;

    std::string title() const override;

private:
    int _audioID;
    bool _loopEnabled;
    bool _hrtfEnabled;
    float _volume;
    float _duration;
    float _timeRatio;

    void* _playItem;
    void* _timeSlider;
    bool _updateTimeSlider;
    bool _isStopped;
    ax::Label* _playOverLabel;
};

class AudioOpusTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioOpusTest);

    virtual ~AudioOpusTest();

    bool init() override;

    void onEnter() override;

    std::string title() const override;

private:
    ax::Label* _stateLabel = nullptr;
    int _audioID           = -1;
};

class AudioWavTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioWavTest);

    virtual ~AudioWavTest();

    bool init() override;

    void onEnter() override;

    std::string title() const override;

private:
    int _audioID = -1;

    int _curIndex = -1;
    std::vector<std::string> _wavFiles;

    ax::Label* _stateLabel = nullptr;
};

class PlaySimultaneouslyTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(PlaySimultaneouslyTest);

    virtual ~PlaySimultaneouslyTest();

    bool init() override;

    std::string title() const override;

private:
    static const int TEST_COUNT = 10;
    std::string _files[TEST_COUNT];

    void* _playItem;
    int _playingcount;
};

class AudioProfileTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioProfileTest);

    virtual ~AudioProfileTest();

    bool init() override;

    std::string title() const override;
    std::string subtitle() const override;

    void update(float dt) override;

private:
    static const int FILE_COUNT = 2;
    std::string _files[FILE_COUNT];
    ax::AudioProfile _audioProfile;

    int _audioCount;
    ax::Label* _showLabel;
    float _time;
    float _minDelay;
    void* _timeSlider;
};

class InvalidAudioFileTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(InvalidAudioFileTest);

    virtual ~InvalidAudioFileTest();

    bool init() override;

    std::string title() const override;
    std::string subtitle() const override;

private:
};

class LargeAudioFileTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(LargeAudioFileTest);

    virtual ~LargeAudioFileTest();

    bool init() override;

    std::string title() const override;

private:
};

class AudioLoadTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioLoadTest);

    bool init() override;

    std::string title() const override;
};

class AudioIssue18597Test : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioIssue18597Test);

    float _time;

    bool init() override;

    std::string title() const override;
    std::string subtitle() const override;
};

class AudioIssue11143Test : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioIssue11143Test);

    bool init() override;

    std::string title() const override;
    std::string subtitle() const override;
};

class AudioPerformanceTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioPerformanceTest);

    bool init() override;

    std::string title() const override;
    std::string subtitle() const override;
};

class AudioSwitchStateTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioSwitchStateTest);

    void onEnter() override;
    std::string title() const override;
    std::string subtitle() const override;
};

class AudioSmallFileTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioSmallFileTest);

    void onEnter() override;

    std::string title() const override;
    std::string subtitle() const override;
};

class AudioSmallFile2Test : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioSmallFile2Test);

    void onEnter() override;

    std::string title() const override;
    std::string subtitle() const override;
};

class AudioSmallFile3Test : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioSmallFile3Test);

    void onEnter() override;

    std::string title() const override;
    std::string subtitle() const override;
};

class AudioPauseResumeAfterPlay : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioPauseResumeAfterPlay);

    void onEnter() override;

    std::string title() const override;
    std::string subtitle() const override;
};

class AudioIssue16938Test : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioIssue16938Test);

    void onEnter() override;

    std::string title() const override;
    std::string subtitle() const override;
};

class AudioIssue3317Test : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioIssue3317Test);

    void onEnter() override;

    std::string title() const override;
    std::string subtitle() const override;

private:
    int _audioID = ax::AudioEngine::INVALID_AUDIO_ID;
    int _state   = 0;
};

class AudioPreloadSameFileMultipleTimes : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioPreloadSameFileMultipleTimes);

    void onEnter() override;

    std::string title() const override;
    std::string subtitle() const override;
};

class AudioPlayFileInWritablePath : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioPlayFileInWritablePath);

    void onEnter() override;
    void onExit() override;

    std::string title() const override;
    std::string subtitle() const override;

private:
    std::vector<std::string> _oldSearchPaths;
};

class AudioPlayInFinishedCB : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioPlayInFinishedCB);

    void onEnter() override;
    void onExit() override;

    std::string title() const override;
    std::string subtitle() const override;

private:
    void doPlay(std::string_view filename);
    void playMusic(std::string_view filename);
    std::list<std::string> _playList;
};

class AudioUncacheInFinishedCB : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioUncacheInFinishedCB);

    void onEnter() override;
    void onExit() override;

    std::string title() const override;
    std::string subtitle() const override;

private:
};

class AudioPanningTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioPanningTest);

    ~AudioPanningTest() override;

    bool init() override;
    void update(float dt) override;
    std::string title() const override;

private:
    int _audioID;
    bool _loopEnabled;
    float _volume;
    float _pan;
    float _duration;
    float _timeRatio;

    void* _playItem;
    void* _timeSlider;
    bool _updateTimeSlider;
    bool _isStopped;
    ax::Label* _playOverLabel;
};

#    if AX_USE_ALSOFT
class AudioReverbTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioReverbTest);

    ~AudioReverbTest() override;

    bool init() override;
    void update(float dt) override;
    std::string title() const override;

private:
    int _audioID;
    bool _loopEnabled;
    float _volume;
    float _duration;
    float _timeRatio;

    void* _playItem;
    void* _timeSlider;
    bool _updateTimeSlider;
    bool _isStopped;
    ax::Label* _playOverLabel;
    std::map<std::string, ax::ReverbProperties> _reverbSettingsMap;
    std::map<std::string, ax::ReverbProperties>::const_iterator _currentReverbItr;
};
#    endif

class AudioListenerOrientationTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioListenerOrientationTest);

    bool init() override;
    void onExit() override;
    std::string title() const override;
    std::string subtitle() const override;

private:
    void setListenerAngle(float degrees);

    ax::DrawNode* _listener = nullptr;
    ax::Label* _angleLabel  = nullptr;
};

class AudioVelocityTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioVelocityTest);

    bool init() override;
    void onExit() override;
    void update(float dt) override;
    std::string title() const override;
    std::string subtitle() const override;

private:
    ax::AudioId _audioID    = -1;
    ax::DrawNode* _listener = nullptr;
    ax::DrawNode* _source   = nullptr;
    ax::Label* _speedLabel  = nullptr;
    ax::Vec2 _center;
    bool _moveListener = false;
    float _speed       = 100.0f;
    float _direction   = 1.0f;
    float _offset      = -180.0f;
};

class AudioAttenuationTest : public AudioEngineTestDemo
{
public:
    CREATE_FUNC(AudioAttenuationTest);

    bool init() override;
    std::string title() const override;
    std::string subtitle() const override;

private:
    void addSlider(std::string_view name, float y, float maxValue, float* value);
    void applySettings();

    ax::AudioId _audioID     = -1;
    float _distance          = 10.0f;
    float _referenceDistance = 10.0f;
    float _maxDistance       = 100.0f;
    float _rolloffFactor     = 1.0f;
};

#endif /* defined(__NEWAUDIOENGINE_TEST_H_) */
