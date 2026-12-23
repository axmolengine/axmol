/****************************************************************************
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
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

#ifndef __tests__VideoPlayerTest__
#define __tests__VideoPlayerTest__

#include "../UIScene.h"

DEFINE_TEST_SUITE(VideoPlayerTests);

class VideoPlayerTest : public UIScene
{
public:
    CREATE_FUNC(VideoPlayerTest);

    virtual bool init() override;

    void menuCloseCallback(ax::Object* sender);

    void menuRatioCallback(ax::Object* sender);
    void menuResourceVideoCallback(ax::Object* sender);
    void menuOnlineVideoCallback(ax::Object* sender);

    void menuFullScreenCallback(ax::Object* sender);
    void menuPauseCallback(ax::Object* sender);
    void menuResumeCallback(ax::Object* sender);
    void menuStopCallback(ax::Object* sender);
    void menuHintCallback(ax::Object* sender);
    void menuLoopCallback(ax::Object* sender);

    void sliderCallback(ax::Object* sender, ax::ui::Slider::EventType eventType);

    void videoEventCallback(ax::Object* sender, ax::ui::VideoPlayer::EventType eventType);

    void onEnter() override;
    void onExit() override;

private:
    void createVideo();
    void createSlider();

    ax::ui::VideoPlayer* _videoPlayer = nullptr;
    ax::Label* _videoStateLabel;
    ax::Label* _loopStatusLabel;
    ax::Rect _visibleRect;
};

class SimpleVideoPlayerTest : public UIScene
{
public:
    CREATE_FUNC(SimpleVideoPlayerTest);

    SimpleVideoPlayerTest();

    virtual bool init() override;

    void menuCloseCallback(ax::Object* sender);
    void switchStyleCallback(ax::Object* sender);
    void switchUserInputCallback(ax::Object* sender);

    void onEnter() override;
    void onExit() override;

private:
    void createVideo();

    ax::Rect _visibleRect;
    ax::ui::VideoPlayer* _videoPlayer = nullptr;

    ax::MenuItemFont* _switchUserInputEnabled;
    ax::MenuItemFont* _switchStyle;

    bool _userInputEnabled;
    ax::ui::VideoPlayer::StyleType _style;

    void updateButtonsTexts();
};

class VideoPlayerMissingSourceTest : public UIScene
{
public:
    CREATE_FUNC(VideoPlayerMissingSourceTest);

    bool init() override;
    void onEnter() override;
    void onExit() override;

    void menuRemote404Callback(ax::Object* sender);
    void menuRemoteUnreachableCallback(ax::Object* sender);
    void menuLocalRelativeMissingCallback(ax::Object* sender);
    void menuLocalAbsoluteMissingCallback(ax::Object* sender);
    void menuLocalFileUrlMissingCallback(ax::Object* sender);
    void menuInvalidUtf8UrlCallback(ax::Object* sender);

    void videoEventCallback(ax::Object* sender, ax::ui::VideoPlayer::EventType eventType);

private:
    void createVideo();
    void updateStatusLabel(std::string_view eventName);

    ax::ui::VideoPlayer* _videoPlayer = nullptr;
    ax::Label* _videoStateLabel       = nullptr;
    ax::Label* _sourceLabel           = nullptr;
    ax::Rect _visibleRect;
};

class VideoPlayerNonAlignedSizeTest : public UIScene
{
public:
    CREATE_FUNC(VideoPlayerNonAlignedSizeTest);

    bool init() override;
    void onEnter() override;
    void onExit() override;
    void update(float dt) override;

    void menuPlay614x818H264Callback(ax::Object* sender);
    void menuPlay640x818H264Callback(ax::Object* sender);
    void menuPlay614x818H265Callback(ax::Object* sender);
    void menuPlay1280x720BaselineCallback(ax::Object* sender);
    void menuToggleStressSwitchCallback(ax::Object* sender);

    void videoEventCallback(ax::Object* sender, ax::ui::VideoPlayer::EventType eventType);

private:
    void playSource(std::string_view relativePath);
    void updateStatusLabel();

    ax::ui::VideoPlayer* _videoPlayer{nullptr};
    ax::Label* _videoStateLabel{nullptr};
    ax::Label* _sourceLabel{nullptr};
    ax::MenuItemFont* _stressSwitchItem{nullptr};
    ax::Rect _visibleRect;
    std::string _lastEventName{"IDLE"};
    float _statusRefreshAccum{0.0f};
    bool _stressSwitchEnabled{false};
    size_t _stressIndex{0};
};

#endif  // __tests__VideoPlayerTest__
