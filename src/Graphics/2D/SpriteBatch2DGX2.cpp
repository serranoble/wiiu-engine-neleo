#include "Graphics/2D/SpriteBatch2D.hpp"
#include "Graphics/Sprite2DShaderBinary.hpp"
#include "Core/AssetManager.hpp"
#include "Core/MemoryManager.hpp"
#include "Core/Window.hpp"
#include <cstring>
#include <vector>

#include <gx2/context.h>
#include <gx2/draw.h>
#include <gx2/event.h>
#include <gx2/mem.h>
#include <gx2/registers.h>
#include <gx2/sampler.h>
#include <gx2/shaders.h>
#include <gx2/state.h>
#include <gx2/surface.h>
#include <gx2/texture.h>
#include <gx2/utils.h>
#include <gfd.h>

namespace Neleo {

namespace {

constexpr uint32_t kRingFrames = 3u;

struct GX2SpriteState {
    GX2VertexShader* vs{nullptr};
    void* vsProg{nullptr};
    GX2PixelShader* ps{nullptr};
    void* psProg{nullptr};
    GX2FetchShader fetchShader{};
    void* fsProg{nullptr};
    int32_t samplerSlot{0};
    int32_t viewProjReg{-1};

    void* vboRing[kRingFrames]{nullptr, nullptr, nullptr};
    uint32_t ringIndex{0u};

    GX2Texture whiteTex{};
    void* whiteTexData{nullptr};
    GX2Sampler samplerNearest{};
    GX2Sampler samplerBilinear{};
};

GX2SpriteState& GetGX2State() noexcept {
    static GX2SpriteState s_state;
    return s_state;
}

void ApplyBlendModeGX2(BlendMode2D mode) noexcept {
    GX2SetAlphaTest(GX2_DISABLE, GX2_COMPARE_FUNC_ALWAYS, 0.0f);
    switch (mode) {
    case BlendMode2D::PremultipliedAlpha:
        GX2SetBlendControl(GX2_RENDER_TARGET_0,
                           GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_INV_SRC_ALPHA, GX2_BLEND_COMBINE_MODE_ADD,
                           GX2_ENABLE,
                           GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_INV_SRC_ALPHA, GX2_BLEND_COMBINE_MODE_ADD);
        break;
    case BlendMode2D::Additive:
        GX2SetBlendControl(GX2_RENDER_TARGET_0,
                           GX2_BLEND_MODE_SRC_ALPHA, GX2_BLEND_MODE_ONE, GX2_BLEND_COMBINE_MODE_ADD,
                           GX2_ENABLE,
                           GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_ONE, GX2_BLEND_COMBINE_MODE_ADD);
        break;
    case BlendMode2D::Multiply:
        GX2SetBlendControl(GX2_RENDER_TARGET_0,
                           GX2_BLEND_MODE_DST_COLOR, GX2_BLEND_MODE_INV_SRC_ALPHA, GX2_BLEND_COMBINE_MODE_ADD,
                           GX2_ENABLE,
                           GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_INV_SRC_ALPHA, GX2_BLEND_COMBINE_MODE_ADD);
        break;
    case BlendMode2D::Alpha:
    default:
        GX2SetBlendControl(GX2_RENDER_TARGET_0,
                           GX2_BLEND_MODE_SRC_ALPHA, GX2_BLEND_MODE_INV_SRC_ALPHA, GX2_BLEND_COMBINE_MODE_ADD,
                           GX2_ENABLE,
                           GX2_BLEND_MODE_ONE, GX2_BLEND_MODE_INV_SRC_ALPHA, GX2_BLEND_COMBINE_MODE_ADD);
        break;
    }
    GX2SetColorControl(GX2_LOGIC_OP_COPY, 0xFFu, GX2_DISABLE, GX2_ENABLE);
}

} // namespace

bool SpriteBatch2D::Init() noexcept {
    if (m_initialized) {
        return true;
    }

    auto& st = GetGX2State();
    std::vector<uint8_t> shaderData;
    if (!AssetManager::LoadBinaryFile("shaders/sprite2d_gx2.gsh", shaderData) || shaderData.empty()) {
        shaderData.assign(SPRITE2D_GX2_GSH_DATA, SPRITE2D_GX2_GSH_DATA + SPRITE2D_GX2_GSH_SIZE);
    }
    if (shaderData.empty()) {
        return false;
    }

    const uint32_t vsHdrSz  = GFDGetVertexShaderHeaderSize(0, shaderData.data());
    const uint32_t vsProgSz = GFDGetVertexShaderProgramSize(0, shaderData.data());
    const uint32_t psHdrSz  = GFDGetPixelShaderHeaderSize(0, shaderData.data());
    const uint32_t psProgSz = GFDGetPixelShaderProgramSize(0, shaderData.data());
    if (vsHdrSz == 0u || vsProgSz == 0u || psHdrSz == 0u || psProgSz == 0u) {
        return false;
    }

    st.vs     = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSz, MemoryTag::UI, "Sprite2D_VS_Hdr"));
    st.vsProg = MemoryManager::Instance().AllocAligned(256, vsProgSz, MemoryTag::UI, "Sprite2D_VS_Prog");
    st.ps     = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdrSz, MemoryTag::UI, "Sprite2D_PS_Hdr"));
    st.psProg = MemoryManager::Instance().AllocAligned(256, psProgSz, MemoryTag::UI, "Sprite2D_PS_Prog");
    if (!st.vs || !st.vsProg || !st.ps || !st.psProg) {
        return false;
    }

    if (!GFDGetVertexShader(st.vs, st.vsProg, 0, shaderData.data()) ||
        !GFDGetPixelShader(st.ps, st.psProg, 0, shaderData.data())) {
        return false;
    }
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, st.vsProg, vsProgSz);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, st.psProg, psProgSz);

    GX2AttribStream attrs[3]{};
    attrs[0].location   = 0u;
    attrs[0].buffer     = 0u;
    attrs[0].offset     = offsetof(SpriteVertex2D, pos);
    attrs[0].format     = GX2_ATTRIB_FORMAT_FLOAT_32_32;
    attrs[0].type       = GX2_ATTRIB_INDEX_PER_VERTEX;
    attrs[0].mask       = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
    attrs[0].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

    attrs[1].location   = 1u;
    attrs[1].buffer     = 0u;
    attrs[1].offset     = offsetof(SpriteVertex2D, uv);
    attrs[1].format     = GX2_ATTRIB_FORMAT_FLOAT_32_32;
    attrs[1].type       = GX2_ATTRIB_INDEX_PER_VERTEX;
    attrs[1].mask       = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_0, GX2_SQ_SEL_1);
    attrs[1].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

    attrs[2].location   = 2u;
    attrs[2].buffer     = 0u;
    attrs[2].offset     = offsetof(SpriteVertex2D, color);
    attrs[2].format     = GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32;
    attrs[2].type       = GX2_ATTRIB_INDEX_PER_VERTEX;
    attrs[2].mask       = GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W);
    attrs[2].endianSwap = GX2_ENDIAN_SWAP_DEFAULT;

    const uint32_t fsSize = GX2CalcFetchShaderSizeEx(
        3u, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    st.fsProg = MemoryManager::Instance().AllocAligned(256, fsSize, MemoryTag::UI, "Sprite2D_FS_Prog");
    if (!st.fsProg) {
        return false;
    }
    GX2InitFetchShaderEx(&st.fetchShader, static_cast<uint8_t*>(st.fsProg), 3u, attrs,
                         GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, st.fsProg, fsSize);

    st.samplerSlot = 0;
    if (st.ps->samplerVars != nullptr) {
        for (uint32_t s = 0u; s < st.ps->samplerVarCount; ++s) {
            if (st.ps->samplerVars[s].name && std::strcmp(st.ps->samplerVars[s].name, "uSpriteTex") == 0) {
                st.samplerSlot = static_cast<int32_t>(st.ps->samplerVars[s].location);
                break;
            }
        }
    }

    st.viewProjReg = 0;
    if (st.vs->uniformVars != nullptr) {
        for (uint32_t u = 0u; u < st.vs->uniformVarCount; ++u) {
            if (st.vs->uniformVars[u].name && std::strcmp(st.vs->uniformVars[u].name, "uViewProj") == 0) {
                st.viewProjReg = static_cast<int32_t>(st.vs->uniformVars[u].offset);
                break;
            }
        }
    }

    const uint32_t vboBytes = MAX_VERTICES * sizeof(SpriteVertex2D);
    for (uint32_t i = 0u; i < kRingFrames; ++i) {
        st.vboRing[i] = MemoryManager::Instance().AllocAligned(64, vboBytes, MemoryTag::UI, "Sprite2D_VBO");
        if (!st.vboRing[i]) {
            return false;
        }
    }

    std::memset(&st.whiteTex, 0, sizeof(st.whiteTex));
    st.whiteTex.surface.dim       = GX2_SURFACE_DIM_TEXTURE_2D;
    st.whiteTex.surface.width     = 1u;
    st.whiteTex.surface.height    = 1u;
    st.whiteTex.surface.depth     = 1u;
    st.whiteTex.surface.mipLevels = 1u;
    st.whiteTex.surface.format    = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
    st.whiteTex.surface.use       = GX2_SURFACE_USE_TEXTURE;
    st.whiteTex.surface.tileMode  = GX2_TILE_MODE_LINEAR_ALIGNED;
    st.whiteTex.viewNumSlices     = 1u;
    st.whiteTex.viewNumMips       = 1u;
    st.whiteTex.compMap           = GX2_COMP_MAP(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_W);
    GX2CalcSurfaceSizeAndAlignment(&st.whiteTex.surface);
    GX2InitTextureRegs(&st.whiteTex);

    st.whiteTexData = MemoryManager::Instance().AllocAligned(
        st.whiteTex.surface.alignment, st.whiteTex.surface.imageSize, MemoryTag::UI, "Sprite2D_WhiteTex");
    if (!st.whiteTexData) {
        return false;
    }
    std::memset(st.whiteTexData, 0xFF, st.whiteTex.surface.imageSize);
    st.whiteTex.surface.image = st.whiteTexData;
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, st.whiteTexData, st.whiteTex.surface.imageSize);

    GX2InitSampler(&st.samplerNearest, GX2_TEX_CLAMP_MODE_CLAMP, GX2_TEX_XY_FILTER_MODE_POINT);
    GX2InitSampler(&st.samplerBilinear, GX2_TEX_CLAMP_MODE_CLAMP, GX2_TEX_XY_FILTER_MODE_LINEAR);

    m_initialized = true;
    return true;
}

void SpriteBatch2D::Shutdown() noexcept {
    if (!m_initialized) {
        return;
    }
    if (Window::HasForeground() && !Window::IsExitingProcUI()) {
        GX2DrawDone();
    }
    m_initialized = false;
}

void SpriteBatch2D::NextFrame() noexcept {
    auto& st = GetGX2State();
    st.ringIndex = (st.ringIndex + 1u) % kRingFrames;
}

void SpriteBatch2D::FlushGPU() noexcept {
    if (!m_initialized || m_vertexCount == 0u || m_runCount == 0u) {
        return;
    }
    auto& st = GetGX2State();
    void* vbo = st.vboRing[st.ringIndex];
    if (!vbo) {
        return;
    }

    const uint32_t copyBytes = m_vertexCount * sizeof(SpriteVertex2D);
    std::memcpy(vbo, m_vertices.data(), copyBytes);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, vbo, copyBytes);

    GX2SetDepthOnlyControl(GX2_DISABLE, GX2_DISABLE, GX2_COMPARE_FUNC_ALWAYS);
    GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW, GX2_DISABLE, GX2_DISABLE);
    GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
    GX2SetFetchShader(&st.fetchShader);
    GX2SetVertexShader(st.vs);
    GX2SetPixelShader(st.ps);

    if (st.viewProjReg >= 0) {
        GX2SetVertexUniformReg(static_cast<uint32_t>(st.viewProjReg), 16u, m_viewProj);
    }

    GX2SetAttribBuffer(0u, copyBytes, sizeof(SpriteVertex2D), vbo);

    for (uint32_t i = 0u; i < m_runCount; ++i) {
        const SpriteBatchRun& run = m_runs[i];
        ApplyBlendModeGX2(run.blendMode);

        const GX2Texture* tex = (run.texture != nullptr) ? run.texture : &st.whiteTex;
        GX2SetPixelTexture(const_cast<GX2Texture*>(tex), static_cast<uint32_t>(st.samplerSlot));
        GX2SetPixelSampler(
            (run.filter == TextureFilter2D::Bilinear) ? &st.samplerBilinear : &st.samplerNearest,
            static_cast<uint32_t>(st.samplerSlot));

        GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, run.vertexCount, run.firstVertex, 1u);
    }
}

} // namespace Neleo
