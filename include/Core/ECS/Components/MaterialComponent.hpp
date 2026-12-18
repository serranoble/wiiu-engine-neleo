#pragma once

/**
 * @file MaterialComponent.hpp
 * @ingroup engine_core
 * @brief Componente de material PBR/Blinn-Phong y modos de mezcla para renderizado 3D.
 */

#include "Graphics/Color.hpp"
#include "Core/ResourceHandle.hpp"
#include <cstdint>

struct GX2Texture;

namespace Neleo {

/**
 * @brief Modos de mezcla (blending) soportados por MaterialComponent.
 */
enum class BlendMode : uint8_t {
    Opaque = 0,  ///< Opaco sin transparencia.
    AlphaBlend,  ///< Mezcla alfa estándar (srcAlpha, 1 - srcAlpha).
    Additive,    ///< Mezcla aditiva (srcAlpha, 1).
    AlphaCutout  ///< Descarte binario por umbral alfa (alpha test).
};

/**
 * @brief Componente desacoplado de material y pipeline state orientado a datos.
 * 
 * Almacena parámetros de superficie y sombreado físico (PBR/Blinn-Phong) para shaders CafeGLSL
 * y RHI multiplataforma. Empaquetado POD contiguo.
 */
struct MaterialComponent {
    ColorRGBA baseColor{ColorRGBA::White()};    ///< Color base albedo RGBA.
    float roughness{0.5f};                      ///< Rugosidad superficial PBR [0.0, 1.0].
    float metallic{0.0f};                       ///< Factor metálico PBR [0.0, 1.0].
    float uvTiling{1.0f};                       ///< Factor de repetición de coordenadas UV.
    float materialMode{1.0f};                   ///< Modo de shader: 0=SkyDome, 1=Textured, 2=Water, 3=Emissive/Sun.
    float customParam{0.0f};                    ///< Parámetro auxiliar de silicio (ej. waterLevel = -0.35f).
    uint32_t textureId{0};                      ///< Identificador numérico de textura.
    void* diffuseTexture{nullptr};              ///< Puntero RHI opaco opcional (GX2Texture* en Wii U).
    void* envCubeMap{nullptr};                  ///< CubeMap ambiental RHI opaco opcional.
    ResourceHandle<GX2Texture> textureHandle{}; ///< Handle generacional de textura administrada.
    BlendMode blendMode{BlendMode::Opaque};     ///< Modo de mezcla del pipeline.
    bool depthTest{true};                       ///< true para habilitar prueba de profundidad.
    bool depthWrite{true};                      ///< true para habilitar escritura en el búfer de profundidad.
    bool isVisible{true};                       ///< true si el material es visible.

    /** @brief Constructor por defecto. */
    constexpr MaterialComponent() noexcept = default;

    /**
     * @brief Construye un material configurado.
     * @param mode Modo de shader.
     * @param tiling Factor de repetición UV.
     * @param rough Rugosidad superficial.
     * @param custom Parámetro auxiliar de silicio.
     * @param blend Modo de mezcla.
     * @param dTest Habilita prueba de profundidad.
     * @param dWrite Habilita escritura de profundidad.
     */
    constexpr explicit MaterialComponent(float mode, float tiling = 1.0f, float rough = 0.5f,
                                        float custom = 0.0f, BlendMode blend = BlendMode::Opaque,
                                        bool dTest = true, bool dWrite = true) noexcept
        : roughness(rough), metallic(0.0f), uvTiling(tiling), materialMode(mode),
          customParam(custom), textureId(0), blendMode(blend),
          depthTest(dTest), depthWrite(dWrite), isVisible(true) {}
};

} // namespace Neleo
