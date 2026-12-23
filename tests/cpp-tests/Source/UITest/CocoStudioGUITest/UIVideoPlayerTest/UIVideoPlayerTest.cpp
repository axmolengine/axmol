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

#include "UIVideoPlayerTest.h"

using namespace ax;
using namespace ax::ui;

static MenuItemFont* createMenuFontWithColor(std::string_view title,
                                             ax::ccMenuCallback&& cb,
                                             const Color3B& color = Color3B::RED)
{
    auto menuFont = ax::MenuItemFont::create(title, cb);
    menuFont->setColor(color);
    return menuFont;
}

VideoPlayerTests::VideoPlayerTests()
{
    ADD_TEST_CASE(VideoPlayerTest);
    ADD_TEST_CASE(SimpleVideoPlayerTest);
    ADD_TEST_CASE(VideoPlayerMissingSourceTest);
    ADD_TEST_CASE(VideoPlayerNonAlignedSizeTest);
}

bool VideoPlayerTest::init()
{
    if (!UIScene::init())
    {
        return false;
    }

    _visibleRect = Director::getInstance()->getRenderView()->getVisibleRect();

    MenuItemFont::setFontSize(16);

    auto fullSwitch =
        createMenuFontWithColor("FullScreenSwitch", AX_CALLBACK_1(VideoPlayerTest::menuFullScreenCallback, this));
    fullSwitch->setAnchorPoint(Vec2::ANCHOR_BOTTOM_LEFT);
    fullSwitch->setPosition(Vec2(_visibleRect.origin.x + 10, _visibleRect.origin.y + 50));

    auto pauseItem = createMenuFontWithColor("Pause", AX_CALLBACK_1(VideoPlayerTest::menuPauseCallback, this));
    pauseItem->setAnchorPoint(Vec2::ANCHOR_BOTTOM_LEFT);
    pauseItem->setPosition(Vec2(_visibleRect.origin.x + 10, _visibleRect.origin.y + 100));

    auto resumeItem = createMenuFontWithColor("Resume", AX_CALLBACK_1(VideoPlayerTest::menuResumeCallback, this));
    resumeItem->setAnchorPoint(Vec2::ANCHOR_BOTTOM_LEFT);
    resumeItem->setPosition(Vec2(_visibleRect.origin.x + 10, _visibleRect.origin.y + 150));

    auto stopItem = createMenuFontWithColor("Stop", AX_CALLBACK_1(VideoPlayerTest::menuStopCallback, this));
    stopItem->setAnchorPoint(Vec2::ANCHOR_BOTTOM_LEFT);
    stopItem->setPosition(Vec2(_visibleRect.origin.x + 10, _visibleRect.origin.y + 200));

    auto hintItem = createMenuFontWithColor("Hint", AX_CALLBACK_1(VideoPlayerTest::menuHintCallback, this));
    hintItem->setAnchorPoint(Vec2::ANCHOR_BOTTOM_LEFT);
    hintItem->setPosition(Vec2(_visibleRect.origin.x + 10, _visibleRect.origin.y + 250));

    //-------------------------------------------------------------------------------------------------------------------
    auto resourceVideo =
        createMenuFontWithColor("Play resource video", AX_CALLBACK_1(VideoPlayerTest::menuResourceVideoCallback, this));
    resourceVideo->setAnchorPoint(Vec2::ANCHOR_MIDDLE_RIGHT);
    resourceVideo->setPosition(Vec2(_visibleRect.origin.x + _visibleRect.size.width - 10, _visibleRect.origin.y + 50));

    auto onlineVideo =
        createMenuFontWithColor("Play online video", AX_CALLBACK_1(VideoPlayerTest::menuOnlineVideoCallback, this));
    onlineVideo->setAnchorPoint(Vec2::ANCHOR_MIDDLE_RIGHT);
    onlineVideo->setPosition(Vec2(_visibleRect.origin.x + _visibleRect.size.width - 10, _visibleRect.origin.y + 100));

    auto ratioSwitch = createMenuFontWithColor("KeepRatioSwitch", AX_CALLBACK_1(VideoPlayerTest::menuRatioCallback, this));
    ratioSwitch->setAnchorPoint(Vec2::ANCHOR_MIDDLE_RIGHT);
    ratioSwitch->setPosition(Vec2(_visibleRect.origin.x + _visibleRect.size.width - 10, _visibleRect.origin.y + 150));

    auto loopToggle = createMenuFontWithColor("LoopToogle", AX_CALLBACK_1(VideoPlayerTest::menuLoopCallback, this));
    loopToggle->setAnchorPoint(Vec2::ANCHOR_MIDDLE_RIGHT);
    loopToggle->setPosition(Vec2(_visibleRect.origin.x + _visibleRect.size.width - 10, _visibleRect.origin.y + 170));

    auto menu = Menu::create(resourceVideo, onlineVideo, ratioSwitch, loopToggle, fullSwitch, pauseItem, resumeItem,
                             stopItem, hintItem, nullptr);
    menu->setPosition(Vec2::ZERO);
    _uiLayer->addChild(menu, 1);

    _videoStateLabel = Label::createWithSystemFont("IDLE", "Arial", 16);
    _videoStateLabel->setAnchorPoint(Vec2::ANCHOR_MIDDLE_RIGHT);
    _videoStateLabel->setPosition(
        Vec2(_visibleRect.origin.x + _visibleRect.size.width - 10, _visibleRect.origin.y + 200));
    _uiLayer->addChild(_videoStateLabel, 1);
    _videoStateLabel->setTextColor(Color4B::YELLOW);

    _loopStatusLabel = Label::createWithSystemFont("(1)", "Arial", 10);
    _loopStatusLabel->setAnchorPoint(Vec2::ANCHOR_MIDDLE_RIGHT);
    _loopStatusLabel->setPosition(
        Vec2(_visibleRect.origin.x + _visibleRect.size.width - 10, _visibleRect.origin.y + 185));
    _uiLayer->addChild(_loopStatusLabel, 1);
    _loopStatusLabel->setTextColor(Color4B::YELLOW);

    return true;
}

void VideoPlayerTest::onEnter() {
    UIScene::onEnter();

    createVideo();
}

void VideoPlayerTest::onExit()
{
    if (_videoPlayer)
        _videoPlayer->removeFromParent();

    UIScene::onExit();
}


void VideoPlayerTest::menuCloseCallback(Object* sender)
{
    Director::getInstance()->end();
}

void VideoPlayerTest::menuFullScreenCallback(Object* sender)
{
    if (_videoPlayer)
    {
        _videoPlayer->setFullScreenEnabled(!_videoPlayer->isFullScreenEnabled());
    }
}

void VideoPlayerTest::menuRatioCallback(Object* sender)
{
    if (_videoPlayer)
    {
        _videoPlayer->setKeepAspectRatioEnabled(!_videoPlayer->isKeepAspectRatioEnabled());
    }
}

void VideoPlayerTest::menuLoopCallback(Object* sender)
{
    if (_videoPlayer)
    {
        _videoPlayer->setLooping(!_videoPlayer->isLooping());
        _loopStatusLabel->setString(_videoPlayer->isLooping() ? "(OO)" : "(1)");
    }
}

void VideoPlayerTest::menuResourceVideoCallback(Object* sender)
{
    if (_videoPlayer)
    {
#if defined(__APPLE__)
        _videoPlayer->setFileName("video/h265/1912x1080_hvc1.mp4");
#else
        _videoPlayer->setFileName("video/h265/1912x1080_hev1.mp4");
#endif
        _videoPlayer->play();
    }
}

void VideoPlayerTest::menuOnlineVideoCallback(Object* sender)
{
    if (_videoPlayer)
    {
        _videoPlayer->setURL("https://storage.googleapis.com/exoplayer-test-media-1/mp4/android-screens-25s.mp4");
        _videoPlayer->play();
    }
}

void VideoPlayerTest::menuPauseCallback(Object* sender)
{
    if (_videoPlayer)
    {
        _videoPlayer->pause();
    }
}

void VideoPlayerTest::menuResumeCallback(Object* sender)
{
    if (_videoPlayer)
    {
        _videoPlayer->resume();
    }
}

void VideoPlayerTest::menuStopCallback(Object* sender)
{
    if (_videoPlayer)
    {
        _videoPlayer->stop();
    }
}

void VideoPlayerTest::menuHintCallback(Object* sender)
{
    if (_videoPlayer)
    {
        _videoPlayer->setVisible(!_videoPlayer->isVisible());
    }
}

void VideoPlayerTest::createVideo()
{
    if (_videoPlayer)
        return;
    auto centerPos =
        Vec2(_visibleRect.origin.x + _visibleRect.size.width / 2, _visibleRect.origin.y + _visibleRect.size.height / 2);

    auto widgetSize = _widget->getContentSize();

    _videoPlayer = VideoPlayer::create();
    _videoPlayer->setPosition(centerPos);
    _videoPlayer->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
    _videoPlayer->setContentSize(Size(widgetSize.width * 0.4f, widgetSize.height * 0.4f));
    _uiLayer->addChild(_videoPlayer);

    _videoPlayer->addEventListener(AX_CALLBACK_2(VideoPlayerTest::videoEventCallback, this));
}

void VideoPlayerTest::createSlider()
{
    auto centerPos =
        Vec2(_visibleRect.origin.x + _visibleRect.size.width / 2, _visibleRect.origin.y + _visibleRect.size.height / 2);

    auto hSlider = ui::Slider::create();
    hSlider->setTouchEnabled(true);
    hSlider->loadBarTexture("cocosui/sliderTrack.png");
    hSlider->loadSlidBallTextures("cocosui/sliderThumb.png", "cocosui/sliderThumb.png", "");
    hSlider->loadProgressBarTexture("cocosui/sliderProgress.png");
    hSlider->setPosition(Vec2(centerPos.x, _visibleRect.origin.y + _visibleRect.size.height * 0.15f));
    hSlider->setPercent(50);
    hSlider->addEventListener(AX_CALLBACK_2(VideoPlayerTest::sliderCallback, this));
    _uiLayer->addChild(hSlider, 0, 1);

    auto vSlider = ui::Slider::create();
    vSlider->setTouchEnabled(true);
    vSlider->loadBarTexture("cocosui/sliderTrack.png");
    vSlider->loadSlidBallTextures("cocosui/sliderThumb.png", "cocosui/sliderThumb.png", "");
    vSlider->loadProgressBarTexture("cocosui/sliderProgress.png");
    vSlider->setPosition(Vec2(_visibleRect.origin.x + _visibleRect.size.width * 0.15f, centerPos.y));
    vSlider->setRotation(90);
    vSlider->setPercent(50);
    vSlider->addEventListener(AX_CALLBACK_2(VideoPlayerTest::sliderCallback, this));
    _uiLayer->addChild(vSlider, 0, 2);
}

void VideoPlayerTest::sliderCallback(Object* sender, ui::Slider::EventType eventType)
{
    if (eventType == Slider::EventType::ON_PERCENTAGE_CHANGED && _videoPlayer)
    {
        Slider* hSlider = (Slider*)this->getChildByTag(1);
        Slider* vSlider = (Slider*)this->getChildByTag(2);

        auto newPosX = _visibleRect.origin.x + _visibleRect.size.width / 2 + hSlider->getPercent() - 50;
        auto newPosY = _visibleRect.origin.y + _visibleRect.size.height / 2 + 50 - vSlider->getPercent();

        _videoPlayer->setPosition(Vec2(newPosX, newPosY));
    }
}

void VideoPlayerTest::videoEventCallback(Object* sender, VideoPlayer::EventType eventType)
{
    switch (eventType)
    {
    case VideoPlayer::EventType::PLAYING:
        _videoStateLabel->setString("PLAYING");
        break;
    case VideoPlayer::EventType::PAUSED:
        _videoStateLabel->setString("PAUSED");
        break;
    case VideoPlayer::EventType::STOPPED:
        _videoStateLabel->setString("STOPPED");
        break;
    case VideoPlayer::EventType::COMPLETED:
        _videoStateLabel->setString("COMPLETED");
        break;
    default:
        break;
    }
}

// Simple Video Test

SimpleVideoPlayerTest::SimpleVideoPlayerTest()
{
    _videoPlayer      = nullptr;
    _style            = ax::ui::VideoPlayer::StyleType::NONE;
    _userInputEnabled = true;

    _switchUserInputEnabled = nullptr;
    _switchStyle            = nullptr;
}

void SimpleVideoPlayerTest::updateButtonsTexts()
{
    if (_switchUserInputEnabled)
    {
        std::string str = _userInputEnabled ? "< User Input Enabled >" : "< User Input Disabled >";
        _switchUserInputEnabled->setString(str);
    }

    if (_switchStyle)
    {
        std::string str = " - ";
        switch (_style)
        {
        case ax::ui::VideoPlayer::StyleType::NONE:
            _switchUserInputEnabled->setVisible(false);
            str = "< NO Sytle >";
            break;

        case ax::ui::VideoPlayer::StyleType::DEFAULT:
            str = "< Default Style >";
            _switchUserInputEnabled->setVisible(true);
            break;

        default:
            break;
        }

        _switchStyle->setString(str);
    }
}

bool SimpleVideoPlayerTest::init()
{
    if (!UIScene::init())
    {
        return false;
    }

    _visibleRect = Director::getInstance()->getRenderView()->getVisibleRect();

    MenuItemFont::setFontSize(16);

    _switchStyle =
        createMenuFontWithColor("Switch Style", AX_CALLBACK_1(SimpleVideoPlayerTest::switchStyleCallback, this));
    _switchStyle->setAnchorPoint(Vec2::ANCHOR_BOTTOM_LEFT);
    _switchStyle->setPosition(Vec2(_visibleRect.origin.x + 10, _visibleRect.origin.y + 50));

    _switchUserInputEnabled =
        createMenuFontWithColor("Enable User Input", AX_CALLBACK_1(SimpleVideoPlayerTest::switchUserInputCallback, this));
    _switchUserInputEnabled->setAnchorPoint(Vec2::ANCHOR_BOTTOM_LEFT);
    _switchUserInputEnabled->setPosition(Vec2(_visibleRect.origin.x + 10, _visibleRect.origin.y + 100));

    auto menu = Menu::create(_switchUserInputEnabled, _switchStyle, nullptr);
    menu->setPosition(Vec2::ZERO);
    _uiLayer->addChild(menu);

    updateButtonsTexts();

    return true;
}

void SimpleVideoPlayerTest::onEnter()
{
    UIScene::onEnter();

    createVideo();
}

void SimpleVideoPlayerTest::onExit()
{
    if (_videoPlayer)
        _videoPlayer->removeFromParent();

    UIScene::onExit();
}

void SimpleVideoPlayerTest::menuCloseCallback(Object* sender)
{
    Director::getInstance()->end();
}

void SimpleVideoPlayerTest::switchStyleCallback(Object* sender)
{
    switch (_style)
    {
    case ax::ui::VideoPlayer::StyleType::NONE:
        _style = ax::ui::VideoPlayer::StyleType::DEFAULT;
        break;

    case ax::ui::VideoPlayer::StyleType::DEFAULT:
        _style = ax::ui::VideoPlayer::StyleType::NONE;
        break;

    default:
        break;
    }

    if (_videoPlayer)
    {
        _videoPlayer->setStyle(_style);
    }

    updateButtonsTexts();
}

void SimpleVideoPlayerTest::switchUserInputCallback(Object* sender)
{
    _userInputEnabled = !_userInputEnabled;
    if (_videoPlayer)
    {
        _videoPlayer->setUserInputEnabled(_userInputEnabled);
    }

    updateButtonsTexts();
}

void SimpleVideoPlayerTest::createVideo()
{
    if (_videoPlayer)
    {
        _uiLayer->removeChild(_videoPlayer);
    }
    auto centerPos =
        Vec2(_visibleRect.origin.x + _visibleRect.size.width / 2, _visibleRect.origin.y + _visibleRect.size.height / 2);

    auto widgetSize = _widget->getContentSize();

    _videoPlayer = VideoPlayer::create();
    _videoPlayer->setPosition(centerPos);
    _videoPlayer->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
    _videoPlayer->setContentSize(Size(widgetSize.width * 0.4f, widgetSize.height * 0.4f));
    _videoPlayer->setLooping(true);
    _videoPlayer->setStyle(_style);
    _videoPlayer->setUserInputEnabled(_userInputEnabled);
    _videoPlayer->setKeepAspectRatioEnabled(true);

    _uiLayer->addChild(_videoPlayer);

    _videoPlayer->setFileName("video/h264/1920x1080.mp4");
    _videoPlayer->play();
}

// Missing / Invalid Source Video Test

static std::string_view videoStateToString(VideoPlayer::MediaState state)
{
    switch (state)
    {
    case VideoPlayer::MediaState::CLOSED:
        return "CLOSED";
    case VideoPlayer::MediaState::LOADING:
        return "LOADING";
    case VideoPlayer::MediaState::PLAYING:
        return "PLAYING";
    case VideoPlayer::MediaState::PAUSED:
        return "PAUSED";
    case VideoPlayer::MediaState::STOPPED:
        return "STOPPED";
    case VideoPlayer::MediaState::FINISHED:
        return "FINISHED";
    case VideoPlayer::MediaState::ERROR:
        return "ERROR";
    default:
        return "UNKNOWN";
    }
}

bool VideoPlayerMissingSourceTest::init()
{
    if (!UIScene::init())
    {
        return false;
    }

    _visibleRect = Director::getInstance()->getRenderView()->getVisibleRect();

    MenuItemFont::setFontSize(14);

    const float leftX  = _visibleRect.origin.x + 12;
    const float rightX = _visibleRect.origin.x + _visibleRect.size.width - 12;
    const float baseY  = _visibleRect.origin.y + 70;
    const float stepY  = 40;

    auto remote404Item = createMenuFontWithColor(
        "Remote 404 (HTTPS)", AX_CALLBACK_1(VideoPlayerMissingSourceTest::menuRemote404Callback, this));
    remote404Item->setAnchorPoint(Vec2::ANCHOR_BOTTOM_LEFT);
    remote404Item->setPosition(Vec2(leftX, baseY + stepY * 2));

    auto remoteUnreachableItem = createMenuFontWithColor(
        "Remote Unreachable", AX_CALLBACK_1(VideoPlayerMissingSourceTest::menuRemoteUnreachableCallback, this));
    remoteUnreachableItem->setAnchorPoint(Vec2::ANCHOR_BOTTOM_LEFT);
    remoteUnreachableItem->setPosition(Vec2(leftX, baseY + stepY));

    auto invalidUtf8Item = createMenuFontWithColor(
        "Invalid UTF-8 URL", AX_CALLBACK_1(VideoPlayerMissingSourceTest::menuInvalidUtf8UrlCallback, this));
    invalidUtf8Item->setAnchorPoint(Vec2::ANCHOR_BOTTOM_LEFT);
    invalidUtf8Item->setPosition(Vec2(leftX, baseY));

    auto localRelItem = createMenuFontWithColor(
        "Local Missing (Rel)", AX_CALLBACK_1(VideoPlayerMissingSourceTest::menuLocalRelativeMissingCallback, this));
    localRelItem->setAnchorPoint(Vec2::ANCHOR_BOTTOM_RIGHT);
    localRelItem->setPosition(Vec2(rightX, baseY + stepY * 2));

    auto localAbsItem = createMenuFontWithColor(
        "Local Missing (Abs)", AX_CALLBACK_1(VideoPlayerMissingSourceTest::menuLocalAbsoluteMissingCallback, this));
    localAbsItem->setAnchorPoint(Vec2::ANCHOR_BOTTOM_RIGHT);
    localAbsItem->setPosition(Vec2(rightX, baseY + stepY));

    auto localFileUrlItem = createMenuFontWithColor(
        "Local Missing (file://)", AX_CALLBACK_1(VideoPlayerMissingSourceTest::menuLocalFileUrlMissingCallback, this));
    localFileUrlItem->setAnchorPoint(Vec2::ANCHOR_BOTTOM_RIGHT);
    localFileUrlItem->setPosition(Vec2(rightX, baseY));

    auto menu = Menu::create(remote404Item, remoteUnreachableItem, invalidUtf8Item, localRelItem, localAbsItem,
                             localFileUrlItem, nullptr);
    menu->setPosition(Vec2::ZERO);
    _uiLayer->addChild(menu, 1);

    const float centerX = _visibleRect.origin.x + _visibleRect.size.width * 0.5f;

    _videoStateLabel = Label::createWithSystemFont("Event: IDLE | State: CLOSED", "Arial", 14);
    _videoStateLabel->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
    _videoStateLabel->setPosition(Vec2(centerX, _visibleRect.origin.y + _visibleRect.size.height - 75));
    _videoStateLabel->setTextColor(Color4B::YELLOW);
    _uiLayer->addChild(_videoStateLabel, 1);

    _sourceLabel = Label::createWithSystemFont("Source: (none)", "Arial", 12);
    _sourceLabel->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
    _sourceLabel->setPosition(Vec2(centerX, _visibleRect.origin.y + _visibleRect.size.height - 95));
    _sourceLabel->setTextColor(Color4B::WHITE);
    _uiLayer->addChild(_sourceLabel, 1);

    return true;
}

void VideoPlayerMissingSourceTest::onEnter()
{
    UIScene::onEnter();

    createVideo();
}

void VideoPlayerMissingSourceTest::onExit()
{
    if (_videoPlayer)
    {
        _videoPlayer->removeFromParent();
        _videoPlayer = nullptr;
    }

    UIScene::onExit();
}

void VideoPlayerMissingSourceTest::createVideo()
{
    if (_videoPlayer)
        return;

    auto centerPos =
        Vec2(_visibleRect.origin.x + _visibleRect.size.width / 2, _visibleRect.origin.y + _visibleRect.size.height / 2);
    auto widgetSize = _widget->getContentSize();

    _videoPlayer = VideoPlayer::create();
    _videoPlayer->setPosition(centerPos);
    _videoPlayer->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
    _videoPlayer->setContentSize(Size(widgetSize.width * 0.35f, widgetSize.height * 0.35f));
    _uiLayer->addChild(_videoPlayer);

    _videoPlayer->addEventListener(AX_CALLBACK_2(VideoPlayerMissingSourceTest::videoEventCallback, this));
    updateStatusLabel("IDLE");
}

void VideoPlayerMissingSourceTest::updateStatusLabel(std::string_view eventName)
{
    if (!_videoStateLabel)
        return;

    auto stateStr = _videoPlayer ? videoStateToString(_videoPlayer->getState()) : "NONE"sv;
    _videoStateLabel->setString(fmt::format("Event: {} | State: {}", eventName, stateStr));
}

void VideoPlayerMissingSourceTest::menuRemote404Callback(Object* sender)
{
    if (!_videoPlayer)
        return;

    constexpr std::string_view url =
        "https://storage.googleapis.com/exoplayer-test-media-1/mp4/nonexistent-video-404.mp4"sv;
    _sourceLabel->setString(fmt::format("Source: {}", url));
    _videoPlayer->setURL("");
    _videoPlayer->setURL(url);
    _videoPlayer->play();
    updateStatusLabel("PLAY_REQUESTED");
}

void VideoPlayerMissingSourceTest::menuRemoteUnreachableCallback(Object* sender)
{
    if (!_videoPlayer)
        return;

    constexpr std::string_view url = "http://127.0.0.1:1/nonexistent.mp4"sv;
    _sourceLabel->setString(fmt::format("Source: {}", url));
    _videoPlayer->setURL("");
    _videoPlayer->setURL(url);
    _videoPlayer->play();
    updateStatusLabel("PLAY_REQUESTED");
}

void VideoPlayerMissingSourceTest::menuLocalRelativeMissingCallback(Object* sender)
{
    if (!_videoPlayer)
        return;

    constexpr std::string_view path = "video/nonexistent_local_video.mp4"sv;
    _sourceLabel->setString(fmt::format("Source (rel): {}", path));
    _videoPlayer->setURL("");
    _videoPlayer->setFileName(path);
    _videoPlayer->play();
    updateStatusLabel("PLAY_REQUESTED");
}

void VideoPlayerMissingSourceTest::menuLocalAbsoluteMissingCallback(Object* sender)
{
    if (!_videoPlayer)
        return;

    auto absPath = FileUtils::getInstance()->getWritablePath() + "nonexistent_local_video.mp4";
    _sourceLabel->setString(fmt::format("Source (abs): {}", absPath));
    _videoPlayer->setURL("");
    _videoPlayer->setFileName(absPath);
    _videoPlayer->play();
    updateStatusLabel("PLAY_REQUESTED");
}

void VideoPlayerMissingSourceTest::menuLocalFileUrlMissingCallback(Object* sender)
{
    if (!_videoPlayer)
        return;

    constexpr std::string_view url = "file:///nonexistent_axmol_test/nonexistent.mp4"sv;
    _sourceLabel->setString(fmt::format("Source: {}", url));
    _videoPlayer->setURL("");
    _videoPlayer->setURL(url);
    _videoPlayer->play();
    updateStatusLabel("PLAY_REQUESTED");
}

void VideoPlayerMissingSourceTest::menuInvalidUtf8UrlCallback(Object* sender)
{
    if (!_videoPlayer)
        return;

    constexpr std::string_view url = "https://example.com/\xFF\xFE.mp4"sv;
    _sourceLabel->setString("Source: https://example.com/<0xFF 0xFE>.mp4");
    _videoPlayer->setURL("");
    _videoPlayer->setURL(url);
    _videoPlayer->play();
    updateStatusLabel("PLAY_REQUESTED");
}

void VideoPlayerMissingSourceTest::videoEventCallback(Object* sender, VideoPlayer::EventType ev)
{
    switch (ev)
    {
    case VideoPlayer::EventType::PLAYING:
        updateStatusLabel("PLAYING");
        break;
    case VideoPlayer::EventType::PAUSED:
        updateStatusLabel("PAUSED");
        break;
    case VideoPlayer::EventType::STOPPED:
        updateStatusLabel("STOPPED");
        break;
    case VideoPlayer::EventType::COMPLETED:
        updateStatusLabel("COMPLETED");
        break;
    case VideoPlayer::EventType::ERROR:
        updateStatusLabel("ERROR");
        break;
    default:
        break;
    }
}

// Non-16-Aligned Size Video Test

bool VideoPlayerNonAlignedSizeTest::init()
{
    if (!UIScene::init())
    {
        return false;
    }

    _visibleRect = Director::getInstance()->getRenderView()->getVisibleRect();

    const auto widgetSize = _widget->getContentSize();
    const float centerX   = widgetSize.width * 0.5f;
    const float centerY   = widgetSize.height * 0.5f - 8.0f;
    const float leftX     = 16.0f;
    const float rightX    = widgetSize.width - 16.0f;

    MenuItemFont::setFontSize(12);

    auto play614H264Item = createMenuFontWithColor(
        "614x818 H264", AX_CALLBACK_1(VideoPlayerNonAlignedSizeTest::menuPlay614x818H264Callback, this));
    play614H264Item->setAnchorPoint(Vec2::ANCHOR_MIDDLE_LEFT);
    play614H264Item->setPosition(Vec2(leftX, centerY + 40.0f));

    auto play640H264Item = createMenuFontWithColor(
        "640x818 H264", AX_CALLBACK_1(VideoPlayerNonAlignedSizeTest::menuPlay640x818H264Callback, this));
    play640H264Item->setAnchorPoint(Vec2::ANCHOR_MIDDLE_LEFT);
    play640H264Item->setPosition(Vec2(leftX, centerY));

    auto play614H265Item = createMenuFontWithColor(
        "614x818 H265", AX_CALLBACK_1(VideoPlayerNonAlignedSizeTest::menuPlay614x818H265Callback, this));
    play614H265Item->setAnchorPoint(Vec2::ANCHOR_MIDDLE_LEFT);
    play614H265Item->setPosition(Vec2(leftX, centerY - 40.0f));

    auto baselineItem = createMenuFontWithColor(
        "1280x720 H264", AX_CALLBACK_1(VideoPlayerNonAlignedSizeTest::menuPlay1280x720BaselineCallback, this));
    baselineItem->setAnchorPoint(Vec2::ANCHOR_MIDDLE_RIGHT);
    baselineItem->setPosition(Vec2(rightX, centerY + 24.0f));

    _stressSwitchItem = createMenuFontWithColor(
        "Stress: OFF", AX_CALLBACK_1(VideoPlayerNonAlignedSizeTest::menuToggleStressSwitchCallback, this));
    _stressSwitchItem->setAnchorPoint(Vec2::ANCHOR_MIDDLE_RIGHT);
    _stressSwitchItem->setPosition(Vec2(rightX, centerY - 24.0f));

    auto menu = Menu::create(play614H264Item, play640H264Item, play614H265Item, baselineItem, _stressSwitchItem,
                             nullptr);
    menu->setPosition(Vec2::ZERO);
    _uiLayer->addChild(menu, 1);

    _videoStateLabel = Label::createWithSystemFont("Event: IDLE | State: CLOSED | 0.00/0.00s", "Arial", 11);
    _videoStateLabel->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
    _videoStateLabel->setPosition(Vec2(centerX, widgetSize.height - 54.0f));
    _videoStateLabel->setTextColor(Color4B::YELLOW);
    _uiLayer->addChild(_videoStateLabel, 1);

    _sourceLabel = Label::createWithSystemFont("Source: (none)", "Arial", 10);
    _sourceLabel->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
    _sourceLabel->setPosition(Vec2(centerX, widgetSize.height - 68.0f));
    _sourceLabel->setTextColor(Color4B::WHITE);
    _uiLayer->addChild(_sourceLabel, 1);

    return true;
}

void VideoPlayerNonAlignedSizeTest::onEnter()
{
    UIScene::onEnter();

    scheduleUpdate();
    playSource("video/h264/614x818.mp4"sv);
}

void VideoPlayerNonAlignedSizeTest::onExit()
{
    unschedule("__non_aligned_switch_stress"sv);
    unscheduleUpdate();
    if (_videoPlayer)
    {
        _videoPlayer->removeFromParent();
        _videoPlayer = nullptr;
    }

    UIScene::onExit();
}

void VideoPlayerNonAlignedSizeTest::update(float dt)
{
    UIScene::update(dt);

    _statusRefreshAccum += dt;
    if (_statusRefreshAccum >= 0.1f)
    {
        _statusRefreshAccum = 0.0f;
        updateStatusLabel();
    }
}

void VideoPlayerNonAlignedSizeTest::playSource(std::string_view relativePath)
{
    if (_videoPlayer)
    {
        _videoPlayer->removeFromParent();
        _videoPlayer = nullptr;
    }

    const auto widgetSize = _widget->getContentSize();
    const auto centerPos  = Vec2(widgetSize.width * 0.5f, widgetSize.height * 0.5f - 8.0f);

    _videoPlayer = VideoPlayer::create();
    _videoPlayer->setPosition(centerPos);
    _videoPlayer->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
    _videoPlayer->setContentSize(Size(widgetSize.width * 0.36f, widgetSize.height * 0.46f));
    _videoPlayer->setLooping(true);
    _videoPlayer->setKeepAspectRatioEnabled(true);
    _videoPlayer->addEventListener(AX_CALLBACK_2(VideoPlayerNonAlignedSizeTest::videoEventCallback, this));
    _uiLayer->addChild(_videoPlayer);

    _videoPlayer->setFileName(relativePath);
    _videoPlayer->play();

    if (_sourceLabel)
        _sourceLabel->setString(fmt::format("Source: {}", relativePath));
    _lastEventName = "PLAY_REQUESTED";
    updateStatusLabel();
}

void VideoPlayerNonAlignedSizeTest::updateStatusLabel()
{
    if (!_videoStateLabel)
        return;

    const auto stateStr    = _videoPlayer ? videoStateToString(_videoPlayer->getState()) : "NONE"sv;
    const auto currentTime = _videoPlayer ? _videoPlayer->getCurrentTime() : 0.0f;
    const auto duration    = _videoPlayer ? _videoPlayer->getDuration() : 0.0f;
    _videoStateLabel->setString(
        fmt::format("Event: {} | State: {} | {:.2f}/{:.2f}s", _lastEventName, stateStr, currentTime, duration));
}

void VideoPlayerNonAlignedSizeTest::menuPlay614x818H264Callback(Object* sender)
{
    playSource("video/h264/614x818.mp4"sv);
}

void VideoPlayerNonAlignedSizeTest::menuPlay640x818H264Callback(Object* sender)
{
    playSource("video/h264/640x818.mp4"sv);
}

void VideoPlayerNonAlignedSizeTest::menuPlay614x818H265Callback(Object* sender)
{
    playSource("video/h265/614x818_hvc1.mp4"sv);
}

void VideoPlayerNonAlignedSizeTest::menuPlay1280x720BaselineCallback(Object* sender)
{
    playSource("video/h264/1280x720.mp4"sv);
}

void VideoPlayerNonAlignedSizeTest::menuToggleStressSwitchCallback(Object* sender)
{
    _stressSwitchEnabled = !_stressSwitchEnabled;
    if (_stressSwitchItem)
        _stressSwitchItem->setString(_stressSwitchEnabled ? "Stress: ON" : "Stress: OFF");

    if (_stressSwitchEnabled)
    {
        static constexpr std::string_view kSources[] = {
            "video/h264/614x818.mp4"sv,
            "video/h264/640x818.mp4"sv,
            "video/h265/614x818_hvc1.mp4"sv,
            "video/h264/1280x720.mp4"sv,
        };
        schedule([this](float) {
            playSource(kSources[_stressIndex % std::size(kSources)]);
            ++_stressIndex;
        }, 1.5f, "__non_aligned_switch_stress"sv);
    }
    else
    {
        unschedule("__non_aligned_switch_stress"sv);
    }
}

void VideoPlayerNonAlignedSizeTest::videoEventCallback(Object* sender, VideoPlayer::EventType ev)
{
    switch (ev)
    {
    case VideoPlayer::EventType::PLAYING:
        _lastEventName = "PLAYING";
        break;
    case VideoPlayer::EventType::PAUSED:
        _lastEventName = "PAUSED";
        break;
    case VideoPlayer::EventType::STOPPED:
        _lastEventName = "STOPPED";
        break;
    case VideoPlayer::EventType::COMPLETED:
        _lastEventName = "COMPLETED";
        break;
    case VideoPlayer::EventType::ERROR:
        _lastEventName = "ERROR";
        break;
    default:
        break;
    }
    updateStatusLabel();
}
