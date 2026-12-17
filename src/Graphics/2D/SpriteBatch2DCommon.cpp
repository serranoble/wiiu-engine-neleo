#include "Graphics/2D/SpriteBatch2D.hpp"
#include <algorithm>
#include <cmath>

namespace Neleo {

SpriteBatch2D& SpriteBatch2D::Instance() noexcept {
    static SpriteBatch2D s_instance;
    return s_instance;
}

uint64_t SpriteBatch2D::ComputeSortKey(int8_t layer,
                                       int16_t order,
                                       BlendMode2D blend,
                                       TextureFilter2D filter,
                                       uintptr_t texPtr) noexcept {
    const uint64_t uLayer  = static_cast<uint64_t>(static_cast<uint8_t>(static_cast<int32_t>(layer) + 128));
    const uint64_t uOrder  = static_cast<uint64_t>(static_cast<uint16_t>(static_cast<int32_t>(order) + 32768));
    const uint64_t uBlend  = static_cast<uint64_t>(static_cast<uint8_t>(blend) & 0x0Fu);
    const uint64_t uFilter = static_cast<uint64_t>(static_cast<uint8_t>(filter) & 0x01u);
    const uint64_t uTex    = static_cast<uint64_t>(texPtr) & 0x7FFFFFFFFULL;

    return (uLayer << 56u) |
           (uOrder << 40u) |
           (uBlend << 36u) |
           (uFilter << 35u) |
           uTex;
}

void SpriteBatch2D::Begin(const Camera2D& camera) noexcept {
    camera.BuildViewProjectionMatrix(m_viewProj);
    m_queuedCount = 0u;
    m_vertexCount = 0u;
    m_runCount = 0u;
    m_inBatch = true;
}

void SpriteBatch2D::BeginOrtho(float width, float height) noexcept {
    Camera2D cam;
    cam.SetViewport(width, height);
    cam.SetPosition(width * 0.5f, height * 0.5f);
    cam.SetYDown(true);
    Begin(cam);
}

void SpriteBatch2D::Draw(const SpriteDrawDesc& desc) noexcept {
    if (!m_inBatch || m_queuedCount >= MAX_SPRITES) {
        return;
    }

    QueuedSprite& q = m_queue[m_queuedCount];
    q.sortKey = ComputeSortKey(desc.sortingLayer,
                               desc.orderInLayer,
                               desc.blendMode,
                               desc.filter,
                               reinterpret_cast<uintptr_t>(desc.texture));
    q.submitIndex = m_queuedCount;
    q.desc = desc;
    ++m_queuedCount;
}

void SpriteBatch2D::DrawRegion(const TextureAtlas2D& atlas,
                               uint32_t regionIndex,
                               float x,
                               float y,
                               float w,
                               float h,
                               float rotationRad,
                               const ColorRGBA& tint,
                               int8_t sortingLayer,
                               int16_t orderInLayer,
                               BlendMode2D blendMode,
                               bool flipX,
                               bool flipY) noexcept {
    const SpriteRegion* reg = atlas.GetRegion(regionIndex);
    if (!reg) {
        return;
    }

    SpriteDrawDesc desc{};
    desc.texture = atlas.GetTexture();
    desc.x = x;
    desc.y = y;
    desc.w = (w > 0.0f) ? w : static_cast<float>(reg->pixelW);
    desc.h = (h > 0.0f) ? h : static_cast<float>(reg->pixelH);
    desc.pivotX = reg->pivotX;
    desc.pivotY = reg->pivotY;
    desc.rotationRad = rotationRad;
    desc.u0 = reg->u0;
    desc.v0 = reg->v0;
    desc.u1 = reg->u1;
    desc.v1 = reg->v1;
    desc.color = tint;
    desc.sortingLayer = sortingLayer;
    desc.orderInLayer = orderInLayer;
    desc.blendMode = blendMode;
    desc.filter = atlas.GetFilter();
    desc.flipX = flipX;
    desc.flipY = flipY;
    Draw(desc);
}

void SpriteBatch2D::DrawNineSlice(const TextureAtlas2D& atlas,
                                  uint32_t regionIndex,
                                  const NineSliceBorders& borders,
                                  float x,
                                  float y,
                                  float w,
                                  float h,
                                  const ColorRGBA& tint,
                                  int8_t sortingLayer,
                                  int16_t orderInLayer) noexcept {
    const SpriteRegion* reg = atlas.GetRegion(regionIndex);
    if (!reg || w <= 0.0f || h <= 0.0f) {
        return;
    }

    const float texW = static_cast<float>(atlas.GetTextureWidth());
    const float texH = static_cast<float>(atlas.GetTextureHeight());
    const float du = reg->u1 - reg->u0;
    const float dv = reg->v1 - reg->v0;
    const float regW = static_cast<float>(reg->pixelW);
    const float regH = static_cast<float>(reg->pixelH);
    if (texW <= 0.0f || texH <= 0.0f || regW <= 0.0f || regH <= 0.0f) {
        return;
    }

    const float bl = std::min(borders.left, w * 0.5f);
    const float br = std::min(borders.right, w * 0.5f);
    const float bt = std::min(borders.top, h * 0.5f);
    const float bb = std::min(borders.bottom, h * 0.5f);

    const float xs[4] = { x, x + bl, x + w - br, x + w };
    const float ys[4] = { y, y + bt, y + h - bb, y + h };

    const float us[4] = {
        reg->u0,
        reg->u0 + du * (borders.left / regW),
        reg->u1 - du * (borders.right / regW),
        reg->u1
    };
    const float vs[4] = {
        reg->v0,
        reg->v0 + dv * (borders.top / regH),
        reg->v1 - dv * (borders.bottom / regH),
        reg->v1
    };

    for (int row = 0; row < 3; ++row) {
        const float ch = ys[row + 1] - ys[row];
        if (ch <= 0.0f) continue;
        for (int col = 0; col < 3; ++col) {
            const float cw = xs[col + 1] - xs[col];
            if (cw <= 0.0f) continue;
            SpriteDrawDesc slice{};
            slice.texture = atlas.GetTexture();
            slice.x = xs[col];
            slice.y = ys[row];
            slice.w = cw;
            slice.h = ch;
            slice.pivotX = 0.0f;
            slice.pivotY = 0.0f;
            slice.u0 = us[col];
            slice.v0 = vs[row];
            slice.u1 = us[col + 1];
            slice.v1 = vs[row + 1];
            slice.color = tint;
            slice.sortingLayer = sortingLayer;
            slice.orderInLayer = orderInLayer;
            slice.filter = atlas.GetFilter();
            Draw(slice);
        }
    }
}

void SpriteBatch2D::EmitQuadVertices(const SpriteDrawDesc& d) noexcept {
    if (m_vertexCount + 6u > MAX_VERTICES) {
        return;
    }

    const float lx0 = -d.pivotX * d.w;
    const float ly0 = -d.pivotY * d.h;
    const float lx1 = (1.0f - d.pivotX) * d.w;
    const float ly1 = (1.0f - d.pivotY) * d.h;

    const float c = (d.rotationRad != 0.0f) ? std::cos(d.rotationRad) : 1.0f;
    const float s = (d.rotationRad != 0.0f) ? std::sin(d.rotationRad) : 0.0f;

    auto xformX = [&](float lx, float ly) noexcept -> float {
        return d.x + (lx * c - ly * s);
    };
    auto xformY = [&](float lx, float ly) noexcept -> float {
        return d.y + (lx * s + ly * c);
    };

    const float u0 = d.flipX ? d.u1 : d.u0;
    const float u1 = d.flipX ? d.u0 : d.u1;
    const float v0 = d.flipY ? d.v1 : d.v0;
    const float v1 = d.flipY ? d.v0 : d.v1;

    constexpr float kInv255 = 1.0f / 255.0f;
    const float cr = static_cast<float>(d.color.r) * kInv255;
    const float cg = static_cast<float>(d.color.g) * kInv255;
    const float cb = static_cast<float>(d.color.b) * kInv255;
    const float ca = static_cast<float>(d.color.a) * kInv255;

    const SpriteVertex2D vTL{{xformX(lx0, ly0), xformY(lx0, ly0)}, {u0, v0}, {cr, cg, cb, ca}};
    const SpriteVertex2D vTR{{xformX(lx1, ly0), xformY(lx1, ly0)}, {u1, v0}, {cr, cg, cb, ca}};
    const SpriteVertex2D vBR{{xformX(lx1, ly1), xformY(lx1, ly1)}, {u1, v1}, {cr, cg, cb, ca}};
    const SpriteVertex2D vBL{{xformX(lx0, ly1), xformY(lx0, ly1)}, {u0, v1}, {cr, cg, cb, ca}};

    m_vertices[m_vertexCount++] = vTL;
    m_vertices[m_vertexCount++] = vTR;
    m_vertices[m_vertexCount++] = vBR;

    m_vertices[m_vertexCount++] = vTL;
    m_vertices[m_vertexCount++] = vBR;
    m_vertices[m_vertexCount++] = vBL;
}

uint32_t SpriteBatch2D::BuildBatchesCPU() noexcept {
    m_vertexCount = 0u;
    m_runCount = 0u;
    m_lastSpriteCount = m_queuedCount;
    m_lastDrawCallCount = 0u;

    if (m_queuedCount == 0u) {
        return 0u;
    }

    std::sort(m_queue.begin(), m_queue.begin() + m_queuedCount,
              [](const QueuedSprite& a, const QueuedSprite& b) noexcept {
                  if (a.sortKey != b.sortKey) {
                      return a.sortKey < b.sortKey;
                  }
                  return a.submitIndex < b.submitIndex;
              });

    for (uint32_t i = 0u; i < m_queuedCount; ++i) {
        const SpriteDrawDesc& d = m_queue[i].desc;
        const uint32_t startVtx = m_vertexCount;
        EmitQuadVertices(d);
        const uint32_t addedVtx = m_vertexCount - startVtx;
        if (addedVtx == 0u) {
            break;
        }

        if (m_runCount > 0u) {
            SpriteBatchRun& last = m_runs[m_runCount - 1u];
            if (last.texture == d.texture &&
                last.blendMode == d.blendMode &&
                last.filter == d.filter) {
                last.vertexCount += addedVtx;
                continue;
            }
        }

        if (m_runCount < MAX_RUNS) {
            m_runs[m_runCount++] = SpriteBatchRun{
                d.texture,
                d.blendMode,
                d.filter,
                startVtx,
                addedVtx
            };
        }
    }

    m_lastDrawCallCount = m_runCount;
    return m_runCount;
}

void SpriteBatch2D::End() noexcept {
    if (!m_inBatch) {
        return;
    }
    BuildBatchesCPU();
    if (m_runCount > 0u && m_initialized) {
        FlushGPU();
    }
    m_queuedCount = 0u;
    m_inBatch = false;
}

} // namespace Neleo
