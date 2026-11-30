/****************************************************************************
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

//
//  NewEventDispatcherTest.cpp
//  samples
//
//  Created by James Chen on 9/13/13.
//
//

#include "EventDispatcherTest.h"
#include "testResource.h"

using namespace ax;

namespace
{

class TextButton : public Label
{
public:
    static TextButton* create(std::string_view text, const std::function<void(TextButton*)>& onTriggered)
    {
        auto ret = new TextButton();

        TTFConfig ttfconfig("fonts/arial.ttf", 25);
        if (ret->setTTFConfig(ttfconfig))
        {
            ret->setString(text);
            ret->_onTriggered = onTriggered;

            ret->autorelease();

            return ret;
        }

        delete ret;
        return nullptr;
    }

    void setEnabled(bool enabled)
    {
        _enabled = enabled;
        if (_enabled)
        {
            this->setColor(Color32::white);
        }
        else
        {
            this->setColor(Color32::gray);
        }
    }

private:
    TextButton() : _onTriggered(nullptr), _enabled(true)
    {
        auto listener = PointerEventListener::create();

        listener->onPointerDown   = AX_CALLBACK_1(TextButton::onPointerDown, this);
        listener->onPointerUp     = AX_CALLBACK_1(TextButton::onPointerUp, this);
        listener->onPointerCancel = AX_CALLBACK_1(TextButton::onPointerCancel, this);

        _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);
    }

    bool touchHits(PointerEvent* event)
    {
        auto hitPos = this->convertToNodeSpace(event->getWorldPoint());
        if (hitPos.x >= 0 && hitPos.y >= 0 && hitPos.x <= _contentSize.width && hitPos.y <= _contentSize.height)
        {
            return true;
        }
        return false;
    }

    bool onPointerDown(PointerEvent* event)
    {
        auto hits = touchHits(event);
        if (hits)
        {
            scaleButtonTo(0.95f);
        }
        return hits;
    }

    void onPointerUp(PointerEvent* event)
    {
        if (_enabled)
        {
            auto hits = touchHits(event);
            if (hits && _onTriggered)
            {
                _onTriggered(this);
            }
        }

        scaleButtonTo(1);
    }

    void onPointerCancel(PointerEvent* event) { scaleButtonTo(1); }

    void scaleButtonTo(float scale)
    {
        auto action = ScaleTo::create(0.05f, scale);
        action->setTag(10000);
        stopActionByTag(10000);
        runAction(action);
    }

    std::function<void(TextButton*)> _onTriggered;

    bool _enabled;
};
}  // namespace

EventDispatcherTests::EventDispatcherTests()
{
    ADD_TEST_CASE(RemovePointerListenerOnPointerDown);
    ADD_TEST_CASE(TouchableSpriteTest);
    ADD_TEST_CASE(FixedPriorityTest);
    ADD_TEST_CASE(RemoveListenerWhenDispatching);
    ADD_TEST_CASE(CustomEventTest);
    ADD_TEST_CASE(LabelKeyboardEventTest);
    ADD_TEST_CASE(SpriteAccelerationEventTest);
    ADD_TEST_CASE(RemoveAndRetainNodeTest);
    ADD_TEST_CASE(RemoveListenerAfterAddingTest);
    ADD_TEST_CASE(DirectorEventTest);
    ADD_TEST_CASE(GlobalZTouchTest);
    ADD_TEST_CASE(StopPropagationTest);
    ADD_TEST_CASE(PauseResumeTargetTest);
    ADD_TEST_CASE(PauseResumeTargetTest2);
    ADD_TEST_CASE(PauseResumeTargetTest3);
    ADD_TEST_CASE(Issue4129);
    ADD_TEST_CASE(Issue4160);
    ADD_TEST_CASE(DanglingNodePointersTest);
    ADD_TEST_CASE(RegisterAndUnregisterWhileEventHanldingTest);
    ADD_TEST_CASE(WindowEventsTest);
    ADD_TEST_CASE(Issue8194);
    ADD_TEST_CASE(Issue9898);
    ADD_TEST_CASE(XRInputEventTest);
    ADD_TEST_CASE(PointerEventSyncTest);
}

std::string EventDispatcherTestDemo::title() const
{
    return "No title";
}

// TouchableSpriteTest
void TouchableSpriteTest::onEnter()
{
    EventDispatcherTestDemo::onEnter();

    Vec2 origin = Director::getInstance()->getVisibleOrigin();
    Size size   = Director::getInstance()->getVisibleSize();

    auto containerForSprite1 = Node::create();
    auto sprite1             = Sprite::create("Images/CyanSquare.png");
    sprite1->setPosition(origin + Vec2(size.width / 2, size.height / 2) + Vec2(-80.0f, 80.0f));
    containerForSprite1->addChild(sprite1);
    addChild(containerForSprite1, 10);

    auto sprite2 = Sprite::create("Images/MagentaSquare.png");
    sprite2->setPosition(origin + Vec2(size.width / 2, size.height / 2));
    addChild(sprite2, 20);

    auto sprite3 = Sprite::create("Images/YellowSquare.png");
    sprite3->setPosition(Vec2(0, 0));
    sprite2->addChild(sprite3, 1);

    // Make sprite1 touchable
    auto listener1 = PointerEventListener::create();

    listener1->onPointerDown = [](PointerEvent* event) {
        auto target = static_cast<Sprite*>(event->getCurrentTarget());

        Vec2 locationInNode = target->convertToNodeSpace(event->getWorldPoint());
        Size s              = target->getContentSize();
        Rect rect           = Rect(0, 0, s.width, s.height);

        if (rect.containsPoint(locationInNode))
        {
            AXLOGD("sprite began... x = {}, y = {}", locationInNode.x, locationInNode.y);
            target->setOpacity(180);
            event->stopPropagation();
            return true;
        }
        return false;
    };

    listener1->onPointerMove = [](PointerEvent* event) {
        if (!event->isCaptured())
            return;
        auto target = static_cast<Sprite*>(event->getCurrentTarget());
        target->setPosition(target->getPosition() + (event->getWorldPoint() - event->getPrevWorldPoint()));
    };

    listener1->onPointerUp = [=](PointerEvent* event) {
        auto target = static_cast<Sprite*>(event->getCurrentTarget());
        AXLOGD("sprite onPointerUp.. ");
        target->setOpacity(255);
        if (target == sprite2)
        {
            containerForSprite1->setLocalZOrder(100);
        }
        else if (target == sprite1)
        {
            containerForSprite1->setLocalZOrder(0);
        }
    };

    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener1, sprite1);
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener1->clone(), sprite2);
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener1->clone(), sprite3);

    auto removeAllTouchItem = MenuItemFont::create("Remove All Touch Listeners", [this, listener1](Object* sender) {
        auto senderItem = static_cast<MenuItemFont*>(sender);
        senderItem->setString("Only Next item could be clicked");
        _eventDispatcher->removeEventListenersForType(EventListener::Type::POINTER);

        auto nextItem = MenuItemFont::create("Next", [this](Object* sender) { getTestSuite()->enterNextTest(); });

        nextItem->setFontSizeObj(16);
        nextItem->setPosition(VisibleRect::right() + Vec2(-100.0f, -30.0f));

        auto menu2 = Menu::create(nextItem, nullptr);
        menu2->setPosition(Vec2(0, 0));
        menu2->setAnchorPoint(Vec2(0, 0));
        this->addChild(menu2);
    });

    removeAllTouchItem->setFontSizeObj(16);
    removeAllTouchItem->setPosition(VisibleRect::right() + Vec2(-100.0f, 0.0f));

    auto menu = Menu::create(removeAllTouchItem, nullptr);
    menu->setPosition(Vec2(0, 0));
    menu->setAnchorPoint(Vec2(0, 0));
    addChild(menu);
}

std::string TouchableSpriteTest::title() const
{
    return "Touchable Sprite Test";
}

std::string TouchableSpriteTest::subtitle() const
{
    return "Please drag the blocks";
}

// FixedPriorityChangedTest

class TouchableSprite : public Sprite
{
public:
    static TouchableSprite* create(int priority = 0)
    {
        auto ret = new TouchableSprite(priority);
        if (ret->init())
        {
            ret->autorelease();
        }
        else
        {
            AX_SAFE_DELETE(ret);
        }
        return ret;
    }

protected:
    TouchableSprite(int priority) : _listener(nullptr), _fixedPriority(priority), _removeListenerOnTouchEnded(false) {}

    virtual bool init() override
    {
        if (!Sprite::init())
            return false;

        auto listener = PointerEventListener::create();

        listener->onPointerDown = [this](PointerEvent* event) {
            Vec2 locationInNode = this->convertToNodeSpace(event->getWorldPoint());
            Size s              = this->getContentSize();
            Rect rect           = Rect(0, 0, s.width, s.height);

            if (rect.containsPoint(locationInNode))
            {
                AXLOGD("TouchableSprite: onPointerDown ...");
                this->setColor(Color32::red);
                event->stopPropagation();
                return true;
            }
            return false;
        };

        listener->onPointerUp = [this](PointerEvent* event) {
            AXLOGD("TouchableSprite: onPointerUp ...");
            this->setColor(Color32::white);

            if (_removeListenerOnTouchEnded)
            {
                _eventDispatcher->removeEventListener(_listener);
                _listener = nullptr;
            }
        };

        if (_fixedPriority != 0)
        {
            _eventDispatcher->addEventListenerWithFixedPriority(listener, _fixedPriority);
        }
        else
        {
            _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);
        }

        _listener = listener;
        return true;
    }

    virtual void onExit() override
    {
        if (_listener != nullptr && _fixedPriority != 0)
        {
            _eventDispatcher->removeEventListener(_listener);
        }

        Sprite::onExit();
    }

public:
    void removeListenerOnTouchEnded(bool toRemove) { _removeListenerOnTouchEnded = toRemove; };

    inline EventListener* getListener() { return _listener; };

private:
    EventListener* _listener;
    int _fixedPriority;
    bool _removeListenerOnTouchEnded;
};

void FixedPriorityTest::onEnter()
{
    EventDispatcherTestDemo::onEnter();

    Vec2 origin = Director::getInstance()->getVisibleOrigin();
    Size size   = Director::getInstance()->getVisibleSize();

    auto sprite1 = TouchableSprite::create(30);
    sprite1->setTexture("Images/CyanSquare.png");
    sprite1->setPosition(origin + Vec2(size.width / 2, size.height / 2) + Vec2(-80.0f, 40.0f));
    addChild(sprite1, 10);

    auto sprite2 = TouchableSprite::create(20);
    sprite2->setTexture("Images/MagentaSquare.png");
    sprite2->setPosition(origin + Vec2(size.width / 2, size.height / 2));
    addChild(sprite2, 20);

    auto sprite3 = TouchableSprite::create(10);
    sprite3->setTexture("Images/YellowSquare.png");
    sprite3->setPosition(Vec2(0, 0));
    sprite2->addChild(sprite3, 1);
}

std::string FixedPriorityTest::title() const
{
    return "Fixed priority test";
}

std::string FixedPriorityTest::subtitle() const
{
    return "Fixed Priority, Blue: 30, Red: 20, Yellow: 10\n The lower value the higher priority will be.";
}

// RemovePointerListenerOnPointerDown
void RemovePointerListenerOnPointerDown::onEnter()
{
    EventDispatcherTestDemo::onEnter();

    Vec2 origin = Director::getInstance()->getVisibleOrigin();
    Size size   = Director::getInstance()->getVisibleSize();

    auto statusLabel = Label::createWithSystemFont("Remove PointerListener onPoinerDown, shouldn't crash!", "", 20);
    statusLabel->setPosition(origin + Vec2(size.width / 2, size.height - 90));
    addChild(statusLabel);

    auto sprite1 = Sprite::create("Images/CyanSquare.png");
    sprite1->setPosition(origin + Vec2(size.width / 2, size.height / 2));
    addChild(sprite1, 10);

    // Make sprite1 touchable
    auto listener1 = PointerEventListener::create();
    setUserObject(listener1);

    listener1->onPointerDown = [sprite1, statusLabel, listener1, this](PointerEvent* event) {
        Vec2 locationInNode = sprite1->convertToNodeSpace(event->getWorldPoint());
        Size s              = sprite1->getContentSize();
        Rect rect           = Rect(0, 0, s.width, s.height);

        if (rect.containsPoint(locationInNode))
        {
            sprite1->setColor(Color32::red);

            _eventDispatcher->removeEventListener(listener1);

            statusLabel->setString(
                fmt::format("The PointerListener: {} was removed, shouldn't crash", fmt::ptr(listener1)));
            return true;
        }
        return false;
    };

    listener1->onPointerUp = [=](PointerEvent* event) {
        AXASSERT(false, "Shouldn't go here because the listener should removed in onPointerDown");
    };

    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener1, sprite1);
}

std::string RemovePointerListenerOnPointerDown::title() const
{
    return "Remove PointerListener onPointerDown";
}

std::string RemovePointerListenerOnPointerDown::subtitle() const
{
    return "";
}

// RemoveListenerWhenDispatching
void RemoveListenerWhenDispatching::onEnter()
{
    EventDispatcherTestDemo::onEnter();

    Vec2 origin = Director::getInstance()->getVisibleOrigin();
    Size size   = Director::getInstance()->getVisibleSize();

    auto sprite1 = Sprite::create("Images/CyanSquare.png");
    sprite1->setPosition(origin + Vec2(size.width / 2, size.height / 2));
    addChild(sprite1, 10);

    // Make sprite1 touchable
    auto listener1 = PointerEventListener::create();
    setUserObject(listener1);

    //    std::shared_ptr<bool> firstClick(new bool(true));

    listener1->onPointerDown = [=](PointerEvent* event) {
        Vec2 locationInNode = sprite1->convertToNodeSpace(event->getWorldPoint());
        Size s              = sprite1->getContentSize();
        Rect rect           = Rect(0, 0, s.width, s.height);

        if (rect.containsPoint(locationInNode))
        {
            sprite1->setColor(Color32::red);
            return true;
        }
        return false;
    };

    listener1->onPointerUp = [=](PointerEvent* event) { sprite1->setColor(Color32::white); };

    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener1, sprite1);

    auto statusLabel = Label::createWithSystemFont("The sprite could be touched!", "", 20);
    statusLabel->setPosition(origin + Vec2(size.width / 2, size.height - 90));
    addChild(statusLabel);
    std::shared_ptr<bool> enable(new bool(true));
    // Enable/Disable item
    auto toggleItem =
        MenuItemToggle::createWithCallback([this, enable, listener1, statusLabel, sprite1](Object* sender) {
        if (*enable)
        {
            _eventDispatcher->removeEventListener(listener1);
            statusLabel->setString("The sprite could not be touched!");

            (*enable) = false;
        }
        else
        {
            _eventDispatcher->addEventListenerWithSceneGraphPriority(listener1, sprite1);
            statusLabel->setString("The sprite could be touched!");

            (*enable) = true;
        }
    }, MenuItemFont::create("Enabled"), MenuItemFont::create("Disabled"), nullptr);

    toggleItem->setPosition(origin + Vec2(size.width / 2, 80.0f));
    auto menu = Menu::create(toggleItem, nullptr);
    menu->setPosition(Vec2(0.0f, 0.0f));
    menu->setAnchorPoint(Vec2(0.0f, 0.0f));
    addChild(menu, -1);
}

std::string RemoveListenerWhenDispatching::title() const
{
    return "Add and remove listener\n when dispatching event";
}

std::string RemoveListenerWhenDispatching::subtitle() const
{
    return "";
}

// CustomEventTest
void CustomEventTest::onEnter()
{
    EventDispatcherTestDemo::onEnter();

    Vec2 origin = Director::getInstance()->getVisibleOrigin();
    Size size   = Director::getInstance()->getVisibleSize();

    MenuItemFont::setFontSize(20);

    auto statusLabel = Label::createWithSystemFont("No custom event 1 received!", "", 20);
    statusLabel->setPosition(origin + Vec2(size.width / 2, size.height - 90));
    addChild(statusLabel);

    _listener = CustomEventListener::create("game_custom_event1", [statusLabel](CustomEvent* event) {
        std::string str("Custom event 1 received, ");
        auto& buf = *static_cast<std::string*>(event->getUserData());
        str += buf;
        str += " times";
        statusLabel->setString(str);
    });

    _eventDispatcher->addEventListenerWithFixedPriority(_listener, 1);

    auto sendItem = MenuItemFont::create("Send Custom Event 1", [this](Object* /*sender*/) {
        static int count = 0;
        ++count;
        auto str = fmt::to_string(count);
        CustomEvent event("game_custom_event1");
        event.setUserData(&str);
        _eventDispatcher->dispatchEvent(&event);
    });
    sendItem->setPosition(origin + Vec2(size.width / 2, size.height / 2));

    auto statusLabel2 = Label::createWithSystemFont("No custom event 2 received!", "", 20);
    statusLabel2->setPosition(origin + Vec2(size.width / 2, size.height - 120));
    addChild(statusLabel2);

    _listener2 = CustomEventListener::create("game_custom_event2", [=](CustomEvent* event) {
        std::string str("Custom event 2 received, ");
        auto& buf = *static_cast<std::string*>(event->getUserData());
        str += buf;
        str += " times";
        statusLabel2->setString(str.c_str());
    });

    _eventDispatcher->addEventListenerWithFixedPriority(_listener2, 1);

    auto sendItem2 = MenuItemFont::create("Send Custom Event 2", [this](Object* /*sender*/) {
        static int count = 0;
        ++count;
        auto buf = fmt::to_string(count);
        CustomEvent event("game_custom_event2");
        event.setUserData(&buf);
        _eventDispatcher->dispatchEvent(&event);
    });
    sendItem2->setPosition(origin + Vec2(size.width / 2, size.height / 2 - 40));

    auto menu = Menu::create(sendItem, sendItem2, nullptr);
    menu->setPosition(Vec2(0, 0));
    menu->setAnchorPoint(Vec2(0, 0));
    addChild(menu, -1);
}

void CustomEventTest::onExit()
{
    _eventDispatcher->removeEventListener(_listener);
    _eventDispatcher->removeEventListener(_listener2);
    EventDispatcherTestDemo::onExit();
}

std::string CustomEventTest::title() const
{
    return "Send custom event";
}

std::string CustomEventTest::subtitle() const
{
    return "";
}

// LabelKeyboardEventTest
void LabelKeyboardEventTest::onEnter()
{
    EventDispatcherTestDemo::onEnter();

    Vec2 origin = Director::getInstance()->getVisibleOrigin();
    Size size   = Director::getInstance()->getVisibleSize();

#ifdef AX_PLATFORM_PC
    auto statusLabel = Label::createWithSystemFont("No keyboard event received!", "", 20);
    statusLabel->setPosition(origin + Vec2(size.width / 2, size.height / 2));
    addChild(statusLabel);

    auto listener          = KeyboardEventListener::create();
    listener->onKeyPressed = [](KeyboardEvent* event) {
        char buf[100];
        auto keyCode = event->getKeyCode();
        auto infoStr = fmt::format_to_z(buf, "Key {} was pressed!", (int)keyCode);
        auto label   = static_cast<Label*>(event->getCurrentTarget());
        label->setString(infoStr);

        switch (keyCode)
        {
        case KeyboardEvent::KeyCode::KEY_1:
            Director::getInstance()->setStatsAnchor(AnchorPreset::BOTTOM_LEFT);
            break;
        case KeyboardEvent::KeyCode::KEY_4:
            Director::getInstance()->setStatsAnchor(AnchorPreset::CENTER_LEFT);
            break;
        case KeyboardEvent::KeyCode::KEY_7:
            Director::getInstance()->setStatsAnchor(AnchorPreset::TOP_LEFT);
            break;
        case KeyboardEvent::KeyCode::KEY_8:
            Director::getInstance()->setStatsAnchor(AnchorPreset::TOP_CENTER);
            break;
        case KeyboardEvent::KeyCode::KEY_9:
            Director::getInstance()->setStatsAnchor(AnchorPreset::TOP_RIGHT);
            break;
        case KeyboardEvent::KeyCode::KEY_6:
            Director::getInstance()->setStatsAnchor(AnchorPreset::CENTER_RIGHT);
            break;
        case KeyboardEvent::KeyCode::KEY_3:
            Director::getInstance()->setStatsAnchor(AnchorPreset::BOTTOM_RIGHT);
            break;
        case KeyboardEvent::KeyCode::KEY_2:
            Director::getInstance()->setStatsAnchor(AnchorPreset::BOTTOM_CENTER);
            break;
        case KeyboardEvent::KeyCode::KEY_5:
            Director::getInstance()->setStatsAnchor(AnchorPreset::CENTER);
            break;
        default:
            break;
        }
    };

    listener->onKeyReleased = [](KeyboardEvent* event) {
        char buf[100];
        auto infoStr = fmt::format_to_z(buf, "Key {} was released!", (int)event->getKeyCode());
        auto label   = static_cast<Label*>(event->getCurrentTarget());
        label->setString(infoStr);
    };

    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, statusLabel);
#else
    auto& layerSize            = this->getContentSize();
    static AnchorPreset anchor = AnchorPreset::BOTTOM_LEFT;
    anchor                     = AnchorPreset::BOTTOM_LEFT;
    auto playPrev              = TextButton::create("Show Fps Prev Pos", [=](TextButton* button) {
        if (anchor > AnchorPreset::BOTTOM_LEFT)
        {
            anchor = static_cast<AnchorPreset>((int)anchor - 1);
            Director::getInstance()->setStatsAnchor(anchor);
        }
    });
    playPrev->setPosition(layerSize.width * 0.35f, layerSize.height * 0.5f);
    addChild(playPrev);

    auto playNext = TextButton::create("Show Fps Next Pos", [=](TextButton* button) {
        if (anchor < AnchorPreset::TOP_RIGHT)
        {
            anchor = static_cast<AnchorPreset>((int)anchor + 1);
            Director::getInstance()->setStatsAnchor(anchor);
        }
    });
    playNext->setPosition(layerSize.width * 0.65f, layerSize.height * 0.5f);
    addChild(playNext);
    Director::getInstance()->setStatsAnchor(AnchorPreset::BOTTOM_LEFT);
#endif
}

std::string LabelKeyboardEventTest::title() const
{
    return "Label Receives Keyboard Event";
}

std::string LabelKeyboardEventTest::subtitle() const
{
#ifdef AX_PLATFORM_PC
    return "Press keys 1 through 9 to change the stats anchor on the screen.";
#else
    return "Change the stats anchor [1-9]";
#endif
}

// SpriteAccelerationEventTest
void SpriteAccelerationEventTest::onEnter()
{
#define FIX_POS(_pos, _min, _max) \
    if (_pos < _min)              \
        _pos = _min;              \
    else if (_pos > _max)         \
        _pos = _max;

    EventDispatcherTestDemo::onEnter();

    Vec2 origin = Director::getInstance()->getVisibleOrigin();
    Size size   = Director::getInstance()->getVisibleSize();

    Device::setAccelerometerEnabled(true);

    auto sprite = Sprite::create(s_Ball);
    sprite->setPosition(origin + Vec2(size.width / 2, size.height / 2));
    addChild(sprite);

    auto listener = AccelerationEventListener::create([=](AccelerationEvent* event) {
        auto ballSize = sprite->getContentSize();

        auto ptNow = sprite->getPosition();

        auto& acc = event->getAcceleration();

        AXLOGD("acc: x = {}, y = {}", acc.x, acc.y);

        ptNow.x += acc.x * 9.81f;
        ptNow.y += acc.y * 9.81f;

        FIX_POS(ptNow.x, (VisibleRect::left().x + ballSize.width / 2.0),
                (VisibleRect::right().x - ballSize.width / 2.0f));
        FIX_POS(ptNow.y, (VisibleRect::bottom().y + ballSize.height / 2.0),
                (VisibleRect::top().y - ballSize.height / 2.0f));
        sprite->setPosition(ptNow);
    });

    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, sprite);
}

void SpriteAccelerationEventTest::onExit()
{
    Device::setAccelerometerEnabled(false);
    EventDispatcherTestDemo::onExit();
}

std::string SpriteAccelerationEventTest::title() const
{
    return "Sprite Receives Acceleration Event";
}

std::string SpriteAccelerationEventTest::subtitle() const
{
    return "Please move your device\n(Only available on mobile)";
}

// RemoveAndRetainNodeTest
void RemoveAndRetainNodeTest::onEnter()
{
    _spriteSaved = false;

    EventDispatcherTestDemo::onEnter();

    Vec2 origin = Director::getInstance()->getVisibleOrigin();
    Size size   = Director::getInstance()->getVisibleSize();

    _sprite = Sprite::create("Images/CyanSquare.png");
    _sprite->setPosition(origin + Vec2(size.width / 2, size.height / 2));
    addChild(_sprite, 10);

    // Make sprite1 touchable
    auto listener1 = PointerEventListener::create();

    listener1->onPointerDown = [](PointerEvent* event) {
        auto target = static_cast<Sprite*>(event->getCurrentTarget());

        Vec2 locationInNode = target->convertToNodeSpace(event->getWorldPoint());
        Size s              = target->getContentSize();
        Rect rect           = Rect(0, 0, s.width, s.height);

        if (rect.containsPoint(locationInNode))
        {
            AXLOGD("sprite began... x = {}, y = {}", locationInNode.x, locationInNode.y);
            target->setOpacity(180);
            return true;
        }
        return false;
    };

    listener1->onPointerMove = [](PointerEvent* event) {
        if (!event->isCaptured())
            return;
        auto target = static_cast<Sprite*>(event->getCurrentTarget());
        target->setPosition(target->getPosition() + (event->getWorldPoint() - event->getPrevWorldPoint()));
    };

    listener1->onPointerUp = [=](PointerEvent* event) {
        auto target = static_cast<Sprite*>(event->getCurrentTarget());
        AXLOGD("sprite onPointerUp.. ");
        target->setOpacity(255);
    };

    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener1, _sprite);

    this->runAction(Sequence::create(DelayTime::create(5.0f), CallFunc::create([this]() {
        _spriteSaved = true;
        _sprite->retain();
        _sprite->removeFromParentAndCleanup(false);
    }),
                                     DelayTime::create(5.0f), CallFunc::create([this]() {
        _spriteSaved = false;
        this->addChild(_sprite);
        _sprite->release();
    }),
                                     nullptr));
}

void RemoveAndRetainNodeTest::onExit()
{
    EventDispatcherTestDemo::onExit();
    if (_spriteSaved)
    {
        _sprite->release();
    }
}

std::string RemoveAndRetainNodeTest::title() const
{
    return "RemoveAndRetainNodeTest";
}

std::string RemoveAndRetainNodeTest::subtitle() const
{
    return "Sprite should be removed after 5s, add to scene again after 5s";
}

// RemoveListenerAfterAddingTest
void RemoveListenerAfterAddingTest::onEnter()
{
    EventDispatcherTestDemo::onEnter();

    auto item1 = MenuItemFont::create("Click Me 1", [this](Object* sender) {
        auto listener           = PointerEventListener::create();
        listener->onPointerDown = [](PointerEvent* event) -> bool {
            AXASSERT(false, "Should not come here!");
            return true;
        };

        _eventDispatcher->addEventListenerWithFixedPriority(listener, -1);
        _eventDispatcher->removeEventListener(listener);
    });

    item1->setPosition(VisibleRect::center() + Vec2(0.0f, 80.0f));

    auto addNextButton = [this]() {
        auto next = MenuItemFont::create("Please Click Me To Reset!",
                                         [this](Object* sender) { getTestSuite()->restartCurrTest(); });
        next->setPosition(VisibleRect::center() + Vec2(0.0f, -40.0f));

        auto menu = Menu::create(next, nullptr);
        menu->setPosition(VisibleRect::leftBottom());
        menu->setAnchorPoint(Vec2::zero);
        this->addChild(menu);
    };

    auto item2 = MenuItemFont::create("Click Me 2", [this, addNextButton](Object* sender) {
        auto listener           = PointerEventListener::create();
        listener->onPointerDown = [](PointerEvent* event) -> bool {
            AXASSERT(false, "Should not come here!");
            return true;
        };

        _eventDispatcher->addEventListenerWithFixedPriority(listener, -1);
        _eventDispatcher->removeEventListenersForType(EventListener::Type::POINTER);

        addNextButton();
    });

    item2->setPosition(VisibleRect::center() + Vec2(0.0f, 40.0f));

    auto item3 = MenuItemFont::create("Click Me 3", [this, addNextButton](Object* /*sender*/) {
        auto listener           = PointerEventListener::create();
        listener->onPointerDown = [](PointerEvent* event) -> bool {
            AXASSERT(false, "Should not come here!");
            return true;
        };

        _eventDispatcher->addEventListenerWithFixedPriority(listener, -1);
        _eventDispatcher->removeAllEventListeners();

        addNextButton();
    });

    item3->setPosition(VisibleRect::center());

    auto menu = Menu::create(item1, item2, item3, nullptr);
    menu->setPosition(VisibleRect::leftBottom());
    menu->setAnchorPoint(Vec2::zero);

    addChild(menu);
}

void RemoveListenerAfterAddingTest::onExit()
{
    EventDispatcherTestDemo::onExit();
}

std::string RemoveListenerAfterAddingTest::title() const
{
    return "RemoveListenerAfterAddingTest";
}

std::string RemoveListenerAfterAddingTest::subtitle() const
{
    return "Should not crash!";
}

//
// DirectorEventTest
//
DirectorEventTest::DirectorEventTest() : _count1(0), _count2(0), _count3(0), _count4(0) {}

void DirectorEventTest::onEnter()
{
    EventDispatcherTestDemo::onEnter();

    Size s = Director::getInstance()->getCanvasSize();

    TTFConfig ttfConfig("fonts/arial.ttf", 20);

    _label1 = Label::createWithTTF(ttfConfig, "Update: 0");
    _label1->setAnchorPoint(Anchors::bottomLeft);
    _label1->setPosition(30, s.height / 2 + 60);
    this->addChild(_label1);

    _label2 = Label::createWithTTF(ttfConfig, "Visit: 0");
    _label2->setAnchorPoint(Anchors::bottomLeft);
    _label2->setPosition(30, s.height / 2 + 20);
    this->addChild(_label2);

    _label3 = Label::createWithTTF(ttfConfig, "Draw: 0");
    _label3->setAnchorPoint(Anchors::bottomLeft);
    _label3->setPosition(30, 30);
    _label3->setPosition(30, s.height / 2 - 20);
    this->addChild(_label3);

    _label4 = Label::createWithTTF(ttfConfig, "Projection: 0");
    _label4->setAnchorPoint(Anchors::bottomLeft);
    _label4->setPosition(30, 30);
    _label4->setPosition(30, s.height / 2 - 60);
    this->addChild(_label4);

    auto dispatcher = Director::getInstance()->getEventDispatcher();

    _event1 = dispatcher->addCustomEventListener(Director::EVENT_AFTER_UPDATE,
                                                 std::bind(&DirectorEventTest::onEvent1, this, std::placeholders::_1));
    _event2 = dispatcher->addCustomEventListener(Director::EVENT_AFTER_VISIT,
                                                 std::bind(&DirectorEventTest::onEvent2, this, std::placeholders::_1));
    _event3 = dispatcher->addCustomEventListener(Director::EVENT_AFTER_DRAW, [&](CustomEvent* event) {
        char buf[20];
        auto infoStr = fmt::format_to_z(buf, "Draw: {}", _count3++);
        _label3->setString(buf);
    });
    _event1->retain();
    _event2->retain();
    _event3->retain();

    scheduleUpdate();
}

void DirectorEventTest::update(float dt)
{
    static float time = 0;

    time += dt;
    if (time > 0.5)
    {
        time = 0;
    }
}

void DirectorEventTest::onExit()
{
    EventDispatcherTestDemo::onExit();

    auto dispatcher = Director::getInstance()->getEventDispatcher();
    dispatcher->removeEventListener(_event1);
    dispatcher->removeEventListener(_event2);
    dispatcher->removeEventListener(_event3);

    _event1->release();
    _event2->release();
    _event3->release();
}

void DirectorEventTest::onEvent1(CustomEvent* event)
{
    char buf[20];
    auto infoStr = fmt::format_to_z(buf, "Update: {}", _count1++);
    _label1->setString(infoStr);
}

void DirectorEventTest::onEvent2(CustomEvent* event)
{
    char buf[20];
    auto infoStr = fmt::format_to_z(buf, "Visit: {}", _count2++);
    _label2->setString(infoStr);
}

std::string DirectorEventTest::title() const
{
    return "Testing Director Events";
}

std::string DirectorEventTest::subtitle() const
{
    return "after visit, after draw, after update, projection changed";
}

// GlobalZTouchTest
GlobalZTouchTest::GlobalZTouchTest() : _sprite(nullptr), _accum(0)
{

    auto listener = PointerEventListener::create();

    listener->onPointerDown = [](PointerEvent* event) {
        auto target = static_cast<Sprite*>(event->getCurrentTarget());

        Vec2 locationInNode = target->convertToNodeSpace(event->getWorldPoint());
        Size s              = target->getContentSize();
        Rect rect           = Rect(0, 0, s.width, s.height);

        if (rect.containsPoint(locationInNode))
        {
            AXLOGD("sprite began... x = {}, y = {}", locationInNode.x, locationInNode.y);
            target->setOpacity(180);
            event->stopPropagation();
            return true;
        }
        return false;
    };

    listener->onPointerMove = [](PointerEvent* event) {
        if (!event->isCaptured())
            return;
        auto target = static_cast<Sprite*>(event->getCurrentTarget());
        target->setPosition(target->getPosition() + (event->getWorldPoint() - event->getPrevWorldPoint()));
    };

    listener->onPointerUp = [=](PointerEvent* event) {
        auto target = static_cast<Sprite*>(event->getCurrentTarget());
        AXLOGD("sprite onPointerUp.. ");
        target->setOpacity(255);
    };

    const int SPRITE_COUNT = 8;

    for (int i = 0; i < SPRITE_COUNT; i++)
    {
        Sprite* sprite;
        if (i == 4)
        {
            sprite  = Sprite::create("Images/CyanSquare.png");
            _sprite = sprite;
            _sprite->setGlobalZOrder(-1);
        }
        else
        {
            sprite = Sprite::create("Images/YellowSquare.png");
        }

        _eventDispatcher->addEventListenerWithSceneGraphPriority(listener->clone(), sprite);

        this->addChild(sprite);

        Size visibleSize = Director::getInstance()->getVisibleSize();
        sprite->setPosition(VisibleRect::left().x + visibleSize.width / (SPRITE_COUNT - 1) * i,
                            VisibleRect::center().y);
    }

    this->scheduleUpdate();
}

void GlobalZTouchTest::update(float dt)
{
    _accum += dt;
    if (_accum > 2.0f)
    {
        float z = _sprite->getGlobalZOrder();
        _sprite->setGlobalZOrder(-z);
        _accum = 0;
    }
}

std::string GlobalZTouchTest::title() const
{
    return "Global Z Value, Try touch blue sprite";
}

std::string GlobalZTouchTest::subtitle() const
{
    return "Blue Sprite should change go from foreground to background";
}

StopPropagationTest::StopPropagationTest()
{
    static const int TAG_BLUE_SPRITE  = 101;
    static const int TAG_BLUE_SPRITE2 = 102;

    auto listener1 = PointerEventListener::create();

    auto topHalfHitTest = [this](PointerEvent* event, Vec3* /*outHitPoint*/) {
        return this->isPointInTopHalfAreaOfScreen(event->getWorldPoint());
    };

    auto bottomHalfHitTest = [this](PointerEvent* event, Vec3* /*outHitPoint*/) {
        return !this->isPointInTopHalfAreaOfScreen(event->getWorldPoint());
    };

    listener1->onPointerDown = [this](PointerEvent* event) {
        // Skip if don't touch top half screen.
        if (!this->isPointInTopHalfAreaOfScreen(event->getWorldPoint()))
            return false;

        auto target = static_cast<Sprite*>(event->getCurrentTarget());
        AXASSERT(target->getTag() == TAG_BLUE_SPRITE, "Yellow blocks shouldn't response event.");

        if (this->isPointInNode(event->getWorldPoint(), target))
        {
            target->setOpacity(180);
            event->stopPropagation();
            return true;
        }

        // Stop propagation, so yellow blocks will not be able to receive event.
        event->stopPropagation();
        return false;
    };

    listener1->onPointerUp = [=](PointerEvent* event) {
        auto target = static_cast<Sprite*>(event->getCurrentTarget());
        target->setOpacity(255);
    };

    auto listener2           = PointerEventListener::create();
    listener2->onPointerDown = [this](PointerEvent* event) {
        // Skip if don't touch top half screen.
        if (this->isPointInTopHalfAreaOfScreen(event->getWorldPoint()))
            return false;

        auto target = static_cast<Sprite*>(event->getCurrentTarget());
        AXASSERT(target->getTag() == TAG_BLUE_SPRITE2, "Yellow blocks shouldn't response event.");

        if (this->isPointInNode(event->getWorldPoint(), target))
        {
            target->setOpacity(180);
        }
        // Stop propagation, so yellow blocks will not be able to receive event.
        event->stopPropagation();

        return true;
    };

    listener2->onPointerUp = [this](PointerEvent* event) {
        // Skip if don't touch top half screen.
        if (this->isPointInTopHalfAreaOfScreen(event->getWorldPoint()))
            return;

        auto target = static_cast<Sprite*>(event->getCurrentTarget());
        AXASSERT(target->getTag() == TAG_BLUE_SPRITE2, "Yellow blocks shouldn't response event.");

        if (this->isPointInNode(event->getWorldPoint(), target))
        {
            target->setOpacity(255);
        }
        // Stop propagation, so yellow blocks will not be able to receive event.
        event->stopPropagation();
    };

    auto keyboardEventListener          = KeyboardEventListener::create();
    keyboardEventListener->onKeyPressed = [](KeyboardEvent* event) {
        auto target = static_cast<Sprite*>(event->getCurrentTarget());
        AX_UNUSED_PARAM(target);
        AXASSERT(target->getTag() == TAG_BLUE_SPRITE || target->getTag() == TAG_BLUE_SPRITE2,
                 "Yellow blocks shouldn't response event.");
        // Stop propagation, so yellow blocks will not be able to receive event.
        event->stopPropagation();
    };

    const int SPRITE_COUNT = 8;

    for (int i = 0; i < SPRITE_COUNT; i++)
    {
        Sprite* sprite;
        Sprite* sprite2;

        if (i == 4)
        {
            sprite = Sprite::create("Images/CyanSquare.png");
            sprite->setTag(TAG_BLUE_SPRITE);
            addChild(sprite, 100);

            sprite2 = Sprite::create("Images/CyanSquare.png");
            sprite2->setTag(TAG_BLUE_SPRITE2);
            addChild(sprite2, 100);
        }
        else
        {
            sprite = Sprite::create("Images/YellowSquare.png");
            addChild(sprite, 0);
            sprite2 = Sprite::create("Images/YellowSquare.png");
            addChild(sprite2, 0);
        }

        auto spriteListener = listener1->clone();
        if (sprite->getTag() == TAG_BLUE_SPRITE)
            spriteListener->onPointerHitTest = topHalfHitTest;
        _eventDispatcher->addEventListenerWithSceneGraphPriority(spriteListener, sprite);

        _eventDispatcher->addEventListenerWithSceneGraphPriority(keyboardEventListener->clone(), sprite);

        auto sprite2Listener = listener2->clone();
        if (sprite2->getTag() == TAG_BLUE_SPRITE2)
            sprite2Listener->onPointerHitTest = bottomHalfHitTest;
        _eventDispatcher->addEventListenerWithSceneGraphPriority(sprite2Listener, sprite2);

        _eventDispatcher->addEventListenerWithSceneGraphPriority(keyboardEventListener->clone(), sprite2);

        Size visibleSize = Director::getInstance()->getVisibleSize();
        sprite->setPosition(VisibleRect::left().x + visibleSize.width / (SPRITE_COUNT - 1) * i,
                            VisibleRect::center().y + sprite2->getContentSize().height / 2 + 10);
        sprite2->setPosition(VisibleRect::left().x + visibleSize.width / (SPRITE_COUNT - 1) * i,
                             VisibleRect::center().y - sprite2->getContentSize().height / 2 - 10);
    }
}

bool StopPropagationTest::isPointInNode(Vec2 pt, Node* node)
{
    Vec2 locationInNode = node->convertToNodeSpace(pt);
    Size s              = node->getContentSize();
    Rect rect           = Rect(0, 0, s.width, s.height);

    if (rect.containsPoint(locationInNode))
    {
        return true;
    }
    return false;
}

bool StopPropagationTest::isPointInTopHalfAreaOfScreen(Vec2 pt)
{
    Size canvasSize = Director::getInstance()->getCanvasSize();

    if (pt.y >= canvasSize.height / 2)
    {
        return true;
    }

    return false;
}

std::string StopPropagationTest::title() const
{
    return "Stop Propagation Test";
}

std::string StopPropagationTest::subtitle() const
{
    return "Shouldn't crash and only blue block could be clicked";
}

// PauseResumeTargetTest
PauseResumeTargetTest::PauseResumeTargetTest()
{
    Vec2 origin = Director::getInstance()->getVisibleOrigin();
    Size size   = Director::getInstance()->getVisibleSize();

    auto sprite1 = TouchableSprite::create();
    sprite1->setTexture("Images/CyanSquare.png");
    sprite1->setPosition(origin + Vec2(size.width / 2, size.height / 2) + Vec2(-80.0f, 40.0f));
    addChild(sprite1, -10);

    auto sprite2 = TouchableSprite::create();
    sprite2->setTexture("Images/MagentaSquare.png");
    sprite2->setPosition(origin + Vec2(size.width / 2, size.height / 2));
    addChild(sprite2, -20);

    auto sprite3 = TouchableSprite::create(100);  // Sprite3 uses fixed priority listener
    sprite3->setTexture("Images/YellowSquare.png");
    sprite3->setPosition(Vec2(0, 0));
    sprite2->addChild(sprite3, -1);

    auto popup = MenuItemFont::create("Popup", [this, sprite3](Object* sender) {
        sprite3->getListener()->setEnabled(false);
        _eventDispatcher->pauseEventListenersForTarget(this, true);

        auto colorLayer = LayerColor::create(Color32(0, 0, 255, 100));
        this->addChild(colorLayer, 99999);

        auto closeItem = MenuItemFont::create("close", [this, colorLayer, sprite3](Object* /*sender*/) {
            colorLayer->removeFromParent();
            _eventDispatcher->resumeEventListenersForTarget(this, true);
            sprite3->getListener()->setEnabled(true);
        });

        closeItem->setPosition(VisibleRect::center());

        auto closeMenu = Menu::create(closeItem, nullptr);
        closeMenu->setAnchorPoint(Anchors::bottomLeft);
        closeMenu->setPosition(Vec2::zero);

        colorLayer->addChild(closeMenu);
    });

    popup->setAnchorPoint(Anchors::rightCenter);
    popup->setPosition(VisibleRect::right());

    auto menu = Menu::create(popup, nullptr);
    menu->setAnchorPoint(Anchors::bottomLeft);
    menu->setPosition(Vec2::zero);

    addChild(menu);
}

PauseResumeTargetTest::~PauseResumeTargetTest() {}

std::string PauseResumeTargetTest::title() const
{
    return "PauseResumeTargetTest";
}

std::string PauseResumeTargetTest::subtitle() const
{
    return "Yellow block uses fixed priority";
}

// PauseResumeTargetTest2
PauseResumeTargetTest2::PauseResumeTargetTest2()
{
    MenuItemFont::getFontSize();
    Vec2 origin = Director::getInstance()->getVisibleOrigin();
    Size size   = Director::getInstance()->getVisibleSize();

    _touchableSprite = TouchableSprite::create();
    _touchableSprite->retain();
    _touchableSprite->setTexture("Images/CyanSquare.png");
    _touchableSprite->setPosition(origin + Vec2(size.width / 2, size.height / 2) + Vec2(-80.0f, 40.0f));
    addChild(_touchableSprite);

    _itemPauseTouch = MenuItemFont::create("pauseTouch", [this](Object* /*sender*/) {
        _itemPauseTouch->setEnabled(false);
        _itemResumeTouch->setEnabled(true);

        _eventDispatcher->pauseEventListenersForTarget(_touchableSprite);
    });

    _itemPauseTouch->setAnchorPoint(Anchors::rightCenter);
    _itemPauseTouch->setPosition(VisibleRect::right() + Vec2(-150.0f, 0.0f));

    _itemResumeTouch = MenuItemFont::create("resumeTouch", [this](Object* /*sender*/) {
        _itemPauseTouch->setEnabled(true);
        _itemResumeTouch->setEnabled(false);

        _eventDispatcher->resumeEventListenersForTarget(_touchableSprite);
    });

    _itemResumeTouch->setAnchorPoint(Anchors::rightCenter);
    _itemResumeTouch->setPosition(VisibleRect::right() + Vec2(0, 0));

    _itemAddToScene = MenuItemFont::create("addToScene", [this](Object* /*sender*/) {
        _itemAddToScene->setEnabled(false);
        _itemRemoveFromScene->setEnabled(true);

        this->addChild(_touchableSprite);
    });

    _itemAddToScene->setAnchorPoint(Anchors::rightCenter);
    _itemAddToScene->setPosition(VisibleRect::right() + Vec2(-150.0f, -50.0f));

    _itemRemoveFromScene = MenuItemFont::create("removeFromScene", [this](Object* /*sender*/) {
        _itemAddToScene->setEnabled(true);
        _itemRemoveFromScene->setEnabled(false);
        _touchableSprite->removeFromParentAndCleanup(false);
    });

    _itemRemoveFromScene->setAnchorPoint(Anchors::rightCenter);
    _itemRemoveFromScene->setPosition(VisibleRect::right() + Vec2(0.0f, -50.0f));

    _itemAddToScene->setEnabled(false);
    _itemResumeTouch->setEnabled(false);

    _itemPauseTouch->setFontSizeObj(20);
    _itemResumeTouch->setFontSizeObj(20);
    _itemAddToScene->setFontSizeObj(20);
    _itemRemoveFromScene->setFontSizeObj(20);

    auto menu = Menu::create(_itemPauseTouch, _itemResumeTouch, _itemAddToScene, _itemRemoveFromScene, nullptr);
    menu->setAnchorPoint(Anchors::bottomLeft);
    menu->setPosition(Vec2::zero);

    addChild(menu);
}

PauseResumeTargetTest2::~PauseResumeTargetTest2()
{
    _touchableSprite->release();
}

std::string PauseResumeTargetTest2::title() const
{
    return "PauseResumeTargetTest2";
}

std::string PauseResumeTargetTest2::subtitle() const
{
    return "";
}

// PauseResumeTargetTest3
PauseResumeTargetTest3::PauseResumeTargetTest3()
{
    MenuItemFont::getFontSize();
    Vec2 origin = Director::getInstance()->getVisibleOrigin();
    Size size   = Director::getInstance()->getVisibleSize();

    _touchableSprite = Sprite::create("Images/CyanSquare.png");
    _touchableSprite->setPosition(origin + Vec2(size.width / 2, size.height / 2) + Vec2(-80.0f, 40.0f));
    addChild(_touchableSprite);

    auto item = MenuItemFont::create("addListener", [this](Object* sender) {
        MenuItemFont* senderItem = static_cast<MenuItemFont*>(sender);
        senderItem->setEnabled(false);

        auto listener = PointerEventListener::create();

        listener->onPointerDown = [this](PointerEvent* event) {
            Vec2 locationInNode = _touchableSprite->convertToNodeSpace(event->getWorldPoint());
            Size s              = _touchableSprite->getContentSize();
            Rect rect           = Rect(0, 0, s.width, s.height);

            if (rect.containsPoint(locationInNode))
            {
                AXLOGD("TouchableSprite: onPointerDown ...");
                _touchableSprite->setColor(Color32::red);
                return true;
            }
            return false;
        };

        listener->onPointerUp = [this](PointerEvent* event) {
            AXLOGD("TouchableSprite: onPointerUp ...");
            _touchableSprite->setColor(Color32::white);
        };

        _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, _touchableSprite);
        _eventDispatcher->pauseEventListenersForTarget(_touchableSprite);
    });

    item->setAnchorPoint(Anchors::rightCenter);
    item->setPosition(VisibleRect::right());

    auto menu = Menu::create(item, nullptr);
    menu->setAnchorPoint(Anchors::bottomLeft);
    menu->setPosition(Vec2::zero);

    addChild(menu);
}

PauseResumeTargetTest3::~PauseResumeTargetTest3() {}

std::string PauseResumeTargetTest3::title() const
{
    return "PauseResumeTargetTest3";
}

std::string PauseResumeTargetTest3::subtitle() const
{
    return "Sprite should not be touchable";
}

// Issue4129
Issue4129::Issue4129() : _bugFixed(false)
{
    _customlistener = _eventDispatcher->addCustomEventListener(EVENT_COME_TO_BACKGROUND, [this](CustomEvent* event) {
        auto label = Label::createWithSystemFont("Yeah, this issue was fixed.", "", 20);
        label->setAnchorPoint(Vec2(0.0f, 0.5f));
        label->setPosition(Vec2(VisibleRect::left() + Vec2(0.0f, 30.0f)));
        this->addChild(label);

        // After test, remove it.
        _eventDispatcher->removeEventListener(_customlistener);
        _customlistener = nullptr;

        _bugFixed = true;
    });

    auto removeAllTouchItem = MenuItemFont::create("Remove All Listeners", [this](Object* sender) {
        auto senderItem = static_cast<MenuItemFont*>(sender);
        senderItem->setString("Only 'Reset' item could be clicked");

        _eventDispatcher->removeAllEventListeners();

        auto nextItem = MenuItemFont::create("Reset", [this](Object* /*sender*/) {
            AXASSERT(_bugFixed, "This issue was not fixed!");
            getTestSuite()->restartCurrTest();
        });

        nextItem->setFontSizeObj(16);
        nextItem->setPosition(VisibleRect::right() + Vec2(-100.0f, -30.0f));

        auto menu2 = Menu::create(nextItem, nullptr);
        menu2->setPosition(Vec2(0, 0));
        menu2->setAnchorPoint(Vec2(0, 0));
        this->addChild(menu2);

        // Simulate to dispatch 'come to background' event
        _eventDispatcher->dispatchCustomEvent(EVENT_COME_TO_BACKGROUND, nullptr, true);
    });

    removeAllTouchItem->setFontSizeObj(16);
    removeAllTouchItem->setPosition(VisibleRect::right() + Vec2(-100.0f, 0.0f));

    auto menu = Menu::create(removeAllTouchItem, nullptr);
    menu->setPosition(Vec2(0, 0));
    menu->setAnchorPoint(Vec2(0, 0));
    addChild(menu);
}

Issue4129::~Issue4129()
{
    if (_customlistener)
    {
        _eventDispatcher->removeEventListener(_customlistener);
    }
}

std::string Issue4129::title() const
{
    return "Issue 4129: Remove All Listeners";
}

std::string Issue4129::subtitle() const
{
    return "Should see 'Yeah, this issue was fixed.'";
}

// Issue4160
Issue4160::Issue4160()
{
    Vec2 origin = Director::getInstance()->getVisibleOrigin();
    Size size   = Director::getInstance()->getVisibleSize();

    auto sprite1 = TouchableSprite::create(-30);
    sprite1->setTexture("Images/CyanSquare.png");
    sprite1->setPosition(origin + Vec2(size.width / 2, size.height / 2) + Vec2(-80.0f, 40.0f));
    addChild(sprite1, -10);

    auto sprite2 = TouchableSprite::create(-20);
    sprite2->setTexture("Images/MagentaSquare.png");
    sprite2->removeListenerOnTouchEnded(true);
    sprite2->setPosition(origin + Vec2(size.width / 2, size.height / 2));
    addChild(sprite2, -20);

    auto sprite3 = TouchableSprite::create(-10);
    sprite3->setTexture("Images/YellowSquare.png");
    sprite3->setPosition(Vec2(0, 0));
    sprite2->addChild(sprite3, -1);
}

Issue4160::~Issue4160() {}

std::string Issue4160::title() const
{
    return "Issue 4160: Out of range exception";
}

std::string Issue4160::subtitle() const
{
    return "Touch the red block twice \n should not crash and the red one couldn't be touched";
}

// DanglingNodePointersTest
class DanglingNodePointersTestSprite : public Sprite
{
public:
    typedef std::function<void(DanglingNodePointersTestSprite* sprite)> TappedCallback;

    static DanglingNodePointersTestSprite* create(const TappedCallback& tappedCallback)
    {
        auto ret = new DanglingNodePointersTestSprite(tappedCallback);

        if (ret->init())
        {
            ret->autorelease();
            return ret;
        }

        AX_SAFE_DELETE(ret);
        return nullptr;
    }

protected:
    DanglingNodePointersTestSprite(const TappedCallback& tappedCallback)
        : _eventListener(nullptr), _tappedCallback(tappedCallback)
    {}

public:
    void onEnter() override
    {
        Sprite::onEnter();

        _eventListener = PointerEventListener::create();

        _eventListener->onPointerHitTest = [this](PointerEvent*, Vec3*) {
            return true;  // return true always passthrough to onPointerDown
        };

        _eventListener->onPointerDown = [this](PointerEvent* /*event*/) -> bool {
            _tappedCallback(this);
            return false;  // Don't capture the touch so it can propagate
        };

        _eventListener->onPointerUp = [](PointerEvent* /*event*/) {
            AXASSERT(false, "Shouldn't go here since we don't capture in onPointerDown");
            // Do nothing
        };

        _eventDispatcher->addEventListenerWithSceneGraphPriority(_eventListener, this);
    }

    void onExit() override
    {
        _eventDispatcher->removeEventListenersForTarget(this);
        _eventListener = nullptr;
        Sprite::onExit();
    }

private:
    PointerEventListener* _eventListener;
    TappedCallback _tappedCallback;
};

DanglingNodePointersTest::DanglingNodePointersTest()
{
#if AX_NODE_DEBUG_VERIFY_EVENT_LISTENERS == 1 && _AX_DEBUG > 0
    Vec2 origin = Director::getInstance()->getVisibleOrigin();
    Size size   = Director::getInstance()->getVisibleSize();

    auto callback2 = [](DanglingNodePointersTestSprite* sprite2) {
        AXASSERT(false, "This should never be called because the sprite gets removed from it's parent and destroyed!");
        exit(1);
    };

    auto callback1 = [callback2, origin, size](DanglingNodePointersTestSprite* sprite1) {
        DanglingNodePointersTestSprite* sprite2 =
            dynamic_cast<DanglingNodePointersTestSprite*>(sprite1->getChildren().at(0));
        AXASSERT(sprite2, "The first child of sprite 1 should be sprite 2!");
        AXASSERT(
            sprite2->getReferenceCount() == 1,
            "There should only be 1 reference to sprite 1, from it's parent node. Hence removing it will destroy it!");
        sprite1->removeAllChildren();  // This call should cause sprite 2 to be destroyed

        // Recreate sprite 1 again
        sprite2 = DanglingNodePointersTestSprite::create(callback2);
        sprite2->setTexture("Images/MagentaSquare.png");
        sprite2->setPosition(origin + Vec2(size.width / 2, size.height / 2));
        sprite1->addChild(sprite2, -20);
    };

    auto sprite1 = DanglingNodePointersTestSprite::create(callback1);  // Sprite 1 will receive touch before sprite 2
    sprite1->setTexture("Images/CyanSquare.png");
    sprite1->setPosition(origin + Vec2(size.width / 2, size.height / 2));
    addChild(sprite1, -10);

    auto sprite2 = DanglingNodePointersTestSprite::create(
        callback2);  // Sprite 2 will be removed when sprite 1 is touched, should never receive an event.
    sprite2->setTexture("Images/MagentaSquare.png");
    sprite2->setPosition(origin + Vec2(size.width / 2, size.height / 2));
    sprite1->addChild(sprite2, -20);

#endif
}

DanglingNodePointersTest::~DanglingNodePointersTest() {}

std::string DanglingNodePointersTest::title() const
{
    return "DanglingNodePointersTest";
}

std::string DanglingNodePointersTest::subtitle() const
{
#if AX_NODE_DEBUG_VERIFY_EVENT_LISTENERS == 1 && _AX_DEBUG > 0
    return "Tap the square - should not crash!";
#else
    return "For test to work, must be compiled with:\n"
           "AX_NODE_DEBUG_VERIFY_EVENT_LISTENERS == 1\n&& _AX_DEBUG > 0";
#endif
}

RegisterAndUnregisterWhileEventHanldingTest::RegisterAndUnregisterWhileEventHanldingTest()
{
    Vec2 origin = Director::getInstance()->getVisibleOrigin();
    Size size   = Director::getInstance()->getVisibleSize();

    auto callback1 = [this, origin, size](DanglingNodePointersTestSprite* sprite) {
        auto callback2 = [](DanglingNodePointersTestSprite* sprite) {
            AXASSERT(false, "This should never get called!");
        };

        {
            AutoreleasePool pool;

            auto sprite2 = DanglingNodePointersTestSprite::create(callback2);
            sprite2->setTexture("Images/CyanSquare.png");
            sprite2->setPosition(origin + Vec2(size.width / 2, size.height / 2));

            addChild(sprite2, 0);
            removeChild(sprite2);
        }
    };

    auto sprite1 = DanglingNodePointersTestSprite::create(callback1);
    sprite1->setTexture("Images/CyanSquare.png");
    sprite1->setPosition(origin + Vec2(size.width / 2, size.height / 2));
    addChild(sprite1, -10);
}

std::string RegisterAndUnregisterWhileEventHanldingTest::title() const
{
    return "RegisterAndUnregisterWhileEventHanldingTest";
}

std::string RegisterAndUnregisterWhileEventHanldingTest::subtitle() const
{
    return "Tap the square multiple times - should not crash!";
}

//
WindowEventsTest::WindowEventsTest()
{
#if (AX_TARGET_PLATFORM == AX_PLATFORM_WIN32) || (AX_TARGET_PLATFORM == AX_PLATFORM_LINUX) || \
    (AX_TARGET_PLATFORM == AX_PLATFORM_MAC)
    auto dispatcher = Director::getInstance()->getEventDispatcher();
    dispatcher->addCustomEventListener(RenderView::EVENT_WINDOW_RESIZED, [](CustomEvent* event) {
        // TODO: need to create resizeable window
        AXLOGD("<<< WINDOW RESIZED! >>> ");
    });
    dispatcher->addCustomEventListener(RenderView::EVENT_WINDOW_FOCUSED,
                                       [](CustomEvent* event) { AXLOGD("<<< WINDOW FOCUSED! >>> "); });
    dispatcher->addCustomEventListener(RenderView::EVENT_WINDOW_UNFOCUSED,
                                       [](CustomEvent* event) { AXLOGD("<<< WINDOW BLURRED! >>> "); });
#endif
}

std::string WindowEventsTest::title() const
{
    return "WindowEventsTest";
}

std::string WindowEventsTest::subtitle() const
{
#if (AX_TARGET_PLATFORM == AX_PLATFORM_WIN32) || (AX_TARGET_PLATFORM == AX_PLATFORM_LINUX) || \
    (AX_TARGET_PLATFORM == AX_PLATFORM_MAC)
    return "Resize and Switch to another window and back. Read Logs.";
#else
    return "Unsupported platform.";
#endif
}

// https://github.com/cocos2d/cocos2d-x/issues/8194
Issue8194::Issue8194()
{
    auto origin            = Director::getInstance()->getVisibleOrigin();
    auto size              = Director::getInstance()->getVisibleSize();
    static bool nodesAdded = false;
#define tagA 100
#define tagB 101
    // dispatch custom event in another custom event, make the custom event "Issue8194" take effect immediately
    _listener =
        getEventDispatcher()->addCustomEventListener(Director::EVENT_AFTER_UPDATE, [this](ax::CustomEvent* event) {
        if (nodesAdded)
        {
            // AXLOGD("Fire Issue8194 Event");
            getEventDispatcher()->dispatchCustomEvent("Issue8194");

            // clear test nodes and listeners
            getEventDispatcher()->removeCustomEventListeners("Issue8194");
            removeChildByTag(tagA);
            removeChildByTag(tagB);
            nodesAdded = false;
        }
    });

    // When click this menuitem, it will add two node A and B, then send a custom event.
    // Because Node B's localZOrder < A's, the custom event should process by node B.
    auto menuItem = MenuItemFont::create("Dispatch Custom Event", [this](Object* sender) {
        // add nodeA to scene
        auto nodeA = Node::create();
        addChild(nodeA, 1, tagA);

        ax::CustomEventListener* listenerA = ax::CustomEventListener::create("Issue8194", [&](ax::CustomEvent* event) {
            _subtitleLabel->setString("Bug has been fixed.");
            event->stopPropagation();
        });
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(listenerA, nodeA);

        // add nodeB to scene
        auto nodeB = Node::create();
        addChild(nodeB, -1, tagB);

        ax::CustomEventListener* listenerB = ax::CustomEventListener::create("Issue8194", [&](ax::CustomEvent* event) {
            _subtitleLabel->setString("Bug exist yet.");
            event->stopPropagation();
        });
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(listenerB, nodeB);

        nodesAdded = true;
    });

    menuItem->setPosition(origin.x + size.width / 2, origin.y + size.height / 2);
    auto menu = Menu::create(menuItem, nullptr);
    menu->setPosition(Vec2::zero);
    addChild(menu);
}

Issue8194::~Issue8194()
{
    getEventDispatcher()->removeEventListener(_listener);
}

std::string Issue8194::title() const
{
    return "Issue 8194";
}

std::string Issue8194::subtitle() const
{
    return "After click button, should show 'Bug has been fixed.'";
}

Issue9898::Issue9898()
{
    auto origin = Director::getInstance()->getVisibleOrigin();
    auto size   = Director::getInstance()->getVisibleSize();

    auto nodeA = Node::create();
    addChild(nodeA);

    _listener = ax::CustomEventListener::create("Issue9898", [&](ax::CustomEvent* event) {
        _eventDispatcher->removeEventListener(_listener);
        _eventDispatcher->dispatchCustomEvent("Issue9898");
    });
    _eventDispatcher->addEventListenerWithSceneGraphPriority(_listener, nodeA);

    auto menuItem = MenuItemFont::create("Dispatch Custom Event",
                                         [&](Object* sender) { _eventDispatcher->dispatchCustomEvent("Issue9898"); });
    menuItem->setPosition(origin.x + size.width / 2, origin.y + size.height / 2);
    auto menu = Menu::create(menuItem, nullptr);
    menu->setPosition(Vec2::zero);
    addChild(menu);
}

std::string Issue9898::title() const
{
    return "Issue 9898";
}

std::string Issue9898::subtitle() const
{
    return "Should not crash if dispatch event after remove\n event listener in callback";
}

// XRInputEventTest

namespace
{
const char* xrHandName(XRInputEvent::Hand hand)
{
    switch (hand)
    {
    case XRInputEvent::Hand::Left:
        return "Left";
    case XRInputEvent::Hand::Right:
        return "Right";
    }
    return "?";
}

const char* xrInputName(XRInputEvent::Input input)
{
    switch (input)
    {
    case XRInputEvent::Input::Trigger:
        return "Trigger";
    case XRInputEvent::Input::Grip:
        return "Grip";
    case XRInputEvent::Input::Thumbstick:
        return "Thumbstick";
    case XRInputEvent::Input::ThumbstickClick:
        return "ThumbstickClick";
    case XRInputEvent::Input::Menu:
        return "Menu";
    case XRInputEvent::Input::A:
        return "A";
    case XRInputEvent::Input::B:
        return "B";
    case XRInputEvent::Input::X:
        return "X";
    case XRInputEvent::Input::Y:
        return "Y";
    case XRInputEvent::Input::AimPose:
        return "AimPose";
    case XRInputEvent::Input::GripPose:
        return "GripPose";
    }
    return "?";
}

const char* xrPhaseName(XRInputEvent::Phase phase)
{
    switch (phase)
    {
    case XRInputEvent::Phase::Pressed:
        return "Pressed";
    case XRInputEvent::Phase::Released:
        return "Released";
    case XRInputEvent::Phase::Changed:
        return "Changed";
    case XRInputEvent::Phase::Active:
        return "Active";
    case XRInputEvent::Phase::Inactive:
        return "Inactive";
    }
    return "?";
}
}  // namespace

XRInputEventTest::XRInputEventTest() : _xrListener(nullptr), _statusLabel(nullptr)
{
    auto origin = Director::getInstance()->getVisibleOrigin();
    auto size   = Director::getInstance()->getVisibleSize();

    _statusLabel = Label::createWithSystemFont("Waiting for XR input events...", "", 18);
    _statusLabel->setAnchorPoint(Vec2(0.0f, 1.0f));
    _statusLabel->setPosition(origin + Vec2(10.0f, size.height - 60.0f));
    _statusLabel->setWidth(size.width - 20.0f);
    addChild(_statusLabel);

    _xrListener = XRInputEventListener::create();

    _xrListener->onButton = [this](XRInputEvent* event) {
        auto msg = fmt::format("[Button] {} {} {} value={:.2f}", xrHandName(event->getHand()),
                               xrInputName(event->getInput()), xrPhaseName(event->getPhase()), event->getValue());
        AXLOGD("{}", msg);
        _statusLabel->setString(msg);
    };

    _xrListener->onAxis = [this](XRInputEvent* event) {
        auto msg =
            fmt::format("[Axis] {} {} axis=({:.2f},{:.2f}) value={:.2f}", xrHandName(event->getHand()),
                        xrInputName(event->getInput()), event->getAxis().x, event->getAxis().y, event->getValue());
        AXLOGD("{}", msg);
        _statusLabel->setString(msg);
    };

    // _xrListener->onPose = [this](XRInputEvent* event) {
    //     auto msg = fmt::format("[Pose] {} {} valid={}", xrHandName(event->getHand()),
    //                            xrInputName(event->getInput()), event->isPoseValid());
    //     AXLOGD("{}", msg);
    //     _statusLabel->setString(msg);
    // };

    _eventDispatcher->addEventListenerWithFixedPriority(_xrListener, 1);
}

XRInputEventTest::~XRInputEventTest()
{
    if (_xrListener)
    {
        _eventDispatcher->removeEventListener(_xrListener);
        _xrListener = nullptr;
    }
}

std::string XRInputEventTest::title() const
{
    return "XR Input Event Test";
}

std::string XRInputEventTest::subtitle() const
{
    return "Press XR controller buttons / move sticks to see events in log and on screen.";
}

// Related to https://github.com/axmolengine/axmol/issues/3365
PointerEventSyncTest::PointerEventSyncTest()
{
    auto origin = Director::getInstance()->getVisibleOrigin();
    auto size   = Director::getInstance()->getVisibleSize();
    auto center = origin + Vec2(size.width * 0.5f, size.height * 0.5f);

    _statusLabel = Label::createWithSystemFont("", "", 13);
    _statusLabel->setPosition(origin + Vec2(size.width * 0.5f, size.height - 98.0f));
    addChild(_statusLabel, 10);

    const float squareY      = center.y - 2.0f;
    const float labelOffsetY = -50.0f;

    // 1. SceneGraphPriority target (Cyan)
    auto sgSprite = Sprite::create("Images/CyanSquare.png");
    sgSprite->setScale(0.75f);
    sgSprite->setPosition(Vec2(center.x - 130.0f, squareY));
    addChild(sgSprite);

    auto sgLabel = Label::createWithSystemFont("SceneGraph\n(Click/AltTab)", "", 11);
    sgLabel->setAlignment(TextHAlignment::CENTER);
    sgLabel->setPosition(sgSprite->getPosition() + Vec2(0.0f, labelOffsetY));
    addChild(sgLabel);

    auto sgListener           = PointerEventListener::create();
    sgListener->onPointerDown = [this, sgSprite](PointerEvent* ev) -> bool {
        ++_sgDown;
        sgSprite->setColor(Color32::yellow);
        AXLOGD("[PointerEventSyncTest] SG PointerDown id={}", ev->getPointerId());
        updateStatusLabel();
        return true;
    };
    sgListener->onPointerUp = [this, sgSprite](PointerEvent* ev) {
        ++_sgUp;
        sgSprite->setColor(Color32::white);
        AXLOGD("[PointerEventSyncTest] SG PointerUp id={}", ev->getPointerId());
        updateStatusLabel();
    };
    sgListener->onPointerCancel = [this, sgSprite](PointerEvent* ev) {
        ++_sgCancel;
        sgSprite->setColor(Color32::white);
        AXLOGD("[PointerEventSyncTest] SG PointerCancel id={}", ev->getPointerId());
        updateStatusLabel();
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(sgListener, sgSprite);

    // 2. FixedPriority control target (Magenta)
    auto fpSprite = Sprite::create("Images/MagentaSquare.png");
    fpSprite->setScale(0.75f);
    fpSprite->setPosition(Vec2(center.x, squareY));
    addChild(fpSprite);

    auto fpLabel = Label::createWithSystemFont("FixedPriority\n(Control)", "", 11);
    fpLabel->setAlignment(TextHAlignment::CENTER);
    fpLabel->setPosition(fpSprite->getPosition() + Vec2(0.0f, labelOffsetY));
    addChild(fpLabel);

    _fixedListener = PointerEventListener::create();
    _fixedListener->retain();
    _fixedListener->onPointerDown = [this, fpSprite](PointerEvent* ev) -> bool {
        auto canvasPos = Director::getInstance()->screenToCanvas(ev->getPoint());
        auto localPos  = fpSprite->convertToNodeSpace(canvasPos);
        Rect bounds(Vec2::zero, fpSprite->getContentSize());
        if (!bounds.containsPoint(localPos))
            return false;
        ++_fpDown;
        fpSprite->setColor(Color32::yellow);
        updateStatusLabel();
        return true;
    };
    _fixedListener->onPointerUp = [this, fpSprite](PointerEvent*) {
        ++_fpUp;
        fpSprite->setColor(Color32::white);
        updateStatusLabel();
    };
    _fixedListener->onPointerCancel = [this, fpSprite](PointerEvent*) {
        ++_fpCancel;
        fpSprite->setColor(Color32::white);
        updateStatusLabel();
    };
    _eventDispatcher->addEventListenerWithFixedPriority(_fixedListener, 1);

    // 3. ProtectedNode child target (Yellow)
    _protectedContainer = ProtectedNode::create();
    addChild(_protectedContainer);

    auto protSprite = Sprite::create("Images/YellowSquare.png");
    protSprite->setScale(0.75f);
    protSprite->setPosition(Vec2(center.x + 130.0f, squareY));
    _protectedContainer->addProtectedChild(protSprite);

    auto protLabel = Label::createWithSystemFont("ProtectedChild\n(Pause/Resume)", "", 11);
    protLabel->setAlignment(TextHAlignment::CENTER);
    protLabel->setPosition(protSprite->getPosition() + Vec2(0.0f, labelOffsetY));
    addChild(protLabel);

    auto protListener           = PointerEventListener::create();
    protListener->onPointerDown = [this, protSprite](PointerEvent*) -> bool {
        ++_protDown;
        protSprite->setColor(Color32::green);
        updateStatusLabel();
        return true;
    };
    protListener->onPointerUp = [this, protSprite](PointerEvent*) {
        ++_protUp;
        protSprite->setColor(Color32::white);
        updateStatusLabel();
    };
    protListener->onPointerCancel = [this, protSprite](PointerEvent*) {
        ++_protCancel;
        protSprite->setColor(Color32::white);
        updateStatusLabel();
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(protListener, protSprite);

    // Action buttons for reproducing TransitionScene & ProtectedNode pause/resume
    auto toggleProtectedItem = MenuItemFont::create("Pause ProtectedNode", [this](Object* sender) {
        auto* item       = static_cast<MenuItemFont*>(sender);
        _protectedPaused = !_protectedPaused;
        if (_protectedPaused)
        {
            _eventDispatcher->pauseEventListenersForTarget(_protectedContainer, true);
            item->setString("Resume ProtectedNode");
        }
        else
        {
            _eventDispatcher->resumeEventListenersForTarget(_protectedContainer, true);
            item->setString("Pause ProtectedNode");
        }
        updateStatusLabel();
    });
    toggleProtectedItem->setFontSizeObj(15);
    toggleProtectedItem->setPosition(origin + Vec2(size.width * 0.5f - 105.0f, 68.0f));

    auto transitionItem = MenuItemFont::create("Run TransitionFade", [](Object*) {
        auto nextScene  = PointerEventSyncTest::create();
        auto transition = TransitionFade::create(0.6f, nextScene);
        transition->scheduleOnce([](float) {
            PointerEvent moveEvent;
            PointerInputState state;
            state.id             = 0;
            state.button         = InputButton::None;
            state.pressedButtons = 0;
            state.type           = PointerType::Mouse;
            moveEvent.setPointerInfo(InputPhase::PointerMove, Vec2::zero, state);
            Director::getInstance()->getEventDispatcher()->dispatchEvent(&moveEvent, true);
        }, 0.1f, "pointer_event_sync_transition_forced_sort");
        Director::getInstance()->replaceScene(transition);
    });
    transitionItem->setFontSizeObj(15);
    transitionItem->setPosition(origin + Vec2(size.width * 0.5f + 110.0f, 68.0f));

    auto menu = Menu::create(toggleProtectedItem, transitionItem, nullptr);
    menu->setPosition(Vec2::zero);
    addChild(menu);

    updateStatusLabel();
}

PointerEventSyncTest::~PointerEventSyncTest()
{
    if (_fixedListener)
    {
        _eventDispatcher->removeEventListener(_fixedListener);
        AX_SAFE_RELEASE_NULL(_fixedListener);
    }
}

void PointerEventSyncTest::updateStatusLabel()
{
    if (!_statusLabel)
        return;
    _statusLabel->setString(fmt::format("SG(D:{}/U:{}/C:{}) | FP(D:{}/U:{}/C:{}) | Prot(D:{}/U:{}/C:{}, P:{})", _sgDown,
                                        _sgUp, _sgCancel, _fpDown, _fpUp, _fpCancel, _protDown, _protUp, _protCancel,
                                        _protectedPaused ? "Y" : "N"));
}

std::string PointerEventSyncTest::title() const
{
    return "Pointer Event Sync Test";
}

std::string PointerEventSyncTest::subtitle() const
{
    return "Click squares, hold+AltTab, test TransitionFade & ProtectedNode";
}
