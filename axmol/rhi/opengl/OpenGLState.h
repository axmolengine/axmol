#pragma once

#include <optional>

#include "axmol/rhi/RHITypes.h"
#include "axmol/platform/GL.h"
#include "axmol/platform/PlatformDefine.h"

#define AX_ENABLE_STATE_GUARD 1

#ifndef GL_SHADER_STORAGE_BUFFER
#    define GL_SHADER_STORAGE_BUFFER 0x90D2
#endif

#ifndef GL_COMPUTE_SHADER
#    define GL_COMPUTE_SHADER 0x91B9
#endif

#ifndef GL_MAX_COMPUTE_WORK_GROUP_COUNT
#    define GL_MAX_COMPUTE_WORK_GROUP_COUNT 0x91BE
#endif

#ifndef GL_MAX_COMPUTE_WORK_GROUP_SIZE
#    define GL_MAX_COMPUTE_WORK_GROUP_SIZE 0x91BF
#endif

#ifndef GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS
#    define GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS 0x90EB
#endif

#ifndef GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS
#    define GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS 0x90DD
#endif

#ifndef GL_MAX_SHADER_STORAGE_BLOCK_SIZE
#    define GL_MAX_SHADER_STORAGE_BLOCK_SIZE 0x90DE
#endif

#ifndef GL_ALL_BARRIER_BITS
#    define GL_ALL_BARRIER_BITS 0xFFFFFFFF
#endif

// Compute shader support at compile time. Axmol's desktop glad loader exposes
// the GL 4.3 entry points. The GLES 3.0 glad loader does not expose the two
// GLES 3.1 compute commands, so supported EGL platforms resolve them at
// runtime. iOS OpenGLES and WebGL remain on the CPU fallback.
#if (!AX_GLES_PROFILE && (AX_TARGET_PLATFORM == AX_PLATFORM_WIN32 || AX_TARGET_PLATFORM == AX_PLATFORM_LINUX)) || \
    (AX_GLES_PROFILE && (AX_TARGET_PLATFORM == AX_PLATFORM_ANDROID))
#    define AX_GL_HAS_COMPUTE 1
#else
#    define AX_GL_HAS_COMPUTE 0
#endif

// Inline opengl state set calls

namespace ax::rhi::gl
{

#if AX_GL_HAS_COMPUTE
bool loadComputeEntryPoints();
bool hasComputeEntryPoints();
void dispatchCompute(GLuint groupCountX, GLuint groupCountY, GLuint groupCountZ);
void memoryBarrier(GLbitfield barriers);
#endif

struct BlendEquationSeparateState
{
    BlendEquationSeparateState(GLenum rgb, GLenum alpha) : rgbBlendOp(rgb), alphaBlendOp(alpha) {}
    bool equals(GLenum rgb, GLenum alpha) const { return this->rgbBlendOp == rgb && this->alphaBlendOp == alpha; }
    GLenum rgbBlendOp;
    GLenum alphaBlendOp;
};

struct BlendFuncSeparateState
{
    BlendFuncSeparateState(GLenum sfactorRGB, GLenum dfactorRGB, GLenum sfactorAlpha, GLenum dfactorAlpha)
        : sourceRGBBlendFactor(sfactorRGB)
        , destinationRGBBlendFactor(dfactorRGB)
        , sourceAlphaBlendFactor(sfactorAlpha)
        , destinationAlphaBlendFactor(dfactorAlpha)
    {}
    inline bool equals(GLenum sfactorRGB, GLenum dfactorRGB, GLenum sfactorAlpha, GLenum dfactorAlpha) const
    {
        return this->sourceRGBBlendFactor == sfactorRGB && this->destinationRGBBlendFactor == dfactorRGB &&
               this->sourceAlphaBlendFactor == sfactorAlpha && this->destinationAlphaBlendFactor == dfactorAlpha;
    }

    GLenum sourceRGBBlendFactor;
    GLenum destinationRGBBlendFactor;
    GLenum sourceAlphaBlendFactor;
    GLenum destinationAlphaBlendFactor;
};

struct ColorMaskState
{
    ColorMaskState(GLboolean r, GLboolean g, GLboolean b, GLboolean a)
        : writeMaskRed(r), writeMaskGreen(g), writeMaskBlue(b), writeMaskAlpha(a)
    {}
    inline bool equals(GLboolean r, GLboolean g, GLboolean b, GLboolean a) const
    {
        return this->writeMaskRed == r && this->writeMaskGreen == g && this->writeMaskBlue == b &&
               this->writeMaskAlpha == a;
    }
    GLboolean writeMaskRed;
    GLboolean writeMaskGreen;
    GLboolean writeMaskBlue;
    GLboolean writeMaskAlpha;
};

struct StencilFuncState
{
    StencilFuncState(GLenum func, GLint ref, GLuint mask)
        : stencilCompareFunc(func), stencilReferenceValueFront(ref), readMask(mask)
    {}
    inline bool equals(GLenum func, GLint ref, GLuint mask) const
    {
        return this->stencilCompareFunc == func && this->stencilReferenceValueFront == ref && this->readMask == mask;
    }
    unsigned int stencilCompareFunc;
    int stencilReferenceValueFront;
    unsigned int readMask;
};

struct StencilOperationState
{
    StencilOperationState(GLenum fail, GLenum zfail, GLenum zpass)
        : stencilFailureOp(fail), depthFailureOp(zfail), depthStencilPassOp(zpass)
    {}
    inline bool equals(GLenum fail, GLenum zfail, GLenum zpass) const
    {
        return this->stencilFailureOp == fail && this->depthFailureOp == zfail && this->depthStencilPassOp == zpass;
    }
    unsigned int stencilFailureOp;
    unsigned int depthFailureOp;
    unsigned int depthStencilPassOp;
};

struct TextureBindState
{
    TextureBindState(GLenum t, GLuint h) : target(t), handle(h) {}
    inline bool equals(GLenum t, GLuint h) const { return this->target == t && this->handle == h; }
    GLenum target;
    GLuint handle;
};

struct SamplerBindState
{
    SamplerBindState(GLuint s, GLuint h) : slot(s), handle(h) {}
    inline bool equals(GLuint s, GLuint h) const { return this->slot == s && this->handle == h; }
    GLuint slot;
    GLuint handle;
};

struct UniformBufferBaseBindState
{
    UniformBufferBaseBindState(GLenum i, GLuint h) : index(i), handle(h) {}
    inline bool equals(GLenum i, GLuint h) const { return this->index == i && this->handle == h; }

    GLuint index;
    GLuint handle;
};

struct AX_DLL OpenGLState
{
    constexpr static GLenum BufferTargets[] = {
        GL_ARRAY_BUFFER,           // VERTEX of VAO
        GL_ELEMENT_ARRAY_BUFFER,   // INDEX of VAO
        GL_UNIFORM_BUFFER,         // UNIFORM
        GL_PIXEL_PACK_BUFFER,      // PIXEL
        GL_SHADER_STORAGE_BUFFER,  // STORAGE
    };

    constexpr static int MAX_VERTEX_ATTRIBS = 16;
    constexpr static int MAX_TEXTURE_UNITS  = 16;

    template <typename _Left>
    static inline void try_enable(GLenum target, _Left& opt)
    {
#if defined(AX_ENABLE_STATE_GUARD)
        if (opt.has_value() && opt.value())
            return;
        opt = true;
#endif
        glEnable(target);
    }
    template <typename _Left>
    static inline void try_disable(GLenum target, _Left& opt)
    {
#if defined(AX_ENABLE_STATE_GUARD)
        if (!opt.has_value() || !opt.value())
            return;
        opt = false;
#endif
        glDisable(target);
    }
    template <typename _Func, typename _Left, typename _Right>
    static inline void try_call(_Func&& func, _Left& opt, _Right&& v)
    {
#if defined(AX_ENABLE_STATE_GUARD)
        if (opt == v)
            return;
        opt = v;
#endif
        func(v);
    }
    template <typename _Func, typename _Left, typename _Right, typename... _Args>
    static inline void try_callf(_Func&& func, _Left& opt, _Right&& v, _Args&&... args)
    {
#if defined(AX_ENABLE_STATE_GUARD)
        if (opt == v)
            return;
        opt = v;
#endif
        func(args...);
    }
    template <typename _Func, typename _Left, typename _Right>
    static inline void try_callu(_Func&& func, GLenum target, _Left& opt, _Right&& v)
    {
#if defined(AX_ENABLE_STATE_GUARD)
        if (opt == v)
            return;
        opt = v;
#endif
        func(target, v);
    }
    template <typename _Func, typename _Left, typename... _Args>
    static inline void try_callx(_Func&& func, _Left& opt, _Args&&... args)
    {
#if defined(AX_ENABLE_STATE_GUARD)
        if (opt && (*opt).equals(args...))
            return;
        opt.emplace(args...);
#endif
        func(args...);
    }

    template <typename _Func, typename _Left, typename... _Args>
    static inline void try_callxu(_Func&& func, GLenum upvalue, _Left& opt, _Args&&... args)
    {
#if defined(AX_ENABLE_STATE_GUARD)
        if (opt && (*opt).equals(args...))
            return;
        opt.emplace(args...);
#endif
        func(upvalue, args...);
    }

    static void reset();

    OpenGLState();
    ~OpenGLState();

    void viewport(const Viewport& v) { try_callf(glViewport, _viewport, v, v.x, v.y, v.width, v.height); }
    void winding(GLenum v) { try_callf(glFrontFace, _winding, v, v); }
    void enableDepthTest() { try_enable(GL_DEPTH_TEST, _depthTest); }
    void disableDepthTest() { try_disable(GL_DEPTH_TEST, _depthTest); }
    void enableBlend() { try_enable(GL_BLEND, _blend); }
    void disableBlend() { try_disable(GL_BLEND, _blend); }
    void enableScissor() { try_enable(GL_SCISSOR_TEST, _scissor); }
    void setScissor(GLint x, GLint y, GLsizei width, GLsizei height) { glScissor(x, y, width, height); }
    void disableScissor() { try_disable(GL_SCISSOR_TEST, _scissor); }
    void lineWidth(float v) { try_call(glLineWidth, _lineWidth, v); }
    void bindFrameBuffer(GLuint v) { try_callu(glBindFramebuffer, GL_FRAMEBUFFER, _frameBufferBind, v); }
    void blendEquationSeparate(GLenum modeRGB, GLenum modeAlpha)
    {
        try_callx(glBlendEquationSeparate, _blendEquationSeparate, modeRGB, modeAlpha);
    }
    void blendFuncSeparate(GLenum sfactorRGB, GLenum dfactorRGB, GLenum sfactorAlpha, GLenum dfactorAlpha)
    {
        try_callx(glBlendFuncSeparate, _blendFuncSeparate, sfactorRGB, dfactorRGB, sfactorAlpha, dfactorAlpha);
    }
    void colorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a)
    {
        try_callx(glColorMask, _colorMask, r, g, b, a);
    }
    void depthMask(GLboolean v) { try_call(glDepthMask, _depthMask, v); }
    void depthFunc(GLenum v) { try_call(glDepthFunc, _depthFunc, v); }
    void enableStencilTest() { try_enable(GL_STENCIL_TEST, _stencilTest); }
    void disableStencilTest() { try_disable(GL_STENCIL_TEST, _stencilTest); }
    void enableCullFace(GLenum mode)
    {
        try_enable(GL_CULL_FACE, _cullFace);
        glCullFace(mode);
    }
    void disableCullFace() { try_disable(GL_CULL_FACE, _cullFace); }
    void useProgram(GLuint v) { try_call(glUseProgram, _programBind, v); }

    void stencilFunc(GLenum func, GLint ref, GLuint mask) { try_callx(glStencilFunc, _stencilFunc, func, ref, mask); }

    void stencilFuncFront(GLenum func, GLint ref, GLuint mask)
    {
        try_callxu(glStencilFuncSeparate, GL_FRONT, _stencilFuncFront, func, ref, mask);
    }
    void stencilFuncBack(GLenum func, GLint ref, GLuint mask)
    {
        try_callxu(glStencilFuncSeparate, GL_BACK, _stencilFuncBack, func, ref, mask);
    }

    void stencilOp(GLenum fail, GLenum zfail, GLenum zpass) { try_callx(glStencilOp, _stencilOp, fail, zfail, zpass); }
    void stencilOpFront(GLenum fail, GLenum zfail, GLenum zpass)
    {
        try_callxu(glStencilOpSeparate, GL_FRONT, _stencilOpFront, fail, zfail, zpass);
    }
    void stencilOpBack(GLenum fail, GLenum zfail, GLenum zpass)
    {
        try_callxu(glStencilOpSeparate, GL_BACK, _stencilOpBack, fail, zfail, zpass);
    }

    void stencilMask(GLuint v) { try_call(glStencilMask, _stencilMask, v); }
    void stencilMaskFront(GLuint v) { try_callu(glStencilMaskSeparate, GL_FRONT, _stencilMaskFront, v); }
    void stencilMaskBack(GLuint v) { try_callu(glStencilMaskSeparate, GL_BACK, _stencilMaskBack, v); }
    void activeTexture(GLenum v) { try_call(glActiveTexture, _activeTexture, v); }
    void bindTexture(GLenum target, GLuint handle)
    {
        auto activeLayer = _activeTexture.has_value() ? _activeTexture.value() - GL_TEXTURE0 : 0;
        if (activeLayer < MAX_TEXTURE_UNITS)
            try_callx(glBindTexture, _textureBindings[activeLayer], target, handle);
    }
    void deleteTexture(GLuint handle)
    {
        glDeleteTextures(1, &handle);

        for (auto& textureBinding : _textureBindings)
        {
            if (textureBinding.has_value() && textureBinding->handle == handle)
                textureBinding.reset();
        }
    }
    void bindSampler(GLuint slot, GLuint handle)
    {
        if (slot < MAX_TEXTURE_UNITS)
            try_callx(glBindSampler, _samplerBindings[slot], slot, handle);
    }
    void deleteSampler(GLuint handle)
    {
        glDeleteSamplers(1, &handle);

        for (auto& samplerBinding : _samplerBindings)
        {
            if (samplerBinding.has_value() && samplerBinding->handle == handle)
                samplerBinding.reset();
        }
    }
    void invalidateSamplerState()
    {
        for (auto& samplerBinding : _samplerBindings)
        {
            if (samplerBinding.has_value())
                samplerBinding.reset();
        }
    }
    GLenum bindBuffer(BufferType type, GLuint buffer)
    {
        auto target = BufferTargets[static_cast<int>(type)];
        try_callu(glBindBuffer, target, _bufferBindings[static_cast<int>(type)], buffer);
        return target;
    }
    void deleteBuffer(BufferType type, GLuint buffer)
    {
        glDeleteBuffers(1, &buffer);
        if (_bufferBindings[static_cast<int>(type)] == buffer)
            _bufferBindings[static_cast<int>(type)].reset();
    }
    void bindUniformBufferBase(GLuint index, GLuint handle)
    {
        try_callxu(glBindBufferBase, GL_UNIFORM_BUFFER, _uniformBufferState, index, handle);
    }

    void bindVertexArray(GLuint handle) { try_call(glBindVertexArray, _vao, handle); }

    void deleteVertexArray(GLuint handle)
    {
        glDeleteVertexArrays(1, &handle);
        if (_vao == handle)
            _vao.reset();
    }

    // Useful for multiple GL contexts, call it on the state of the context to switch to.
    // Textures, samplers, programs and buffers are shared between contexts, but their bindings are cached per context:
    // another context may have deleted or respecified an object that this context still considers bound, so all of them
    // must be bound again. Drawing with such a stale binding can hang the GPU.
    // FBO and VAO are not shared, the VAO bindings (GL_ARRAY_BUFFER, GL_ELEMENT_ARRAY_BUFFER) are reset as well.
    void invalidateSharedObjectState()
    {
        for (auto& bufferBinding : _bufferBindings)
            bufferBinding.reset();
        for (auto& textureBinding : _textureBindings)
            textureBinding.reset();
        invalidateSamplerState();
        _uniformBufferState.reset();
        _programBind.reset();
    }

    void enableVertexAttribArray(GLuint index)
    {
        const auto mask = 1 << index;
        if (!(_attribBits & mask))
        {
            glEnableVertexAttribArray(index);
            _attribBits |= mask;
        }
    }

    void disableVertexAttribArray(GLuint index)
    {
        const auto mask = 1 << index;
        if (_attribBits & mask)
        {
            glDisableVertexAttribArray(index);
            _attribBits &= ~mask;
        }
    }

    void disableUnusedVertexAttribs(uint32_t usedBits)
    {
        if (usedBits != _attribBits)
        {
            uint32_t unusedEnabledBits = _attribBits & ~usedBits;
#if defined(_DEBUG)
            struct VertexBits
            {
                uint16_t bit0 : 1;
                uint16_t bit1 : 1;
                uint16_t bit2 : 1;
                uint16_t bit3 : 1;
                uint16_t bit4 : 1;
                uint16_t bit5 : 1;
                uint16_t bit6 : 1;
                uint16_t bit7 : 1;
                uint16_t bit8 : 1;
                uint16_t bit9 : 1;
                uint16_t bit10 : 1;
                uint16_t bit11 : 1;
                uint16_t bit12 : 1;
                uint16_t bit13 : 1;
                uint16_t bit14 : 1;
                uint16_t bit15 : 1;
                uint16_t reserved;
            };
            VertexBits *usedBitsDeb          = reinterpret_cast<VertexBits*>(&usedBits),
                       *enabledBitsDeb       = reinterpret_cast<VertexBits*>(&_attribBits),
                       *unusedEnabledBitsDeb = reinterpret_cast<VertexBits*>(&unusedEnabledBits);
#endif
            for (auto i = 0; unusedEnabledBits && i < MAX_VERTEX_ATTRIBS; ++i)
            {
                if (unusedEnabledBits & 1)
                    disableVertexAttribArray(i);
                unusedEnabledBits >>= 1;
            }

            assert(usedBits == _attribBits);
        }
    }

    void setVertexAttribDivisor(GLuint index)
    {
        const auto mask = 1 << index;
        if (!(_divisorBits & mask))
        {
            glVertexAttribDivisor(index, 1);
            _divisorBits |= mask;
        }
    }

    void clearVertexAttribDivisor(GLuint index)
    {
        const auto mask = 1 << index;
        if (_divisorBits & mask)
        {
            glVertexAttribDivisor(index, 0);
            _divisorBits &= ~mask;
        }
    }

private:
    std::optional<GLuint> _vao;
    uint32_t _attribBits{0};   // vertexAttribArray bitset
    uint32_t _divisorBits{0};  // divisor bitset
    std::optional<GLuint> _bufferBindings[(int)BufferType::COUNT];
    std::optional<TextureBindState> _textureBindings[MAX_TEXTURE_UNITS];
    std::optional<SamplerBindState> _samplerBindings[MAX_TEXTURE_UNITS];

    std::optional<Viewport> _viewport;
    std::optional<GLenum> _winding;
    std::optional<bool> _depthTest;
    std::optional<bool> _blend;
    std::optional<bool> _scissor;

    std::optional<float> _lineWidth;
    std::optional<GLuint> _frameBufferBind;
    std::optional<BlendEquationSeparateState> _blendEquationSeparate;
    std::optional<BlendFuncSeparateState> _blendFuncSeparate;
    std::optional<ColorMaskState> _colorMask;
    std::optional<GLboolean> _depthMask;
    std::optional<GLenum> _depthFunc;
    std::optional<bool> _stencilTest;
    std::optional<bool> _cullFace;

    std::optional<GLuint> _programBind;
    std::optional<StencilFuncState> _stencilFunc;
    std::optional<StencilFuncState> _stencilFuncFront;
    std::optional<StencilFuncState> _stencilFuncBack;
    std::optional<StencilOperationState> _stencilOp;
    std::optional<StencilOperationState> _stencilOpFront;
    std::optional<StencilOperationState> _stencilOpBack;
    std::optional<GLuint> _stencilMask;
    std::optional<GLuint> _stencilMaskFront;
    std::optional<GLuint> _stencilMaskBack;
    std::optional<GLenum> _activeTexture;
    std::optional<UniformBufferBaseBindState> _uniformBufferState;
};

AX_DLL extern OpenGLState* __state;

}  // namespace ax::rhi::gl
