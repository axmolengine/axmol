# Effekseer Extension for Axmol

## Upstream Baseline

- **Upstream version**: EffekseerForCpp **1.80.8**
- **Vendored scope**: Only `src/Effekseer/` and `src/EffekseerRendererCommon/` are vendored into this directory. Upstream `3rdParty/LLGI` and platform renderer backends are not included.

## Directory Layout

- `Effekseer/` — Vendored Effekseer core runtime (from upstream `src/Effekseer/`).
- `EffekseerRendererCommon/` — Vendored common renderer utilities and GPU particle system (from upstream `src/EffekseerRendererCommon/`).
- `EffekseerAxmol/` — Axmol RHI adapter (`GraphicsDevice`, `Renderer`, `ModelShaderCache`, `GpuParticleSystemAX`, `DistortingCallbackAxmol`).
- `Shaders/` — Migrated HLSL 2021 shaders compiled via `axslcc` (`Effekseer_shaders` CMake target).
- `tests/` — Verification notes for `cpp-tests` (`Particles(Effekseer)`).

## Local Patches Against Upstream 1.80.8

Only the following 6 files inside the vendored upstream directories carry Axmol-specific patches; all other upstream files are unmodified:

1. **`Effekseer/CMakeLists.txt`**
   Links the `EffekseerAxmolSIMDOptions` `INTERFACE` target (when defined) so top-level `CMakeLists.txt` can propagate `EFK_SIMD_LEVEL` and platform SIMD flags (e.g., WASM/Linux).
2. **`Effekseer/Effekseer/SIMD/Base.h`**
   Adds `EFK_SIMD_LEVEL` (default `4`) to control SIMD instruction sets (`0` forces `EFK_SIMD_GEN`, `1` = SSE2, `2` = SSE3/SSSE3/SSE4.1, `3` = SSE4.2, `4` = AVX/AVX2) while keeping upstream's Windows ARM / ARM64EC detection ahead of the x64/SSE branch.
3. **`Effekseer/Effekseer/Effekseer.Color.cpp`**
   Replaces raw architecture macros with `EFK_SIMD_SSE2` / `EFK_SIMD_NEON` so `EFK_SIMD_LEVEL=0` cleanly disables SIMD paths.
4. **`Effekseer/Effekseer/Effekseer.Matrix43.cpp`**
   Same `EFK_SIMD_SSE2` / `EFK_SIMD_NEON` macro gating as `Effekseer.Color.cpp`.
5. **`Effekseer/Effekseer/Utils/Effekseer.CustomAllocator.cpp`**
   Replaces `<xmmintrin.h>` + `_mm_malloc`/`_mm_free` on `_WIN32` with `<malloc.h>` + `_aligned_malloc`/`_aligned_free` so Windows ARM64 builds compile without x86 SSE headers.
6. **`EffekseerRendererCommon/EffekseerRendererCommon/EffekseerRenderer.GpuParticles.cpp`**
   Fixes 4 free-list bugs in `GpuParticleSystem::BlockAllocator`:
   - Decrements `block.Size -= size;` when splitting a block in `Allocate()`.
   - Returns immediately (`return;` instead of `break;`) after coalescing or inserting in `Deallocate()`.
   - Updates both `block.Offset = newBlock.Offset;` and `block.Size += newBlock.Size;` when coalescing with the following block.
   - Appends `BufferBlocks.push_back(newBlock);` when the released block belongs at the end of the free list.

## Shader & GPU Particle Conventions

All shaders in `Shaders/` follow Axmol's single-UBO-per-stage convention (`docs/hlsl-spec.md`):

- `gpu_particles_{clear,spawn,update}_cs.hlsl`: single `cbuffer cs_ub` (496 B — `ComputeConstants` @ 0, `ParameterData` @ 16, `EmitterData` @ 384; `b0`).
- `gpu_particles_render_vs.hlsl`: single `cbuffer vs_ub` (784 B — `RenderConstants` @ 0, `ParameterData` @ 304, `EmitterData` @ 672; `b0`).
- `gpu_particles_render_ps.hlsl`: single `cbuffer fs_ub` (672 B — `RenderConstants` @ 0, `ParameterData` @ 304; `b1`). Retains `#if 0` `ReservedParticles`/`ReservedTrails` declarations so `ColorTex`/`NormalTex` stay bound at `t2`/`t3`.

`EffekseerAxmol/EffekseerRendererAxmol.cpp` packs Effekseer's separate uniform buffers into `ComputeUniformBlock`, `RenderVSUniformBlock`, and `RenderPSUniformBlock` (verified with compile-time `static_assert`s on `sizeof` and `offsetof`) before calling `setUniformBlock`.

## Upgrading Effekseer

1. Sync `src/Effekseer/` and `src/EffekseerRendererCommon/` from the target `EffekseerForCpp` release.
2. Re-apply (or drop, if upstreamed) the 6 local patches listed above.
3. Check `Effekseer/Effekseer/Backend/` for interface changes and verify all `GpuParticles` ABI `static_assert`s in `EffekseerAxmol/EffekseerRendererAxmol.cpp`.
4. Diff upstream `EffekseerRendererDX11/Shader/` and `EffekseerRendererDX12/Shader/` against the previous baseline and port any functional shader changes to `Shaders/` (for example, `tangentHandedness` in `sprite_unlit_vs.hlsl`).
5. Rebuild `Effekseer_shaders`, `Effekseer`, and `EffekseerAxmol`, and verify in `cpp-tests -> Particles(Effekseer)` (see `tests/README.md`).
