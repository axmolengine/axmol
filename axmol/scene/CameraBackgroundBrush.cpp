/****************************************************************************
 Copyright (c) 2015-2016 Chukong Technologies Inc.
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.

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
#include "axmol/scene/CameraBackgroundBrush.h"
#include <stddef.h>  // offsetof
#include "axmol/base/Types.h"
#include "axmol/scene/Camera.h"
#include "axmol/scene/Node.h"
#include "axmol/base/Macros.h"
#include "axmol/base/Utils.h"
#include "axmol/base/Environment.h"
#include "axmol/base/Director.h"
#include "axmol/renderer/Renderer.h"
#include "axmol/renderer/RenderState.h"
#include "axmol/renderer/TextureCube.h"
#include "axmol/renderer/Shaders.h"
#include "axmol/rhi/GraphicsCore.h"

#if AX_ENABLE_CONTEXT_LOSS_RECOVERY
#    include "axmol/base/CustomEvent.h"
#    include "axmol/base/CustomEventListener.h"
#    include "axmol/base/EventType.h"
#    include "axmol/base/EventDispatcher.h"
#endif

namespace ax
{

CameraBackgroundBrush::CameraBackgroundBrush() {}

CameraBackgroundBrush::~CameraBackgroundBrush()
{
    AX_SAFE_RELEASE_NULL(_programState);
    AX_SAFE_RELEASE_NULL(_vertexLayout);
}

void CameraBackgroundBrush::drawBackground(Camera* camera)
{
    if (!camera)
        return;

    SceneRenderState state(Director::getInstance()->getRenderer(), camera);
    drawBackground(state);
}

CameraBackgroundBrush* CameraBackgroundBrush::createNoneBrush()
{
    auto ret = new CameraBackgroundBrush();
    ret->init();

    ret->autorelease();
    return ret;
}

CameraBackgroundColorBrush* CameraBackgroundBrush::createColorBrush(const Color& color, float depth)
{
    return CameraBackgroundColorBrush::create(color, depth);
}

CameraBackgroundDepthBrush* CameraBackgroundBrush::createDepthBrush(float depth)
{
    return CameraBackgroundDepthBrush::create(depth);
}

CameraBackgroundSkyBoxBrush* CameraBackgroundBrush::createSkyboxBrush(std::string_view positive_x,
                                                                      std::string_view negative_x,
                                                                      std::string_view positive_y,
                                                                      std::string_view negative_y,
                                                                      std::string_view positive_z,
                                                                      std::string_view negative_z)
{
    return CameraBackgroundSkyBoxBrush::create(positive_x, negative_x, positive_y, negative_y, positive_z, negative_z);
}

//////////////////////////////////////////////////////////////////////////////////////////

CameraBackgroundDepthBrush::CameraBackgroundDepthBrush()
    : _depth(0.f)
    , _clearColor(false)
#if AX_ENABLE_CONTEXT_LOSS_RECOVERY
    , _backToForegroundListener(nullptr)
#endif
{
#if AX_ENABLE_CONTEXT_LOSS_RECOVERY
    _backToForegroundListener =
        CustomEventListener::create(EVENT_RENDERER_RECREATED, [this](CustomEvent*) { initBuffer(); });
    Director::getInstance()->getEventDispatcher()->addEventListenerWithFixedPriority(_backToForegroundListener, -1);
#endif
}
CameraBackgroundDepthBrush::~CameraBackgroundDepthBrush()
{
#if AX_ENABLE_CONTEXT_LOSS_RECOVERY
    Director::getInstance()->getEventDispatcher()->removeEventListener(_backToForegroundListener);
#endif
}

CameraBackgroundDepthBrush* CameraBackgroundDepthBrush::create(float depth)
{
    auto ret = new CameraBackgroundDepthBrush();

    if (ret->init())
    {
        ret->_depth = depth;
        ret->autorelease();
    }
    else
    {
        AX_SAFE_DELETE(ret);
    }

    return ret;
}

bool CameraBackgroundDepthBrush::init()
{
    AX_SAFE_RELEASE_NULL(_programState);
    auto* program = ProgramManager::getInstance()->getBuiltinProgram(rhi::ProgramType::CAMERA_CLEAR);
    _programState = new rhi::ProgramState(program);
    Object::assign(_vertexLayout, program->getVertexLayout());

    _locDepth = _programState->getUniformLocation("depth");

    _customCommand.setWeakPSVL(_programState, _vertexLayout);

    _vertices.resize(4);
    _vertices[0].position = Vec3(-1, -1, 0);
    _vertices[1].position = Vec3(1, -1, 0);
    _vertices[2].position = Vec3(1, 1, 0);
    _vertices[3].position = Vec3(-1, 1, 0);

    _vertices[0].color = _vertices[1].color = _vertices[2].color = _vertices[3].color = Color32::black;

    _vertices[0].texCoord = Tex2F(0, 0);
    _vertices[1].texCoord = Tex2F(1, 0);
    _vertices[2].texCoord = Tex2F(1, 1);
    _vertices[3].texCoord = Tex2F(0, 1);

    _customCommand.setBeforeCallback(AX_CALLBACK_0(CameraBackgroundDepthBrush::onBeforeDraw, this));
    _customCommand.setAfterCallback(AX_CALLBACK_0(CameraBackgroundDepthBrush::onAfterDraw, this));

    initBuffer();
    return true;
}

void CameraBackgroundDepthBrush::initBuffer()
{
    uint16_t indices[6] = {0, 1, 2, 2, 3, 0};
    _customCommand.createVertexBuffer(sizeof(_vertices[0]), _vertices.size(), CustomCommand::BufferUsage::STATIC);
    _customCommand.createIndexBuffer(CustomCommand::IndexFormat::U_SHORT, sizeof(indices) / sizeof(indices[0]),
                                     CustomCommand::BufferUsage::STATIC);

    _customCommand.updateVertexBuffer(_vertices.data(), sizeof(_vertices[0]) * _vertices.size());
    _customCommand.updateIndexBuffer(indices, sizeof(indices));
}

void CameraBackgroundDepthBrush::drawBackground(const SceneRenderState& state)
{
    auto* renderer = state.getRenderer();
    if (!renderer)
        return;

    // `clear screen` should be executed before other commands
    auto* groupCommand = renderer->getNextGroupCommand();
    groupCommand->init(-1.0f);
    _customCommand.init(0.0f);

    renderer->addCommand(groupCommand);
    renderer->pushGroup(groupCommand->getRenderQueueID());

    auto& blend     = _customCommand.blendDesc();
    blend.writeMask = _clearColor ? rhi::ColorWriteMask::ALL : rhi::ColorWriteMask::NONE;

    // draw
    const float clipDepth = rhi::GraphicsCore::isOpenGL() ? _depth * 2.0f - 1.0f : _depth;
    _programState->setUniform(_locDepth, &clipDepth, sizeof(clipDepth));

    renderer->addCommand(&_customCommand);

    renderer->popGroup();
}

void CameraBackgroundDepthBrush::onBeforeDraw()
{
    auto* renderer               = Director::getInstance()->getRenderer();
    _stateBlock.stencilWriteMask = renderer->getStencilWriteMask();
    _stateBlock.depthTest        = renderer->getDepthTest();
    _stateBlock.depthWrite       = renderer->getDepthWrite();
    _stateBlock.compareFunc      = renderer->getDepthCompareFunc();

    renderer->setStencilWriteMask(0);
    renderer->setDepthTest(true);
    renderer->setDepthWrite(true);
    renderer->setDepthCompareFunc(rhi::CompareFunc::ALWAYS);
}

void CameraBackgroundDepthBrush::onAfterDraw()
{
    auto* renderer = Director::getInstance()->getRenderer();
    renderer->setStencilWriteMask(_stateBlock.stencilWriteMask);
    renderer->setDepthTest(_stateBlock.depthTest);
    renderer->setDepthWrite(_stateBlock.depthWrite);
    renderer->setDepthCompareFunc(_stateBlock.compareFunc);
}

//////////////////////////////////////////////////////////////////////////////////////////

CameraBackgroundColorBrush::CameraBackgroundColorBrush() : _color(0.f, 0.f, 0.f, 0.f) {}

CameraBackgroundColorBrush::~CameraBackgroundColorBrush() {}

bool CameraBackgroundColorBrush::init()
{
    CameraBackgroundDepthBrush::init();
    this->_clearColor = true;
    return true;
}

void CameraBackgroundColorBrush::drawBackground(const SceneRenderState& state)
{
    BlendFunc op = {BlendFunc::ALPHA_NON_PREMULTIPLIED.src, BlendFunc::ALPHA_NON_PREMULTIPLIED.dst};

    auto& blend                = _customCommand.blendDesc();
    blend.sourceRGBBlendFactor = blend.sourceAlphaBlendFactor = op.src;
    blend.destinationRGBBlendFactor = blend.destinationAlphaBlendFactor = op.dst;
    blend.blendEnabled                                                  = true;

    CameraBackgroundDepthBrush::drawBackground(state);
}

void CameraBackgroundColorBrush::setColor(const Color& color)
{
    ax::Color32 tmp{color};
    for (auto&& vert : _vertices)
    {
        vert.color.value = tmp.value;
    }
    _customCommand.updateVertexBuffer(_vertices.data(), sizeof(_vertices[0]) * _vertices.size());
}

CameraBackgroundColorBrush* CameraBackgroundColorBrush::create(const Color& color, float depth)
{
    auto ret = new CameraBackgroundColorBrush();

    if (ret->init())
    {
        ret->setColor(color);
        ret->setDepth(depth);
        ret->autorelease();
    }
    else
    {
        AX_SAFE_DELETE(ret);
    }

    return ret;
}

/////////////////////////////////////////////////////////////////////////////////////////////
CameraBackgroundSkyBoxBrush::CameraBackgroundSkyBoxBrush()
    : _texture(nullptr)
    , _actived(true)
    , _textureValid(true)
#if AX_ENABLE_CONTEXT_LOSS_RECOVERY
    , _backToForegroundListener(nullptr)
#endif
{
#if AX_ENABLE_CONTEXT_LOSS_RECOVERY
    _backToForegroundListener =
        CustomEventListener::create(EVENT_RENDERER_RECREATED, [this](CustomEvent*) { initBuffer(); });
    Director::getInstance()->getEventDispatcher()->addEventListenerWithFixedPriority(_backToForegroundListener, -1);
#endif
}

CameraBackgroundSkyBoxBrush::~CameraBackgroundSkyBoxBrush()
{
    AX_SAFE_RELEASE(_texture);
#if AX_ENABLE_CONTEXT_LOSS_RECOVERY
    Director::getInstance()->getEventDispatcher()->removeEventListener(_backToForegroundListener);
#endif
}

CameraBackgroundSkyBoxBrush* CameraBackgroundSkyBoxBrush::create(std::string_view positive_x,
                                                                 std::string_view negative_x,
                                                                 std::string_view positive_y,
                                                                 std::string_view negative_y,
                                                                 std::string_view positive_z,
                                                                 std::string_view negative_z)
{
    CameraBackgroundSkyBoxBrush* ret = nullptr;

    auto texture = TextureCube::create(positive_x, negative_x, positive_y, negative_y, positive_z, negative_z);

    if (texture != nullptr)
    {

        Texture2D::TexParams tRepeatParams{};
        texture->setTexParameters(tRepeatParams);

        ret = new CameraBackgroundSkyBoxBrush;

        if (ret->init())
        {
            ret->setTexture(texture);
            ret->autorelease();
        }
        else
        {
            AX_SAFE_DELETE(texture);
            AX_SAFE_DELETE(ret);
        }
    }

    return ret;
}

CameraBackgroundSkyBoxBrush* CameraBackgroundSkyBoxBrush::create()
{
    auto ret = new CameraBackgroundSkyBoxBrush();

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

void CameraBackgroundSkyBoxBrush::drawBackground(const SceneRenderState& state)
{
    auto* renderer = state.getRenderer();
    if (!renderer || !_actived)
        return;

    // `clear screen` should be executed before other commands
    auto* groupCommand = renderer->getNextGroupCommand();
    groupCommand->init(-1.0f);
    _customCommand.init(0.0f);

    Mat4 viewToWorld          = state.getViewMatrix().getInversed();
    const Mat4& projectionMat = state.getProjectionMatrix();

    _customCommand.blendDesc().blendEnabled = false;

    Vec4 color(1.f, 1.f, 1.f, 1.f);
    viewToWorld.m[12] = viewToWorld.m[13] = viewToWorld.m[14] = 0;
    viewToWorld.scale(1 / projectionMat.m[0], 1 / projectionMat.m[5], 1.0);

    _programState->setUniform(_uniformColorLoc, &color, sizeof(color));
    _programState->setUniform(_uniformCameraRotLoc, viewToWorld.m, sizeof(viewToWorld.m));

    renderer->addCommand(groupCommand);
    renderer->pushGroup(groupCommand->getRenderQueueID());

    renderer->addCommand(&_customCommand);

    renderer->popGroup();

    AX_INCREMENT_GL_DRAWN_BATCHES_AND_VERTICES(1, 4);
}

bool CameraBackgroundSkyBoxBrush::init()
{

    _customCommand.setBeforeCallback(AX_CALLBACK_0(CameraBackgroundSkyBoxBrush::onBeforeDraw, this));
    _customCommand.setAfterCallback(AX_CALLBACK_0(CameraBackgroundSkyBoxBrush::onAfterDraw, this));

    AX_SAFE_RELEASE_NULL(_programState);
    auto* program = axpm->getBuiltinProgram(rhi::ProgramType::SKYBOX_3D);
    _programState = new rhi::ProgramState(program);
    Object::assign(_vertexLayout, program->getVertexLayout());
    _uniformColorLoc     = _programState->getUniformLocation("u_color");
    _uniformCameraRotLoc = _programState->getUniformLocation("u_cameraRot");
    _uniformEnvLoc       = _programState->getUniformLocation("u_Env");

    _customCommand.setWeakPSVL(_programState, _vertexLayout);

    // disable blend
    _customCommand.blendDesc().blendEnabled = false;

    initBuffer();

    return true;
}

void CameraBackgroundSkyBoxBrush::initBuffer()
{
    // The skybox is rendered using a purpose-built shader which makes use of
    // the shader language's inherent support for cubemaps. Hence there is no
    // need to build a cube mesh. All that is needed is a single quad that
    // covers the entire screen. The vertex shader will draw the appropriate
    // view of the cubemap onto that quad.
    //
    // The vertex shader does not apply either the model/view matrix or the
    // projection matrix, so the appropriate quad is one with unit coordinates
    // in the x and y dimensions. Such a quad will exactly cover the screen.
    // To ensure that the skybox is rendered behind all other objects, z needs
    // to be 1.0, but the vertex shader overwrites z to 1.0, so - for the sake
    // of z-buffering - it is unimportant what we set it to for the vertices
    // of the quad.
    //
    // The quad vertex positions are also used in deriving a direction
    // vector for the cubemap lookup. We choose z = -1 which matches the
    // negative-z pointing direction of the camera and gives a field of
    // view of 90deg in both x and y, if not otherwise adjusted. That fov
    // is then adjusted to exactly match the camera by applying a prescaling
    // to the camera's world transformation before sending it to the shader.
    Vec3 vexBuf[]     = {Vec3(1, -1, -1), Vec3(1, 1, -1), Vec3(-1, 1, -1), Vec3(-1, -1, -1)};
    uint16_t idxBuf[] = {0, 1, 2, 0, 2, 3};

    _customCommand.createVertexBuffer(sizeof(Vec3), sizeof(vexBuf) / sizeof(Vec3), CustomCommand::BufferUsage::STATIC);
    _customCommand.updateVertexBuffer(vexBuf, sizeof(vexBuf));
    _customCommand.createIndexBuffer(CustomCommand::IndexFormat::U_SHORT, sizeof(idxBuf) / sizeof(uint16_t),
                                     CustomCommand::BufferUsage::STATIC);
    _customCommand.updateIndexBuffer(idxBuf, sizeof(idxBuf));
}

void CameraBackgroundSkyBoxBrush::setTexture(TextureCube* texture)
{
    AX_SAFE_RETAIN(texture);
    AX_SAFE_RELEASE(_texture);
    _texture = texture;
    _programState->setTexture(_uniformEnvLoc, 0, _texture->getRHITexture());
}

bool CameraBackgroundSkyBoxBrush::isActived() const
{
    return _actived;
}
void CameraBackgroundSkyBoxBrush::setActived(bool actived)
{
    _actived = actived;
}

void CameraBackgroundSkyBoxBrush::setTextureValid(bool valid)
{
    _textureValid = valid;
}

bool CameraBackgroundSkyBoxBrush::isValid()
{
    return _actived;
}

void CameraBackgroundSkyBoxBrush::onBeforeDraw()
{
    auto* renderer         = Director::getInstance()->getRenderer();
    _stateBlock.depthTest  = renderer->getDepthTest();
    _stateBlock.depthWrite = renderer->getDepthWrite();
    _stateBlock.depthFunc  = renderer->getDepthCompareFunc();
    _stateBlock.cullMode   = renderer->getCullMode();
    renderer->setDepthTest(true);
    renderer->setDepthCompareFunc(rhi::CompareFunc::LESS_EQUAL);
    // the quad ignores the projection, so its winding does not follow a projection flipped by RenderTexturePass
    renderer->setCullMode(CullMode::NONE);
}

void CameraBackgroundSkyBoxBrush::onAfterDraw()
{
    auto* renderer = Director::getInstance()->getRenderer();
    renderer->setDepthTest(_stateBlock.depthTest);
    renderer->setDepthWrite(_stateBlock.depthWrite);
    renderer->setDepthCompareFunc(_stateBlock.depthFunc);
    renderer->setCullMode(_stateBlock.cullMode);
}

}  // namespace ax
