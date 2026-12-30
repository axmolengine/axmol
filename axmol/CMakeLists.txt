# /****************************************************************************
# Copyright (c) 2013 cocos2d-x.org
# Copyright (c) 2014 martell malone
# Copyright (c) 2015-2017 Chukong Technologies Inc.
# Copyright (c) 2019-present Simdsoft Limited.
#
# https://axmol.dev/
#
# SPDX-License-Identifier: MIT
# ****************************************************************************/

# this CMakeLists is to generate Axmol Library
# build ax
# build axlua if AX_ENABLE_EXT_LUA=ON

# include_guard (GLOBAL)

# The version number
set(_AX_VERSION 3.0)

if(NOT DEFINED _AX_CORE_LIB)
  set(_AX_CORE_LIB axmol CACHE INTERNAL "The axmol lib name")
endif()

cmake_policy(SET CMP0127 NEW)

project(ax_libs)

if(WIN32)
  # explicit set source charset to utf-8 for windows targets
  add_compile_options("$<$<C_COMPILER_ID:MSVC>:/utf-8>")
  add_compile_options("$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")
endif()

include(CMakeDependentOption)

# check linux system libraries
if(LINUX)
  find_package(X11 REQUIRED)

  # including GTK3.0 and WebKit2Gtk4.x
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(GTK3 REQUIRED gtk+-3.0)

  set(_webkit2gtk_vers "4.1;4.0")

  foreach(_ver ${_webkit2gtk_vers})
    pkg_check_modules(WEBKIT2GTK webkit2gtk-${_ver})

    if(WEBKIT2GTK_LIBRARY_DIRS)
      break()
    endif()
  endforeach()
endif()

set(AX_RENDER_API "auto" CACHE STRING "Specify axmol graphics render API (semicolon separated list)")

if(APPLE)
  # macOS / iOS
  set(_ax_valid_apis mtl gl)   # Metal + optional GL (desktop macOS)
elseif(WINRT)
  # Windows UWP / WinRT
  set(_ax_valid_apis d3d11 d3d12)
elseif(WIN32)
  # Windows
  set(_ax_valid_apis d3d11 d3d12 vk gl)
elseif(ANDROID)
  # Android
  set(_ax_valid_apis vk gl)
elseif(LINUX)
  # Linux
  set(_ax_valid_apis vk gl)
elseif(WASM)
  # WebAssembly
  set(_ax_valid_apis gl)
else()
  # Fallback
  set(_ax_valid_apis gl)
endif()

# Parse AX_RENDER_API into list
if(AX_RENDER_API STREQUAL "auto")
  if(APPLE)
    set(AX_RENDER_API "mtl" CACHE STRING "" FORCE)
  elseif(ANDROID OR LINUX)
    set(AX_RENDER_API "vk;gl" CACHE STRING "" FORCE)
  elseif(WINRT)
    set(AX_RENDER_API "d3d11;d3d12" CACHE STRING "" FORCE)
  elseif(WIN32)
    set(AX_RENDER_API "d3d11;d3d12;vk;gl" CACHE STRING "" FORCE)
  else() # WebAssembly and other platforms default to OpenGL
    set(AX_RENDER_API "gl" CACHE STRING "" FORCE)
  endif()
endif()

string(REPLACE ";" " " AX_RENDER_API_LIST "${AX_RENDER_API}")
separate_arguments(AX_RENDER_API_LIST)

# Remove duplicates
list(REMOVE_DUPLICATES AX_RENDER_API_LIST)

# Validate and set macros
foreach(api IN LISTS _ax_valid_apis)
  string(TOUPPER ${api} api)
  set(AX_ENABLE_${api} 0 CACHE BOOL "" FORCE) # default all to 0
endforeach()

foreach(api IN LISTS AX_RENDER_API_LIST)
  if(NOT api IN_LIST _ax_valid_apis)
    message(FATAL_ERROR "Invalid RHI backend: ${api}. Valid values: ${_ax_valid_apis}")
  endif()
  string(TOUPPER ${api} api)
  set(AX_ENABLE_${api} 1 CACHE BOOL "" FORCE)
endforeach()

# Platform forced disables
if(APPLE)
  set(AX_ENABLE_D3D11 0 CACHE BOOL "" FORCE)
  set(AX_ENABLE_D3D12 0 CACHE BOOL "" FORCE)
  set(AX_ENABLE_VK 0 CACHE BOOL "" FORCE)
elseif(WINRT)
  set(AX_ENABLE_MTL 0 CACHE BOOL "" FORCE)
  set(AX_ENABLE_VK 0 CACHE BOOL "" FORCE)
  set(AX_ENABLE_GL 0 CACHE BOOL "" FORCE)
elseif(WIN32)
  set(AX_ENABLE_MTL 0 CACHE BOOL "" FORCE)
elseif(ANDROID OR LINUX)
  set(AX_ENABLE_D3D11 0 CACHE BOOL "" FORCE)
  set(AX_ENABLE_D3D12 0 CACHE BOOL "" FORCE)
  set(AX_ENABLE_MTL 0 CACHE BOOL "" FORCE)
endif()

if(AX_ENABLE_GL)
  if(WIN32 OR MACOSX OR LINUX)
    # Desktop OpenGL, no GLES profile needed
    unset(AX_GLES_PROFILE CACHE)
  else()
    set(_GLES_MIN_PROFILE 300)
    set(AX_GLES_PROFILE ${_GLES_MIN_PROFILE} CACHE STRING "")
    # These platforms require GLES profile >= 300
    if(NOT AX_GLES_PROFILE OR AX_GLES_PROFILE LESS _GLES_MIN_PROFILE)
      set(AX_GLES_PROFILE ${_GLES_MIN_PROFILE} CACHE STRING "" FORCE)
      message(AUTHOR_WARNING "AX_GLES_PROFILE was too low; forced to ${_GLES_MIN_PROFILE}")
    endif()
  endif()
else()
  unset(AX_GLES_PROFILE CACHE)
endif()

# Render notice
set(_RENDER_NOTICE "AX_RENDER_API=${AX_RENDER_API_LIST}")
if(AX_GLES_PROFILE)
  string(APPEND _RENDER_NOTICE ", AX_GLES_PROFILE=${AX_GLES_PROFILE}")
endif()
message(STATUS "${_RENDER_NOTICE}")

option(AX_FEAT_HINT "The default features hint" ON)

if(LINUX)
  include(CheckIncludeFile)
  check_include_file(vlc/vlc.h _AX_HAVE_VLC)
  cmake_dependent_option(AX_ENABLE_VLC_MEDIA "Enabling vlc media" ON "_AX_HAVE_VLC" OFF)
endif()

cmake_dependent_option(AX_ENABLE_MSEDGE_WEBVIEW2 "Use Microsoft Edge webview2" ${AX_FEAT_HINT} "(WIN32 AND NOT WINRT)" OFF)

cmake_dependent_option(AX_ENABLE_MFMEDIA "Enabling microsoft media foundation" ${AX_FEAT_HINT} "WIN32" OFF)
cmake_dependent_option(AX_ENABLE_VLC_MEDIA "Enabling vlc media" OFF "(WIN32 AND NOT WINRT) OR LINUX" OFF)

cmake_dependent_option(AX_ENABLE_WAYLAND "Enabling linux wayland" OFF "LINUX" OFF)
cmake_dependent_option(AX_ENABLE_XBOX_USB_RUMBLE "Enable direct HID rumble for wired Xbox controllers on macOS" OFF "MACOSX" OFF)

option(AX_ENABLE_PHYSICS_2D "Build Physics2D support" ${AX_FEAT_HINT})
cmake_dependent_option(AX_ENABLE_VIDEO "Build video support" ${AX_FEAT_HINT} "AX_ENABLE_MFMEDIA OR AX_ENABLE_VLC_MEDIA OR APPLE OR ANDROID OR WASM" OFF)
option(AX_ENABLE_AUDIO "Build audio support" ${AX_FEAT_HINT})
cmake_dependent_option(AX_ENABLE_OPUS "Build with opus support" ${AX_FEAT_HINT} "AX_ENABLE_AUDIO" OFF)

option(AX_ENABLE_3D "Build 3D support" ${AX_FEAT_HINT})
cmake_dependent_option(AX_ENABLE_PHYSICS_3D "Build Physics3D support" ${AX_FEAT_HINT} "AX_ENABLE_3D" OFF)
cmake_dependent_option(AX_ENABLE_NAVMESH "Build NavMesh support" ${AX_FEAT_HINT} "AX_ENABLE_3D" OFF)

option(AX_ENABLE_VR "Build VR support" OFF)

option(AX_UPDATE_BUILD_VERSION "Update build version" ON)
option(AX_DISABLE_GLES2 "Whether disable GLES2 support" OFF)
option(AX_CORE_PROFILE "Whether strip deprecated features" ON)

set(AX_PROFILER_BACKEND "NONE" CACHE STRING "Profiling backend")
set_property(CACHE AX_PROFILER_BACKEND PROPERTY STRINGS NONE TRACY)

# default value for axmol extensions modules to Build
# total supported extensions count: 13
# extensions dependicies: COCOSTUDIO may depend on spine & dragonBones if they are present in buildset
option(AX_EXT_HINT "The default extensions hint" ON)

option(AX_ENABLE_EXT_LUA "Build lua libraries" ${AX_EXT_HINT})
option(AX_ENABLE_EXT_GUI "Build extension GUI" ${AX_EXT_HINT})
option(AX_ENABLE_EXT_ASSETMANAGER "Build extension asset-manager" ${AX_EXT_HINT})
option(AX_ENABLE_EXT_SPINE "Build extension spine" ${AX_EXT_HINT})
option(AX_ENABLE_EXT_DRAGONBONES "Build extension DragonBones" ${AX_EXT_HINT})
option(AX_ENABLE_EXT_SCENEIO "Build extension sceneio (aka cocostudio)" ${AX_EXT_HINT})
option(AX_ENABLE_EXT_FAIRYGUI "Build extension FairyGUI" ${AX_EXT_HINT})
option(AX_ENABLE_EXT_IMGUI "Build extension ImGui" ${AX_EXT_HINT})
option(AX_ENABLE_EXT_EFFEKSEER "Build extension Effekseer" ${AX_EXT_HINT})
option(AX_ENABLE_EXT_SCENEEXT "Whether enable extension: sceneext" ${AX_EXT_HINT})
option(AX_ENABLE_EXT_LIVE2D "Build extension Live2D" OFF)

cmake_dependent_option(AX_ENABLE_OPENXR "Build OpenXR support" OFF "AX_ENABLE_VR;NOT IOS;NOT WASM" OFF)
cmake_dependent_option(AX_ENABLE_EXT_PARTICLE3D "Build extension Particle3D" ${AX_EXT_HINT} "AX_ENABLE_3D" OFF)
cmake_dependent_option(AX_ENABLE_EXT_PHYSICS_NODE "Build extension physics-nodes" ${AX_EXT_HINT} "AX_ENABLE_PHYSICS_2D" OFF)
cmake_dependent_option(AX_ENABLE_EXT_INSPECTOR "Build extension Inspector" ${AX_EXT_HINT} "AX_ENABLE_EXT_IMGUI" OFF)
cmake_dependent_option(AX_ENABLE_EXT_SDFGEN "Build extension SDFGen" ${AX_EXT_HINT} "AX_ENABLE_EXT_IMGUI" OFF)

option(AX_ENABLE_EXT_JSONDEFAULT "Build extension JSONDefault" ${AX_EXT_HINT})
option(AX_ENABLE_EXT_SVG "Build extension SVG" OFF)
set(_AX_THIRDPARTY_NAME "3rdparty" CACHE INTERNAL "")

if(WIN32)
  option(WIN32_PATH_USE_ACP "" OFF)

  if(NOT WIN32_PATH_USE_ACP)
    add_definitions(-DNTCVT_CP_DEFAULT=CP_UTF8)
  else()
    add_definitions(-DNTCVT_CP_DEFAULT=CP_ACP)
  endif()
endif()

if(WASM)
  set(AX_WASM_TIMING_USE_TIMEOUT OFF CACHE BOOL "")
endif()

# axmolver.h
find_program(GIT_EXECUTABLE NAMES git)

if(AX_UPDATE_BUILD_VERSION AND GIT_EXECUTABLE AND EXISTS "${_AX_ROOT}/.git")
  # Get the current working branch and its latest abbreviated commit hash
  execute_process(COMMAND ${GIT_EXECUTABLE} -C "${_AX_ROOT}" rev-list --count HEAD
    TIMEOUT 5
    OUTPUT_VARIABLE AX_BUILD_NUM
    OUTPUT_STRIP_TRAILING_WHITESPACE)
  execute_process(COMMAND ${GIT_EXECUTABLE} -C "${_AX_ROOT}" branch --show-current
    TIMEOUT 5
    OUTPUT_VARIABLE AX_GIT_BRANCH
    OUTPUT_STRIP_TRAILING_WHITESPACE)
  execute_process(COMMAND ${GIT_EXECUTABLE} -C "${_AX_ROOT}" rev-parse --short=7 HEAD
    TIMEOUT 5
    OUTPUT_VARIABLE AX_GIT_COMMIT_HASH
    OUTPUT_STRIP_TRAILING_WHITESPACE)
  set(AX_GIT_PRESENT 1)
else()
  set(AX_GIT_BRANCH "UNKNOWN")
  set(AX_GIT_COMMIT_HASH "unknown")
  set(AX_GIT_PRESENT 0)
endif()

configure_file(
  "${CMAKE_CURRENT_LIST_DIR}/axmolver.h.in"
  "${CMAKE_CURRENT_LIST_DIR}/axmolver.h" @ONLY)

# early experimental features
# include(CMakeDependentOption)
# cmake_dependent_option(AX_ENABLE_EARLY_FEATURES
# "Build the tests when we are the root project" ON
# "NOT (AX_GIT_BRANCH STREQUAL \"dev\")" OFF)

include(scene/CMakeLists.txt)
include(2d/CMakeLists.txt)

if(AX_ENABLE_3D)
  include(3d/CMakeLists.txt)
endif()

include(platform/CMakeLists.txt)
if(AX_ENABLE_PHYSICS_2D OR AX_ENABLE_PHYSICS_3D)
    include(physics/CMakeLists.txt)
endif()
include(math/CMakeLists.txt)

if(AX_ENABLE_NAVMESH)
  include(navmesh/CMakeLists.txt)
endif()

include(rhi/CMakeLists.txt)
include(renderer/CMakeLists.txt)
include(tlx/CMakeLists.txt)
include(base/CMakeLists.txt)
include(ui/CMakeLists.txt)
include(network/CMakeLists.txt)

if(AX_ENABLE_AUDIO)
  include(audio/CMakeLists.txt)
endif()

if(AX_ENABLE_VIDEO)
  file(GLOB_RECURSE _AX_MEDIA_HEADER media/*.h)
  file(GLOB_RECURSE _AX_MEDIA_SRC media/*.cpp)

  if(APPLE)
    list(APPEND _AX_MEDIA_SRC media/AvfMediaEngine.mm)
    set_source_files_properties(media/MediaEngine.cpp PROPERTIES LANGUAGE OBJCXX)
  endif()
endif()

if(AX_ENABLE_VR)
    include(vr/CMakeLists.txt)
    if (APPLE)
      set_source_files_properties(vr/VRGenericHeadTracker.cpp PROPERTIES LANGUAGE OBJCXX)
    endif()
endif()

set(_AX_HEADER axmol.h
  ${_AX_SCENE_HEADER}
  ${_AX_2D_HEADER}
  ${_AX_PLATFORM_HEADER}
  ${_AX_MATH_HEADER}
  ${_AX_RHI_HEADER}
  ${_AX_RENDERER_HEADER}
  ${_AX_BASE_HEADER}
  ${_AX_UI_HEADER}
  ${_AX_NETWORK_HEADER}
  ${_AX_TLX_FILES}
)

set(_AX_SRC axmol.cpp
  ${_AX_SCENE_SRC}
  ${_AX_2D_SRC}
  ${_AX_PLATFORM_SRC}
  ${_AX_MATH_SRC}
  ${_AX_RHI_SRC}
  ${_AX_RENDERER_SRC}
  ${_AX_BASE_SRC}
  ${_AX_UI_SRC}
  ${_AX_NETWORK_SRC}
)

if(AX_ENABLE_3D)
  list(APPEND _AX_HEADER ${_AX_3D_HEADER})
  list(APPEND _AX_SRC ${_AX_3D_SRC})
endif()

if(AX_ENABLE_PHYSICS_2D OR AX_ENABLE_PHYSICS_3D)
  list(APPEND _AX_HEADER ${_AX_PHYSICS_HEADER})
  list(APPEND _AX_SRC ${_AX_PHYSICS_SRC})
endif()

if(AX_ENABLE_NAVMESH)
  list(APPEND _AX_HEADER ${_AX_NAVMESH_HEADER})
  list(APPEND _AX_SRC ${_AX_NAVMESH_SRC})
endif()

if(AX_ENABLE_VIDEO)
  list(APPEND _AX_HEADER ${_AX_MEDIA_HEADER})
  list(APPEND _AX_SRC ${_AX_MEDIA_SRC})
endif()

if(AX_ENABLE_AUDIO)
  list(APPEND _AX_HEADER ${_AX_AUDIO_HEADER})
  list(APPEND _AX_SRC ${_AX_AUDIO_SRC})
endif()

if(AX_ENABLE_VR)
  list(APPEND _AX_HEADER ${_AX_VR_HEADER})
  list(APPEND _AX_SRC ${_AX_VR_SRC})
endif()

list(APPEND _AX_SRC ${_AX_HEADER})

add_library(${_AX_CORE_LIB} ${_AX_SRC})

if(APPLE)
  # Controller haptics are optional on older Apple deployment targets.
  target_link_options(${_AX_CORE_LIB} PUBLIC "LINKER:-weak_framework,CoreHaptics")
  set_xcode_property(${_AX_CORE_LIB} CLANG_ENABLE_OBJC_WEAK "YES")
  # Keep the Xcode project setting visible while also covering non-Xcode
  # Apple generators.
  set_xcode_property(${_AX_CORE_LIB} CLANG_ENABLE_OBJC_ARC "YES")
  target_compile_options(${_AX_CORE_LIB} PRIVATE
    "$<$<COMPILE_LANGUAGE:OBJC>:-fobjc-arc>"
    "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
endif()

if(WASM)
  if(${EMSCRIPTEN_VERSION} VERSION_GREATER_EQUAL "3.1.51")
    target_link_options(${_AX_CORE_LIB} PUBLIC -sGL_ENABLE_GET_PROC_ADDRESS)
  endif()

  target_link_options(${_AX_CORE_LIB} PUBLIC -lwebsocket.js)

  if(AX_WASM_TIMING_USE_TIMEOUT)
    target_compile_definitions(${_AX_CORE_LIB} PUBLIC AX_WASM_TIMING_USE_TIMEOUT=1)
  endif()
elseif(AX_ENABLE_MFMEDIA AND NOT WINRT)
  if(BUILD_SHARED_LIBS)
    ax_add_delay_load_options(${_AX_CORE_LIB})
  endif()
endif()

if(IOS)
  # Add Obj-C source files for iOS platform to avoid hack categories not working without -ObjC flag
  target_link_options(${_AX_CORE_LIB} INTERFACE -ObjC)
endif()

ax_find_shaders(${_AX_ROOT}/axmol/renderer/shaders _builtin_shaders)
set(_AX_BUILTIN_SHADERS ${_builtin_shaders} CACHE STATIC "" FORCE)

# configure engine builtin light num
if(NOT DEFINED AX_MAX_DIRECTIONAL_LIGHT)
  set(AX_MAX_DIRECTIONAL_LIGHT 1)
endif()

if(NOT DEFINED AX_MAX_POINT_LIGHT)
  set(AX_MAX_POINT_LIGHT 1)
endif()

if(NOT DEFINED AX_MAX_SPOT_LIGHT)
  set(AX_MAX_SPOT_LIGHT 1)
endif()

configure_file(
  "${CMAKE_CURRENT_LIST_DIR}/renderer/RenderConsts.h.in"
  "${CMAKE_CURRENT_LIST_DIR}/renderer/RenderConsts.h" @ONLY)

# SKINPOSITION_NORMAL_TEXTURE_3D:       skinPositionNormalTexture_vs.hlsl,     colorNormalTexture_fs.hlsl, LightDefs
# POSITION_NORMAL_TEXTURE_3D:           skinPositionNormalTexture_vs.hlsl,     colorNormalTexture_fs.hlsl, LightDefs
# POSITION_NORMAL_3D:                   positionNormalTexture_vs.hlsl,         colorNormal_fs.hlsl,        LightDefs
# POSITION_BUMPEDNORMAL_TEXTURE_3D:     positionNormalTexture_vs.hlsl,         colorNormalTexture_fs.hlsl, lightNormMapDef
# SKINPOSITION_BUMPEDNORMAL_TEXTURE_3D: skinPositionNormalTexture_vs.hlsl,     colorNormalTexture_fs.hlsl, lightNormMapDef
set_source_files_properties(
  ${_AX_ROOT}/axmol/renderer/shaders/colorNormal_fs.hlsl
  ${_AX_ROOT}/axmol/renderer/shaders/colorNormalTexture_fs.hlsl
  ${_AX_ROOT}/axmol/renderer/shaders/positionNormalTexture_vs.hlsl
  ${_AX_ROOT}/axmol/renderer/shaders/skinPositionNormalTexture_vs.hlsl
  PROPERTIES AXSLCC_DEFINES
  "MAX_DIRECTIONAL_LIGHT_NUM=${AX_MAX_DIRECTIONAL_LIGHT},MAX_POINT_LIGHT_NUM=${AX_MAX_POINT_LIGHT},MAX_SPOT_LIGHT_NUM=${AX_MAX_SPOT_LIGHT}"
)
set_source_files_properties(
  ${_AX_ROOT}/axmol/renderer/shaders/colorNormalTexture_fs.hlsl
  ${_AX_ROOT}/axmol/renderer/shaders/positionNormalTexture_vs.hlsl
  ${_AX_ROOT}/axmol/renderer/shaders/skinPositionNormalTexture_vs.hlsl
  PROPERTIES AXSLCC_VARIANT_DEFINES "USE_NORMAL_MAPPING=1"
)
set_source_files_properties(
  ${_AX_ROOT}/axmol/renderer/shaders/label_normal_fs.hlsl
  ${_AX_ROOT}/axmol/renderer/shaders/label_outline_fs.hlsl
  ${_AX_ROOT}/axmol/renderer/shaders/positionTextureColor_fs.hlsl
  ${_AX_ROOT}/axmol/renderer/shaders/dualSampler_fs.hlsl
  PROPERTIES AXSLCC_VARIANT_DEFINES "USE_POINT_SAMPLER=1"
)
ax_add_shader_target_for(${_AX_CORE_LIB} FILES ${_builtin_shaders} BUILTIN)

ax_config_pred(${_AX_CORE_LIB} AX_ENABLE_MFMEDIA)
ax_config_pred(${_AX_CORE_LIB} AX_ENABLE_MSEDGE_WEBVIEW2)
ax_config_pred(${_AX_CORE_LIB} AX_ENABLE_PHYSICS_2D)
ax_config_pred(${_AX_CORE_LIB} AX_ENABLE_3D)
ax_config_pred(${_AX_CORE_LIB} AX_ENABLE_PHYSICS_3D)
ax_config_pred(${_AX_CORE_LIB} AX_ENABLE_NAVMESH)
ax_config_pred(${_AX_CORE_LIB} AX_ENABLE_VIDEO)
ax_config_pred(${_AX_CORE_LIB} AX_ENABLE_AUDIO)
ax_config_pred(${_AX_CORE_LIB} AX_ENABLE_VR)
ax_config_pred(${_AX_CORE_LIB} AX_ENABLE_OPENXR)
ax_config_pred(${_AX_CORE_LIB} AX_CORE_PROFILE)
ax_config_pred(${_AX_CORE_LIB} AX_ENABLE_WAYLAND)
ax_config_pred(${_AX_CORE_LIB} AX_ENABLE_XBOX_USB_RUMBLE)

ax_config_pred1(${_AX_CORE_LIB} AX_ENABLE_D3D11)
ax_config_pred1(${_AX_CORE_LIB} AX_ENABLE_D3D12)
ax_config_pred1(${_AX_CORE_LIB} AX_ENABLE_GL)
ax_config_pred1(${_AX_CORE_LIB} AX_ENABLE_VK)
ax_config_pred1(${_AX_CORE_LIB} AX_ENABLE_MTL)

if(LINUX AND WEBKIT2GTK_FOUND)
  target_compile_definitions(${_AX_CORE_LIB} PUBLIC AX_HAVE_WEBKIT2GTK=1)
endif()

# add base macro define and compile options
use_ax_compile_define(${_AX_CORE_LIB})
use_ax_compile_options(${_AX_CORE_LIB})

# use all platform related system libs
use_ax_depend(${_AX_CORE_LIB})

target_include_directories(${_AX_CORE_LIB}
  PUBLIC ${_AX_ROOT}
  PUBLIC ${_AX_ROOT}/3rdparty
)

set_target_properties(${_AX_CORE_LIB}
  PROPERTIES
  ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
  VERSION "${_AX_VERSION}"
  FOLDER "Engine"
)

if(XCODE OR VS)
  ax_mark_code_files("${_AX_CORE_LIB}")
endif()

message(STATUS "CMake precompile headers for ${_AX_CORE_LIB}")
target_precompile_headers(${_AX_CORE_LIB} PRIVATE
  "$<$<COMPILE_LANGUAGE:CXX>:axmol/axmol.h>"
)

if(WINDOWS)
  # cppwinrt or webview2 require nuget
  if(WINDOWS_STORE OR AX_ENABLE_MSEDGE_WEBVIEW2)
    find_program(NUGET_EXE NAMES nuget
      PATHS "${_AX_ROOT}/tools/external/nuget")

    if(NOT NUGET_EXE)
      message("NUGET.EXE not found.")
      message(FATAL_ERROR "Please run setup.ps1 again to download NUGET.EXE, and run CMake again.")
    endif()
  endif()

  if(WINDOWS_STORE)
    configure_file(${_AX_ROOT}/cmake/CppWinRT.props.in ${CMAKE_BINARY_DIR}/CppWinRT.props @ONLY)

    # intsall cppwinrt package for xaml apps
    execute_process(COMMAND "${NUGET_EXE}"
      install "Microsoft.Windows.CppWinRT" -Version ${AX_CPPWINRT_VERSION} -ExcludeVersion -OutputDirectory "${_NUGET_PACKAGE_DIR}")
    set_target_properties(${_AX_CORE_LIB} PROPERTIES
      VS_PROJECT_IMPORT ${_NUGET_PACKAGE_DIR}/Microsoft.Windows.CppWinRT/build/native/Microsoft.Windows.CppWinRT.props
    )
    target_link_libraries(${_AX_CORE_LIB} ${_NUGET_PACKAGE_DIR}/Microsoft.Windows.CppWinRT/build/native/Microsoft.Windows.CppWinRT.targets)
  endif()

  if(AX_ENABLE_MSEDGE_WEBVIEW2)
    execute_process(COMMAND "${NUGET_EXE}"
      install "Microsoft.Web.WebView2" -Version ${AX_MSEDGE_WEBVIEW2_VERSION} -ExcludeVersion -OutputDirectory "${_NUGET_PACKAGE_DIR}")

    if(CMAKE_GENERATOR MATCHES "Ninja")
      target_link_libraries(${_AX_CORE_LIB} ${_NUGET_PACKAGE_DIR}/Microsoft.Web.WebView2/build/native/${ARCH_ALIAS}/WebView2Loader.dll.lib)
      target_include_directories(${_AX_CORE_LIB} PUBLIC ${_NUGET_PACKAGE_DIR}/Microsoft.Web.WebView2/build/native/include)
    else()
      target_link_libraries(${_AX_CORE_LIB} ${_NUGET_PACKAGE_DIR}/Microsoft.Web.WebView2/build/native/Microsoft.Web.WebView2.targets)
    endif()
  endif()
endif()

include(AXConfigSIMD)

set(_simdc_defines)
set(_simdc_options)

if(NOT WASM) # native platforms auto detect from cmake or preprocessor check
  if(AX_ISA_SIMD MATCHES "sse")
    list(APPEND _simdc_defines AX_SSE_INTRINSICS=1)

    if(AX_ISA_SIMD MATCHES "sse4")
      list(APPEND _simdc_defines __SSE4_1__=1)

      if(LINUX)
        list(APPEND _simdc_options -msse4.1)
      endif()
    endif()
  elseif(AX_ISA_SIMD MATCHES "neon")
    list(APPEND _simdc_defines AX_NEON_INTRINSICS=1)
  endif()
else() # wasm requires user specify SIMD intrinsics manually
  if(AX_WASM_ISA_SIMD MATCHES "sse")
    message(AUTHOR_WARNING "Using SSE intrinsics for WASM ...")
    list(APPEND _simdc_defines AX_SSE_INTRINSICS=1 __SSE__=1 __SSE2__=1 __SSE3__=1 __SSSE3__=1)
    set(AX_HAVE_SSE2_INTRINSICS TRUE CACHE BOOL "" FORCE)

    if(AX_ISA_LEVEL GREATER_EQUAL 2)
      set(AX_HAVE_SSE41_INTRINSICS TRUE CACHE BOOL "" FORCE)
      list(APPEND _simdc_defines __SSE4_1__=1)
    endif()

    list(APPEND _simdc_options -msimd128)
  elseif(AX_WASM_ISA_SIMD MATCHES "neon")
    message(AUTHOR_WARNING "Using NEON intrinsics for WASM ...")
    list(APPEND _simdc_defines AX_NEON_INTRINSICS=1)
    list(APPEND _simdc_options -mfpu=neon -msimd128)
  endif()
endif()

if(_simdc_defines)
  target_compile_definitions(${_AX_CORE_LIB} PUBLIC ${_simdc_defines})

  if(_simdc_options)
    target_compile_options(${_AX_CORE_LIB} PUBLIC ${_simdc_options})
  endif()
endif()

# profiling configuration
ax_apply_profiler_backend(${_AX_CORE_LIB} PUBLIC)
message(STATUS "AX_PROFILER_BACKEND=${AX_PROFILER_BACKEND}")

# 3rd libs
if(AX_ENABLE_PHYSICS_3D)
  # Jolt enables floating point exceptions on its worker threads by default. Optimized MSVC builds raise them for valid
  # input too (0 / 0 in unused SIMD lanes), which ends the program, e.g. when a ConeTwistJoint3D reaches its swing limit.
  set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF CACHE BOOL "Enable floating point exceptions" FORCE)
endif()

add_subdirectory(${_AX_ROOT}/3rdparty ${ENGINE_BINARY_PATH}/3rdparty)
target_link_libraries(${_AX_CORE_LIB} 3rdparty)

# engine extensions
add_subdirectory(${_AX_ROOT}/extensions ${ENGINE_BINARY_PATH}/extensions)

if(MSVC)
  target_sources(${_AX_CORE_LIB} PRIVATE ./axmol.natvis)
  target_sources(${_AX_CORE_LIB} PRIVATE ../3rdparty/robin-map/tsl-robin-map.natvis)
  target_compile_options(${_AX_CORE_LIB} PUBLIC "/Zm2000")
endif()

if(ANDROID)
  add_subdirectory(${_AX_ROOT}/axmol/platform/android ${ENGINE_BINARY_PATH}/axmol/cpp-android)

  if(BUILD_SHARED_LIBS)
    # whole archive for jni
    target_link_libraries(${_AX_CORE_LIB} -Wl,--whole-archive cpp_android_spec -Wl,--no-whole-archive)

    if(_AX_LUA_PROJ)
      add_subdirectory(${_AX_ROOT}/extensions/scripting/lua-bindings/proj.android ${ENGINE_BINARY_PATH}/extensions/lua-android)
      target_link_libraries(${_AX_CORE_LIB} -Wl,--whole-archive lua_android_spec -Wl,--no-whole-archive)
    endif()

    if(_AX_LUA_PROJ OR AX_ENABLE_EXT_LUA)
      target_link_libraries(${_AX_CORE_LIB} ${AX_LUA_ENGINE})
    endif()
  endif()
elseif(LINUX)
  target_include_directories(${_AX_CORE_LIB} PUBLIC "${X11_X11_INCLUDE_PATH}")

  # remove system freetype2 due to we already embed freetype
  set(_gtk_includes "")
  set(_filtered_freetype FALSE)
  foreach(dir IN LISTS GTK3_INCLUDE_DIRS)
    if(NOT dir MATCHES "freetype2")
      list(APPEND _gtk_includes "${dir}")
    else()
      set(_filtered_freetype TRUE)
    endif()
  endforeach()

  if(_filtered_freetype)
    message(STATUS "GTK3: filtered out system freetype include directory")
  endif()

  target_include_directories(${_AX_CORE_LIB} PUBLIC ${_gtk_includes})
  target_link_directories(${_AX_CORE_LIB} PRIVATE ${GTK3_LIBRARY_DIRS})

  if(WEBKIT2GTK_FOUND)
    target_include_directories(${_AX_CORE_LIB} PUBLIC ${WEBKIT2GTK_INCLUDE_DIRS})
    target_link_libraries(${_AX_CORE_LIB} ${WEBKIT2GTK_LIBRARIES})
  endif()
endif()

# ====================================================================
# Create 'axmol-sdk' target to cascade build the core and all extensions
# ====================================================================
if(BUILD_ENGINE_BEGAN)
    add_custom_target(axmol-sdk)

    set(_sdk_exts ${_AX_EXTENSION_LIBS})
    if(AX_ENABLE_EXT_LUA)
      list(APPEND _sdk_exts axlua)
    endif()
    add_dependencies(axmol-sdk axmol ${_sdk_exts})
   
    # Automatically gather only the necessary libraries (Core + 3rdparty + Extensions)
    ax_collect_sdk_targets(${CMAKE_SOURCE_DIR} _axmol_libs)

    # Export the clean library target map
    export(TARGETS ${_axmol_libs} FILE "${CMAKE_BINARY_DIR}/AxmolTargets.cmake")

    message(STATUS "🔧 Created target 'axmol-sdk' (included extensions: ${_sdk_exts}) and exported clean SDK library map (Tests excluded).")
endif()
