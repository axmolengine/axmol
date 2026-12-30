/****************************************************************************
 Copyright (c) 2008-2010 Ricardo Quesada
 Copyright (c) 2010-2013 cocos2d-x.org
 Copyright (c) 2011      Zynga Inc.
 Copyright (c) 2013-2016 Chukong Technologies Inc.
 Copyright (c) 2017-2019 Xiamen Yaji Software Co., Ltd.
 Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
****************************************************************************/
#pragma once

#include <functional>
#include <memory>
#include <stack>
#include <thread>
#include <chrono>

#include "axmol/platform/PlatformMacros.h"
#include "axmol/base/Object.h"
#include "axmol/base/Vector.h"
#include "axmol/scene/Scene.h"
#include "axmol/math/Math.h"
#include "axmol/platform/RenderViewCore.h"
#include "concurrentqueue/concurrentqueue.h"
#include "axmol/base/JobSystem.h"
#include "axmol/tlx/bitmask.hpp"

extern void _axmolPerformFrameBoundaryTasks();

namespace ax
{

/**
 * @addtogroup base
 * @{
 */

/* Forward declarations. */
class Label;
class LabelAtlas;
class DirectorDelegate;
class Node;
class Scheduler;
class ActionManager;
class EventDispatcher;
class CustomEvent;
class CustomEventListener;
class TextureCache;
class Renderer;
class Camera;
class SceneCompositor;
class Application;
class ApplicationCore;
class PoolManager;

/** @brief Flags that control which parts of the main loop the Director runs. */
enum class DirectorLoopFlags : uint8_t
{
    None             = 0,
    Active           = 1 << 0,
    RenderingEnabled = 1 << 1
};
AX_ENABLE_BITMASK_OPS(DirectorLoopFlags)

/**
 @brief Class that creates and handles the main Window and manages how
 and when to execute the Scenes.

 The Director is also responsible for:
 - initializing the graphics context
 - setting the buffer depth (default one is 0-bit)
 - setting the projection (default one is 3D)

 Since the Director is a singleton, the standard way to use it is by calling:
 _ Director::getInstance()->methodName();
 */
class AX_DLL Director
{
    using FrameTaskQueue = moodycamel::ConcurrentQueue<std::function<void()>>;

public:
    /** Director will trigger an event before set next scene. */
    static std::string_view EVENT_BEFORE_SET_NEXT_SCENE;
    /** Director will trigger an event after set next scene. */
    static std::string_view EVENT_AFTER_SET_NEXT_SCENE;

    /** Director will trigger an event before Schedule::update() is invoked. */
    static std::string_view EVENT_BEFORE_UPDATE;
    /** Director will trigger an event after Schedule::update() is invoked. */
    static std::string_view EVENT_AFTER_UPDATE;

    /** Director will trigger an event after Scene::render() is invoked. */
    static std::string_view EVENT_AFTER_VISIT;
    /** Director will trigger an event after a scene is drawn, the data is sent to GPU. */
    static std::string_view EVENT_AFTER_DRAW;
    /** Director will trigger an event before a scene is drawn, right after clear. */
    static std::string_view EVENT_BEFORE_DRAW;

    /** Director will trigger an event while resetting Director */
    static std::string_view EVENT_RESET;

    /** Director dispatches this event before deletion. */
    static std::string_view EVENT_DISPOSING;

    /** Director will trigger an event before dropping the graphics subsystem */
    static std::string_view EVENT_BEFORE_GFX_DROP;
    /** Director will trigger an event after dropping the graphics subsystem */
    static std::string_view EVENT_AFTER_GFX_DROP;

    /**
     * @brief Defines the execution timing for asynchronous tasks dispatched to the main execution thread.
     */
    enum class TaskTiming
    {
        /**
         * @brief Defer the task to the next main logic update tick (inside Scheduler::update).
         * @note Recommended for 95% of standard gameplay logic, UI refreshes, and network response handlers.
         */
        NextUpdate,

        /**
         * @brief Defer the task to the absolute boundary of a frame (outside the main loop's update/visit/render
         * stages).
         * @note Reserved for heavy, structural operations such as scene destruction/replacement,
         * massive resource purges, or critical RHI context resets on mobile platforms.
         */
        FrameBoundary
    };

    /**
     * Returns a shared instance of the director.
     */
    static Director* getInstance();
    static void destroyInstance();

    /**
     */
    Director();

    /**
     * @lua NA
     */
    ~Director();
    bool init();

    // attribute

    /** Gets the current running Scene. Director can only run one Scene at a time. */
    Scene* getRunningScene() { return _runningScene; }

    /** Gets the top(next) scene which will going to running state. */
    Scene* getNextScene() { return _nextScene; }

    /** Gets the FPS value. */
    float getAnimationInterval() { return _animationInterval; }
    /** Sets the FPS value. FPS = 1/interval. */
    void setAnimationInterval(float interval);

    /** Whether the FPS on the bottom-left corner of the screen is displayed or not. */
    bool isStatsDisplay() { return _statsDisplay; }
    /** Display the FPS on the bottom-left corner of the screen. */
    void setStatsDisplay(bool displayStats) { _statsDisplay = displayStats; }

    /** Gets the seconds per frame. */
    float getSecondsPerFrame() { return _secondsPerFrame; }

    /** Sets the stats corner displayed on screen if display stats is enabled. */
    void setStatsAnchor(AnchorPreset anchor = (AnchorPreset)0);

    /** Sets the FPS value. */

    /**
     * Get the RenderView.
     * @lua NA
     */
    RenderViewCore* getRenderView() { return _renderView; }
    /**
     * Sets the RenderView.
     * @lua NA
     */
    void setRenderView(RenderViewCore* renderView);

    /*
     * Gets singleton of TextureCache.
     */
    TextureCache* getTextureCache() const;

    /** Whether or not `_nextDeltaTimeZero` is set to 0. */
    bool isNextDeltaTimeZero() { return _nextDeltaTimeZero; }
    /**
     * Sets the delta time between current frame and next frame is 0.
     * This value will be used in Schedule, and will affect all functions that are using frame delta time, such as
     * Actions. This value will take effect only one time.
     */
    void setNextDeltaTimeZero(bool nextDeltaTimeZero);

    /** Gets the maximum delta time allowed per frame. */
    float getMaxDeltaTime() const { return _maxDeltaTime; }

    /** Sets the maximum delta time allowed per frame. Default is 1/3 second, minimum is 1/60 second. */
    void setMaxDeltaTime(float maxDeltaTime);

    /** Whether or not the Director is paused. */
    bool isPaused() { return _paused; }

    /** How many frames were called since the director started */
    unsigned int getTotalFrames() { return _totalFrames; }

    /** Sets the viewport.*/
    void setViewport();

    /** Whether or not the replaced scene will receive the cleanup message.
     * If the new scene is pushed, then the old scene won't receive the "cleanup" message.
     * If the new scene replaces the old one, the it will receive the "cleanup" message.
     * @since v0.99.0
     */
    bool isSendCleanupToScene() { return _sendCleanupToScene; }

    /** This object will be visited after the main scene is visited.
     * This object MUST implement the "visit" function.
     * Useful to hook a notification object, like Notifications (http://github.com/manucorporat/CCNotifications)
     * @since v0.99.5
     */
    Node* getNotificationNode() const { return _notificationNode; }
    /**
     * Sets the notification node.
     * @see Director::getNotificationNode()
     */
    void setNotificationNode(Node* node);

    /** Converts a size from canvas coordinates to canvas pixels.
     *
     * This applies only the Director content scale factor. Use this when a
     * canvas-sized logical area needs a texture with matching pixel density,
     * while preserving the same logical content size when used by Sprite.
     */
    Vec2 canvasToPixels(const Vec2& size) const;

    // canvas size

    /** Returns the size of the render view in points.
     */
    const Vec2& getCanvasSize() const;

    /** Returns the size of the render view in pixels. */
    Vec2 getCanvasSizeInPixels() const;

    /** Converts a screen point (top-left origin) to canvas point (bottom-left origin). */
    Vec2 screenToCanvas(const Vec2& screenPoint) const;

    /**
     * Returns visible size of the render view in points.
     * The value is equal to `Director::getCanvasSize()` if don't invoke `RenderView::setDesignResolutionSize()`.
     */
    Vec2 getVisibleSize() const;

    /** Returns visible origin coordinate of the render view in points. */
    Vec2 getVisibleOrigin() const;

    /**
     * Returns safe area rectangle of the render view in points.
     */
    Rect getSafeAreaRect() const;

    /**
     * Gets the distance between camera and near clipping frame.
     * It is correct for default camera that near clipping frame is same as the screen.
     */
    float getZEye() const;

    // Scene Management

    /**
     * Enters the Director's main loop with the given Scene.
     * Call it to run only your FIRST scene.
     * Don't call it if there is already a running scene.
     *
     * It will call pushScene: and then it will call activate
     */
    void runWithScene(Scene* scene);

    /**
     * Suspends the execution of the running scene, pushing it on the stack of suspended scenes.
     * The new scene will be executed.
     * Try to avoid big stacks of pushed scenes to reduce memory allocation.
     * ONLY call it if there is a running scene.
     */
    void pushScene(Scene* scene);

    /**
     * Pops out a scene from the stack.
     * This scene will replace the running one.
     * The running scene will be deleted. If there are no more scenes in the stack the execution is terminated.
     * ONLY call it if there is a running scene.
     */
    void popScene();

    /**
     * Pops out all scenes from the stack until the root scene in the queue.
     * This scene will replace the running one.
     * Internally it will call `popToSceneStackLevel(1)`.
     */
    void popToRootScene();

    /** Pops out all scenes from the stack until it reaches `level`.
     If level is 0, it will end the director.
     If level is 1, it will pop all scenes until it reaches to root scene.
     If level is <= than the current stack level, it won't do anything.
     */
    void popToSceneStackLevel(int level);

    /** Replaces the running scene with a new one. The running scene is terminated.
     * ONLY call it if there is a running scene.
     */
    void replaceScene(Scene* scene);

    /** Removes the previous scene from the stack if it exists, and returns it
     * If there are less than 2 scenes in the stack, or if there is a
     * scene switch about to occur, then this call would be invalid, and a nullptr
     * will be returned.
     *
     * Returns previous scene or nullptr if invalid
     */
    Scene* popPreviousSceneOut();

    /** Ends the execution, releases the running scene.
     * @lua endToLua
     */
    void end();

    /** Pauses the running scene.
     * The running scene will be _drawed_ but all scheduled timers will be paused.
     * While paused, the draw rate will be 4 FPS to reduce CPU consumption.
     */
    void pause();

    /** Resumes the paused scene.
     * The scheduled timers will be activated again.
     * The "delta time" will be 0 (as if the game wasn't paused).
     */
    void resume();

    /*
     * Restart the director.
     */
    void restart();

    /**
     * @brief Deactivates the Director, suspending logic updates and rendering.
     *
     * When deactivated, `renderFrame()` will skip all internal logic updates
     * and rendering processes (saving CPU/GPU resources), while still allowing
     * the OS event pump to run. This is typically invoked when the application
     * enters the background or loses window focus.
     *
     * @note Unlike `pause()`, which only stops the logic updates but continues to render
     * the current frame, `deactivate()` completely freezes the engine's world.
     * @note This safely replaces the legacy `stopAnimation()` method.
     */
    void deactivate();

    /**
     * @brief Activates the Director, enabling the main frame processing loop.
     *
     * When activated, the Director will process game logic, update the scheduler,
     * and render the scene during each `renderFrame()` call. It also resets the
     * delta time to prevent physics or animation spikes upon resuming.
     *
     * @note This safely replaces the legacy `startAnimation()` method.
     */
    void activate();

    // Memory Helper

    /** Removes all axmol cached data.
     * It will purge the TextureCache, SpriteFrameCache, LabelBMFont cache
     * @since v0.99.3
     */
    void purgeCachedData();

    /** Sets the default values based on the Environment info. */
    void setDefaultValues();

    // Render Helper

    /** Sets the Render default values.
     * It will enable alpha blending, disable depth test.
     */
    void setRenderDefaults();

    /** Sets clear values for the color buffers,
     * value range of each element is [0.0, 1.0].
     */
    void setClearColor(const Color& clearColor);
    const Color& getClearColor() const { return _clearColor; }

    /**
     * @brief Drives the execution of a single engine frame.
     *
     * This is the core function of the engine's main loop. In a single call, it:
     * 1. Polls underlying OS events to keep the application responsive.
     * 2. Handles pending Director lifecycle states (e.g., restart or cleanup).
     * 3. If the Director is active (`isActive() == true`):
     *    - Advances the scheduler and game logic (if not paused).
     *    - Changes to the next scene and steps physics and navigation.
     *    - Submits render commands via the RHI and swaps buffers (if rendering is enabled).
     *
     * @note This method should be called continuously by the platform-specific application loop.
     * @note This replaces the legacy `stepFrame()` and `processFrame()` methods.
     */
    [[internal]] void renderFrame();
    /**
     * @brief Drives the execution of a single engine frame with a caller-provided delta time.
     *
     * This overload allows the platform layer to pass in a custom delta time (e.g., from a display link),
     * bypassing `calculateDeltaTime()`. The delta passed may include vsync time. See issue #17806.
     *
     * @note This replaces the legacy `stepFrame(float dt)` method.
     */
    [[internal]] void renderFrame(float dt);

    /** The size in pixels of the surface. It could be different than the screen size.
     * High-res devices might have a higher surface size than the screen size.
     * Only available when compiled using SDK >= 4.0.
     * @since v0.99.4
     */
    void setContentScaleFactor(float scaleFactor);
    /**
     * Gets content scale factor.
     * @see Director::setContentScaleFactor()
     */
    float getContentScaleFactor() const { return _contentScaleFactor; }

    /** Gets the JobSystem associated with this director.
     * @since axmol-2.1.4
     */
    JobSystem* getJobSystem() const { return _jobSystem; }

    /**
     * @brief Run work on the JobSystem and optionally post a completion callback to the Axmol thread.
     *
     * The task function runs on the JobSystem. After task returns, done is posted through Director::postTask()
     * and therefore runs later on the Axmol thread.
     *
     * @param task Function executed by the JobSystem.
     * @param done Optional completion callback posted to the Axmol thread after task returns.
     * @return A handle for the background job. The handle reaches a terminal state after task returns; it does not wait
     *         for the posted done callback to run.
     *
     * @note This is the preferred high-level API for the common background-work-then-main-thread-callback pattern.
     *       Use JobSystem::enqueue() directly for low-level jobs that do not need Director or Scheduler semantics.
     * @since axmol-3.0.0
     */
    JobHandle runAsync(std::function<void()> task, std::function<void()> done = nullptr);

    /** Gets the Scheduler associated with this director.
     * @since v2.0
     */
    Scheduler* getScheduler() const { return _scheduler; }

    /** Sets the Scheduler associated with this director.
     * @since v2.0
     */
    void setScheduler(Scheduler* scheduler);

    /** Gets the ActionManager associated with this director.
     * @since v2.0
     */
    ActionManager* getActionManager() const { return _actionManager; }

    /** Sets the ActionManager associated with this director.
     * @since v2.0
     */
    void setActionManager(ActionManager* actionManager);

    /** Gets the EventDispatcher associated with this director.
     * @since v3.0
     */
    EventDispatcher* getEventDispatcher() const { return _eventDispatcher; }

    /** Sets the EventDispatcher associated with this director.
     * @since v3.0
     */
    void setEventDispatcher(EventDispatcher* dispatcher);

    /** Returns the Renderer associated with this director.
     * @since v3.0
     */
    Renderer* getRenderer() const { return _renderer; }

    Camera* getOffscreenCamera();

    /* Gets delta time since last tick to main loop. */
    float getDeltaTime() const;

    /**
     *  Gets Frame Rate.
     */
    float getFrameRate() const { return _frameRate; }

    /**
     * returns the axmol thread id.
     Useful to know if certain code is already running on the axmol thread
     */
    const std::thread::id& getCocos2dThreadId() const { return getAxmolThreadId(); }
    const std::thread::id& getAxmolThreadId() const { return _axmol_thread_id; }

    /** Enable node tree children indexer map, the concept is like database INDEX
     * Notes:
     * If enable is true: will cost more memory to speed up getChildByTag & getChildByName
     */
    void setChildrenIndexerEnabled(bool enable) { _childrenIndexerEnabled = enable; }

    /**
     * returns whether or not node tree children indexer map enabled
     */
    bool isChildrenIndexerEnabled() const { return _childrenIndexerEnabled; }

    /**
     * @brief Safely dispatches a callable task from any background thread (e.g., Java UI thread,
     * network thread, or audio thread) to be executed on the main Axmol thread.
     * * This API provides a high-performance, Zero-Allocation (Zero GC) pipeline across platforms by
     * utilizing modern C++ move semantics internally, paired with an optimized FIFO signaling pipeline
     * on Android to completely eliminate runtime heap allocations.
     * * @param task   The callable closure, lambda, or std::function to be executed.
     * @param timing The specific execution timing when this task should be consumed.
     * Defaults to TaskTiming::NextUpdate.
     * * @code
     * // Example 1: Standard asynchronous network callback (runs in the next logic tick)
     * Director::getInstance()->postTask([=]() {
     * this->updatePlayerGold(goldCount);
     * });
     * * // Example 2: Critical structural engine operation (runs at the safe frame boundary)
     * Director::getInstance()->postTask([=]() {
     * Director::getInstance()->replaceScene(battleScene);
     * }, Director::TaskTiming::FrameBoundary);
     * @endcode
     * @since axmol-3.0.0
     */
    void postTask(std::function<void()> task, TaskTiming timing = TaskTiming::NextUpdate);

    /**
     * @brief Forcefully purges all pending tasks from the specified queue.
     * @warning This is an extreme, engine-level utility (e.g., during full game reboot or director end).
     * Calling this on FrameBoundary may leak graphics contexts or skip critical structural cleanups.
     * Do NOT use this for standard gameplay object lifecycle management.
     */
    void clearPendingTasks(TaskTiming timing = TaskTiming::NextUpdate);

    /** @brief Checks whether the Director is currently active and processing frames. */
    bool isActive() const { return bitmask::any(_loopFlags, DirectorLoopFlags::Active); }

    /**
     * @brief Sets whether the Director renders frames.
     *
     * While rendering is disabled, an active Director keeps running the scheduler, posted tasks, scene changes, physics
     * and navigation, but draws nothing. This is useful for keeping game logic or networking alive while the window is
     * minimized. The update rate can be lowered with `setAnimationInterval()`.
     *
     * @note This does not change whether the Director is active. `deactivate()` still stops updates and rendering.
     * @param enabled True (the default) to render frames, false to only update.
     */
    void setRenderingEnabled(bool enabled);

    /** @brief Checks whether the Director renders frames. */
    bool isRenderingEnabled() const { return bitmask::any(_loopFlags, DirectorLoopFlags::RenderingEnabled); }

protected:
    static void performFrameTasks(FrameTaskQueue& frameTasks);

    void performFrameBoundaryTasks();

    void reset();

    void dispatchDisposing();

    /**
     * @brief Internal-only: Sets canvas size aka design size, invoked by RenderView
     */
    void setCanvasSize(const Vec2& canvasSize);

    virtual void activate(SetIntervalReason reason);
    virtual void setAnimationInterval(float interval, SetIntervalReason reason);

    void cleanupDirector();
    bool _cleanupDirectorInNextLoop = false;  // this flag will be set to true in end()

    void restartDirector();
    bool _restartDirectorInNextLoop = false;  // this flag will be set to true in restart()

    void setNextScene();

    void updateFrameRate();
    Camera* getOverlayCamera();
    void updateOverlayCamera();
    void updateOffscreenCamera();

#if !AX_STRIP_FPS
    void showStats();
    void createStatsLabel();
    void calculateMPF();
    void getFPSImageData(unsigned char** datapointer, ssize_t* length);
#endif

    /** Shows VR mode active indicator when a VR scene compositor is active. */
    void showVRModeIndicator();

    /** calculates delta time since last time it was called */
    void calculateDeltaTime();

    // textureCache creation or release
    void initTextureCache();
    void destroyTextureCache();

    static Director* s_SharedDirector;

    /** Scheduler associated with this director
     @since v2.0
     */
    Scheduler* _scheduler = nullptr;

    /** ActionManager associated with this director
     @since v2.0
     */
    ActionManager* _actionManager = nullptr;

    /** EventDispatcher associated with this director
     @since v3.0
     */
    EventDispatcher* _eventDispatcher    = nullptr;
    CustomEvent* _eventBeforeDraw        = nullptr;
    CustomEvent* _eventAfterDraw         = nullptr;
    CustomEvent* _eventAfterVisit        = nullptr;
    CustomEvent* _eventBeforeUpdate      = nullptr;
    CustomEvent* _eventAfterUpdate       = nullptr;
    CustomEvent* _beforeSetNextScene     = nullptr;
    CustomEvent* _afterSetNextScene      = nullptr;
    CustomEvent* _eventDirectorReset     = nullptr;
    CustomEvent* _eventDirectorDisposing = nullptr;
    CustomEvent* _eventBeforeGfxDrop     = nullptr;
    CustomEvent* _eventAfterGfxDrop      = nullptr;

    /* maximum delta time allowed per frame, default is 1/3 second */
    float _maxDeltaTime = 1.0f / 3;
    /* delta time since last tick to main loop */
    float _deltaTime              = 1e-6f;
    bool _deltaTimePassedByCaller = false;

    /* The _renderView, where everything is rendered, RenderViewCore is a abstract class,axmol provide RenderView
     which inherit from it as default renderer context,you can have your own by inherit from it*/
    RenderViewCore* _renderView = nullptr;

    JobSystem* _jobSystem = nullptr;

    // texture cache belongs to this director
    TextureCache* _textureCache = nullptr;

    float _animationInterval    = 0.0f;
    float _oldAnimationInterval = 0.0f;

    bool _statsDisplay = false;
    float _accumDt     = 0.0f;
    float _frameRate   = 0.0f;

    LabelAtlas* _FPSLabel           = nullptr;
    LabelAtlas* _drawnBatchesLabel  = nullptr;
    LabelAtlas* _drawnVerticesLabel = nullptr;
    Label* _VRModeLabel             = nullptr;

    /** Whether or not the Director is paused */
    bool _paused = false;

    /* How many frames were called since the director started */
    unsigned int _totalFrames = 0;
    unsigned int _frames      = 0;
    float _secondsPerFrame    = 1.f;

    /* The running scene */
    Scene* _runningScene = nullptr;

    /* will be the next 'runningScene' in the next frame
     nextScene is a weak reference. */
    Scene* _nextScene = nullptr;

    /* If true, then "old" scene will receive the cleanup message */
    bool _sendCleanupToScene = false;

    /* scheduled scenes */
    Vector<Scene*> _scenesStack;

    /* last time the main loop was updated */
    std::chrono::steady_clock::time_point _lastUpdate;

    /* whether or not the next delta time will be zero */
    bool _nextDeltaTimeZero = false;

    /* canvas size in points */
    Vec2 _canvasSizeInPoints = Vec2::zero;

    /* content scale factor */
    float _contentScaleFactor = 1.0f;

    /* This object will be visited after the scene. Useful to hook a notification node */
    Node* _notificationNode = nullptr;

    /* Renderer for the Director */
    Renderer* _renderer = nullptr;

    PoolManager* _poolManager = nullptr;

    Camera* _overlayCamera   = nullptr;  // retained
    Camera* _offscreenCamera = nullptr;  // retained

    Color _clearColor          = {0, 0, 0, 1};
    bool _isStatusLabelUpdated = true;

    /* which parts of the main loop are running */
    DirectorLoopFlags _loopFlags = DirectorLoopFlags::RenderingEnabled;

    bool _childrenIndexerEnabled = false;

    /* axmol thread id */
    std::thread::id _axmol_thread_id;

    /** @brief Thread-safe FIFO queue for tasks executed during the main logic update loop. */
    FrameTaskQueue _nextUpdateTasks;

    /** @brief Thread-safe FIFO queue for engine-level structural tasks executed at the frame boundary. */
    FrameTaskQueue _frameBoundaryTasks;

#if AX_ENABLE_CONTEXT_LOSS_RECOVERY
    CustomEventListener* _rendererRecreatedListener = nullptr;
#endif

    // RenderViewCore will recreate stats labels to fit visible rect
    friend class RenderViewCore;
    friend class ApplicationCore;
    friend class Application;

    friend void ::_axmolPerformFrameBoundaryTasks();
};

// end of base group
/** @} */

}  // namespace ax
