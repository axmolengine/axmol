#/****************************************************************************
# Copyright (c) 2019-present Simdsoft Limited.
#
# https://axmol.dev/
#
# SPDX-License-Identifier: MIT
# ****************************************************************************/

# ax_shader_profile_overrides(shaders_dir)
#
# Declare the test shaders that need more than axslcc's default target profile.
#
# Source file properties are scoped to the CMake directory (project) that sets
# them, so every project compiling these sources has to request the same axslcc
# targets. lua-tests reuses the cpp-tests shader directory, so the requirements
# live here once instead of being copied into each test project.
function(ax_shader_profile_overrides shaders_dir)
  # Compute dispatch shaders read storage buffers and need compute-capable
  # GLSL/ESSL profiles: the default 'gl'/'gles' targets are GLSL 330/ESSL 300,
  # which cannot express a compute stage.
  set_source_files_properties(
    "${shaders_dir}/compute_dispatch_cs.hlsl"
    "${shaders_dir}/compute_dispatch_vs.hlsl"
    "${shaders_dir}/compute_dispatch_ps.hlsl"
    PROPERTIES
      AXSLCC_TARGETS "gl-430;gles-310;d3d11;d3d12;vk;mtl"
  )
endfunction()
