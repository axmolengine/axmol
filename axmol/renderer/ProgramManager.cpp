/****************************************************************************
 Copyright (c) 2018-2019 Xiamen Yaji Software Co., Ltd.
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include "axmol/renderer/ProgramManager.h"
#include "axmol/rhi/GraphicsCore.h"
#include "axmol/rhi/ShaderModule.h"
#include "axmol/renderer/VertexLayoutManager.h"
#include "axmol/renderer/Shaders.h"
#include "axmol/base/Macros.h"
#include "axmol/base/Environment.h"
#include "axmol/platform/FileUtils.h"

#include "xxhash/xxhash.h"

namespace ax
{

ProgramManager* ProgramManager::_instance = nullptr;

ProgramManager* ProgramManager::getInstance()
{
    if (!_instance)
    {
        _instance = new ProgramManager();
        _instance->init();
    }
    return _instance;
}

void ProgramManager::destroyInstance()
{
    AX_SAFE_DELETE(_instance);
}

int ProgramManager::chooseSpriteProgramType(rhi::PixelFormat pixelFormat)
{
    switch (pixelFormat)
    {
    case PixelFormat::R8:
        return rhi::ProgramType::POSITION_TEXTURE_GRAY;
    case PixelFormat::RG8:
        return rhi::ProgramType::POSITION_TEXTURE_GRAY_ALPHA;
    case PixelFormat::RGBA8:
        return rhi::ProgramType::POSITION_TEXTURE_COLOR;
    default:
        return rhi::ProgramType::POSITION_TEXTURE_COLOR;
    }
}

ProgramManager::ProgramManager()
{
    _programIdGen = XXH64_createState();
}

ProgramManager::~ProgramManager()
{
    XXH64_freeState(_programIdGen);

    for (auto& [_, program] : _cachedPrograms)
    {
        AX_SAFE_RELEASE(program);
    }
    AXLOGD("deallocing ProgramManager: {}", fmt::ptr(this));
    rhi::ShaderCache::destroyInstance();
}

// ### end of vertex layout setup functions
static std::string joinPath(std::string_view path, std::string_view childPath)
{
    std::string ret;
    ret.reserve(path.length() + childPath.length());
    ret += path;
    ret += childPath;
    return ret;
}

void ProgramManager::init()
{
    auto fileUtils = FileUtils::getInstance();
#if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32 || AX_TARGET_PLATFORM == AX_PLATFORM_LINUX
    // load compiled shader from exeDir/axslc
    auto axslcDir = joinPath(fileUtils->getAppRoot(), "axslc"sv);
    fileUtils->addSearchPath(axslcDir);
#else  // APPLE, ANDROID, WINRT
    fileUtils->addSearchPath("axslc"sv);
#endif

    registerProgram(ProgramType::POSITION_TEXTURE_COLOR, positionTextureColor_vs, positionTextureColor_fs,
                    VertexLayoutKind::Sprite);
    registerProgram(ProgramType::DUAL_SAMPLER, positionTextureColor_vs, dualSampler_fs, VertexLayoutKind::Sprite);
    registerProgram(ProgramType::LABEL_DISTANCE_NORMAL, positionTextureColor_vs, label_distanceNormal_fs,
                    VertexLayoutKind::Sprite);
    registerProgram(ProgramType::LABEL_NORMAL, positionTextureColor_vs, label_normal_fs, VertexLayoutKind::Sprite);
    registerProgram(ProgramType::LABLE_OUTLINE, positionTextureColor_vs, label_outline_fs, VertexLayoutKind::Sprite);
    registerProgram(ProgramType::LABEL_NORMAL_ALIAS, positionTextureColor_vs, label_normal_fs_1,
                    VertexLayoutKind::Sprite);
    registerProgram(ProgramType::LABLE_OUTLINE_ALIAS, positionTextureColor_vs, label_outline_fs_1,
                    VertexLayoutKind::Sprite);
    registerProgram(ProgramType::POSITION_TEXTURE_COLOR_ALIAS, positionTextureColor_vs, positionTextureColor_fs_1,
                    VertexLayoutKind::Sprite);
    registerProgram(ProgramType::DUAL_SAMPLER_ALIAS, positionTextureColor_vs, dualSampler_fs_1,
                    VertexLayoutKind::Sprite);
    registerProgram(ProgramType::LABEL_DISTANCE_OUTLINE, positionTextureColor_vs, label_distanceOutline_fs,
                    VertexLayoutKind::Sprite);
    registerProgram(ProgramType::LABLE_DISTANCE_GLOW, positionTextureColor_vs, label_distanceGlow_fs,
                    VertexLayoutKind::Sprite);
    registerProgram(ProgramType::POSITION_COLOR_LENGTH_TEXTURE, positionColorLengthTexture_vs,
                    positionColorLengthTexture_fs, VertexLayoutKind::DrawNode);
    registerProgram(ProgramType::POSITION_COLOR_TEXTURE_AS_POINTSIZE, positionColorTextureAsPointsize_vs,
                    positionColor_fs, VertexLayoutKind::DrawNode);
    registerProgram(ProgramType::POSITION_COLOR, positionColor_vs, positionColor_fs, VertexLayoutKind::posColor);
    registerProgram(ProgramType::LAYER_RADIA_GRADIENT, layer_radialGradient_vs, layer_radialGradient_fs,
                    VertexLayoutKind::Pos);
    registerProgram(ProgramType::POSITION_TEXTURE, positionTexture_vs, positionTexture_fs, VertexLayoutKind::Texture);
    registerProgram(ProgramType::POSITION_TEXTURE_COLOR_ALPHA_TEST, positionTextureColor_vs,
                    positionTextureColorAlphaTest_fs, VertexLayoutKind::Sprite);
    registerProgram(ProgramType::POSITION_TEXTURE_GRAY_ALPHA, positionTextureColor_vs, positionTextureGrayAlpha_fs,
                    VertexLayoutKind::Sprite);
    registerProgram(ProgramType::POSITION_TEXTURE_GRAY, positionTextureColor_vs, positionTextureGray_fs,
                    VertexLayoutKind::Sprite);
    registerProgram(ProgramType::POSITION_UCOLOR, positionUColor_vs, positionColor_fs, VertexLayoutKind::Pos);
    registerProgram(ProgramType::DUAL_SAMPLER_GRAY, positionTextureColor_vs, dualSampler_gray_fs,
                    VertexLayoutKind::Sprite);
    registerProgram(ProgramType::GRAY_SCALE, positionTextureColor_vs, grayScale_fs, VertexLayoutKind::Sprite);
    registerProgram(ProgramType::LINE_COLOR_3D, lineColor_vs, lineColor_fs, VertexLayoutKind::DrawNode3D);
    registerProgram(ProgramType::CAMERA_CLEAR, cameraClear_vs, cameraClear_fs, VertexLayoutKind::Sprite);
    registerProgram(ProgramType::SKYBOX_3D, skybox_vs, skybox_fs, VertexLayoutKind::SkyBox);
    registerProgram(ProgramType::SKINPOSITION_TEXTURE_3D, skinPositionTexture_vs, colorTexture_fs,
                    VertexLayoutKind::Invalid);
    registerProgram(ProgramType::SKINPOSITION_NORMAL_TEXTURE_3D, skinPositionNormalTexture_vs, colorNormalTexture_fs,
                    VertexLayoutKind::Invalid);
    registerProgram(ProgramType::POSITION_NORMAL_TEXTURE_3D, positionNormalTexture_vs, colorNormalTexture_fs,
                    VertexLayoutKind::Invalid);
    registerProgram(ProgramType::UNLIT, unlit_vs, colorTexture_fs, VertexLayoutKind::Invalid);
    registerProgram(ProgramType::UNLIT_INSTANCE, unlit_instance_vs, colorTexture_fs, VertexLayoutKind::Instanced);
    registerProgram(ProgramType::POSITION_3D, position_vs, color_fs, VertexLayoutKind::Invalid);
    registerProgram(ProgramType::POSITION_NORMAL_3D, positionNormalTexture_vs, colorNormal_fs,
                    VertexLayoutKind::Invalid);
    registerProgram(ProgramType::POSITION_BUMPEDNORMAL_TEXTURE_3D, positionNormalTexture_vs_1, colorNormalTexture_fs_1,
                    VertexLayoutKind::Invalid);
    registerProgram(ProgramType::SKINPOSITION_BUMPEDNORMAL_TEXTURE_3D, skinPositionNormalTexture_vs_1,
                    colorNormalTexture_fs_1, VertexLayoutKind::Invalid);
    registerProgram(ProgramType::TERRAIN_3D, terrain_vs, terrain_fs, VertexLayoutKind::Terrain3D);
    registerProgram(ProgramType::PARTICLE_TEXTURE_3D, particle_vs, particleTexture_fs, VertexLayoutKind::PosUvColor);
    registerProgram(ProgramType::PARTICLE_COLOR_3D, particle_vs, particleColor_fs, VertexLayoutKind::PosUvColor);
    registerProgram(ProgramType::QUAD_COLOR_2D, quadColor_vs, quadColor_fs, VertexLayoutKind::Invalid);
    registerProgram(ProgramType::QUAD_TEXTURE_2D, quadTexture_vs, quadTexture_fs, VertexLayoutKind::Invalid);
    registerProgram(ProgramType::HSV, positionTextureColor_vs, hsv_fs, VertexLayoutKind::Sprite);
    registerProgram(ProgramType::HSV_DUAL_SAMPLER, positionTextureColor_vs, dualSampler_hsv_fs,
                    VertexLayoutKind::Sprite);

    registerProgram(ProgramType::VIDEO_TEXTURE_YUY2, positionTextureColor_vs, videoTextureYUY2_fs,
                    VertexLayoutKind::Sprite);
    registerProgram(ProgramType::VIDEO_TEXTURE_NV12, positionTextureColor_vs, videoTextureNV12_fs,
                    VertexLayoutKind::Sprite);
    registerProgram(ProgramType::VIDEO_TEXTURE_I420, positionTextureColor_vs, videoTextureI420_fs,
                    VertexLayoutKind::Sprite);

    registerProgram(ProgramType::POS_UV_COLOR_2D, posUVColor2D_vs, positionTextureColor_fs, VertexLayoutKind::Sprite2D);

    registerProgram(ProgramType::POSITION_TEXTURE_COLOR_REPEAT, positionTextureColor_vs, positionTextureColor_fs_2,
                    VertexLayoutKind::Sprite);
    registerProgram(ProgramType::POSITION_TEXTURE_GRAY_ALPHA_REPEAT, positionTextureColor_vs,
                    positionTextureGrayAlpha_fs_1, VertexLayoutKind::Sprite);
    registerProgram(ProgramType::POSITION_TEXTURE_GRAY_REPEAT, positionTextureColor_vs, positionTextureGray_fs_1,
                    VertexLayoutKind::Sprite);

    // The builtin dual sampler shader registry
    ProgramStateRegistry::getInstance()->registerProgram(ProgramType::POSITION_TEXTURE_COLOR,
                                                         TextureSamplerFlag::DUAL_SAMPLER, ProgramType::DUAL_SAMPLER);

    ProgramStateRegistry::getInstance()->registerProgram(ProgramType::GRAY_SCALE, TextureSamplerFlag::DUAL_SAMPLER,
                                                         ProgramType::DUAL_SAMPLER_GRAY);

    ProgramStateRegistry::getInstance()->registerProgram(ProgramType::HSV, TextureSamplerFlag::DUAL_SAMPLER,
                                                         ProgramType::HSV_DUAL_SAMPLER);

    // The builtin repeat sampler shader registry
    ProgramStateRegistry::getInstance()->registerProgram(
        ProgramType::POSITION_TEXTURE_COLOR, TextureSamplerFlag::REPEAT, ProgramType::POSITION_TEXTURE_COLOR_REPEAT);

    ProgramStateRegistry::getInstance()->registerProgram(ProgramType::POSITION_TEXTURE_GRAY_ALPHA,
                                                         TextureSamplerFlag::REPEAT,
                                                         ProgramType::POSITION_TEXTURE_GRAY_ALPHA_REPEAT);

    ProgramStateRegistry::getInstance()->registerProgram(ProgramType::POSITION_TEXTURE_GRAY, TextureSamplerFlag::REPEAT,
                                                         ProgramType::POSITION_TEXTURE_GRAY_REPEAT);
}

Program* ProgramManager::getBuiltinProgram(uint32_t type)
{
    assert(type < ProgramType::BUILTIN_COUNT);

    auto& info = _builtinRegistry[static_cast<int>(type)];
    return loadProgram(info.vsName, info.fsName, type, static_cast<uint64_t>(type), info.vlk);
}

Program* ProgramManager::loadProgram(uint64_t progId)
{
    if (progId < ProgramType::BUILTIN_COUNT)
        return getBuiltinProgram(static_cast<uint32_t>(progId));

    auto it = _customRegistry.find(progId);
    if (it != _customRegistry.end())
        return loadProgram(it->second.vsName, it->second.fsName, ProgramType::CUSTOM_PROGRAM, progId, it->second.vlk);
    return nullptr;
}

Program* ProgramManager::loadProgram(std::string_view vsName, std::string_view fsName, VertexLayoutKind vlk)
{
    return loadProgram(vsName, fsName, vlk, LoadPolicy::Required);
}

Program* ProgramManager::loadProgram(std::string_view vsName,
                                     std::string_view fsName,
                                     VertexLayoutKind vlk,
                                     LoadPolicy policy)
{
    return loadProgram(vsName, fsName, ProgramType::CUSTOM_PROGRAM, computeProgramId(vsName, fsName), vlk, policy);
}

Program* ProgramManager::loadProgram(std::string_view vsName,
                                     std::string_view fsName,
                                     uint32_t progType,
                                     uint64_t progId,
                                     VertexLayoutKind vlk,
                                     LoadPolicy policy)
{
    assert(!vsName.empty() && !fsName.empty());

    auto it = _cachedPrograms.find(progId);
    if (it != _cachedPrograms.end())
        return it->second;

    auto fileUtils = FileUtils::getInstance();
    auto vertFile  = fileUtils->fullPathForFilename(vsName);
    auto fragFile  = fileUtils->fullPathForFilename(fsName);
    if (vertFile.empty() || fragFile.empty())
    {
        AXLOGE("Load program: {} {}, {} fail, vert or frag file not found", progId, vsName, fsName);
        AXASSERT(policy == LoadPolicy::Optional, "Load program fail, vert or frag file not found");
        return nullptr;
    }

    auto vertSource = fileUtils->getDataFromFile(vertFile);
    auto fragSource = fileUtils->getDataFromFile(fragFile);
    if (vertSource.isNull() || fragSource.isNull())
    {
        AXLOGE("Load program: {} {}, {} fail, empty shader archive", progId, vsName, fsName);
        AXASSERT(policy == LoadPolicy::Optional, "Load program fail, empty shader archive");
        return nullptr;
    }
    auto program = axdrv->createProgram(std::move(vertSource), std::move(fragSource));

    if (program && program->isValid())
    {
        AXLOGD("Load program: {} {}, {} ok", progId, vsName, fsName);

        program->setProgramIds(progType, progId);
        if ((unsigned int)vlk < (unsigned int)VertexLayoutKind::Count)
        {
            auto layout = axvlm->getBuiltinVertexLayout(vlk, program);
            program->setVertexLayout(layout);
        }
        _cachedPrograms.emplace(progId, program);
    }
    else
    {
        AXLOGE("Load program: {} {}, {} fail", progId, vsName, fsName);
        AX_SAFE_RELEASE_NULL(program);
        AXASSERT(policy == LoadPolicy::Optional, "Load program fail");
    }
    return program;
}

uint64_t ProgramManager::registerCustomProgram(std::string_view vsName,
                                               std::string_view fsName,
                                               VertexLayoutKind vlk,
                                               bool force)
{
    return registerProgram(ProgramType::CUSTOM_PROGRAM, vsName, fsName, vlk, force);
}

uint64_t ProgramManager::registerProgram(uint32_t progType,
                                         std::string_view vsName,
                                         std::string_view fsName,
                                         VertexLayoutKind vlk,
                                         bool force)
{
    uint64_t progId = 0;
    if (progType < ProgramType::BUILTIN_COUNT)
    {
        _builtinRegistry[static_cast<int>(progType)] = {vsName, fsName, vlk};
        progId                                       = progType;
    }
    else
    {
        progId  = computeProgramId(vsName, fsName);
        auto it = _customRegistry.find(progId);
        if (it == _customRegistry.end())
            _customRegistry.emplace(progId, BuiltinRegInfo{vsName, fsName, vlk});
        else if (force)
            it->second = BuiltinRegInfo{vsName, fsName, vlk};
        else
            progId = 0;
    }
    return progId;
}

uint64_t ProgramManager::computeProgramId(std::string_view vsName, std::string_view fsName)
{
    XXH64_reset(_programIdGen, 0);
    XXH64_update(_programIdGen, vsName.data(), vsName.length());
    XXH64_update(_programIdGen, fsName.data(), fsName.length());
    return XXH64_digest(_programIdGen);
}

void ProgramManager::unloadProgram(Program* program)
{
    if (!program)
    {
        return;
    }

    auto it = _cachedPrograms.find(program->_programId);
    if (it != _cachedPrograms.end())
    {
        it->second->release();
        _cachedPrograms.erase(it);
    }
}

void ProgramManager::unloadUnusedPrograms()
{
    for (auto iter = _cachedPrograms.cbegin(); iter != _cachedPrograms.cend();)
    {
        auto program = iter->second;
        if (program->getReferenceCount() == 1)
        {
            program->release();
            iter = _cachedPrograms.erase(iter);
        }
        else
        {
            ++iter;
        }
    }
}

void ProgramManager::unloadAllPrograms()
{
    ProgramStateRegistry::getInstance()->clearPrograms();
    for (auto&& program : _cachedPrograms)
    {
        program.second->release();
    }
    _cachedPrograms.clear();
}

}  // namespace ax
