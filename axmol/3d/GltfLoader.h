/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/
#pragma once

#include <string_view>

#include "axmol/3d/Bundle3DData.h"

namespace ax
{

/** Loads glTF 2.0 models (.gltf and .glb). MeshRenderer and Animation3D use it for these file types. */
namespace GltfLoader
{
/**
 * Loads the meshes, materials and nodes of the default scene.
 *
 * @param meshes Receives the meshes.
 * @param materials Receives the materials.
 * @param nodes Receives the skeleton and the node hierarchy.
 * @param path The full path of the file.
 * @return Whether the file was loaded. An error is logged and the output can be incomplete if it was not.
 */
AX_DLL bool load(MeshDatas& meshes, MaterialDatas& materials, NodeDatas& nodes, std::string_view path);

/**
 * Loads one animation.
 *
 * @param animation Receives the keys, its previous content is removed.
 * @param path The full path of the file.
 * @param animationName The name of the animation, the first one is loaded if it is empty.
 * @return Whether the animation was loaded. An error is logged if it was not.
 */
AX_DLL bool loadAnimationData(Animation3DData& animation, std::string_view path, std::string_view animationName = {});
}  // namespace GltfLoader
}  // namespace ax
