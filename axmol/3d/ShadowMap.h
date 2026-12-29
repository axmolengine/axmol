/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/
#pragma once

#include <vector>

#include "axmol/base/Object.h"
#include "axmol/base/RefPtr.h"
#include "axmol/math/AABB.h"
#include "axmol/math/Mat4.h"
#include "axmol/scene/Node.h"

namespace ax
{

class Camera;
class DirectionLight;
class MeshRenderer;
class Renderer;
class RenderTexture;
class RenderTexturePass;
class Scene;
class Texture2D;

/**
 * @addtogroup _3d
 * @{
 */

/**
 * @brief The shadow of a DirectionLight, see DirectionLight::setShadowEnabled().
 *
 * For every camera that shows meshes, the casting meshes are drawn from the direction of the light into a depth
 * texture that covers the view of the camera up to a distance. The built-in lit materials read that texture.
 *
 * Casting: visible meshes that are lit by the light (see MeshRenderer::setLightMask), are opaque and not instanced.
 * The mesh is cast as it is stored, so vertices moved by a custom vertex shader and transparent parts of a texture are
 * not taken into account. Use MeshRenderer::setCastShadow() to exclude a mesh.
 *
 * Receiving: meshes with a built-in lit material, see MeshRenderer::setReceiveShadow().
 */
class AX_DLL ShadowMap : public Object
{
public:
    ShadowMap();
    ~ShadowMap() override;

    /** Edge length of the depth texture in pixels, default 2048. */
    void setSize(int size);
    int getSize() const { return _size; }

    /** How far from the camera shadows are visible, default 50. A smaller distance gives sharper shadows. */
    void setDistance(float distance);
    float getDistance() const { return _distance; }

    /** How dark the shadow is, from 0 (invisible) to 1 (the light is blocked completely, default). */
    void setStrength(float strength);
    float getStrength() const { return _strength; }

    /**
     * Offset against surfaces shadowing themselves, in texels of the depth texture, default 1.5.
     * Too small values show stripes on lit surfaces, too large ones detach the shadow from its caster.
     */
    void setBias(float bias) { _bias = bias; }
    float getBias() const { return _bias; }

    /** The depth texture, nullptr until the shadow was rendered for the first time. */
    Texture2D* getTexture() const;

    /** Transforms a world position into the texture, x, y and depth are in the range [0, 1]. */
    const Mat4& getWorldToShadow() const { return _worldToShadow; }

    /** Number of mesh renderers drawn into the depth texture for the last camera. */
    size_t getCasterCount() const { return _casterCount; }

    const DirectionLight* getLight() const { return _light; }

    /** @internal Offset along the normal in world units. */
    float getNormalOffset() const { return _bias * _texelSize; }
    /** @internal The value of u_ShadowParams for the light with the given index. */
    Vec4 getShaderParams(int lightIndex) const;

    /**
     * @internal Renders the shadow of the first light of the scene that has one. Flushes the renderer.
     * @return the shadow to be used for the camera, nullptr if there is none.
     */
    static const ShadowMap* renderForCamera(Renderer* renderer, Scene* scene, const Camera* camera);

    /**
     * @internal Places the area covered by the texture.
     *
     * The area is a sphere around the view up to the shadow distance. Its size does not depend on the view direction
     * and it moves in steps of whole texels, otherwise the edges of the shadows flicker while the camera moves.
     */
    void fit(const SceneViewData& view, const Vec3& lightDirection);

    /** @internal Extends the area towards the light up to the nearest caster, see canCastInto(). */
    void finishFit(float nearestCaster);

    /** @internal Whether a sphere can cast a shadow into the covered area, valid after fit(). */
    bool canCastInto(const Vec3& center, float radius, float* nearest) const;

private:
    void collectCasters(Node* node, const Mat4& parentTransform, unsigned short cameraFlag);
    bool render(Renderer* renderer, Scene* scene, const DirectionLight* light, const Camera* camera);
    bool prepareTexture();

    struct Caster
    {
        MeshRenderer* renderer;
        Mat4 transform;
    };

    int _size       = 2048;
    float _distance = 50.0f;
    float _strength = 1.0f;
    float _bias     = 1.5f;

    const DirectionLight* _light = nullptr;  // weak, only compared
    RefPtr<RenderTexture> _texture;
    RefPtr<RenderTexturePass> _pass;
    std::vector<Caster> _casters;
    int _casterCount     = 0;
    float _nearestCaster = 0.0f;

    Mat4 _lightView;  // rotation only
    Vec3 _center;     // of the covered area, in light space
    float _radius     = 1.0f;
    float _depthRange = 1.0f;
    float _texelSize  = 1.0f;
    SceneViewData _view;
    Mat4 _worldToShadow;
};

// end of 3d group
/// @}

}  // namespace ax
