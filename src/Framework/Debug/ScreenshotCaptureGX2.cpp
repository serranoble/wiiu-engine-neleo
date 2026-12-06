#include "Framework/Debug/ScreenshotCapture.hpp"
#include "Core/MemoryManager.hpp"
#include "Core/Window.hpp"
#include <algorithm>
#include <cstring>

#if defined(__WIIU__) || defined(__wiiu__)
#include <coreinit/cache.h>
#include <gx2/context.h>
#include <gx2/event.h>
#include <gx2/mem.h>
#include <gx2/state.h>
#include <gx2/surface.h>
#include <proc_ui/procui.h>
#endif

namespace Neleo {

bool ScreenshotCapture::PlatformInitBuffer() noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
    GX2Surface probe{};
    probe.dim = GX2_SURFACE_DIM_TEXTURE_2D;
    probe.width = MAX_WIDTH;
    probe.height = MAX_HEIGHT;
    probe.depth = 1u;
    probe.mipLevels = 1u;
    probe.format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
    probe.aa = GX2_AA_MODE1X;
    probe.use = GX2_SURFACE_USE_TEXTURE;
    probe.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
    GX2CalcSurfaceSizeAndAlignment(&probe);

    m_bufferCapacity = std::max<size_t>(BUFFER_BYTES, probe.imageSize);
    m_bufferAlignment = std::max<size_t>(256u, probe.alignment);
    m_pixelBuffer = static_cast<uint8_t*>(
        MemoryManager::Instance().AllocAligned(
            m_bufferAlignment, m_bufferCapacity, MemoryTag::General, "Screenshot_MEM2"));
    if (!m_pixelBuffer) {
        m_bufferCapacity = 0u;
        return false;
    }
    std::memset(m_pixelBuffer, 0, m_bufferCapacity);
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU, m_pixelBuffer, m_bufferCapacity);
    return true;
#else
    return false;
#endif
}

bool ScreenshotCapture::PlatformCaptureFrame(uint32_t& outWidth,
                                             uint32_t& outHeight,
                                             uint32_t& outPitchPixels,
                                             bool& outFlipVertical) noexcept {
#if defined(__WIIU__) || defined(__wiiu__)
    if (!Window::HasForeground() || Window::IsExitingProcUI() || ProcUIInShutdown()) {
        return false;
    }

    auto* colorBuffer = static_cast<GX2ColorBuffer*>(Window::GetActiveNativeColorBuffer());
    if (!colorBuffer || !colorBuffer->surface.image || !m_pixelBuffer) {
        return false;
    }

    const uint32_t w = std::min(colorBuffer->surface.width, MAX_WIDTH);
    const uint32_t h = std::min(colorBuffer->surface.height, MAX_HEIGHT);
    if (w == 0u || h == 0u) {
        return false;
    }

    GX2Surface dstSurface{};
    dstSurface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
    dstSurface.width = colorBuffer->surface.width;
    dstSurface.height = colorBuffer->surface.height;
    dstSurface.depth = 1u;
    dstSurface.mipLevels = 1u;
    dstSurface.format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
    dstSurface.aa = GX2_AA_MODE1X;
    dstSurface.use = GX2_SURFACE_USE_TEXTURE;
    dstSurface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
    GX2CalcSurfaceSizeAndAlignment(&dstSurface);

    if (dstSurface.imageSize > m_bufferCapacity || dstSurface.alignment > m_bufferAlignment) {
        return false;
    }

    dstSurface.image = m_pixelBuffer;
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU, m_pixelBuffer, dstSurface.imageSize);
    GX2CopySurface(&colorBuffer->surface, 0u, 0u, &dstSurface, 0u, 0u);

    if (Window::HasForeground() && !Window::IsExitingProcUI() && !ProcUIInShutdown()) {
        GX2DrawDone();
    } else {
        return false;
    }

    DCInvalidateRange(m_pixelBuffer, dstSurface.imageSize);
    if (void* ctx = Window::GetActiveNativeContextState()) {
        GX2SetContextState(static_cast<GX2ContextState*>(ctx));
    }

    outWidth = w;
    outHeight = h;
    outPitchPixels = dstSurface.pitch;
    outFlipVertical = true;
    return true;
#else
    (void)outWidth;
    (void)outHeight;
    (void)outPitchPixels;
    (void)outFlipVertical;
    return false;
#endif
}

} // namespace Neleo
