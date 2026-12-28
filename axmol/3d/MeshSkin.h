/****************************************************************************
 Copyright (c) 2014-2016 Chukong Technologies Inc.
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

#pragma once

#include "axmol/3d/Bundle3DData.h"
#include "axmol/base/Object.h"
#include "axmol/base/Vector.h"
#include "axmol/math/Math.h"
#include <vector>

namespace ax
{

/**
 * @addtogroup _3d
 * @{
 */

class Bone3D;
class Skeleton3D;

/**
 * @brief MeshSkin, A class maintain a collection of bones that affect Mesh vertex.
 * And it is responsible for computing matrix palettes that used by skin mesh rendering.
 * @lua NA
 */
class AX_DLL MeshSkin : public Object
{
    friend class Mesh;

public:
    /**create a new meshskin if do not want to share meshskin*/
    static MeshSkin* create(Skeleton3D* skeleton, std::string_view filename, std::string_view name);

    static MeshSkin* create(Skeleton3D* skeleton,
                            const std::vector<std::string>& boneNames,
                            const std::vector<Mat4>& invBindPose);

    /**get total bone count, skin bone + node bone*/
    ssize_t getBoneCount() const;

    /**get bone*/
    Bone3D* getBoneByIndex(unsigned int index) const;
    Bone3D* getBoneByName(std::string_view id) const;

    /**get bone index*/
    int getBoneIndex(Bone3D* bone) const;

    /**compute matrix palette used by gpu skin*/
    Vec4* getMatrixPalette();

    /**getSkinBoneCount() * 3*/
    ssize_t getMatrixPaletteSize() const;

    /**getSkinBoneCount() * 3 * sizeof(Vec4) */
    ssize_t getMatrixPaletteSizeInBytes() const;

    /**
     * Compute a box that contains the skinned mesh in its current pose.
     *
     * A skinned vertex is a weighted average of the vertex moved by each of its bones, so it never leaves the union
     * of the bind pose box moved by every bone. The result is conservative, not tight.
     *
     * @param bindBounds box of the mesh vertices in bind pose
     */
    AABB getPosedBounds(const AABB& bindBounds) const;

    /**get root bone of the skin*/
    Bone3D* getRootBone() const;

    MeshSkin();

    ~MeshSkin();

    /**remove all bones*/
    void removeAllBones();

    /**add skin bone*/
    void addSkinBone(Bone3D* bone);

    /** get inverse bind pose */
    const Mat4& getInvBindPose(const Bone3D* bone);

protected:
    Vector<Bone3D*> _skinBones;       // bones with skin
    std::vector<Mat4> _invBindPoses;  // inverse bind pose of bone

    Bone3D* _rootBone;
    Skeleton3D* _skeleton;  // skeleton the skin referred

    // Pointer to the array of palette matrices.
    // This array is passed to the vertex shader as a uniform.
    // Each 4x3 row-wise matrix is represented as 3 Vec4's.
    // The number of Vec4's is (_skinBones.size() * 3).
    std::vector<Vec4> _matrixPalette;
};

// end of 3d group
/// @}

}  // namespace ax
