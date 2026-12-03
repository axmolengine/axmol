set(lib_name llhttp)
set(target_name ${lib_name})

project(${lib_name})

add_library(${target_name} STATIC
  include/llhttp.h
  src/api.c
  src/http.c
  src/llhttp.c
)

target_include_directories(${target_name} PUBLIC "include")

# Honor Axmol's ISA level (3 = SSE4.2). Unlike a global ISA selection, llhttp
# dispatches at runtime, so only the target toolchain needs to support it.
# Use the requested Apple architectures, and skip mixed-architecture builds.
set(llhttp_arch "${ARCH_ALIAS}")
if(APPLE AND CMAKE_OSX_ARCHITECTURES)
  set(llhttp_arch "${CMAKE_OSX_ARCHITECTURES}")
endif()

if(NOT WASM AND AX_ISA_LEVEL GREATER_EQUAL 3 AND llhttp_arch MATCHES "^(x64|x86_64)$"
    AND NOT MSVC AND CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
  include(CheckCCompilerFlag)
  include(CheckCSourceCompiles)
  check_c_compiler_flag("-msse4.2" LLHTTP_HAVE_SSE42_FLAG)
  check_c_source_compiles([=[
    int main(void) { return __builtin_cpu_supports("sse4.2") != 0; }
  ]=] LLHTTP_HAVE_CPU_SUPPORTS)

  if(LLHTTP_HAVE_SSE42_FLAG AND LLHTTP_HAVE_CPU_SUPPORTS)
    target_sources(${target_name} PRIVATE src/llhttp_sse42.c src/llhttp_sse42_rename.h)
    set_source_files_properties(src/llhttp_sse42.c PROPERTIES COMPILE_OPTIONS "-msse4.2")
    target_compile_definitions(${target_name} PRIVATE LLHTTP_SSE42_DISPATCH)
  endif()
endif()
