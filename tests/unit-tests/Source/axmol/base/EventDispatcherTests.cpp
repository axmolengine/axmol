/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include <doctest.h>

#include "axmol/2d/ProtectedNode.h"
#include "axmol/2d/Transition.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventDispatcher.h"
#include "axmol/base/InputSystem.h"
#include "axmol/base/PointerEvent.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/scene/Camera.h"
#include "axmol/scene/Node.h"
#include "axmol/scene/Scene.h"

using namespace ax;

namespace
{

class DirectorTestAccess : public Director
{
public:
    void applyNextSceneForTest() { setNextScene(); }
    void setCanvasSizeForTest(const Vec2& size) { setCanvasSize(size); }

    void clearRunningSceneForTest()
    {
        if (_runningScene)
        {
            _runningScene->onExit();
            _runningScene->cleanup();
            _runningScene->release();
            _runningScene = nullptr;
        }
        _nextScene = nullptr;
        _scenesStack.clear();
    }
};

class TestProtectedContainer : public ProtectedNode
{
public:
    static TestProtectedContainer* create()
    {
        auto ret = new TestProtectedContainer();
        if (ret->init())
        {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

void resetPointers()
{
    auto input = InputSystem::getInstance();
    if (input->isInteractive())
    {
        input->setInteractive(false);
        input->setInteractive(true);
    }
}

struct EventDispatcherTestGuard
{
    DirectorTestAccess* director{static_cast<DirectorTestAccess*>(Director::getInstance())};
    EventDispatcher* dispatcher{director->getEventDispatcher()};
    InputSystem* input{InputSystem::getInstance()};
    Vec2 prevCanvasSize{director->getCanvasSize()};
    bool prevEnabled{dispatcher->isEnabled()};
    bool prevInteractive{input->isInteractive()};

    EventDispatcherTestGuard()
    {
        if (prevCanvasSize.width <= 0.0f || prevCanvasSize.height <= 0.0f)
            director->setCanvasSizeForTest(Vec2(800.0f, 600.0f));
        director->clearRunningSceneForTest();
        dispatcher->setEnabled(true);
        input->setInteractive(true);
    }

    ~EventDispatcherTestGuard()
    {
        input->resetInput();
        input->setInteractive(prevInteractive);
        director->clearRunningSceneForTest();
        dispatcher->removeEventListenersForType(EventListener::Type::POINTER);
        dispatcher->setEnabled(prevEnabled);
        director->setCanvasSizeForTest(prevCanvasSize);
    }
};

Scene* createTestScene()
{
    auto scene = Scene::createWithSize(Vec2(800.0f, 600.0f));
    REQUIRE(scene != nullptr);
    return scene;
}

Node* createHitTarget(const Vec2& pos, const Vec2& size)
{
    auto node = Node::create();
    REQUIRE(node != nullptr);
    node->setAnchorPoint(Vec2::zero);
    node->setPosition(pos);
    node->setContentSize(size);
    return node;
}

PointerInputState makeMouseButtonState(int button, uint32_t pressedButtons)
{
    PointerInputState state;
    state.id             = 0;
    state.pressure       = pressedButtons ? 1.0f : 0.0f;
    state.button         = button;
    state.pressedButtons = pressedButtons;
    state.type           = PointerType::Controller;
    return state;
}

void dispatchRayPointer(EventDispatcher* dispatcher,
                        InputPhase phase,
                        const Vec2& worldHitXY,
                        const PointerInputState& state)
{
    PointerEvent event;
    event.setPointerInfo(phase, worldHitXY, state);
    event.setRay(Ray(Vec3(worldHitXY.x, worldHitXY.y, 100.0f), Vec3(0.0f, 0.0f, -1.0f)));
    dispatcher->dispatchEvent(&event);
}

}  // namespace

TEST_SUITE("base/EventDispatcher")
{
    // Regression test for issue #3365:
    // If a SceneGraphPriority sort runs while a TransitionScene is the running scene
    // (where _inScene is not a child of TransitionScene), _nodePriorityMap omits _inScene's
    // nodes and Director::setNextScene() skips _inScene->onEnter() when the transition finishes.
    // Without scene-root tracking and resync, _inScene's SceneGraphPriority PointerEventListeners
    // silently stop receiving ALL events (Down/Move/Up/Cancel).
    TEST_CASE("SceneGraphPriority_DeliversEventsAfterTransitionSceneSwitch")
    {
        EventDispatcherTestGuard guard;
        auto* director   = guard.director;
        auto* dispatcher = guard.dispatcher;

        auto* sceneA = createTestScene();
        director->pushScene(sceneA);
        director->applyNextSceneForTest();

        auto* sceneB = createTestScene();
        auto* target = createHitTarget(Vec2(100.0f, 100.0f), Vec2(200.0f, 200.0f));
        sceneB->addChild(target);

        int downCount = 0;
        int upCount   = 0;

        auto* listener          = PointerEventListener::create();
        listener->onPointerDown = [&](PointerEvent*) -> bool {
            ++downCount;
            return true;
        };
        listener->onPointerUp = [&](PointerEvent*) { ++upCount; };
        dispatcher->addEventListenerWithSceneGraphPriority(listener, target);

        auto* transition = TransitionScene::create(0.1f, sceneB);
        REQUIRE(transition != nullptr);
        director->replaceScene(transition);
        director->applyNextSceneForTest();

        // Simulate a forced pointer move while TransitionScene is active:
        // this consumes the SCENE_GRAPH_PRIORITY dirty flag against TransitionScene,
        // whose child tree does not contain sceneB's target node.
        PointerEvent moveDuringTransition;
        moveDuringTransition.setPointerInfo(InputPhase::PointerMove, Vec2(150.0f, 150.0f),
                                            makeMouseButtonState(InputButton::None, 0));
        moveDuringTransition.setRay(Ray(Vec3(150.0f, 150.0f, 100.0f), Vec3(0.0f, 0.0f, -1.0f)));
        dispatcher->dispatchEvent(&moveDuringTransition, true);

        // Complete transition: outgoingScene is TransitionScene, so Director::setNextScene()
        // does not invoke sceneB->onEnter() again.
        director->replaceScene(sceneB);
        director->applyNextSceneForTest();

        const Vec2 hitPos(150.0f, 150.0f);
        dispatchRayPointer(dispatcher, InputPhase::PointerDown, hitPos,
                           makeMouseButtonState(InputButton::Primary, 1u << InputButton::Primary));
        dispatchRayPointer(dispatcher, InputPhase::PointerUp, hitPos, makeMouseButtonState(InputButton::Primary, 0));

        CHECK_EQ(downCount, 1);
        CHECK_EQ(upCount, 1);
    }

    // Regression test for issue #3365:
    // ProtectedNode::getProtectedChildren() must be traversed by pause/resume/remove/setDirtyForNode
    // just like visitTarget(), otherwise listeners attached to protected children (e.g. ui::Widget
    // internals) stay paused or unsynced with _nodePriorityMap.
    TEST_CASE("SceneGraphPriority_ProtectedNodeChildrenPauseAndResume")
    {
        EventDispatcherTestGuard guard;
        auto* director   = guard.director;
        auto* dispatcher = guard.dispatcher;

        auto* scene     = createTestScene();
        auto* container = TestProtectedContainer::create();
        auto* child     = createHitTarget(Vec2(50.0f, 50.0f), Vec2(100.0f, 100.0f));
        container->addProtectedChild(child);
        scene->addChild(container);

        director->pushScene(scene);
        director->applyNextSceneForTest();

        int downCount = 0;
        int upCount   = 0;

        auto* listener          = PointerEventListener::create();
        listener->onPointerDown = [&](PointerEvent*) -> bool {
            ++downCount;
            return true;
        };
        listener->onPointerUp = [&](PointerEvent*) { ++upCount; };
        dispatcher->addEventListenerWithSceneGraphPriority(listener, child);

        const Vec2 hitPos(80.0f, 80.0f);
        dispatchRayPointer(dispatcher, InputPhase::PointerDown, hitPos,
                           makeMouseButtonState(InputButton::Primary, 1u << InputButton::Primary));
        dispatchRayPointer(dispatcher, InputPhase::PointerUp, hitPos, makeMouseButtonState(InputButton::Primary, 0));
        CHECK_EQ(downCount, 1);
        CHECK_EQ(upCount, 1);

        // Pausing container recursively must pause protected children as well.
        dispatcher->pauseEventListenersForTarget(container, true);
        dispatchRayPointer(dispatcher, InputPhase::PointerDown, hitPos,
                           makeMouseButtonState(InputButton::Primary, 1u << InputButton::Primary));
        dispatchRayPointer(dispatcher, InputPhase::PointerUp, hitPos, makeMouseButtonState(InputButton::Primary, 0));
        CHECK_EQ(downCount, 1);
        CHECK_EQ(upCount, 1);

        // Resuming container recursively must resume protected children and mark them dirty.
        dispatcher->resumeEventListenersForTarget(container, true);
        dispatchRayPointer(dispatcher, InputPhase::PointerDown, hitPos,
                           makeMouseButtonState(InputButton::Primary, 1u << InputButton::Primary));
        dispatchRayPointer(dispatcher, InputPhase::PointerUp, hitPos, makeMouseButtonState(InputButton::Primary, 0));
        CHECK_EQ(downCount, 2);
        CHECK_EQ(upCount, 2);
    }

    // Regression test for issue #3365:
    // A paused claimed listener should not continue receiving PointerMove events,
    // and InputSystem::resetInput() (used on window focus loss) must emit PointerCancel
    // and clear stale captures so subsequent clicks deliver normally.
    TEST_CASE("ClaimedPointerListener_RespectsPausedStateAndResetInputCancel")
    {
        EventDispatcherTestGuard guard;
        auto* director   = guard.director;
        auto* dispatcher = guard.dispatcher;

        auto* scene  = createTestScene();
        auto* target = createHitTarget(Vec2(100.0f, 100.0f), Vec2(200.0f, 200.0f));
        scene->addChild(target);

        director->pushScene(scene);
        director->applyNextSceneForTest();

        int downCount   = 0;
        int moveCount   = 0;
        int upCount     = 0;
        int cancelCount = 0;

        auto* listener          = PointerEventListener::create();
        listener->onPointerDown = [&](PointerEvent*) -> bool {
            ++downCount;
            return true;
        };
        listener->onPointerMove   = [&](PointerEvent*) { ++moveCount; };
        listener->onPointerUp     = [&](PointerEvent*) { ++upCount; };
        listener->onPointerCancel = [&](PointerEvent*) { ++cancelCount; };
        dispatcher->addEventListenerWithSceneGraphPriority(listener, target);

        const Vec2 hitPos(150.0f, 150.0f);
        auto downState = makeMouseButtonState(InputButton::Primary, 1u << InputButton::Primary);
        auto moveState = makeMouseButtonState(InputButton::None, 1u << InputButton::Primary);
        auto upState   = makeMouseButtonState(InputButton::Primary, 0);

        // Claim pointer via InputSystem so resetInput() tracks the active pointer stream.
        InputSystem::getInstance()->handleVRPointerEvent(
            InputPhase::PointerDown, hitPos, Ray(Vec3(hitPos.x, hitPos.y, 100.0f), Vec3(0.0f, 0.0f, -1.0f)), downState);
        CHECK_EQ(downCount, 1);

        // Pausing the target mid-capture must stop delivering claimed PointerMove.
        dispatcher->pauseEventListenersForTarget(target);
        InputSystem::getInstance()->handleVRPointerEvent(InputPhase::PointerMove, Vec2(160.0f, 160.0f),
                                                         Ray(Vec3(160.0f, 160.0f, 100.0f), Vec3(0.0f, 0.0f, -1.0f)),
                                                         moveState);
        CHECK_EQ(moveCount, 0);

        // Simulate window focus loss cleanup via resetInput().
        dispatcher->resumeEventListenersForTarget(target);
        InputSystem::getInstance()->resetInput();
        CHECK_EQ(cancelCount, 1);

        // Subsequent press/release cycle must work cleanly.
        InputSystem::getInstance()->handleVRPointerEvent(
            InputPhase::PointerDown, hitPos, Ray(Vec3(hitPos.x, hitPos.y, 100.0f), Vec3(0.0f, 0.0f, -1.0f)), downState);
        InputSystem::getInstance()->handleVRPointerEvent(
            InputPhase::PointerUp, hitPos, Ray(Vec3(hitPos.x, hitPos.y, 100.0f), Vec3(0.0f, 0.0f, -1.0f)), upState);
        CHECK_EQ(downCount, 2);
        CHECK_EQ(upCount, 1);
    }

    struct MouseResetTest
    {
        InputSystem* input{InputSystem::getInstance()};
        PointerEventListener* listener{PointerEventListener::create()};
        PointerInputState mouse{.id = 0, .type = PointerType::Mouse};
        int cancels{0};
        EventDispatcherTestGuard guard;

        MouseResetTest()
        {
            listener->onPointerDown   = [](PointerEvent*) { return true; };
            listener->onPointerCancel = [&](PointerEvent* event) {
                CHECK_FALSE(event->isStopped());
                ++cancels;
            };
            guard.dispatcher->addEventListenerWithFixedPriority(listener, 1);
        }

        void down(int button)
        {
            mouse.button = button;
            mouse.pressedButtons |= 1u << button;
            input->handlePointerDown(Vec2::zero, mouse);
        }

        void up(int button)
        {
            mouse.button = button;
            mouse.pressedButtons &= ~(1u << button);
            input->handlePointerUp(Vec2::zero, mouse);
        }
    };

    // #3461: opening a Win32 EditBox can reset input from the PointerUp listener.
    TEST_CASE_FIXTURE(MouseResetTest, "ResetOnUp")
    {
        int ups = 0;
        listener->onPointerUp = [&](PointerEvent* event) {
            if (++ups == 1)
                resetPointers();
            CHECK_EQ(event->getPhase(), InputPhase::PointerUp);
        };
        down(InputButton::Left);
        up(InputButton::Left);
        CHECK_EQ(ups, 1);
        CHECK_EQ(cancels, 0);

        down(InputButton::Left);
        up(InputButton::Left);
        CHECK_EQ(ups, 2);
        CHECK_EQ(cancels, 0);
    }

    TEST_CASE_FIXTURE(MouseResetTest, "ResetOnDown")
    {
        listener->onPointerDown = [&](PointerEvent* event) {
            event->stopPropagation();
            resetPointers();
            CHECK_EQ(event->getPhase(), InputPhase::PointerDown);
            return true;
        };
        down(InputButton::Left);
        CHECK_EQ(cancels, 1);
    }

    TEST_CASE_FIXTURE(MouseResetTest, "DownDuringUp")
    {
        int ups = 0;
        listener->onPointerUp = [&](PointerEvent* event) {
            if (++ups == 1)
                down(InputButton::Left);
            CHECK_EQ(event->getPhase(), InputPhase::PointerUp);
        };
        down(InputButton::Left);
        up(InputButton::Left);
        up(InputButton::Left);
        CHECK_EQ(ups, 2);
    }

    TEST_CASE_FIXTURE(MouseResetTest, "NestedTouchDown")
    {
        const PointerInputState touch{.id = 1, .type = PointerType::Touch};
        int downs = 0, ups = 0;
        listener->onPointerDown = [&](PointerEvent*) {
            if (++downs == 1)
                input->handlePointerDown(Vec2::zero, touch);
            else
                CHECK_EQ(cancels, 1);
            return true;
        };
        listener->onPointerUp = [&](PointerEvent*) { ++ups; };
        input->handlePointerDown(Vec2::zero, touch);
        input->handlePointerUp(Vec2::zero, touch);
        CHECK_EQ(downs, 2);
        CHECK_EQ(ups, 1);
    }

    TEST_CASE_FIXTURE(MouseResetTest, "TouchEndsDuringReset")
    {
        const PointerInputState touch{.id = 1, .type = PointerType::Touch};
        for (auto endTouch : {&InputSystem::handlePointerUp, &InputSystem::handlePointerCancel})
        {
            int downs = 0;
            cancels   = 0;
            listener->onPointerDown = [&](PointerEvent*) {
                if (++downs == 1)
                {
                    input->handlePointerDown(Vec2::zero, touch);
                    (input->*endTouch)(Vec2::zero, touch);
                }
                return true;
            };
            input->handlePointerDown(Vec2::zero, touch);
            CHECK_EQ(downs, 1);
            CHECK_EQ(cancels, 1);
        }
    }

    TEST_CASE_FIXTURE(MouseResetTest, "ResetWithTwoButtons")
    {
        int ups = 0;
        listener->onPointerUp = [&](PointerEvent* event) {
            ++ups;
            REQUIRE_EQ(event->getButton(), InputButton::Left);
            resetPointers();
            up(InputButton::Right);  // GLFW releases held buttons on focus loss.
        };
        down(InputButton::Left);
        down(InputButton::Right);
        up(InputButton::Left);
        CHECK_EQ(ups, 1);
        CHECK_EQ(cancels, 1);
    }
}
