#pragma once

/**
 * @file Physics2DTypes.hpp
 * @ingroup engine_physics
 * @brief Primitivas geométricas 2D, pruebas de intersección exactas, Raycast y Swept AABB.
 */

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Neleo {

/**
 * @brief Caja delimitadora 2D alineada a los ejes (AABB).
 */
struct AABB2D {
    float minX{0.0f}; ///< Coordenada X mínima de la caja.
    float minY{0.0f}; ///< Coordenada Y mínima de la caja.
    float maxX{0.0f}; ///< Coordenada X máxima de la caja.
    float maxY{0.0f}; ///< Coordenada Y máxima de la caja.

    /**
     * @brief Construye un AABB 2D a partir de su centro y semiejes.
     * @param cx Coordenada X del centro.
     * @param cy Coordenada Y del centro.
     * @param halfW Semiancho en X.
     * @param halfH Semialto en Y.
     * @return Caja delimitadora resultante.
     */
    [[nodiscard]] static constexpr AABB2D FromCenter(float cx, float cy, float halfW, float halfH) noexcept {
        return AABB2D{cx - halfW, cy - halfH, cx + halfW, cy + halfH};
    }

    /**
     * @brief Comprueba si esta caja se solapa con otra.
     * @param o Otra caja AABB 2D.
     * @return `true` si ambas cajas se intersecan.
     */
    [[nodiscard]] constexpr bool Intersects(const AABB2D& o) const noexcept {
        return (minX < o.maxX) && (maxX > o.minX) && (minY < o.maxY) && (maxY > o.minY);
    }

    /**
     * @brief Comprueba si un punto está contenido dentro de la caja.
     * @param px Coordenada X del punto.
     * @param py Coordenada Y del punto.
     * @return `true` si el punto está dentro o sobre el borde del AABB.
     */
    [[nodiscard]] constexpr bool Contains(float px, float py) const noexcept {
        return (px >= minX) && (px <= maxX) && (py >= minY) && (py <= maxY);
    }
};

/**
 * @brief Círculo 2D para colisiones radiales.
 */
struct Circle2D {
    float cx{0.0f};     ///< Coordenada X del centro.
    float cy{0.0f};     ///< Coordenada Y del centro.
    float radius{16.0f}; ///< Radio del círculo.
};

/**
 * @brief Caja orientada 2D (OBB) con rotación en radianes.
 */
struct OBB2D {
    float cx{0.0f};          ///< Coordenada X del centro.
    float cy{0.0f};          ///< Coordenada Y del centro.
    float halfW{16.0f};      ///< Semiancho local.
    float halfH{16.0f};      ///< Semialto local.
    float rotationRad{0.0f}; ///< Ángulo de rotación en radianes.
};

/**
 * @brief Resultado de contacto 2D con normal de separación (de A hacia B) y penetración.
 */
struct ContactManifold2D {
    bool hit{false};         ///< Indica si hubo colisión.
    float normalX{0.0f};     ///< Componente X de la normal de separación (de A hacia B).
    float normalY{0.0f};     ///< Componente Y de la normal de separación (de A hacia B).
    float penetration{0.0f}; ///< Profundidad de penetración en unidades de mundo.
    float contactX{0.0f};    ///< Coordenada X aproximada del punto de contacto.
    float contactY{0.0f};    ///< Coordenada Y aproximada del punto de contacto.
};

/**
 * @brief Resultado de raycast o swept AABB en 2D.
 */
struct RaycastHit2D {
    bool hit{false};     ///< Indica si el rayo o barrido impactó.
    float t{1.0f};       ///< Fracción normalizada del impacto en `[0, 1]`.
    float pointX{0.0f};  ///< Coordenada X del punto de impacto.
    float pointY{0.0f};  ///< Coordenada Y del punto de impacto.
    float normalX{0.0f}; ///< Componente X de la normal de la superficie impactada.
    float normalY{0.0f}; ///< Componente Y de la normal de la superficie impactada.
};

/**
 * @brief Prueba de intersección exacta entre dos AABB 2D.
 * @param a Primer volumen AABB 2D.
 * @param b Segundo volumen AABB 2D.
 * @return Estructura ContactManifold2D con el resultado de la colisión y datos de contacto.
 */
[[nodiscard]] inline ContactManifold2D TestAABB2D(const AABB2D& a, const AABB2D& b) noexcept {
    ContactManifold2D m{};
    const float overlapX = std::min(a.maxX, b.maxX) - std::max(a.minX, b.minX);
    if (overlapX <= 0.0f) return m;
    const float overlapY = std::min(a.maxY, b.maxY) - std::max(a.minY, b.minY);
    if (overlapY <= 0.0f) return m;

    const float aCx = 0.5f * (a.minX + a.maxX);
    const float aCy = 0.5f * (a.minY + a.maxY);
    const float bCx = 0.5f * (b.minX + b.maxX);
    const float bCy = 0.5f * (b.minY + b.maxY);

    m.hit = true;
    if (overlapX < overlapY) {
        m.penetration = overlapX;
        m.normalX = (bCx >= aCx) ? 1.0f : -1.0f;
        m.normalY = 0.0f;
        m.contactX = (m.normalX > 0.0f) ? a.maxX : a.minX;
        m.contactY = 0.5f * (std::max(a.minY, b.minY) + std::min(a.maxY, b.maxY));
    } else {
        m.penetration = overlapY;
        m.normalX = 0.0f;
        m.normalY = (bCy >= aCy) ? 1.0f : -1.0f;
        m.contactX = 0.5f * (std::max(a.minX, b.minX) + std::min(a.maxX, b.maxX));
        m.contactY = (m.normalY > 0.0f) ? a.maxY : a.minY;
    }
    return m;
}

/**
 * @brief Prueba de intersección exacta entre dos círculos 2D.
 * @param a Primer círculo 2D.
 * @param b Segundo círculo 2D.
 * @return Estructura ContactManifold2D con el resultado de la colisión y datos de contacto.
 */
[[nodiscard]] inline ContactManifold2D TestCircle2D(const Circle2D& a, const Circle2D& b) noexcept {
    ContactManifold2D m{};
    const float dx = b.cx - a.cx;
    const float dy = b.cy - a.cy;
    const float rSum = a.radius + b.radius;
    const float distSq = dx * dx + dy * dy;
    if (distSq >= rSum * rSum) return m;

    const float dist = std::sqrt(distSq);
    m.hit = true;
    if (dist > 1e-6f) {
        const float inv = 1.0f / dist;
        m.normalX = dx * inv;
        m.normalY = dy * inv;
    } else {
        m.normalX = 1.0f;
        m.normalY = 0.0f;
    }
    m.penetration = rSum - dist;
    m.contactX = a.cx + m.normalX * a.radius;
    m.contactY = a.cy + m.normalY * a.radius;
    return m;
}

/**
 * @brief Prueba de intersección exacta entre un círculo 2D y un AABB 2D.
 * @param c Círculo 2D a evaluar.
 * @param b Volumen AABB 2D a evaluar.
 * @return Estructura ContactManifold2D con el resultado de la colisión y datos de contacto.
 */
[[nodiscard]] inline ContactManifold2D TestCircleAABB2D(const Circle2D& c, const AABB2D& b) noexcept {
    ContactManifold2D m{};
    const float closestX = std::clamp(c.cx, b.minX, b.maxX);
    const float closestY = std::clamp(c.cy, b.minY, b.maxY);
    const float dx = closestX - c.cx;
    const float dy = closestY - c.cy;
    const float distSq = dx * dx + dy * dy;

    if (distSq > c.radius * c.radius) return m;

    m.hit = true;
    if (distSq > 1e-8f) {
        const float dist = std::sqrt(distSq);
        m.normalX = dx / dist;
        m.normalY = dy / dist;
        m.penetration = c.radius - dist;
        m.contactX = closestX;
        m.contactY = closestY;
    } else {
        const float dLeft   = std::abs(c.cx - b.minX);
        const float dRight  = std::abs(b.maxX - c.cx);
        const float dTop    = std::abs(c.cy - b.minY);
        const float dBottom = std::abs(b.maxY - c.cy);
        const float minD = std::min(std::min(dLeft, dRight), std::min(dTop, dBottom));
        if (minD == dLeft) { m.normalX = -1.0f; m.normalY = 0.0f; }
        else if (minD == dRight) { m.normalX = 1.0f; m.normalY = 0.0f; }
        else if (minD == dTop) { m.normalX = 0.0f; m.normalY = -1.0f; }
        else { m.normalX = 0.0f; m.normalY = 1.0f; }
        m.penetration = c.radius + minD;
        m.contactX = c.cx;
        m.contactY = c.cy;
    }
    return m;
}

/**
 * @brief Prueba de intersección 2D entre dos OBB mediante Separating Axis Theorem (SAT).
 * @param a Primer volumen OBB 2D.
 * @param b Segundo volumen OBB 2D.
 * @return Estructura ContactManifold2D con el resultado de la colisión y datos de contacto.
 */
[[nodiscard]] inline ContactManifold2D TestOBB2DSAT(const OBB2D& a, const OBB2D& b) noexcept {
    ContactManifold2D m{};
    const float ca = std::cos(a.rotationRad), sa = std::sin(a.rotationRad);
    const float cb = std::cos(b.rotationRad), sb = std::sin(b.rotationRad);

    const float axes[4][2] = {
        { ca, sa }, { -sa, ca },
        { cb, sb }, { -sb, cb }
    };

    const float dx = b.cx - a.cx;
    const float dy = b.cy - a.cy;
    float minPen = 1e30f;
    float bestNx = 1.0f;
    float bestNy = 0.0f;

    for (int i = 0; i < 4; ++i) {
        const float ax = axes[i][0];
        const float ay = axes[i][1];

        const float projA = a.halfW * std::abs(ax * ca + ay * sa) +
                            a.halfH * std::abs(ax * (-sa) + ay * ca);
        const float projB = b.halfW * std::abs(ax * cb + ay * sb) +
                            b.halfH * std::abs(ax * (-sb) + ay * cb);
        const float dist = std::abs(dx * ax + dy * ay);
        const float pen = (projA + projB) - dist;
        if (pen <= 0.0f) {
            return m;
        }
        if (pen < minPen) {
            minPen = pen;
            const float sign = ((dx * ax + dy * ay) >= 0.0f) ? 1.0f : -1.0f;
            bestNx = ax * sign;
            bestNy = ay * sign;
        }
    }

    m.hit = true;
    m.penetration = minPen;
    m.normalX = bestNx;
    m.normalY = bestNy;
    m.contactX = 0.5f * (a.cx + b.cx);
    m.contactY = 0.5f * (a.cy + b.cy);
    return m;
}

/**
 * @brief Raycast exacto contra un AABB 2D mediante método de slabs.
 * @param ox Coordenada X del origen del rayo.
 * @param oy Coordenada Y del origen del rayo.
 * @param dx Componente X de la dirección del rayo.
 * @param dy Componente Y de la dirección del rayo.
 * @param maxDist Distancia máxima de evaluación del rayo.
 * @param box Volumen AABB 2D objetivo.
 * @return Estructura RaycastHit2D con el resultado del impacto.
 */
[[nodiscard]] inline RaycastHit2D RaycastAABB2D(float ox,
                                                float oy,
                                                float dx,
                                                float dy,
                                                float maxDist,
                                                const AABB2D& box) noexcept {
    RaycastHit2D res{};
    float tMin = 0.0f;
    float tMax = maxDist;
    float nx = 0.0f, ny = 0.0f;

    auto checkSlab = [&](float o, float d, float bMin, float bMax, float axisNx, float axisNy) noexcept -> bool {
        if (std::abs(d) < 1e-8f) {
            return (o >= bMin && o <= bMax);
        }
        const float invD = 1.0f / d;
        float t1 = (bMin - o) * invD;
        float t2 = (bMax - o) * invD;
        float s = -1.0f;
        if (t1 > t2) {
            std::swap(t1, t2);
            s = 1.0f;
        }
        if (t1 > tMin) {
            tMin = t1;
            nx = axisNx * s;
            ny = axisNy * s;
        }
        tMax = std::min(tMax, t2);
        return tMin <= tMax;
    };

    if (!checkSlab(ox, dx, box.minX, box.maxX, 1.0f, 0.0f)) return res;
    if (!checkSlab(oy, dy, box.minY, box.maxY, 0.0f, 1.0f)) return res;

    if (tMin >= 0.0f && tMin <= maxDist) {
        res.hit = true;
        res.t = (maxDist > 0.0f) ? (tMin / maxDist) : 0.0f;
        res.pointX = ox + dx * tMin;
        res.pointY = oy + dy * tMin;
        res.normalX = nx;
        res.normalY = ny;
    }
    return res;
}

/**
 * @brief Swept AABB 2D (CCD) para detectar colisión continua en el intervalo t=[0..1].
 * @param moving Volumen AABB 2D en movimiento.
 * @param vx Desplazamiento en X durante el paso temporal.
 * @param vy Desplazamiento en Y durante el paso temporal.
 * @param target Volumen AABB 2D estático objetivo.
 * @return Estructura RaycastHit2D con el tiempo normalizado y punto de impacto.
 */
[[nodiscard]] inline RaycastHit2D SweptAABB2D(const AABB2D& moving,
                                              float vx,
                                              float vy,
                                              const AABB2D& target) noexcept {
    const float halfW = 0.5f * (moving.maxX - moving.minX);
    const float halfH = 0.5f * (moving.maxY - moving.minY);
    const float cx = 0.5f * (moving.minX + moving.maxX);
    const float cy = 0.5f * (moving.minY + moving.maxY);

    const AABB2D expanded{
        target.minX - halfW,
        target.minY - halfH,
        target.maxX + halfW,
        target.maxY + halfH
    };
    return RaycastAABB2D(cx, cy, vx, vy, 1.0f, expanded);
}

} // namespace Neleo
