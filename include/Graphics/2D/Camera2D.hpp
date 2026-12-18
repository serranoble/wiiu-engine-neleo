#pragma once

/**
 * @file Camera2D.hpp
 * @ingroup engine_graphics
 * @brief Cámara ortográfica 2D con seguimiento suave, límites de mundo y conversión pantalla-mundo.
 */

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Neleo {

/**
 * @brief Rectángulo 2D alineado a los ejes en espacio de mundo o pantalla.
 */
struct Rect2D {
    float x{0.0f}; ///< Coordenada X de la esquina superior izquierda.
    float y{0.0f}; ///< Coordenada Y de la esquina superior izquierda.
    float w{0.0f}; ///< Ancho del rectángulo.
    float h{0.0f}; ///< Alto del rectángulo.

    /**
     * @brief Comprueba si un punto 2D está dentro del rectángulo.
     * @param px Coordenada X del punto.
     * @param py Coordenada Y del punto.
     * @return true si el punto está contenido dentro del rectángulo.
     */
    [[nodiscard]] constexpr bool Contains(float px, float py) const noexcept {
        return px >= x && px <= (x + w) && py >= y && py <= (y + h);
    }

    /**
     * @brief Comprueba si este rectángulo se solapa con otro.
     * @param other Rectángulo con el que comprobar intersección.
     * @return true si ambos rectángulos se intersectan.
     */
    [[nodiscard]] constexpr bool Intersects(const Rect2D& other) const noexcept {
        return (x < other.x + other.w) && (x + w > other.x) &&
               (y < other.y + other.h) && (y + h > other.y);
    }
};

/**
 * @brief Vector 2D ligero de punto flotante para coordenadas y dimensiones 2D.
 */
struct Vec2 {
    float x{0.0f}; ///< Componente X del vector.
    float y{0.0f}; ///< Componente Y del vector.
};

/**
 * @brief Parámetros de seguimiento suave (smooth follow) y zona muerta para Camera2D.
 */
struct Camera2DFollowConfig {
    float deadzoneW{0.0f};   ///< Ancho de la zona muerta horizontal.
    float deadzoneH{0.0f};   ///< Alto de la zona muerta vertical.
    float smoothSpeed{8.0f}; ///< Velocidad de interpolación exponencial del seguimiento.
    float lookAheadX{0.0f};  ///< Factor de anticipación horizontal según velocidad del objetivo.
    float lookAheadY{0.0f};  ///< Factor de anticipación vertical según velocidad del objetivo.
};

/**
 * @brief Cámara ortográfica 2D orientada a videojuegos con zoom, rotación, límites y sacudida.
 *
 * Soporta coordenadas 2D estándar con origen superior izquierdo (+Y hacia abajo, `yDown = true`)
 * o coordenadas cartesianas (+Y hacia arriba, `yDown = false`), proyección column-major para
 * shaders GX2/OpenGL 3.3 y conversión exacta `ScreenToWorld` / `WorldToScreen`.
 */
class Camera2D {
public:
    Camera2D() noexcept = default;

    /**
     * @brief Configura las dimensiones del viewport lógico de la cámara.
     * @param width Ancho del viewport en píxeles virtuales.
     * @param height Alto del viewport en píxeles virtuales.
     */
    void SetViewport(float width, float height) noexcept {
        m_viewportW = (width > 1.0f) ? width : 1.0f;
        m_viewportH = (height > 1.0f) ? height : 1.0f;
    }

    /**
     * @brief Establece la posición central de la cámara en coordenadas de mundo.
     * @param x Coordenada X en el mundo.
     * @param y Coordenada Y en el mundo.
     */
    void SetPosition(float x, float y) noexcept {
        m_posX = x;
        m_posY = y;
        ApplyWorldBounds();
    }

    /**
     * @brief Establece el factor de zoom de la cámara (acotado entre 0.05 y 32.0).
     * @param zoom Factor de ampliación.
     */
    void SetZoom(float zoom) noexcept {
        m_zoom = std::clamp(zoom, 0.05f, 32.0f);
        ApplyWorldBounds();
    }

    /**
     * @brief Establece la rotación de la cámara en radianes.
     * @param radians Ángulo de rotación en radianes.
     */
    void SetRotation(float radians) noexcept {
        m_rotationRad = radians;
    }

    /**
     * @brief Habilita o deshabilita el ajuste a píxel entero (pixel-perfect snapping).
     * @param enabled true para redondear la posición de renderizado a píxeles enteros.
     */
    void SetPixelSnap(bool enabled) noexcept {
        m_pixelSnap = enabled;
    }

    /**
     * @brief Configura la orientación del eje Y en espacio de mundo.
     * @param yDown true si +Y apunta hacia abajo (estándar 2D), false si +Y apunta hacia arriba.
     */
    void SetYDown(bool yDown) noexcept {
        m_yDown = yDown;
    }

    /**
     * @brief Configura el comportamiento de seguimiento suave con zona muerta y look-ahead.
     * @param cfg Estructura de configuración de seguimiento.
     */
    void SetFollowConfig(const Camera2DFollowConfig& cfg) noexcept {
        m_followCfg = cfg;
    }

    /**
     * @brief Configura los límites del mundo para restringir el área visible de la cámara.
     * @param minX Límite izquierdo del mundo.
     * @param minY Límite superior/inferior mínimo del mundo.
     * @param maxX Límite derecho del mundo.
     * @param maxY Límite inferior/superior máximo del mundo.
     * @param enabled true para activar la restricción de límites.
     */
    void SetWorldBounds(float minX, float minY, float maxX, float maxY, bool enabled = true) noexcept {
        m_boundsMinX = minX;
        m_boundsMinY = minY;
        m_boundsMaxX = maxX;
        m_boundsMaxY = maxY;
        m_useBounds = enabled;
        ApplyWorldBounds();
    }

    /**
     * @brief Dispara una sacudida temporal de cámara (screen shake).
     * @param amplitude Amplitud máxima en unidades de mundo.
     * @param durationSec Duración total del efecto en segundos.
     * @param frequencyHz Frecuencia de oscilación en Hz.
     */
    void TriggerShake(float amplitude, float durationSec, float frequencyHz = 24.0f) noexcept {
        m_shakeAmplitude = (amplitude > 0.0f) ? amplitude : 0.0f;
        m_shakeDuration = (durationSec > 0.0f) ? durationSec : 0.0f;
        m_shakeTimer = m_shakeDuration;
        m_shakeFreq = (frequencyHz > 0.1f) ? frequencyHz : 24.0f;
        m_shakePhase = 0.0f;
    }

    /**
     * @brief Actualiza el seguimiento suave y la sacudida de cámara.
     * @param dt Paso de tiempo en segundos.
     * @param targetX Posición X del objetivo en mundo.
     * @param targetY Posición Y del objetivo en mundo.
     * @param targetVelX Velocidad X del objetivo para look-ahead.
     * @param targetVelY Velocidad Y del objetivo para look-ahead.
     */
    void Update(float dt, float targetX, float targetY,
                float targetVelX = 0.0f, float targetVelY = 0.0f) noexcept {
        if (dt <= 0.0f) {
            return;
        }

        const float desiredX = targetX + targetVelX * m_followCfg.lookAheadX;
        const float desiredY = targetY + targetVelY * m_followCfg.lookAheadY;

        float goalX = m_posX;
        float goalY = m_posY;

        const float halfDeadW = m_followCfg.deadzoneW * 0.5f;
        const float halfDeadH = m_followCfg.deadzoneH * 0.5f;

        if (desiredX > m_posX + halfDeadW) {
            goalX = desiredX - halfDeadW;
        } else if (desiredX < m_posX - halfDeadW) {
            goalX = desiredX + halfDeadW;
        }

        if (desiredY > m_posY + halfDeadH) {
            goalY = desiredY - halfDeadH;
        } else if (desiredY < m_posY - halfDeadH) {
            goalY = desiredY + halfDeadH;
        }

        const float alpha = 1.0f - std::exp(-m_followCfg.smoothSpeed * dt);
        m_posX += (goalX - m_posX) * alpha;
        m_posY += (goalY - m_posY) * alpha;
        ApplyWorldBounds();

        if (m_shakeTimer > 0.0f && m_shakeDuration > 0.0f) {
            m_shakeTimer = std::max(0.0f, m_shakeTimer - dt);
            m_shakePhase += dt * m_shakeFreq * 6.28318530718f;
            const float decay = m_shakeTimer / m_shakeDuration;
            const float amp = m_shakeAmplitude * decay;
            m_shakeOffsetX = std::sin(m_shakePhase) * amp;
            m_shakeOffsetY = std::cos(m_shakePhase * 1.37f) * amp;
        } else {
            m_shakeOffsetX = 0.0f;
            m_shakeOffsetY = 0.0f;
        }
    }

    /**
     * @brief Construye la matriz View-Projection ortográfica 4x4 en orden column-major.
     * @param outMat16 Arreglo de salida de 16 flotantes.
     */
    void BuildViewProjectionMatrix(float outMat16[16]) const noexcept {
        float effX = m_posX + m_shakeOffsetX;
        float effY = m_posY + m_shakeOffsetY;
        if (m_pixelSnap) {
            effX = std::floor(effX * m_zoom + 0.5f) / m_zoom;
            effY = std::floor(effY * m_zoom + 0.5f) / m_zoom;
        }

        const float sx = (2.0f * m_zoom) / m_viewportW;
        const float sy = (m_yDown ? -2.0f : 2.0f) * m_zoom / m_viewportH;
        const float c = std::cos(-m_rotationRad);
        const float s = std::sin(-m_rotationRad);

        // M = OrthoScale * Rot(-theta) * Translate(-effPos)
        // Column 0
        outMat16[0]  = sx * c;
        outMat16[1]  = sy * s;
        outMat16[2]  = 0.0f;
        outMat16[3]  = 0.0f;
        // Column 1
        outMat16[4]  = -sx * s;
        outMat16[5]  = sy * c;
        outMat16[6]  = 0.0f;
        outMat16[7]  = 0.0f;
        // Column 2
        outMat16[8]  = 0.0f;
        outMat16[9]  = 0.0f;
        outMat16[10] = 1.0f;
        outMat16[11] = 0.0f;
        // Column 3
        outMat16[12] = -(outMat16[0] * effX + outMat16[4] * effY);
        outMat16[13] = -(outMat16[1] * effX + outMat16[5] * effY);
        outMat16[14] = 0.0f;
        outMat16[15] = 1.0f;
    }

    /**
     * @brief Convierte coordenadas de pantalla (0..viewportW, 0..viewportH) a coordenadas de mundo.
     * @param screenX Coordenada X en pantalla.
     * @param screenY Coordenada Y en pantalla.
     * @param outWorldX Coordenada X resultante en mundo.
     * @param outWorldY Coordenada Y resultante en mundo.
     */
    void ScreenToWorld(float screenX, float screenY, float& outWorldX, float& outWorldY) const noexcept {
        const float relX = (screenX - m_viewportW * 0.5f) / m_zoom;
        const float relY = (m_yDown ? (screenY - m_viewportH * 0.5f) : (m_viewportH * 0.5f - screenY)) / m_zoom;

        const float c = std::cos(m_rotationRad);
        const float s = std::sin(m_rotationRad);
        outWorldX = (m_posX + m_shakeOffsetX) + (relX * c - relY * s);
        outWorldY = (m_posY + m_shakeOffsetY) + (relX * s + relY * c);
    }

    /**
     * @brief Convierte coordenadas de mundo a coordenadas de pantalla (0..viewportW, 0..viewportH).
     * @param worldX Coordenada X en mundo.
     * @param worldY Coordenada Y en mundo.
     * @param outScreenX Coordenada X resultante en pantalla.
     * @param outScreenY Coordenada Y resultante en pantalla.
     */
    void WorldToScreen(float worldX, float worldY, float& outScreenX, float& outScreenY) const noexcept {
        const float dx = worldX - (m_posX + m_shakeOffsetX);
        const float dy = worldY - (m_posY + m_shakeOffsetY);

        const float c = std::cos(-m_rotationRad);
        const float s = std::sin(-m_rotationRad);
        const float rx = dx * c - dy * s;
        const float ry = dx * s + dy * c;

        outScreenX = m_viewportW * 0.5f + rx * m_zoom;
        outScreenY = m_yDown ? (m_viewportH * 0.5f + ry * m_zoom) : (m_viewportH * 0.5f - ry * m_zoom);
    }

    /**
     * @brief Devuelve el rectángulo envolvente visible en coordenadas de mundo (AABB para culling).
     * @return Rectángulo visible en mundo.
     */
    [[nodiscard]] Rect2D GetVisibleWorldBounds() const noexcept {
        const float halfW = (m_viewportW * 0.5f) / m_zoom;
        const float halfH = (m_viewportH * 0.5f) / m_zoom;
        const float absC = std::abs(std::cos(m_rotationRad));
        const float absS = std::abs(std::sin(m_rotationRad));
        const float extW = halfW * absC + halfH * absS;
        const float extH = halfW * absS + halfH * absC;
        return Rect2D{
            (m_posX + m_shakeOffsetX) - extW,
            (m_posY + m_shakeOffsetY) - extH,
            extW * 2.0f,
            extH * 2.0f
        };
    }

    /** @brief Devuelve la coordenada X actual de la cámara en mundo. @return Posición X. */
    [[nodiscard]] float GetPositionX() const noexcept { return m_posX; }
    /** @brief Devuelve la coordenada Y actual de la cámara en mundo. @return Posición Y. */
    [[nodiscard]] float GetPositionY() const noexcept { return m_posY; }
    /** @brief Devuelve el factor de zoom actual. @return Factor de ampliación. */
    [[nodiscard]] float GetZoom() const noexcept { return m_zoom; }
    /** @brief Devuelve el ángulo de rotación actual en radianes. @return Rotación en radianes. */
    [[nodiscard]] float GetRotation() const noexcept { return m_rotationRad; }
    /** @brief Devuelve el ancho lógico del viewport. @return Ancho en píxeles virtuales. */
    [[nodiscard]] float GetViewportWidth() const noexcept { return m_viewportW; }
    /** @brief Devuelve el alto lógico del viewport. @return Alto en píxeles virtuales. */
    [[nodiscard]] float GetViewportHeight() const noexcept { return m_viewportH; }
    /** @brief Indica si el eje Y apunta hacia abajo (+Y down). @return true si Y apunta hacia abajo. */
    [[nodiscard]] bool IsYDown() const noexcept { return m_yDown; }

private:
    void ApplyWorldBounds() noexcept {
        if (!m_useBounds) {
            return;
        }
        const float halfW = (m_viewportW * 0.5f) / m_zoom;
        const float halfH = (m_viewportH * 0.5f) / m_zoom;

        if ((m_boundsMaxX - m_boundsMinX) <= halfW * 2.0f) {
            m_posX = (m_boundsMinX + m_boundsMaxX) * 0.5f;
        } else {
            m_posX = std::clamp(m_posX, m_boundsMinX + halfW, m_boundsMaxX - halfW);
        }

        if ((m_boundsMaxY - m_boundsMinY) <= halfH * 2.0f) {
            m_posY = (m_boundsMinY + m_boundsMaxY) * 0.5f;
        } else {
            m_posY = std::clamp(m_posY, m_boundsMinY + halfH, m_boundsMaxY - halfH);
        }
    }

    float m_posX{0.0f};
    float m_posY{0.0f};
    float m_zoom{1.0f};
    float m_rotationRad{0.0f};
    float m_viewportW{1280.0f};
    float m_viewportH{720.0f};
    bool m_pixelSnap{false};
    bool m_yDown{true};

    Camera2DFollowConfig m_followCfg{};
    bool m_useBounds{false};
    float m_boundsMinX{0.0f};
    float m_boundsMinY{0.0f};
    float m_boundsMaxX{1280.0f};
    float m_boundsMaxY{720.0f};

    float m_shakeAmplitude{0.0f};
    float m_shakeDuration{0.0f};
    float m_shakeTimer{0.0f};
    float m_shakeFreq{24.0f};
    float m_shakePhase{0.0f};
    float m_shakeOffsetX{0.0f};
    float m_shakeOffsetY{0.0f};
};

} // namespace Neleo
