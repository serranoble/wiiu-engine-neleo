#include "Framework/Debug/ScreenshotCapture.hpp"
#include "Core/MemoryManager.hpp"
#include "Graphics/GL/GLFunctions.hpp"
#include "Platform/Win32InputBridge.hpp"
#include <algorithm>
#include <cstring>

namespace Neleo {

bool ScreenshotCapture::PlatformInitBuffer() noexcept {
    m_bufferCapacity = BUFFER_BYTES;
    m_bufferAlignment = 256u;
    m_pixelBuffer = static_cast<uint8_t*>(
        MemoryManager::Instance().AllocAligned(
            m_bufferAlignment, m_bufferCapacity, MemoryTag::General, "Screenshot_MEM2"));
    if (!m_pixelBuffer) {
        m_bufferCapacity = 0u;
        return false;
    }
    std::memset(m_pixelBuffer, 0, m_bufferCapacity);
    return true;
}

bool ScreenshotCapture::PlatformCaptureFrame(uint32_t& outWidth,
                                             uint32_t& outHeight,
                                             uint32_t& outPitchPixels,
                                             bool& outFlipVertical) noexcept {
    if (!m_pixelBuffer || !Graphics::GL::IsLoaded()) {
        return false;
    }

    const auto& gl = Graphics::GL::GetFunctions();
    if (!gl.ReadPixels || !gl.BindFramebuffer || !gl.ReadBuffer || !gl.PixelStorei) {
        return false;
    }

    const auto& bridge = Platform::GetWin32InputBridge();
    const uint32_t readW = std::clamp(static_cast<uint32_t>(bridge.viewportW), 1u, MAX_WIDTH);
    const uint32_t readH = std::clamp(static_cast<uint32_t>(bridge.viewportH), 1u, MAX_HEIGHT);

    gl.BindFramebuffer(Graphics::GL::GL_READ_FRAMEBUFFER_VAL, 0u);
    gl.ReadBuffer(Graphics::GL::GL_BACK_VAL);
    gl.PixelStorei(Graphics::GL::GL_PACK_ALIGNMENT_VAL, 1);
    gl.ReadPixels(static_cast<Graphics::GL::GLint>(bridge.viewportX),
                  static_cast<Graphics::GL::GLint>(bridge.viewportY),
                  static_cast<Graphics::GL::GLsizei>(readW),
                  static_cast<Graphics::GL::GLsizei>(readH),
                  Graphics::GL::GL_RGBA_VAL,
                  Graphics::GL::GL_UNSIGNED_BYTE_VAL,
                  m_pixelBuffer);
    gl.PixelStorei(Graphics::GL::GL_PACK_ALIGNMENT_VAL, 4);

    outWidth = readW;
    outHeight = readH;
    outPitchPixels = readW;
    outFlipVertical = false;
    return true;
}

} // namespace Neleo
