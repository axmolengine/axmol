/****************************************************************************
 Copyright (c) 2013-2016 Chukong Technologies Inc.
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/
#include "axmol/base/EventDispatcher.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

#include "axmol/base/CustomEvent.h"
#include "axmol/base/PointerEventListener.h"
#include "axmol/base/AccelerationEventListener.h"
#include "axmol/base/KeyboardEventListener.h"
#include "axmol/base/CustomEventListener.h"
#include "axmol/base/FocusEventListener.h"
#include "axmol/base/XRInputEventListener.h"
#if (AX_TARGET_PLATFORM == AX_PLATFORM_ANDROID || AX_TARGET_PLATFORM == AX_PLATFORM_IOS || \
     AX_TARGET_PLATFORM == AX_PLATFORM_MAC || AX_TARGET_PLATFORM == AX_PLATFORM_LINUX ||   \
     AX_TARGET_PLATFORM == AX_PLATFORM_WIN32)
#    include "axmol/base/ControllerEventListener.h"
#endif
#include "axmol/scene/Scene.h"
#include "axmol/base/Director.h"
#include "axmol/base/EventType.h"
#include "axmol/scene/Camera.h"
#include "axmol/scene/Node.h"
#include "axmol/2d/ProtectedNode.h"
#include "axmol/base/Profiling.h"

#define DUMP_LISTENER_ITEM_PRIORITY_INFO 0

namespace
{

class DispatchGuard
{
public:
    explicit DispatchGuard(int& count) : _count(count) { ++_count; }

    ~DispatchGuard() { --_count; }

private:
    int& _count;
};

}  // namespace

namespace ax
{

namespace
{
constexpr uint64_t CAPTURE_BUTTON_BITS  = 8;
constexpr uint64_t CAPTURE_BUTTON_MASK  = (1ull << CAPTURE_BUTTON_BITS) - 1ull;
constexpr uint64_t CAPTURE_POINTER_MASK = ~CAPTURE_BUTTON_MASK;

static uint64_t makeCapturedButtonBits(int32_t button)
{
    return static_cast<uint64_t>(static_cast<uint32_t>(button + 1)) & CAPTURE_BUTTON_MASK;
}

static uint64_t makeCapturedPointerPrefix(intptr_t pointerId)
{
    return (static_cast<uint64_t>(pointerId) << CAPTURE_BUTTON_BITS) & CAPTURE_POINTER_MASK;
}

static uint64_t makePointerCaptureId(intptr_t pointerId, int32_t button)
{
    return makeCapturedPointerPrefix(pointerId) | makeCapturedButtonBits(button);
}

static bool isPointerCaptureIdForPointer(uint64_t key, intptr_t pointerId)
{
    return (key & CAPTURE_POINTER_MASK) == makeCapturedPointerPrefix(pointerId);
}

static PointerEvent::CaptureBits makePointerCaptureBits(PointerEvent* event)
{
    // ensure non major touch pointer also fill capture bits when onPointerDown
    auto bits = static_cast<PointerEvent::CaptureBits>(PointerEvent::CAPTURED);
    if (event->getPointerType() == PointerType::Touch)
    {
        if (event->isPrimary())
            bits |= 1u;
    }
    else
    {
        auto button = event->getButton();
        if (button >= 0 && button < 31)
            bits |= 1u << button;
    }
    return bits;
}

static bool pointerHitTest(PointerEvent* event, const Camera* camera, PointerEventListener* listener, Node* target)
{
    event->setCamera(camera);

    if (!event->resolveRayForCamera(camera) && camera && event->getPointerType() != PointerType::Controller)
        event->setRay(camera->screenToRay(event->getPoint()));

    Vec3 hitPoint;
    bool hitted{false};
    if (listener->onPointerHitTest)
    {
        hitted = listener->onPointerHitTest(event, &hitPoint);
    }
    else if (target)
    {
        hitted = target->onPointerHitTest(event, &hitPoint);
    }

    if (hitted)
        event->setHitResult(hitPoint, camera, target);
    else
        event->clearHitResult();

    return hitted;
}
}  // namespace

static EventListener::ListenerID __getListenerID(Event* event)
{
    EventListener::ListenerID ret;
    switch (event->getType())
    {
    case Event::Type::ACCELERATION:
        ret = AccelerationEventListener::LISTENER_ID;
        break;
    case Event::Type::CUSTOM:
    {
        auto customEvent = static_cast<CustomEvent*>(event);
        ret              = customEvent->getEventName();
    }
    break;
    case Event::Type::KEYBOARD:
        ret = KeyboardEventListener::LISTENER_ID;
        break;
    case Event::Type::FOCUS:
        ret = FocusEventListener::LISTENER_ID;
        break;
    case Event::Type::XR_INPUT:
        ret = XRInputEventListener::LISTENER_ID;
        break;
    case Event::Type::POINTER:
        // Touch listener is very special, it contains two kinds of listeners, PointerEventListener and
        // EventListenerTouchAllAtOnce. return UNKNOWN instead.
        AXASSERT(false, "Don't call this method if the event is for touch.");
        break;
#if (AX_TARGET_PLATFORM == AX_PLATFORM_ANDROID || AX_TARGET_PLATFORM == AX_PLATFORM_IOS || \
     AX_TARGET_PLATFORM == AX_PLATFORM_MAC || AX_TARGET_PLATFORM == AX_PLATFORM_LINUX ||   \
     AX_TARGET_PLATFORM == AX_PLATFORM_WIN32)
    case Event::Type::GAME_CONTROLLER:
        ret = ControllerEventListener::LISTENER_ID;
        break;
#endif
    default:
        AXASSERT(false, "Invalid type!");
        break;
    }

    return ret;
}

EventDispatcher::EventListenerVector::EventListenerVector()
    : _fixedListeners(nullptr), _sceneGraphListeners(nullptr), _gt0Index(0)
{}

EventDispatcher::EventListenerVector::~EventListenerVector()
{
    AX_SAFE_DELETE(_sceneGraphListeners);
    AX_SAFE_DELETE(_fixedListeners);
}

size_t EventDispatcher::EventListenerVector::size() const
{
    size_t ret = 0;
    if (_sceneGraphListeners)
        ret += _sceneGraphListeners->size();
    if (_fixedListeners)
        ret += _fixedListeners->size();

    return ret;
}

bool EventDispatcher::EventListenerVector::empty() const
{
    return (_sceneGraphListeners == nullptr || _sceneGraphListeners->empty()) &&
           (_fixedListeners == nullptr || _fixedListeners->empty());
}

void EventDispatcher::EventListenerVector::emplace_back(EventListener* listener)
{
#if AX_NODE_DEBUG_VERIFY_EVENT_LISTENERS
    AXASSERT(_sceneGraphListeners == nullptr ||
                 std::count(_sceneGraphListeners->begin(), _sceneGraphListeners->end(), listener) == 0,
             "Listener should not be added twice!");

    AXASSERT(_fixedListeners == nullptr || std::count(_fixedListeners->begin(), _fixedListeners->end(), listener) == 0,
             "Listener should not be added twice!");
#endif

    if (listener->getFixedPriority() == 0)
    {
        if (_sceneGraphListeners == nullptr)
        {
            _sceneGraphListeners = new std::vector<EventListener*>();
            _sceneGraphListeners->reserve(100);
        }

        _sceneGraphListeners->emplace_back(listener);
    }
    else
    {
        if (_fixedListeners == nullptr)
        {
            _fixedListeners = new std::vector<EventListener*>();
            _fixedListeners->reserve(100);
        }

        _fixedListeners->emplace_back(listener);
    }
}

void EventDispatcher::EventListenerVector::clearSceneGraphListeners()
{
    if (_sceneGraphListeners)
    {
        _sceneGraphListeners->clear();
        delete _sceneGraphListeners;
        _sceneGraphListeners = nullptr;
    }
}

void EventDispatcher::EventListenerVector::clearFixedListeners()
{
    if (_fixedListeners)
    {
        _fixedListeners->clear();
        delete _fixedListeners;
        _fixedListeners = nullptr;
        _gt0Index       = 0;
    }
}

void EventDispatcher::EventListenerVector::clear()
{
    clearSceneGraphListeners();
    clearFixedListeners();
}

EventDispatcher::EventDispatcher() : _inDispatch(0), _isEnabled(false), _nodePriorityIndex(0)
{
    _toAddedListeners.reserve(50);
    _toRemovedListeners.reserve(50);

    // fixed #4129: Mark the following listener IDs for internal use.
    // Therefore, internal listeners would not be cleaned when removeAllEventListeners is invoked.
    _internalCustomListenerIDs.insert(EVENT_COME_TO_FOREGROUND);
    _internalCustomListenerIDs.insert(EVENT_COME_TO_BACKGROUND);
    _internalCustomListenerIDs.insert(EVENT_RENDERER_RECREATED);
}

EventDispatcher::~EventDispatcher()
{
    // Clear internal custom listener IDs from set,
    // so removeAllEventListeners would clean internal custom listeners.
    _internalCustomListenerIDs.clear();
    removeAllEventListeners();
}

void EventDispatcher::visitTarget(Node* node, bool isRootNode)
{
    auto* protectedNode = dynamic_cast<ProtectedNode*>(node);
    if (protectedNode)
    {
        protectedNode->sortAllProtectedChildren();
        protectedNode->sortAllChildren();

        const auto& children          = protectedNode->getChildren();
        const auto& protectedChildren = protectedNode->getProtectedChildren();

        const auto childrenCount          = children.size();
        const auto protectedChildrenCount = protectedChildren.size();

        if (childrenCount > 0 || protectedChildrenCount > 0)
        {
            int childIndex          = 0;
            int protectedChildIndex = 0;
            Node* child             = nullptr;
            // visit children zOrder < 0
            for (; childIndex < childrenCount; childIndex++)
            {
                child = children.at(childIndex);

                if (child && child->getLocalZOrder() < 0)
                    visitTarget(child, false);
                else
                    break;
            }

            for (; protectedChildIndex < protectedChildrenCount; protectedChildIndex++)
            {
                child = protectedChildren.at(protectedChildIndex);

                if (child && child->getLocalZOrder() < 0)
                    visitTarget(child, false);
                else
                    break;
            }

            if (_nodeListenersMap.find(node) != _nodeListenersMap.end())
            {
                _globalZOrderNodeMap[node->getGlobalZOrder()].emplace_back(node);
            }

            for (; childIndex < childrenCount; childIndex++)
            {
                child = children.at(childIndex);
                if (child)
                    visitTarget(child, false);
            }

            for (; protectedChildIndex < protectedChildrenCount; protectedChildIndex++)
            {
                child = protectedChildren.at(protectedChildIndex);
                if (child)
                    visitTarget(child, false);
            }
        }
        else
        {
            if (_nodeListenersMap.find(node) != _nodeListenersMap.end())
            {
                _globalZOrderNodeMap[node->getGlobalZOrder()].emplace_back(node);
            }
        }
    }
    else
    {
        node->sortAllChildren();

        const auto& children = node->getChildren();

        const auto childrenCount = children.size();

        if (childrenCount > 0)
        {
            int i       = 0;
            Node* child = nullptr;
            // visit children zOrder < 0
            for (; i < childrenCount; i++)
            {
                child = children.at(i);

                if (child && child->getLocalZOrder() < 0)
                    visitTarget(child, false);
                else
                    break;
            }

            if (_nodeListenersMap.find(node) != _nodeListenersMap.end())
            {
                _globalZOrderNodeMap[node->getGlobalZOrder()].emplace_back(node);
            }

            for (; i < childrenCount; i++)
            {
                child = children.at(i);
                if (child)
                    visitTarget(child, false);
            }
        }
        else
        {
            if (_nodeListenersMap.find(node) != _nodeListenersMap.end())
            {
                _globalZOrderNodeMap[node->getGlobalZOrder()].emplace_back(node);
            }
        }
    }

    if (isRootNode)
    {
        std::vector<float> globalZOrders;
        globalZOrders.reserve(_globalZOrderNodeMap.size());

        for (const auto& e : _globalZOrderNodeMap)
        {
            globalZOrders.emplace_back(e.first);
        }

        std::stable_sort(globalZOrders.begin(), globalZOrders.end(),
                         [](const float a, const float b) { return a < b; });

        for (const auto& globalZ : globalZOrders)
        {
            for (const auto& n : _globalZOrderNodeMap[globalZ])
            {
                _nodePriorityMap[n] = ++_nodePriorityIndex;
            }
        }

        _globalZOrderNodeMap.clear();
    }
}

void EventDispatcher::pauseEventListenersForTarget(Node* target, bool recursive /* = false */)
{
    auto listenerIter = _nodeListenersMap.find(target);
    if (listenerIter != _nodeListenersMap.end())
    {
        auto listeners = listenerIter->second;
        for (auto&& l : *listeners)
        {
            l->setPaused(true);
        }
    }

    for (auto&& listener : _toAddedListeners)
    {
        if (listener->getAssociatedNode() == target)
        {
            listener->setPaused(true);
        }
    }

    if (recursive)
    {
        const auto& children = target->getChildren();
        for (const auto& child : children)
        {
            pauseEventListenersForTarget(child, true);
        }

        if (auto* protectedNode = dynamic_cast<ProtectedNode*>(target))
        {
            for (const auto& child : protectedNode->getProtectedChildren())
            {
                pauseEventListenersForTarget(child, true);
            }
        }
    }
}

void EventDispatcher::resumeEventListenersForTarget(Node* target, bool recursive /* = false */)
{
    auto listenerIter = _nodeListenersMap.find(target);
    if (listenerIter != _nodeListenersMap.end())
    {
        auto listeners = listenerIter->second;
        for (auto&& l : *listeners)
        {
            l->setPaused(false);
        }
    }

    for (auto&& listener : _toAddedListeners)
    {
        if (listener->getAssociatedNode() == target)
        {
            listener->setPaused(false);
        }
    }

    setDirtyForNode(target);

    if (recursive)
    {
        const auto& children = target->getChildren();
        for (const auto& child : children)
        {
            resumeEventListenersForTarget(child, true);
        }

        if (auto* protectedNode = dynamic_cast<ProtectedNode*>(target))
        {
            for (const auto& child : protectedNode->getProtectedChildren())
            {
                resumeEventListenersForTarget(child, true);
            }
        }
    }
}

void EventDispatcher::removeEventListenersForTarget(Node* target, bool recursive /* = false */)
{
    removeClaimedPointerListenersForTarget(target);

    // Ensure the node is removed from these immediately also.
    // Don't want any dangling pointers or the possibility of dealing with deleted objects..
    _nodePriorityMap.erase(target);
    _dirtyNodes.erase(target);

    auto listenerIter = _nodeListenersMap.find(target);
    if (listenerIter != _nodeListenersMap.end())
    {
        auto listeners     = listenerIter->second;
        auto listenersCopy = *listeners;
        for (auto&& l : listenersCopy)
        {
            removeEventListener(l);
        }
    }

    // Bug fix: ensure there are no references to the node in the list of listeners to be added.
    // If we find any listeners associated with the destroyed node in this list then remove them.
    // This is to catch the scenario where the node gets destroyed before it's listener
    // is added into the event dispatcher fully. This could happen if a node registers a listener
    // and gets destroyed while we are dispatching an event (touch etc.)
    for (auto iter = _toAddedListeners.begin(); iter != _toAddedListeners.end();)
    {
        EventListener* listener = *iter;

        if (listener->getAssociatedNode() == target)
        {
            listener->setAssociatedNode(nullptr);  // Ensure no dangling ptr to the target node.
            listener->setAttached(false);
            releaseListener(listener);
            iter = _toAddedListeners.erase(iter);
        }
        else
        {
            ++iter;
        }
    }

    if (recursive)
    {
        const auto& children = target->getChildren();
        for (const auto& child : children)
        {
            removeEventListenersForTarget(child, true);
        }

        if (auto* protectedNode = dynamic_cast<ProtectedNode*>(target))
        {
            for (const auto& child : protectedNode->getProtectedChildren())
            {
                removeEventListenersForTarget(child, true);
            }
        }
    }
}

void EventDispatcher::associateNodeAndEventListener(Node* node, EventListener* listener)
{
    std::vector<EventListener*>* listeners = nullptr;
    auto found                             = _nodeListenersMap.find(node);
    if (found != _nodeListenersMap.end())
    {
        listeners = found->second;
    }
    else
    {
        listeners = new std::vector<EventListener*>();
        _nodeListenersMap.emplace(node, listeners);
    }

    listeners->emplace_back(listener);
}

void EventDispatcher::dissociateNodeAndEventListener(Node* node, EventListener* listener)
{
    std::vector<EventListener*>* listeners = nullptr;
    auto found                             = _nodeListenersMap.find(node);
    if (found != _nodeListenersMap.end())
    {
        listeners = found->second;
        auto iter = std::find(listeners->begin(), listeners->end(), listener);
        if (iter != listeners->end())
        {
            listeners->erase(iter);
        }

        if (listeners->empty())
        {
            _nodeListenersMap.erase(found);
            delete listeners;
        }
    }
}

void EventDispatcher::addEventListener(EventListener* listener)
{
    if (_inDispatch == 0)
    {
        forceAddEventListener(listener);
    }
    else
    {
        _toAddedListeners.emplace_back(listener);
    }
#if AX_ENABLE_GC_FOR_NATIVE_OBJECTS
    auto sEngine = ScriptEngineManager::getInstance()->getScriptEngine();
    if (sEngine)
    {
        sEngine->retainScriptObject(this, listener);
    }
#endif  // AX_ENABLE_GC_FOR_NATIVE_OBJECTS
    listener->retain();
}

void EventDispatcher::forceAddEventListener(EventListener* listener)
{
    EventListenerVector* listeners = nullptr;
    auto listenerID                = listener->getListenerID();
    auto itr                       = _listenerMap.find(listenerID);
    if (itr == _listenerMap.end())
    {

        listeners = new EventListenerVector();
        _listenerMap.emplace(listenerID, listeners);
    }
    else
    {
        listeners = itr->second;
    }

    listeners->emplace_back(listener);

    if (listener->getFixedPriority() == 0)
    {
        setDirty(listenerID, DirtyFlag::SCENE_GRAPH_PRIORITY);

        auto node = listener->getAssociatedNode();
        AXASSERT(node != nullptr, "Invalid scene graph priority!");

        associateNodeAndEventListener(node, listener);

        if (!node->isRunning())
        {
            listener->setPaused(true);
        }
    }
    else
    {
        setDirty(listenerID, DirtyFlag::FIXED_PRIORITY);
    }
}

void EventDispatcher::addEventListenerWithSceneGraphPriority(EventListener* listener, Node* node)
{
    AXASSERT(listener && node, "Invalid parameters.");
    AXASSERT(!listener->isAttached(), "The listener has been registered.");

    if (!listener->checkAvailable())
        return;

    listener->setAssociatedNode(node);
    listener->setFixedPriority(0);
    listener->setAttached(true);

    addEventListener(listener);
}

#if AX_NODE_DEBUG_VERIFY_EVENT_LISTENERS && _AX_DEBUG > 0

void EventDispatcher::debugCheckNodeHasNoEventListenersOnDestruction(Node* node)
{
    // Check the listeners map
    for (const auto& keyValuePair : _listenerMap)
    {
        const EventListenerVector* eventListenerVector = keyValuePair.second;

        if (eventListenerVector)
        {
            if (eventListenerVector->getSceneGraphPriorityListeners())
            {
                for (EventListener* listener : *eventListenerVector->getSceneGraphPriorityListeners())
                {
                    AXASSERT(!listener || listener->getAssociatedNode() != node,
                             "Node should have no event listeners registered for it upon destruction!");
                }
            }
        }
    }

    // Check the node listeners map
    for (const auto& keyValuePair : _nodeListenersMap)
    {
        AXASSERT(keyValuePair.first != node, "Node should have no event listeners registered for it upon destruction!");

        if (keyValuePair.second)
        {
            for (EventListener* listener : *keyValuePair.second)
            {
                AXASSERT(listener->getAssociatedNode() != node,
                         "Node should have no event listeners registered for it upon destruction!");
            }
        }
    }

    // Check the node priority map
    for (const auto& keyValuePair : _nodePriorityMap)
    {
        AXASSERT(keyValuePair.first != node, "Node should have no event listeners registered for it upon destruction!");
    }

    // Check the to be added list
    for (EventListener* listener : _toAddedListeners)
    {
        AXASSERT(listener->getAssociatedNode() != node,
                 "Node should have no event listeners registered for it upon destruction!");
    }

    // Check the dirty nodes set
    for (Node* dirtyNode : _dirtyNodes)
    {
        AXASSERT(dirtyNode != node, "Node should have no event listeners registered for it upon destruction!");
    }
}

#endif  // #if AX_NODE_DEBUG_VERIFY_EVENT_LISTENERS && _AX_DEBUG > 0

void EventDispatcher::addEventListenerWithFixedPriority(EventListener* listener, int fixedPriority)
{
    AXASSERT(listener, "Invalid parameters.");
    AXASSERT(!listener->isAttached(), "The listener has been registered.");
    AXASSERT(fixedPriority != 0,
             "0 priority is forbidden for fixed priority since it's used for scene graph based priority.");

    if (!listener->checkAvailable())
        return;

    listener->setAssociatedNode(nullptr);
    listener->setFixedPriority(fixedPriority);
    listener->setAttached(true);
    listener->setPaused(false);

    addEventListener(listener);
}

CustomEventListener* EventDispatcher::addCustomEventListener(std::string_view eventName,
                                                             const std::function<void(CustomEvent*)>& callback,
                                                             int priority)
{
    CustomEventListener* listener = CustomEventListener::create(eventName, callback);
    addEventListenerWithFixedPriority(listener, priority);
    return listener;
}

void EventDispatcher::removeEventListener(EventListener* listener)
{
    if (listener == nullptr)
        return;

    // just return if listener is in _toRemovedListeners to avoid remove listeners more than once
    if (std::find(_toRemovedListeners.begin(), _toRemovedListeners.end(), listener) != _toRemovedListeners.end())
        return;

    bool isFound = false;

    auto removeListenerInVector = [&](std::vector<EventListener*>* listeners) {
        if (listeners == nullptr)
            return;

        for (auto iter = listeners->begin(); iter != listeners->end(); ++iter)
        {
            auto l = *iter;
            if (l == listener)
            {
                AX_SAFE_RETAIN(l);
                removeClaimedPointerListener(l);
                l->setAttached(false);
                if (l->getAssociatedNode() != nullptr)
                {
                    dissociateNodeAndEventListener(l->getAssociatedNode(), l);
                    l->setAssociatedNode(nullptr);  // nullptr out the node pointer so we don't have any dangling
                                                    // pointers to destroyed nodes.
                }

                if (_inDispatch == 0)
                {
                    iter = listeners->erase(iter);
                    releaseListener(l);
                }
                else
                {
                    _toRemovedListeners.emplace_back(l);
                }

                isFound = true;
                break;
            }
        }
    };

    for (auto iter = _listenerMap.begin(); iter != _listenerMap.end();)
    {
        auto listeners                   = iter->second;
        auto fixedPriorityListeners      = listeners->getFixedPriorityListeners();
        auto sceneGraphPriorityListeners = listeners->getSceneGraphPriorityListeners();

        removeListenerInVector(sceneGraphPriorityListeners);
        if (isFound)
        {
            // fixed #4160: Dirty flag need to be updated after listeners were removed.
            setDirty(listener->getListenerID(), DirtyFlag::SCENE_GRAPH_PRIORITY);
        }
        else
        {
            removeListenerInVector(fixedPriorityListeners);
            if (isFound)
            {
                setDirty(listener->getListenerID(), DirtyFlag::FIXED_PRIORITY);
            }
        }

#if AX_NODE_DEBUG_VERIFY_EVENT_LISTENERS
        AXASSERT(
            _inDispatch != 0 || !sceneGraphPriorityListeners ||
                std::count(sceneGraphPriorityListeners->begin(), sceneGraphPriorityListeners->end(), listener) == 0,
            "Listener should be in no lists after this is done if we're not currently in dispatch mode.");

        AXASSERT(_inDispatch != 0 || !fixedPriorityListeners ||
                     std::count(fixedPriorityListeners->begin(), fixedPriorityListeners->end(), listener) == 0,
                 "Listener should be in no lists after this is done if we're not currently in dispatch mode.");
#endif

        if (iter->second->empty())
        {
            _priorityDirtyFlagMap.erase(listener->getListenerID());
            auto list = iter->second;
            iter      = _listenerMap.erase(iter);
            AX_SAFE_DELETE(list);
        }
        else
        {
            ++iter;
        }

        if (isFound)
            break;
    }

    if (isFound)
    {
        releaseListener(listener);
    }
    else
    {
        for (auto iter = _toAddedListeners.begin(); iter != _toAddedListeners.end(); ++iter)
        {
            if (*iter == listener)
            {
                listener->setAttached(false);
                releaseListener(listener);
                _toAddedListeners.erase(iter);
                break;
            }
        }
    }
}

void EventDispatcher::setPriority(EventListener* listener, int fixedPriority)
{
    if (listener == nullptr)
        return;

    for (auto&& iter : _listenerMap)
    {
        auto fixedPriorityListeners = iter.second->getFixedPriorityListeners();
        if (fixedPriorityListeners)
        {
            auto found = std::find(fixedPriorityListeners->begin(), fixedPriorityListeners->end(), listener);
            if (found != fixedPriorityListeners->end())
            {
                AXASSERT(listener->getAssociatedNode() == nullptr,
                         "Can't set fixed priority with scene graph based listener.");

                if (listener->getFixedPriority() != fixedPriority)
                {
                    listener->setFixedPriority(fixedPriority);
                    setDirty(listener->getListenerID(), DirtyFlag::FIXED_PRIORITY);
                }
                return;
            }
        }
    }
}

void EventDispatcher::dispatchEventToListeners(EventListenerVector* listeners,
                                               const std::function<bool(EventListener*)>& onEvent)
{
    bool shouldStopPropagation       = false;
    auto fixedPriorityListeners      = listeners->getFixedPriorityListeners();
    auto sceneGraphPriorityListeners = listeners->getSceneGraphPriorityListeners();

    ssize_t i = 0;
    // priority < 0
    if (fixedPriorityListeners)
    {
        AXASSERT(listeners->getGt0Index() <= static_cast<ssize_t>(fixedPriorityListeners->size()),
                 "Out of range exception!");

        if (!fixedPriorityListeners->empty())
        {
            for (; i < listeners->getGt0Index(); ++i)
            {
                auto l = fixedPriorityListeners->at(i);
                if (l->isEnabled() && !l->isPaused() && l->isAttached() && onEvent(l))
                {
                    shouldStopPropagation = true;
                    break;
                }
            }
        }
    }

    if (sceneGraphPriorityListeners)
    {
        if (!shouldStopPropagation)
        {
            // priority == 0, scene graph priority
            for (auto&& l : *sceneGraphPriorityListeners)
            {
                if (l->isEnabled() && !l->isPaused() && l->isAttached() && onEvent(l))
                {
                    shouldStopPropagation = true;
                    break;
                }
            }
        }
    }

    if (fixedPriorityListeners)
    {
        if (!shouldStopPropagation)
        {
            // priority > 0
            ssize_t size = fixedPriorityListeners->size();
            for (; i < size; ++i)
            {
                auto l = fixedPriorityListeners->at(i);

                if (l->isEnabled() && !l->isPaused() && l->isAttached() && onEvent(l))
                {
                    // shouldStopPropagation = true;
                    break;
                }
            }
        }
    }
}

void EventDispatcher::dispatchEvent(Event* event, bool forced)
{
    AX_PROFILER_ZONE_SCOPED;

    if (!_isEnabled && !forced)
        return;

    updateDirtyFlagForSceneGraph();

    DispatchGuard guard(_inDispatch);

    if (event->getType() == Event::Type::POINTER)
    {
        dispatchPointerEvent(static_cast<PointerEvent*>(event));
    }
    else
    {
        auto listenerID = __getListenerID(event);

        sortEventListeners(listenerID);

        auto iter = _listenerMap.find(listenerID);
        if (iter != _listenerMap.end())
        {
            auto listeners = iter->second;

            auto onEvent = [event](EventListener* listener) -> bool {
                event->setCurrentTarget(listener->getAssociatedNode());
                listener->_onEvent(event);
                return event->isStopped();
            };

            dispatchEventToListeners(listeners, onEvent);
        }
    }

    updateListeners(event);
}

void EventDispatcher::dispatchCustomEvent(std::string_view eventName, void* optionalUserData, bool forced)
{
    CustomEvent ev(eventName);
    ev.setUserData(optionalUserData);
    dispatchEvent(&ev, forced);
}

bool EventDispatcher::hasEventListener(std::string_view listenerID) const
{
    return getListeners(listenerID) != nullptr;
}

bool EventDispatcher::dispatchClaimedPointerEvent(PointerEvent* event)
{
    struct PointerClaimDispatchEntry
    {
        WeakPtr<PointerEventListener> listener{nullptr};
        PointerEvent::CaptureBits captureBits{PointerEvent::CAPTURE_NONE};
        WeakPtr<const Camera> camera{nullptr};
    };

    auto pruneClaimEntry = [](PointerClaimEntry& entry) -> bool {
        auto& targets = entry.targets;

        for (auto iter = targets.begin(); iter != targets.end();)
        {
            auto listener = iter->listener.get();
            if (!listener || !listener->isAttached())
                iter = targets.erase(iter);
            else
                ++iter;
        }

        return !targets.empty();
    };

    auto mergeClaimTarget = [](tlx::inlined_vector<PointerClaimDispatchEntry, 8>& entries,
                               const PointerClaimTarget& target, PointerEvent::CaptureBits captureBits) {
        auto listener = target.listener.get();
        if (!listener || !listener->isAttached())
            return;

        auto found = std::find_if(entries.begin(), entries.end(), [listener](const PointerClaimDispatchEntry& item) {
            return item.listener.get() == listener;
        });

        if (found != entries.end())
        {
            found->captureBits = static_cast<PointerEvent::CaptureBits>(found->captureBits | captureBits);

            // Same listener may be captured by multiple mouse buttons.
            // Keep the first valid camera context, matching the old single-entry merge behavior.
            if (!found->camera)
                found->camera = target.camera;
        }
        else
        {
            entries.emplace_back(PointerClaimDispatchEntry{
                WeakPtr<PointerEventListener>{listener},
                captureBits,
                target.camera,
            });
        }
    };

    auto mergeClaimEntry = [&mergeClaimTarget](tlx::inlined_vector<PointerClaimDispatchEntry, 8>& entries,
                                               const PointerClaimEntry& entry) {
        for (const auto& target : entry.targets)
        {
            mergeClaimTarget(entries, target, entry.captureBits);
        }
    };

    auto deliverClaimedEvent = [event](const PointerClaimDispatchEntry& entry) -> bool {
        auto listener = entry.listener.get();
        if (!listener || !listener->isAttached())
            return false;
        if (event->getPhase() == InputPhase::PointerMove && (!listener->isEnabled() || listener->isPaused()))
            return false;

        auto target = listener->getAssociatedNode();
        event->setCurrentTarget(target);
        event->setCaptureBits(entry.captureBits);
        pointerHitTest(event, entry.camera.get(), listener, target);

        switch (event->getPhase())
        {
        case InputPhase::PointerMove:
            if (listener->onPointerMove)
                listener->onPointerMove(event);
            break;

        case InputPhase::PointerUp:
            if (listener->onPointerUp)
                listener->onPointerUp(event);
            break;

        case InputPhase::PointerCancel:
            if (listener->onPointerCancel)
                listener->onPointerCancel(event);
            break;

        default:
            break;
        }

        return true;
    };

    auto deliverClaimedEntries = [&deliverClaimedEvent, event](
                                     const tlx::inlined_vector<PointerClaimDispatchEntry, 8>& entries,
                                     bool breakOnStopped) -> bool {
        bool delivered = false;

        for (const auto& entry : entries)
        {
            if (deliverClaimedEvent(entry))
                delivered = true;

            if (breakOnStopped && event->isStopped())
                break;
        }

        return delivered;
    };

    const auto pointerId = event->getPointerId();
    tlx::inlined_vector<PointerClaimDispatchEntry, 8> entries;

    switch (event->getPhase())
    {
    case InputPhase::PointerMove:
    {
        if (event->getPointerType() == PointerType::Touch)
        {
            auto iter = _claimedPointerListeners.find(makePointerCaptureId(pointerId, InputButton::None));
            if (iter == _claimedPointerListeners.end())
                return false;

            if (!pruneClaimEntry(iter->second))
            {
                _claimedPointerListeners.erase(iter);
                return false;
            }

            mergeClaimEntry(entries, iter->second);

            if (entries.empty())
                return false;

            return deliverClaimedEntries(entries, true);
        }

        auto buttons = event->getPressedButtons();
        if (buttons == 0)
            return false;

        while (buttons != 0)
        {
            const auto button = static_cast<int32_t>(std::countr_zero(buttons));
            auto iter         = _claimedPointerListeners.find(makePointerCaptureId(pointerId, button));

            if (iter != _claimedPointerListeners.end())
            {
                if (!pruneClaimEntry(iter->second))
                {
                    _claimedPointerListeners.erase(iter);
                }
                else
                {
                    mergeClaimEntry(entries, iter->second);
                }
            }

            buttons &= buttons - 1;
        }

        if (entries.empty())
            return false;

        return deliverClaimedEntries(entries, true);
    }

    case InputPhase::PointerUp:
    {
        auto iter = _claimedPointerListeners.find(makePointerCaptureId(pointerId, event->getButton()));
        if (iter == _claimedPointerListeners.end())
            return false;

        auto entry = iter->second;
        _claimedPointerListeners.erase(iter);

        mergeClaimEntry(entries, entry);

        if (entries.empty())
            return false;

        // PointerUp is a terminal event for the capture slot.
        // Deliver it to all captured targets so every listener can finish its state.
        return deliverClaimedEntries(entries, false);
    }

    case InputPhase::PointerCancel:
    {
        for (auto iter = _claimedPointerListeners.begin(); iter != _claimedPointerListeners.end();)
        {
            if (isPointerCaptureIdForPointer(iter->first, pointerId))
            {
                mergeClaimEntry(entries, iter->second);
                iter = _claimedPointerListeners.erase(iter);
                continue;
            }

            ++iter;
        }

        if (!entries.empty())
        {
            // PointerCancel should be delivered to all captured targets.
            // Do not let stopPropagation prevent another captured listener from cleaning up.
            deliverClaimedEntries(entries, false);
        }

        return true;
    }

    default:
        return false;
    }
}

void EventDispatcher::dispatchUnclaimedPointerEvent(PointerEvent* event, PointerCaptureId captureId)
{
    sortEventListeners(PointerEventListener::LISTENER_ID);

    auto listeners = getListeners(PointerEventListener::LISTENER_ID);
    if (!listeners)
        return;

    const auto captureBits = makePointerCaptureBits(event);

    //  Helper lambda to deliver an unclaimed PointerEvent to a single listener
    auto deliverUnclaimedEvent = [this, event, captureId, captureBits](EventListener* l) -> bool {
        auto listener = static_cast<PointerEventListener*>(l);
        if (!listener || !listener->isAttached())
            return false;

        event->setCurrentTarget(listener->getAssociatedNode());

        bool claimed = false;
        switch (event->getPhase())
        {
        case InputPhase::PointerDown:
            if (listener->onPointerDown)
                claimed = listener->onPointerDown(event);
            if (claimed && listener && listener->isAttached())
            {
                const auto captureBits = makePointerCaptureBits(event);

                auto [entryIt, inserted] =
                    _claimedPointerListeners.try_emplace(captureId, PointerClaimEntry{{}, captureBits});

                auto& entry = entryIt->second;

                // Same captureId should normally have the same captureBits,
                // but refresh it defensively in case this slot survived from a stale capture.
                entry.captureBits = captureBits;

                auto& targets = entry.targets;

                auto targetIt =
                    std::find_if(targets.begin(), targets.end(),
                                 [listener](const PointerClaimTarget& target) { return target.listener == listener; });

                if (targetIt != targets.end())
                {
                    targetIt->camera = WeakPtr<const Camera>{event->getCamera()};
                }
                else
                {
                    targets.emplace_back(PointerClaimTarget{
                        WeakPtr<PointerEventListener>{listener},
                        WeakPtr<const Camera>{event->getCamera()},
                    });
                }
            }
            break;

        case InputPhase::PointerMove:
            if (listener->onPointerMove)
                listener->onPointerMove(event);
            break;

        case InputPhase::PointerScroll:
            if (listener->onPointerScroll)
                listener->onPointerScroll(event);
            break;

        default:
            break;
        }

        if (event->isStopped())
            return true;

        return false;
    };

    /// Iterator listener to dispatch
    bool shouldStopPropagation       = false;
    auto fixedPriorityListeners      = listeners->getFixedPriorityListeners();
    auto sceneGraphPriorityListeners = listeners->getSceneGraphPriorityListeners();

    // Fixed-priority listeners are not camera/node based.
    // Keep their old semantics and clear input camera context.
    if (event)
        event->setCamera(nullptr);

    ssize_t i = 0;

    // priority < 0
    if (fixedPriorityListeners)
    {
        AXASSERT(listeners->getGt0Index() <= static_cast<ssize_t>(fixedPriorityListeners->size()),
                 "Out of range exception!");

        if (!fixedPriorityListeners->empty())
        {
            for (; i < listeners->getGt0Index(); ++i)
            {
                auto l = fixedPriorityListeners->at(i);
                if (l->isEnabled() && !l->isPaused() && l->isAttached() && deliverUnclaimedEvent(l))
                {
                    shouldStopPropagation = true;
                    break;
                }
            }
        }
    }

    auto scene = Director::getInstance()->getRunningScene();
    if (scene && sceneGraphPriorityListeners && !shouldStopPropagation)
    {
        // priority == 0, scene graph priority
        //
        // New model:
        //   listener outer loop
        //   camera inner loop only for hit-test
        //
        // This guarantees the same scene graph listener receives onPointerDown
        // at most once for a raw PointerDown event.
        for (auto&& l : *sceneGraphPriorityListeners)
        {
            if (!l->isEnabled() || l->isPaused() || !l->isAttached())
                continue;
            auto target = l->getAssociatedNode();
            if (target && target->isRunning() && _nodePriorityMap.find(target) == _nodePriorityMap.end())
            {
                sortEventListenersOfSceneGraphPriority(PointerEventListener::LISTENER_ID, scene);
                break;
            }
        }

        std::vector<EventListener*> sceneListeners;
        sceneListeners.reserve(sceneGraphPriorityListeners->size());

        for (auto&& l : *sceneGraphPriorityListeners)
        {
            if (l->isEnabled() && !l->isPaused() && l->isAttached())
                sceneListeners.emplace_back(l);
        }

        auto cameras = scene->getCameras();

        for (auto&& l : sceneListeners)
        {
            if (!l->isEnabled() || l->isPaused() || !l->isAttached())
                continue;

            auto target = l->getAssociatedNode();
            if (!target || _nodePriorityMap.find(target) == _nodePriorityMap.end())
                continue;

            auto pointerListener = static_cast<PointerEventListener*>(l);
            auto hitCamera       = findHitCameraForListener(event, pointerListener, cameras);
            if (!hitCamera)
                continue;

            // Camera context for input callbacks.
            event->setCamera(hitCamera);

            if (deliverUnclaimedEvent(l))
            {
                shouldStopPropagation = true;
                break;
            }
        }

        if (event)
            event->setCamera(nullptr);
    }

    // priority > 0
    if (fixedPriorityListeners && !shouldStopPropagation)
    {
        // Fixed-priority listeners are not camera/node based.
        if (event)
            event->setCamera(nullptr);

        ssize_t size = fixedPriorityListeners->size();
        for (; i < size; ++i)
        {
            auto l = fixedPriorityListeners->at(i);

            if (l->isEnabled() && !l->isPaused() && l->isAttached() && deliverUnclaimedEvent(l))
            {
                // shouldStopPropagation = true;
                break;
            }
        }
    }
}

void EventDispatcher::dispatchPointerEvent(PointerEvent* event)
{
    // Avoid carrying stale camera context into fixed-priority listeners or non-hit paths.
    event->setCamera(nullptr);

    if (dispatchClaimedPointerEvent(event))
        return;

    const auto captureId = makePointerCaptureId(event->getPointerId(), event->getButton());
    dispatchUnclaimedPointerEvent(event, captureId);
}

void EventDispatcher::updateListeners(Event* event)
{
    AXASSERT(_inDispatch > 0, "If program goes here, there should be event in dispatch.");

    if (_inDispatch > 1)
        return;

    auto onUpdateListeners = [this](const EventListener::ListenerID& listenerID) {
        auto listenersIter = _listenerMap.find(listenerID);
        if (listenersIter == _listenerMap.end())
            return;

        auto listeners = listenersIter->second;

        auto fixedPriorityListeners      = listeners->getFixedPriorityListeners();
        auto sceneGraphPriorityListeners = listeners->getSceneGraphPriorityListeners();

        if (sceneGraphPriorityListeners)
        {
            for (auto iter = sceneGraphPriorityListeners->begin(); iter != sceneGraphPriorityListeners->end();)
            {
                auto l = *iter;
                if (!l->isAttached())
                {
                    iter = sceneGraphPriorityListeners->erase(iter);
                    // if item in toRemove list, remove it from the list
                    auto matchIter = std::find(_toRemovedListeners.begin(), _toRemovedListeners.end(), l);
                    if (matchIter != _toRemovedListeners.end())
                        _toRemovedListeners.erase(matchIter);
                    releaseListener(l);
                }
                else
                {
                    ++iter;
                }
            }
        }

        if (fixedPriorityListeners)
        {
            for (auto iter = fixedPriorityListeners->begin(); iter != fixedPriorityListeners->end();)
            {
                auto l = *iter;
                if (!l->isAttached())
                {
                    iter = fixedPriorityListeners->erase(iter);
                    // if item in toRemove list, remove it from the list
                    auto matchIter = std::find(_toRemovedListeners.begin(), _toRemovedListeners.end(), l);
                    if (matchIter != _toRemovedListeners.end())
                        _toRemovedListeners.erase(matchIter);
                    releaseListener(l);
                }
                else
                {
                    ++iter;
                }
            }
        }

        if (sceneGraphPriorityListeners && sceneGraphPriorityListeners->empty())
        {
            listeners->clearSceneGraphListeners();
        }

        if (fixedPriorityListeners && fixedPriorityListeners->empty())
        {
            listeners->clearFixedListeners();
        }
    };

    if (event->getType() == Event::Type::POINTER)
    {
        onUpdateListeners(PointerEventListener::LISTENER_ID);
    }
    else
    {
        onUpdateListeners(__getListenerID(event));
    }

    AXASSERT(_inDispatch == 1, "_inDispatch should be 1 here.");

    for (auto iter = _listenerMap.begin(); iter != _listenerMap.end();)
    {
        if (iter->second->empty())
        {
            _priorityDirtyFlagMap.erase(iter->first);
            delete iter->second;
            iter = _listenerMap.erase(iter);
        }
        else
        {
            ++iter;
        }
    }

    if (!_toAddedListeners.empty())
    {
        for (auto&& listener : _toAddedListeners)
        {
            forceAddEventListener(listener);
        }
        _toAddedListeners.clear();
    }

    if (!_toRemovedListeners.empty())
    {
        cleanToRemovedListeners();
    }
}

void EventDispatcher::updateDirtyFlagForSceneGraph()
{
    if (!_dirtyNodes.empty())
    {
        for (auto&& node : _dirtyNodes)
        {
            auto iter = _nodeListenersMap.find(node);
            if (iter != _nodeListenersMap.end())
            {
                for (auto&& l : *iter->second)
                {
                    setDirty(l->getListenerID(), DirtyFlag::SCENE_GRAPH_PRIORITY);
                }
            }
        }

        _dirtyNodes.clear();
    }
}

void EventDispatcher::sortEventListeners(std::string_view listenerID)
{
    DirtyFlag dirtyFlag = DirtyFlag::NONE;

    auto dirtyIter = _priorityDirtyFlagMap.find(listenerID);
    if (dirtyIter != _priorityDirtyFlagMap.end())
    {
        dirtyFlag = dirtyIter->second;
    }

    auto rootNode = Director::getInstance()->getRunningScene();
    if (rootNode && rootNode != _sortedSceneRoot.get())
    {
        auto listeners = getListeners(listenerID);
        if (listeners && listeners->getSceneGraphPriorityListeners() &&
            !listeners->getSceneGraphPriorityListeners()->empty())
        {
            dirtyFlag = static_cast<DirtyFlag>(static_cast<int>(dirtyFlag) |
                                               static_cast<int>(DirtyFlag::SCENE_GRAPH_PRIORITY));
        }
    }

    if (dirtyFlag != DirtyFlag::NONE)
    {
        // Clear the dirty flag first, if `rootNode` is nullptr, then set its dirty flag of scene graph priority
        if (dirtyIter != _priorityDirtyFlagMap.end())
            dirtyIter->second = DirtyFlag::NONE;

        if ((int)dirtyFlag & (int)DirtyFlag::FIXED_PRIORITY)
        {
            sortEventListenersOfFixedPriority(listenerID);
        }

        if ((int)dirtyFlag & (int)DirtyFlag::SCENE_GRAPH_PRIORITY)
        {
            if (rootNode)
            {
                sortEventListenersOfSceneGraphPriority(listenerID, rootNode);
            }
            else
            {
                setDirty(listenerID, DirtyFlag::SCENE_GRAPH_PRIORITY);
            }
        }
    }
}

void EventDispatcher::sortEventListenersOfSceneGraphPriority(std::string_view listenerID, Node* rootNode)
{
    auto listeners = getListeners(listenerID);

    if (listeners == nullptr)
        return;
    auto sceneGraphListeners = listeners->getSceneGraphPriorityListeners();

    if (sceneGraphListeners == nullptr)
        return;

    // Reset priority index
    _nodePriorityIndex = 0;
    _nodePriorityMap.clear();
    _sortedSceneRoot = rootNode;

    visitTarget(rootNode, true);

    auto getNodePriority = [this](const EventListener* listener) -> int {
        if (!listener || !listener->isAttached())
            return 0;

        auto node = listener->getAssociatedNode();
        if (!node)
            return 0;

        auto iter = _nodePriorityMap.find(node);
        return iter != _nodePriorityMap.end() ? iter->second : 0;
    };

    // After sort: priority < 0, > 0
    std::stable_sort(sceneGraphListeners->begin(), sceneGraphListeners->end(),
                     [&getNodePriority](const EventListener* l1, const EventListener* l2) {
        return getNodePriority(l1) > getNodePriority(l2);
    });

#if DUMP_LISTENER_ITEM_PRIORITY_INFO
    AXLOGI("-----------------------------------");
    for (auto&& l : *sceneGraphListeners)
    {
        AXLOGI("listener priority: node ([{}]{}), priority ({})", typeid(*l->_node).name(), l->_node,
               _nodePriorityMap[l->_node]);
    }
#endif
}

void EventDispatcher::sortEventListenersOfFixedPriority(std::string_view listenerID)
{
    auto listeners = getListeners(listenerID);

    if (listeners == nullptr)
        return;

    auto fixedListeners = listeners->getFixedPriorityListeners();
    if (fixedListeners == nullptr)
        return;

    // After sort: priority < 0, > 0
    std::stable_sort(fixedListeners->begin(), fixedListeners->end(),
                     [](const EventListener* l1, const EventListener* l2) {
        return l1->getFixedPriority() < l2->getFixedPriority();
    });

    // FIXME: Should use binary search
    int index = 0;
    for (auto&& listener : *fixedListeners)
    {
        if (listener->getFixedPriority() >= 0)
            break;
        ++index;
    }

    listeners->setGt0Index(index);

#if DUMP_LISTENER_ITEM_PRIORITY_INFO
    AXLOGI("-----------------------------------");
    for (auto&& l : *fixedListeners)
    {
        AXLOGI("listener priority: node ({}), fixed ({})", l->_node, l->_fixedPriority);
    }
#endif
}

EventDispatcher::EventListenerVector* EventDispatcher::getListeners(std::string_view listenerID) const
{
    auto iter = _listenerMap.find(listenerID);
    if (iter != _listenerMap.end())
    {
        return iter->second;
    }

    return nullptr;
}

void EventDispatcher::removeEventListenersForListenerID(std::string_view listenerID)
{
    auto listenerItemIter = _listenerMap.find(listenerID);
    if (listenerItemIter != _listenerMap.end())
    {
        auto listeners                   = listenerItemIter->second;
        auto fixedPriorityListeners      = listeners->getFixedPriorityListeners();
        auto sceneGraphPriorityListeners = listeners->getSceneGraphPriorityListeners();

        auto removeAllListenersInVector = [&](std::vector<EventListener*>* listenerVector) {
            if (listenerVector == nullptr)
                return;

            for (auto iter = listenerVector->begin(); iter != listenerVector->end();)
            {
                auto l = *iter;
                removeClaimedPointerListener(l);
                l->setAttached(false);
                if (l->getAssociatedNode() != nullptr)
                {
                    dissociateNodeAndEventListener(l->getAssociatedNode(), l);
                    l->setAssociatedNode(nullptr);  // nullptr out the node pointer so we don't have any dangling
                                                    // pointers to destroyed nodes.
                }

                if (_inDispatch == 0)
                {
                    iter = listenerVector->erase(iter);
                    releaseListener(l);
                }
                else
                {
                    ++iter;
                }
            }
        };

        removeAllListenersInVector(sceneGraphPriorityListeners);
        removeAllListenersInVector(fixedPriorityListeners);

        // Remove the dirty flag according the 'listenerID'.
        // No need to check whether the dispatcher is dispatching event.
        _priorityDirtyFlagMap.erase(listenerID);

        if (!_inDispatch)
        {
            listeners->clear();
            delete listeners;
            _listenerMap.erase(listenerItemIter);
        }
    }

    for (auto iter = _toAddedListeners.begin(); iter != _toAddedListeners.end();)
    {
        if ((*iter)->getListenerID() == listenerID)
        {
            (*iter)->setAttached(false);
            releaseListener(*iter);
            iter = _toAddedListeners.erase(iter);
        }
        else
        {
            ++iter;
        }
    }
}

void EventDispatcher::removeEventListenersForType(EventListener::Type listenerType)
{
    if (listenerType == EventListener::Type::POINTER)
    {
        removeEventListenersForListenerID(PointerEventListener::LISTENER_ID);
    }
    else if (listenerType == EventListener::Type::ACCELERATION)
    {
        removeEventListenersForListenerID(AccelerationEventListener::LISTENER_ID);
    }
    else if (listenerType == EventListener::Type::KEYBOARD)
    {
        removeEventListenersForListenerID(KeyboardEventListener::LISTENER_ID);
    }
    else if (listenerType == EventListener::Type::XR_INPUT)
    {
        removeEventListenersForListenerID(XRInputEventListener::LISTENER_ID);
    }
    else
    {
        AXASSERT(false, "Invalid listener type!");
    }
}

void EventDispatcher::removeCustomEventListeners(std::string_view customEventName)
{
    removeEventListenersForListenerID(customEventName);
}

void EventDispatcher::removeAllEventListeners()
{
    bool cleanMap = true;
    std::vector<std::string> types;
    types.reserve(_listenerMap.size());

    for (const auto& e : _listenerMap)
    {
        if (_internalCustomListenerIDs.find(e.first) != _internalCustomListenerIDs.end())
        {
            cleanMap = false;
        }
        else
        {
            types.emplace_back(e.first);
        }
    }

    for (const auto& type : types)
    {
        removeEventListenersForListenerID(type);
    }

    if (!_inDispatch && cleanMap)
    {
        _listenerMap.clear();
    }
}

void EventDispatcher::setEnabled(bool isEnabled)
{
    _isEnabled = isEnabled;
}

bool EventDispatcher::isEnabled() const
{
    return _isEnabled;
}

void EventDispatcher::setDirtyForNode(Node* node)
{
    // Mark the node dirty only when there is an eventlistener associated with it.
    if (_nodeListenersMap.find(node) != _nodeListenersMap.end())
    {
        _dirtyNodes.insert(node);
    }

    // Also set the dirty flag for node's children
    const auto& children = node->getChildren();
    for (const auto& child : children)
    {
        setDirtyForNode(child);
    }

    if (auto* protectedNode = dynamic_cast<ProtectedNode*>(node))
    {
        for (const auto& child : protectedNode->getProtectedChildren())
        {
            setDirtyForNode(child);
        }
    }
}

void EventDispatcher::setDirty(std::string_view listenerID, DirtyFlag flag)
{
    auto iter = _priorityDirtyFlagMap.find(listenerID);
    if (iter == _priorityDirtyFlagMap.end())
    {
        _priorityDirtyFlagMap.emplace(listenerID, flag);
    }
    else
    {
        int ret      = (int)flag | (int)iter->second;
        iter->second = (DirtyFlag)ret;
    }
}

void EventDispatcher::cleanToRemovedListeners()
{
    for (auto&& l : _toRemovedListeners)
    {
        auto listenersIter = _listenerMap.find(l->getListenerID());
        if (listenersIter == _listenerMap.end())
        {
            releaseListener(l);
            continue;
        }

        bool find                        = false;
        auto listeners                   = listenersIter->second;
        auto fixedPriorityListeners      = listeners->getFixedPriorityListeners();
        auto sceneGraphPriorityListeners = listeners->getSceneGraphPriorityListeners();

        if (sceneGraphPriorityListeners)
        {
            auto machedIter = std::find(sceneGraphPriorityListeners->begin(), sceneGraphPriorityListeners->end(), l);
            if (machedIter != sceneGraphPriorityListeners->end())
            {
                find = true;
                releaseListener(l);
                sceneGraphPriorityListeners->erase(machedIter);
            }
        }

        if (fixedPriorityListeners)
        {
            auto machedIter = std::find(fixedPriorityListeners->begin(), fixedPriorityListeners->end(), l);
            if (machedIter != fixedPriorityListeners->end())
            {
                find = true;
                releaseListener(l);
                fixedPriorityListeners->erase(machedIter);
            }
        }

        if (find)
        {
            if (sceneGraphPriorityListeners && sceneGraphPriorityListeners->empty())
            {
                listeners->clearSceneGraphListeners();
            }

            if (fixedPriorityListeners && fixedPriorityListeners->empty())
            {
                listeners->clearFixedListeners();
            }
        }
        else
            AX_SAFE_RELEASE(l);
    }

    _toRemovedListeners.clear();
}

void EventDispatcher::removeClaimedPointerListener(EventListener* listener)
{
    if (listener == nullptr || listener->getType() != EventListener::Type::POINTER)
        return;

    for (auto iter = _claimedPointerListeners.begin(); iter != _claimedPointerListeners.end();)
    {
        auto& targets = iter->second.targets;
        for (auto targetIt = targets.begin(); targetIt != targets.end();)
        {
            if (targetIt->listener && targetIt->listener == listener)
            {
                targetIt = targets.erase(targetIt);
                break;
            }
            else
                ++targetIt;
        }

        if (targets.empty())
            iter = _claimedPointerListeners.erase(iter);
        else
            ++iter;
    }
}

void EventDispatcher::removeClaimedPointerListenersForTarget(Node* target)
{
    if (target == nullptr)
        return;

    for (auto iter = _claimedPointerListeners.begin(); iter != _claimedPointerListeners.end();)
    {
        auto& targets = iter->second.targets;
        for (auto targetIt = targets.begin(); targetIt != targets.end();)
        {
            if (targetIt->listener && targetIt->listener->getAssociatedNode() == target)
                targetIt = targets.erase(targetIt);
            else
                ++targetIt;
        }

        if (targets.empty())
            iter = _claimedPointerListeners.erase(iter);
        else
            ++iter;
    }
}

void EventDispatcher::releaseListener(EventListener* listener)
{
#if AX_ENABLE_GC_FOR_NATIVE_OBJECTS
    auto sEngine = ScriptEngineManager::getInstance()->getScriptEngine();
    if (listener && sEngine)
    {
        sEngine->releaseScriptObject(this, listener);
    }
#endif  // AX_ENABLE_GC_FOR_NATIVE_OBJECTS
    AX_SAFE_RELEASE(listener);
}

const Camera* EventDispatcher::findHitCameraForListener(PointerEvent* event,
                                                        PointerEventListener* listener,
                                                        const std::vector<Camera*>& cameras)
{
    if (!event || !listener)
        return nullptr;

    auto target = listener->getAssociatedNode();
    if (!target)
        return nullptr;

    event->clearHitResult();

    for (auto rit = cameras.rbegin(), ritEnd = cameras.rend(); rit != ritEnd; ++rit)
    {
        auto camera = *rit;
        if (!camera->isVisible())
            continue;

        auto cameraFlag = static_cast<unsigned short>(camera->getCameraFlag());
        if ((target->getCameraMask() & cameraFlag) == 0)
            continue;

        Vec3 hitPoint;
        if (!pointerHitTest(event, camera, listener, target))
            continue;

        return camera;
    }

    return nullptr;
}

PointerHitResult EventDispatcher::hitTestPointerEvent(PointerEvent* event)
{
    if (!event)
        return {};

    event->clearHitResult();
    event->setCamera(nullptr);

    sortEventListeners(PointerEventListener::LISTENER_ID);

    auto listeners = getListeners(PointerEventListener::LISTENER_ID);
    auto scene     = Director::getInstance()->getRunningScene();
    if (!listeners || !scene)
        return {};

    auto sceneGraphPriorityListeners = listeners->getSceneGraphPriorityListeners();
    if (!sceneGraphPriorityListeners)
        return {};

    for (auto&& listener : *sceneGraphPriorityListeners)
    {
        if (!listener || !listener->isEnabled() || listener->isPaused() || !listener->isAttached())
            continue;
        auto target = listener->getAssociatedNode();
        if (target && target->isRunning() && _nodePriorityMap.find(target) == _nodePriorityMap.end())
        {
            sortEventListenersOfSceneGraphPriority(PointerEventListener::LISTENER_ID, scene);
            break;
        }
    }

    auto cameras = scene->getCameras();
    for (auto&& listener : *sceneGraphPriorityListeners)
    {
        if (!listener || !listener->isEnabled() || listener->isPaused() || !listener->isAttached())
            continue;

        auto target = listener->getAssociatedNode();
        if (!target || _nodePriorityMap.find(target) == _nodePriorityMap.end())
            continue;

        auto pointerListener = static_cast<PointerEventListener*>(listener);
        if (!findHitCameraForListener(event, pointerListener, cameras))
            continue;

        auto result = event->getHitResult();
        event->setCamera(nullptr);
        return result;
    }

    event->clearHitResult();
    event->setCamera(nullptr);
    return {};
}

}  // namespace ax
