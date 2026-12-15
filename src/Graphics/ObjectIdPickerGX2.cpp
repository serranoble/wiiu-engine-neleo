#include "Graphics/ObjectIdPicker.hpp"
#include "Core/MemoryManager.hpp"
#include "Core/Window.hpp"
#include "Graphics/ObjectIdShaderBinary.hpp"
#include "Graphics/RHI/RHIPipelineCache.hpp"
#include <algorithm>
#include <cstring>

#if defined(__WIIU__) || defined(__wiiu__)
#include <coreinit/cache.h>
#include <gfd.h>
#include <gx2/context.h>
#include <gx2/draw.h>
#include <gx2/event.h>
#include <gx2/mem.h>
#include <gx2/registers.h>
#include <gx2/state.h>
#include <gx2/utils.h>
#include <gx2r/draw.h>
#include <proc_ui/procui.h>
#endif

namespace Neleo::Graphics {

bool ObjectIdPicker::Initialize() noexcept {
    if (m_initialized) {
        return true;
    }
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_rt.Initialize(PICK_WIDTH, PICK_HEIGHT, "ObjectIdPickerRT", RenderTargetFormat::RGBA8_UNorm, true, false)) {
        Shutdown();
        return false;
    }

    const uint8_t* raw = OBJECT_ID_GX2_GSH_DATA;
    const uint32_t rawSize = static_cast<uint32_t>(OBJECT_ID_GX2_GSH_SIZE);
    const uint32_t vsHdrSize = GFDGetVertexShaderHeaderSize(0, raw);
    const uint32_t vsPgmSize = GFDGetVertexShaderProgramSize(0, raw);
    const uint32_t psHdrSize = GFDGetPixelShaderHeaderSize(0, raw);
    const uint32_t psPgmSize = GFDGetPixelShaderProgramSize(0, raw);
    if (rawSize == 0u || vsHdrSize == 0u || vsPgmSize == 0u || psHdrSize == 0u || psPgmSize == 0u) {
        Shutdown();
        return false;
    }

    m_vs = static_cast<GX2VertexShader*>(MemoryManager::Instance().Alloc(vsHdrSize, MemoryTag::ShaderProgram, "Pick_VS_Hdr"));
    m_vsProgram = MemoryManager::Instance().AllocAligned(GX2_SHADER_PROGRAM_ALIGNMENT, vsPgmSize, MemoryTag::ShaderProgram, "Pick_VS_Pgm");
    m_ps = static_cast<GX2PixelShader*>(MemoryManager::Instance().Alloc(psHdrSize, MemoryTag::ShaderProgram, "Pick_PS_Hdr"));
    m_psProgram = MemoryManager::Instance().AllocAligned(GX2_SHADER_PROGRAM_ALIGNMENT, psPgmSize, MemoryTag::ShaderProgram, "Pick_PS_Pgm");
    if (!m_vs || !m_vsProgram || !m_ps || !m_psProgram) {
        Shutdown();
        return false;
    }

    std::memset(m_vs, 0, vsHdrSize);
    std::memset(m_ps, 0, psHdrSize);
    GFDGetVertexShader(m_vs, m_vsProgram, 0, raw);
    GFDGetPixelShader(m_ps, m_psProgram, 0, raw);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_vsProgram, vsPgmSize);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_psProgram, psPgmSize);

    const GX2AttribStream attrib{0u, 0u, 0u, GX2_ATTRIB_FORMAT_FLOAT_32_32_32, GX2_ATTRIB_INDEX_PER_VERTEX, 0u, GX2_SEL_MASK(GX2_SQ_SEL_X, GX2_SQ_SEL_Y, GX2_SQ_SEL_Z, GX2_SQ_SEL_1), GX2_ENDIAN_SWAP_DEFAULT};
    const uint32_t fsSize = GX2CalcFetchShaderSizeEx(1u, GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    m_fsProgram = MemoryManager::Instance().AllocAligned(GX2_SHADER_PROGRAM_ALIGNMENT, fsSize, MemoryTag::ShaderProgram, "Pick_FS_Pgm");
    if (!m_fsProgram) {
        Shutdown();
        return false;
    }
    GX2InitFetchShaderEx(&m_fs, static_cast<uint8_t*>(m_fsProgram), 1u, &attrib,
                         GX2_FETCH_SHADER_TESSELLATION_NONE, GX2_TESSELLATION_MODE_DISCRETE);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU_SHADER, m_fsProgram, fsSize);

    std::memset(&m_stagingSurface, 0, sizeof(m_stagingSurface));
    m_stagingSurface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
    m_stagingSurface.width = PICK_WIDTH;
    m_stagingSurface.height = PICK_HEIGHT;
    m_stagingSurface.depth = 1u;
    m_stagingSurface.mipLevels = 1u;
    m_stagingSurface.format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
    m_stagingSurface.aa = GX2_AA_MODE1X;
    m_stagingSurface.use = GX2_SURFACE_USE_TEXTURE;
    m_stagingSurface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
    GX2CalcSurfaceSizeAndAlignment(&m_stagingSurface);

    m_stagingSize = m_stagingSurface.imageSize;
    const size_t align = std::max<size_t>(256u, m_stagingSurface.alignment);
    m_stagingBytes = static_cast<uint8_t*>(
        MemoryManager::Instance().AllocAligned(align, m_stagingSize, MemoryTag::General, "Pick_Staging"));
    if (!m_stagingBytes) {
        Shutdown();
        return false;
    }
    std::memset(m_stagingBytes, 0, m_stagingSize);
    m_stagingSurface.image = m_stagingBytes;
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU, m_stagingBytes, m_stagingSize);
#endif
    m_initialized = true;
    m_inPass = false;
    return true;
}

void ObjectIdPicker::Shutdown() noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
    if ((m_vs || m_ps || m_fsProgram || m_stagingBytes) &&
        ProcUIIsRunning() && ProcUIInForeground() && !ProcUIInShutdown() &&
        Window::HasForeground() && !Window::IsExitingProcUI()) {
        GX2DrawDone();
    }
    if (m_stagingBytes) {
        void* p = m_stagingBytes;
        MemoryManager::Instance().FreeAligned(p);
        m_stagingBytes = nullptr;
    }
    m_stagingSize = 0u;
    std::memset(&m_stagingSurface, 0, sizeof(m_stagingSurface));

    if (m_vs)        { void* p = m_vs; MemoryManager::Instance().Free(p); m_vs = nullptr; }
    if (m_vsProgram) { MemoryManager::Instance().FreeAligned(m_vsProgram); m_vsProgram = nullptr; }
    if (m_ps)        { void* p = m_ps; MemoryManager::Instance().Free(p); m_ps = nullptr; }
    if (m_psProgram) { MemoryManager::Instance().FreeAligned(m_psProgram); m_psProgram = nullptr; }
    if (m_fsProgram) { MemoryManager::Instance().FreeAligned(m_fsProgram); m_fsProgram = nullptr; }
    m_rt.Shutdown();
#endif
    m_inPass = false;
    m_initialized = false;
}

bool ObjectIdPicker::BeginPickPass(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) noexcept {
    if (!m_initialized) {
        return false;
    }
#if defined(__WIIU__) || defined(__wiiu__)
    if (!Window::HasForeground() || Window::IsExitingProcUI() || ProcUIInShutdown()) {
        return false;
    }
    if (!m_rt.BeginPass(0.0f, 0.0f, 0.0f, 1.0f, 1.0f)) {
        return false;
    }
    m_vpMatrix = projMatrix * viewMatrix;
    m_inPass = true;

    GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_REGISTER);
    GX2SetColorControl(GX2_LOGIC_OP_COPY, 0x00, FALSE, TRUE);
    GX2SetTargetChannelMasks(GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA,
                             GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA,
                             GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA,
                             GX2_CHANNEL_MASK_RGBA, GX2_CHANNEL_MASK_RGBA);
    GX2SetDepthOnlyControl(TRUE, TRUE, GX2_COMPARE_FUNC_LEQUAL);
    GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW, FALSE, TRUE);
    GX2SetFetchShader(&m_fs);
    GX2SetVertexShader(m_vs);
    GX2SetPixelShader(m_ps);
    return true;
#else
    (void)viewMatrix;
    (void)projMatrix;
    return false;
#endif
}

void ObjectIdPicker::RenderPickableMesh(const StaticMesh& mesh,
                                          const Matrix4x4& modelMatrix,
                                          uint16_t objectId) noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_inPass || !mesh.IsLoaded() || !mesh.GetVBO() || !mesh.GetIBO() || mesh.GetIndexCount() == 0u) {
        return;
    }
    const Matrix4x4 mvp = m_vpMatrix * modelMatrix;
    alignas(256) float vsUniforms[16]{};
    std::memcpy(vsUniforms, mvp.m, sizeof(vsUniforms));
    GX2SetVertexUniformReg(0u, 16u, vsUniforms);

    uint8_t rByte = 0u;
    uint8_t gByte = 0u;
    EncodeIdToRG8(objectId, rByte, gByte);
    alignas(256) float psUniforms[4]{
        static_cast<float>(rByte) / 255.0f,
        static_cast<float>(gByte) / 255.0f,
        0.0f,
        1.0f
    };
    GX2SetPixelUniformReg(0u, 4u, psUniforms);

    const GX2IndexType idxType = (mesh.GetHeader().indexFormat == 1u) ? GX2_INDEX_TYPE_U32 : GX2_INDEX_TYPE_U16;
    GX2RSetAttributeBuffer(const_cast<GX2RBuffer*>(mesh.GetVBO()), 0u, mesh.GetHeader().vertexStride, 0u);
    GX2RDrawIndexed(GX2_PRIMITIVE_MODE_TRIANGLES, const_cast<GX2RBuffer*>(mesh.GetIBO()),
                    idxType, mesh.GetIndexCount(), 0u, 0u, 1u);
#else
    (void)mesh;
    (void)modelMatrix;
    (void)objectId;
#endif
}

void ObjectIdPicker::EndPickPass() noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_inPass) {
        return;
    }
    m_rt.EndPass(static_cast<GX2ContextState*>(Window::GetActiveNativeContextState()),
                 static_cast<GX2ColorBuffer*>(Window::GetActiveNativeColorBuffer()),
                 static_cast<GX2DepthBuffer*>(Window::GetActiveNativeDepthBuffer()),
                 1280u, 720u);
    RHIPipelineCache::Instance().Invalidate();
    m_inPass = false;
#endif
}

uint16_t ObjectIdPicker::ReadObjectId(float normX, float normY) const noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!m_initialized || !m_stagingBytes || !m_rt.GetColorBuffer()) {
        return 0u;
    }
    if (!Window::HasForeground() || Window::IsExitingProcUI() || ProcUIInShutdown()) {
        return 0u;
    }

    GX2Invalidate(GX2_INVALIDATE_MODE_CPU, m_stagingBytes, m_stagingSize);
    GX2CopySurface(&const_cast<RenderTargetGX2&>(m_rt).GetColorBuffer()->surface,
                   0u, 0u, const_cast<GX2Surface*>(&m_stagingSurface), 0u, 0u);

    if (Window::HasForeground() && !Window::IsExitingProcUI() && !ProcUIInShutdown()) {
        GX2DrawDone();
    } else {
        return 0u;
    }

    DCInvalidateRange(m_stagingBytes, m_stagingSize);
    if (void* ctx = Window::GetActiveNativeContextState()) {
        GX2SetContextState(static_cast<GX2ContextState*>(ctx));
    }

    const float cx = std::clamp(normX, 0.0f, 1.0f);
    const float cy = std::clamp(normY, 0.0f, 1.0f);
    const uint32_t px = std::min(static_cast<uint32_t>(cx * static_cast<float>(PICK_WIDTH - 1u)), PICK_WIDTH - 1u);
    const uint32_t py = std::min(static_cast<uint32_t>(cy * static_cast<float>(PICK_HEIGHT - 1u)), PICK_HEIGHT - 1u);
    const uint32_t offset = (py * m_stagingSurface.pitch + px) * 4u;
    if (offset + 2u >= m_stagingSize) {
        return 0u;
    }
    return DecodeIdFromRG8(m_stagingBytes[offset + 0u], m_stagingBytes[offset + 1u]);
#else
    (void)normX;
    (void)normY;
    return 0u;
#endif
}

} // namespace Neleo::Graphics
