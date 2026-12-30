/****************************************************************************
Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
****************************************************************************/
#include "axmol/renderer/RenderTexturePass.h"

#include "axmol/base/Director.h"
#include "axmol/renderer/Renderer.h"
#include "axmol/renderer/GroupCommand.h"
#include "axmol/rhi/GraphicsCore.h"
#include "axmol/scene/Camera.h"
#include "axmol/renderer/RenderTexture.h"

namespace ax
{

RenderTexturePass* RenderTexturePass::obtain(RenderTexture* rt)
{
    RenderTexturePass* pass = new RenderTexturePass(rt);
    // ref count = 1 from Object ctor, caller owns the reference
    return pass;
}

RenderTexturePass::RenderTexturePass() : _renderer(Director::getInstance()->getRenderer()) {}

RenderTexturePass::RenderTexturePass(RenderTexture* renderTexture) : RenderTexturePass()
{
    if (renderTexture)
        setTarget(renderTexture);
}

RenderTexturePass::~RenderTexturePass()
{
    if (_active)
        end();
}

void RenderTexturePass::setTarget(RenderTexture* rt)
{
    setTarget(rt->getRenderTarget());
}

void RenderTexturePass::setTarget(rhi::RenderTarget* rt)
{
    AXASSERT(!_active, "Cannot change target while pass is active");
    _renderTarget = rt;
    updateViewport();
}

void RenderTexturePass::updateViewport()
{
    if (!_renderTarget)
    {
        _viewport.reset();
        return;
    }

    auto colorBuffer = _renderTarget->_color[0];
    if (!colorBuffer)
    {
        AXASSERT(!_active, "Cannot change target while pass is active");
        return;
    }
    _viewport.emplace(0, 0, colorBuffer.texture->getWidth(), colorBuffer.texture->getHeight());
}

void RenderTexturePass::setViewport(std::optional<Viewport> vp)
{
    _viewport = vp;
}

Viewport RenderTexturePass::makeVirtualViewport(const Vec2& rtBegin,
                                                const Rect& fullRect,
                                                const Rect& fullViewport) const
{
    Viewport viewport;
    if (fullViewport.size.width <= 0 || fullViewport.size.height <= 0 || fullRect.size.width <= 0 ||
        fullRect.size.height <= 0)
    {
        return viewport;
    }

    const auto viewportRectWidthRatio  = fullViewport.size.width / fullRect.size.width;
    const auto viewportRectHeightRatio = fullViewport.size.height / fullRect.size.height;

    viewport.x      = static_cast<int>((fullRect.origin.x - rtBegin.x) * viewportRectWidthRatio);
    viewport.y      = static_cast<int>((fullRect.origin.y - rtBegin.y) * viewportRectHeightRatio);
    viewport.width  = static_cast<int>(fullViewport.size.width);
    viewport.height = static_cast<int>(fullViewport.size.height);
    return viewport;
}

void RenderTexturePass::begin(const Camera* camera)
{
    AXASSERT(_renderTarget && !_active,
             "RenderTexturePass::begin requires a valid RenderTexture and not in active state");
    if (!_renderTarget || _active)
        return;

    if (_cameraOverrideEnabled)
    {
        // Fallback chain: explicit camera -> default camera -> offscreen camera
        if (!camera)
        {
            auto scene = Director::getInstance()->getRunningScene();
            camera     = scene ? scene->getDefaultCamera() : nullptr;
            if (!camera)
                camera = Director::getInstance()->getOffscreenCamera();
        }
        _activeCamera = camera;

        // Save and flip visiting camera's projection on OpenGL to keep texture upright
        if (_autoFlipY && rhi::GraphicsCore::isOpenGL())
        {
            auto cam = const_cast<Camera*>(_activeCamera);
            if (cam)
            {
                _savedProjection = cam->getProjectionMatrix();
                Mat4 flipY;
                Mat4::createScale(1.f, -1.f, 1.f, &flipY);
                cam->setProjectionMatrix(flipY * *_savedProjection);
            }
        }
    }

    // Push group to isolate rendered content
    auto groupCmd = _renderer->getNextGroupCommand();
    groupCmd->init(0);
    _renderer->addCommand(groupCmd);
    _renderer->pushGroup(groupCmd->getRenderQueueID());

    // Begin callback: save current render target / viewport, set new ones
    auto beginCmd = _renderer->nextCallbackCommand();
    beginCmd->init(RT_PASS_BEGIN_ORDER);
    beginCmd->func = [target = _renderTarget, vp = _viewport, flipped = _savedProjection.has_value(),
                      self = RefPtr<RenderTexturePass>(this), this]() {
        SavedState state;
        state.renderTarget       = _renderer->getRenderTarget();
        state.projectionMirrored = _renderer->isProjectionMirrored();
        // the flipped projection reverses the winding, back faces would be drawn instead of front faces
        if (flipped)
            _renderer->setProjectionMirrored(true);
        if (vp.has_value())
        {
            state.viewport = _renderer->getViewport();
            _renderer->setViewport(vp->x, vp->y, vp->width, vp->height);
        }
        _renderer->setRenderTarget(target);
        _savedStates.push_back(state);
    };
    _renderer->addCommand(beginCmd);

    _active = true;
}

void RenderTexturePass::clear(ClearFlag flags, const ClearValue& value)
{
    AXASSERT(_active, "RenderTexturePass::clear requires an active pass");
    if (!_active || flags == ClearFlag::NONE)
        return;

    _renderer->clear(flags, value.color, value.depth, value.stencil, RT_PASS_CLEAR_ORDER);
}

void RenderTexturePass::end()
{
    if (!_active)
        return;

    // End callback: restore previous render target / viewport
    auto endCmd = _renderer->nextCallbackCommand();
    endCmd->init(RT_PASS_END_ORDER);
    endCmd->func = [self = RefPtr<RenderTexturePass>(this), this]() {
        if (_savedStates.empty())
            return;
        auto state = _savedStates.back();
        _savedStates.pop_back();
        _renderer->setRenderTarget(state.renderTarget);
        _renderer->setProjectionMirrored(state.projectionMirrored);
        if (state.viewport.has_value())
        {
            _renderer->setViewport(state.viewport->x, state.viewport->y, state.viewport->width, state.viewport->height);
        }
    };
    _renderer->addCommand(endCmd);
    _renderer->popGroup();

    // Restore visiting camera's projection immediately
    if (_savedProjection.has_value())
    {
        auto cam = const_cast<Camera*>(_activeCamera);
        if (cam)
            cam->setProjectionMatrix(*_savedProjection);
        _savedProjection.reset();
    }
    _activeCamera = nullptr;

    _active = false;
}

}  // namespace ax
