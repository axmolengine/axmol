/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/
#include "axmol/3d/ShadowMap.h"

#include <algorithm>
#include <float.h>
#include <cmath>

#include "axmol/2d/Light.h"
#include "axmol/3d/Mesh.h"
#include "axmol/3d/MeshRenderer.h"
#include "axmol/3d/Skeleton3D.h"
#include "axmol/renderer/RenderTexture.h"
#include "axmol/renderer/RenderTexturePass.h"
#include "axmol/renderer/Renderer.h"
#include "axmol/rhi/GraphicsCore.h"
#include "axmol/scene/Camera.h"
#include "axmol/scene/Scene.h"

namespace ax
{

ShadowMap::ShadowMap() = default;

ShadowMap::~ShadowMap() = default;

void ShadowMap::setSize(int size)
{
    _size = std::clamp(size, 16, 8192);
}

void ShadowMap::setDistance(float distance)
{
    _distance = std::max(distance, 0.01f);
}

void ShadowMap::setStrength(float strength)
{
    _strength = std::clamp(strength, 0.0f, 1.0f);
}

Texture2D* ShadowMap::getTexture() const
{
    return _texture.get();
}

Vec4 ShadowMap::getShaderParams(int lightIndex) const
{
    // The bias along the light only has to cover what the offset along the normal leaves on faces towards the light.
    return Vec4(1.0f / static_cast<float>(_size), _strength, 0.5f * _bias * _texelSize / _depthRange,
                static_cast<float>(lightIndex));
}

void ShadowMap::fit(const SceneViewData& view, const Vec3& lightDirection)
{
    Vec3 direction = lightDirection;
    direction.normalize();
    const Vec3 up = std::fabs(direction.y) > 0.99f ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(0.0f, 1.0f, 0.0f);
    Mat4::createLookAt(Vec3::zero, direction, up, &_lightView);

    // The edges of the view, cut off at the shadow distance
    const Mat4 clipToWorld = view.viewProjection.getInversed();
    const float nearZ      = rhi::GraphicsCore::isOpenGL() ? -1.0f : 0.0f;
    Vec3 corners[8];
    int count = 0;
    for (const float x : {-1.0f, 1.0f})
    {
        for (const float y : {-1.0f, 1.0f})
        {
            Vec4 a = clipToWorld * Vec4(x, y, nearZ, 1.0f);
            Vec4 b = clipToWorld * Vec4(x, y, 1.0f, 1.0f);
            const Vec3 front(a.x / a.w, a.y / a.w, a.z / a.w);
            const Vec3 back(b.x / b.w, b.y / b.w, b.z / b.w);

            Vec3 viewFront, viewBack;
            view.view.transformPoint(front, &viewFront);
            view.view.transformPoint(back, &viewBack);
            const float depth = viewFront.z - viewBack.z;
            const float limit = _distance + viewFront.z;  // the camera looks along -z
            const float t     = depth > FLT_EPSILON ? std::clamp(limit / depth, 0.0f, 1.0f) : 1.0f;

            corners[count++] = front;
            corners[count++] = front + (back - front) * t;
        }
    }

    Vec3 center;
    for (const auto& corner : corners)
        center += corner * (1.0f / 8.0f);
    float radius = 0.0f;
    for (const auto& corner : corners)
        radius = std::max(radius, corner.distance(center));

    // Rounded, so that numerical noise does not change the size of the texels
    const float step = std::max(std::exp2(std::floor(std::log2(std::max(radius, 0.001f)))) / 32.0f, FLT_MIN);
    _radius          = std::ceil(radius / step + 0.25f) * step;
    _texelSize       = 2.0f * _radius / static_cast<float>(_size);

    _lightView.transformPoint(center, &_center);
    _center.x = std::floor(_center.x / _texelSize) * _texelSize;
    _center.y = std::floor(_center.y / _texelSize) * _texelSize;
}

bool ShadowMap::canCastInto(const Vec3& center, float radius, float* nearest) const
{
    Vec3 p;
    _lightView.transformPoint(center, &p);
    const float reach = _radius + radius;
    if (std::fabs(p.x - _center.x) > reach || std::fabs(p.y - _center.y) > reach || p.z + radius < _center.z - _radius)
        return false;
    if (nearest)
        *nearest = p.z + radius;
    return true;
}

void ShadowMap::finishFit(float nearestCaster)
{
    // The light looks along -z, so casters in front of the covered area have a larger z.
    const float front = std::max(nearestCaster, _center.z + _radius) + _texelSize;
    const float back  = _center.z - _radius;
    _depthRange       = front - back;

    Mat4 projection;
    Mat4::createOrthographicOffCenter(_center.x - _radius, _center.x + _radius, _center.y - _radius,
                                      _center.y + _radius, -front, -back, &projection);
    _view = SceneViewData::fromMatrices(_lightView, projection, Vec3::zero);

    // From clip space to texture coordinates and a depth of 0 to 1, whatever the conventions of the backend are
    const bool openGL  = rhi::GraphicsCore::isOpenGL();
    Mat4 clipToShadow  = Mat4::identity;
    clipToShadow.m[0]  = 0.5f;
    clipToShadow.m[12] = 0.5f;
    clipToShadow.m[5]  = openGL ? 0.5f : -0.5f;
    clipToShadow.m[13] = 0.5f;
    if (openGL)
    {
        clipToShadow.m[10] = 0.5f;
        clipToShadow.m[14] = 0.5f;
    }
    Mat4::multiply(clipToShadow, _view.viewProjection, &_worldToShadow);
}

void ShadowMap::collectCasters(Node* node, const Mat4& parentTransform, unsigned short cameraFlag)
{
    if (!node->isVisible())
        return;

    // The bones first, nodes attached to them are among the children.
    auto meshRenderer = dynamic_cast<MeshRenderer*>(node);
    if (meshRenderer && meshRenderer->getSkeleton())
        meshRenderer->getSkeleton()->updateBoneMatrix();

    const Mat4 transform = parentTransform * node->getNodeToParentTransform();

    if (meshRenderer && meshRenderer->isCastShadow() && meshRenderer->getDisplayedOpacity() == 255 &&
        (cameraFlag == 0 || (node->getCameraMask() & cameraFlag)) &&
        (meshRenderer->getLightMask() & static_cast<unsigned int>(_light->getLightFlag())))
    {
        Vec3 scale;
        transform.getScale(&scale);
        const float maxScale = std::max({scale.x, scale.y, scale.z});

        bool casts = false;
        for (auto&& mesh : meshRenderer->getMeshes())
        {
            if (!mesh->canCastShadow())
                continue;
            const auto& bounds = mesh->getAABB();
            if (bounds.isEmpty())
            {
                casts = true;
                continue;
            }
            Vec3 center;
            transform.transformPoint((bounds._min + bounds._max) * 0.5f, &center);
            float radius = bounds._min.distance(bounds._max) * 0.5f * maxScale;
            if (mesh->getSkin())
                radius *= 2.0f;  // the bounds are those of the bind pose, leave room for the animation

            float nearest = 0.0f;
            if (canCastInto(center, radius, &nearest))
            {
                casts          = true;
                _nearestCaster = std::max(_nearestCaster, nearest);
            }
        }
        if (casts)
            _casters.push_back({meshRenderer, transform});
    }

    for (auto&& child : node->getChildren())
        collectCasters(child, transform, cameraFlag);
}

bool ShadowMap::prepareTexture()
{
    if (_texture && static_cast<int>(_texture->getPixelSize().width) == _size)
        return true;

    auto texture = new RenderTexture();
    if (!texture->initWithWidthAndHeight(_size, _size, rhi::PixelFormat::RGBA8, rhi::PixelFormat::D24S8, Color::white))
    {
        texture->release();
        AXLOGE("ShadowMap: can't create a render texture of {}x{} pixels", _size, _size);
        return false;
    }
    _texture = RefPtr<RenderTexture>(texture, tlx::adopt_object);
    return true;
}

bool ShadowMap::render(Renderer* renderer, Scene* scene, const DirectionLight* light, const Camera* camera)
{
    _light = light;
    _casters.clear();

    const auto cameraView = SceneViewData::fromCamera(*camera);
    fit(cameraView, light->getDirectionInWorld());

    _nearestCaster = -FLT_MAX;
    collectCasters(scene, Mat4::identity, static_cast<unsigned short>(camera->getCameraFlag()));
    if (_casters.empty() || !prepareTexture())
        return false;
    _casterCount = static_cast<int>(_casters.size());
    finishFit(_nearestCaster);

    if (!_pass)
    {
        _pass = RefPtr<RenderTexturePass>(RenderTexturePass::obtain(_texture.get()), tlx::adopt_object);
        _pass->setCameraOverrideEnabled(false);
    }
    _pass->setTarget(_texture.get());
    _pass->begin();
    _pass->clear(ClearFlag::COLOR | ClearFlag::DEPTH, {.color = Color::white, .depth = 1.0f});

    const SceneRenderState state(renderer, camera, _view);
    for (const auto& caster : _casters)
    {
        for (auto&& mesh : caster.renderer->getMeshes())
        {
            if (mesh->canCastShadow())
                mesh->drawShadow(state, caster.transform, _worldToShadow);
        }
    }

    _pass->end();
    renderer->render();
    return true;
}

const ShadowMap* ShadowMap::renderForCamera(Renderer* renderer, Scene* scene, const Camera* camera)
{
    for (auto&& light : scene->getLights())
    {
        if (light->getLightType() != LightType::DIRECTIONAL || !light->isEnabled())
            continue;
        auto directionLight = static_cast<DirectionLight*>(light);
        if (!directionLight->isShadowEnabled())
            continue;
        auto shadow = directionLight->getShadowMap();
        return shadow->getStrength() > 0.0f && shadow->render(renderer, scene, directionLight, camera) ? shadow
                                                                                                       : nullptr;
    }
    return nullptr;
}

}  // namespace ax
