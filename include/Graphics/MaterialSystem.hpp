#pragma once

/**
 * @file MaterialSystem.hpp
 * @ingroup engine_graphics
 * @brief Sistema de materiales PBR, dominios de sombreado y bloques uniformes GPU.
 */

#include "Core/ResourceHandle.hpp"
#include "Core/ECS/Components/MaterialComponent.hpp"
#include "Graphics/Math3D.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace Neleo {

using RHITexturePtr = void*; ///< Puntero opaco a recurso de textura independiente de la API gráfica.

/**
 * @brief Dominio de sombreado especializado para selección de shader PBR.
 */
enum class MaterialDomain : uint8_t {
    StandardPBR   = 0u, ///< Sombreado PBR estándar metálico-rugosidad.
    ParallaxPOM   = 1u, ///< Sombreado con Parallax Occlusion Mapping.
    Clearcoat     = 2u, ///< Sombreado con capa transparente barnizada (clearcoat).
    ClothSSS      = 3u, ///< Sombreado para tela y dispersión subsuperficial.
    BakedLightmap = 4u  ///< Sombreado con iluminación horneada en lightmap.
};

/**
 * @brief Bloque uniforme GPU puro de material alineado a 256 bytes (Latte GX2).
 */
struct alignas(256) MaterialUBOData {
    float albedoTint[4]{1.0f, 1.0f, 1.0f, 1.0f};      ///< Tinte RGBA del albedo base.
    float materialParams[4]{0.0f, 1.0f, 2.0f, 0.38f}; ///< Parámetros: reflectionIntensity, normalMapEnabled, bumpScale, ambientIntensity.
    float pbrParams[4]{0.5f, 0.0f, 1.0f, 0.0f};       ///< Parámetros PBR: roughness, metallic, uvTiling, customParam.
    float emissive[4]{0.0f, 0.0f, 0.0f, 0.0f};        ///< Color e intensidad emisiva RGB.
    float advancedPbrParams[4]{0.0f, 0.12f, 0.0f, 0.0f}; ///< Parámetros avanzados: clearcoatIntensity, clearcoatRoughness, sheenIntensity, subsurfaceStrength.
    float pomSssParams[4]{0.04f, 6.0f, 0.95f, 0.28f}; ///< Parámetros POM/SSS: pomHeightScale, pomSteps, sssTintR, sssTintG.
    float reservedPad[40]{};                          ///< Relleno explícito a 256 bytes exactos.
};
static_assert(alignof(MaterialUBOData) == 256, "MaterialUBOData debe alinearse a 256B para Latte GX2");
static_assert(sizeof(MaterialUBOData) == 256, "MaterialUBOData debe medir exactamente 256B");

/**
 * @brief Bloque de propiedades de material agnóstico a hardware (UBO + bindings RHI).
 */
struct MaterialPropertyBlock {
    MaterialUBOData ubo{};                 ///< Datos uniformes del material para GPU.

    RHITexturePtr diffuseTexture{nullptr}; ///< Textura difusa principal.
    RHITexturePtr envCubeMap{nullptr};     ///< Cubemap de entorno para reflexiones.
    RHITexturePtr lightmapTexture{nullptr}; ///< Textura de lightmap horneado.
    BlendMode blendMode{BlendMode::Opaque}; ///< Modo de mezcla alfa.
    MaterialDomain domain{MaterialDomain::StandardPBR}; ///< Dominio de sombreado.
    uint16_t shaderId{0};                  ///< Identificador del shader asignado.
    bool depthTest{true};                  ///< Habilita prueba de profundidad.
    bool depthWrite{true};                 ///< Habilita escritura de profundidad.
    bool backfaceCull{true};               ///< Habilita descarte de caras traseras.

    /**
     * @brief Sincroniza los parámetros del bloque desde un `MaterialComponent` ECS.
     * @param mat Componente de material de origen.
     */
    void ApplyFromComponent(const MaterialComponent& mat) noexcept {
        ubo.albedoTint[0] = static_cast<float>(mat.baseColor.r) / 255.0f;
        ubo.albedoTint[1] = static_cast<float>(mat.baseColor.g) / 255.0f;
        ubo.albedoTint[2] = static_cast<float>(mat.baseColor.b) / 255.0f;
        ubo.albedoTint[3] = static_cast<float>(mat.baseColor.a) / 255.0f;
        ubo.materialParams[0] = mat.metallic;
        ubo.materialParams[2] = (mat.customParam != 0.0f) ? mat.customParam : 2.0f;
        ubo.pbrParams[0] = mat.roughness;
        ubo.pbrParams[1] = mat.metallic;
        ubo.pbrParams[2] = mat.uvTiling;
        ubo.pbrParams[3] = mat.customParam;
        diffuseTexture = mat.diffuseTexture;
        envCubeMap = mat.envCubeMap;
        blendMode = mat.blendMode;
        depthTest = mat.depthTest;
        depthWrite = mat.depthWrite;
    }
};

/**
 * @brief Bloque coalescido multi-luz alineado a 256 bytes para UBO / Registros KC2.
 */
struct alignas(256) LightBlockUBO {
    static constexpr uint32_t MAX_POINT_LIGHTS = 8;      ///< Máximo de luces puntuales activas en el UBO.
    static constexpr uint32_t MAX_EXTRA_SPOT_LIGHTS = 2; ///< Luces focales adicionales (total 3 conos).
    static constexpr uint32_t MAX_SPOT_LIGHTS = 3;       ///< Máximo total de luces focales simultáneas.

    float dirLightDir[4]{0.60f, 0.55f, 0.58f, 1.0f};       ///< Dirección de la luz direccional (xyz).
    float dirLightColor[4]{1.0f, 0.96f, 0.88f, 32.0f};     ///< Color RGB de la luz direccional y shininess (w).
    float pointLightPosRadius[MAX_POINT_LIGHTS][4]{};      ///< Posición (xyz) y radio (w) de cada luz puntual.
    float pointLightColorIntensity[MAX_POINT_LIGHTS][4]{}; ///< Color (rgb) e intensidad (w) de cada luz puntual.
    uint32_t activePointLights{0};                         ///< Número de luces puntuales activas.
    uint32_t pad[3]{0, 0, 0};                              ///< Relleno de alineación a 16 bytes.
    float spotLightPosRange[4]{0.0f, 5.0f, 6.0f, 25.0f};      ///< Posición (xyz) y alcance (w) de la luz focal.
    float spotLightDirInner[4]{0.0f, -0.35f, -0.94f, 0.94f};  ///< Dirección unitaria (xyz) y coseno del cono interior (w).
    float spotLightColorOuter[4]{1.0f, 0.96f, 0.88f, 0.85f};  ///< Color RGB y coseno del cono exterior (w) de la luz focal.
    float spotLightIntensity{0.0f};                            ///< Intensidad de la luz focal (0 = apagada).
    uint32_t spotLightPad[3]{0, 0, 0};                         ///< Alineación a 16 bytes para `areaLightPosRadius`.
    float areaLightPosRadius[4]{0.0f, 4.0f, 2.0f, 0.0f};       ///< Posición (xyz) y radio esférico (w) de la luz de área.
    float areaLightColorIntensity[4]{1.0f, 0.95f, 0.88f, 0.0f}; ///< Color RGB e intensidad (w) de la luz de área.
    float extraSpotPosRange[MAX_EXTRA_SPOT_LIGHTS][4]{};       ///< Posición (xyz) y alcance (w) de focos extra.
    float extraSpotDirInner[MAX_EXTRA_SPOT_LIGHTS][4]{};       ///< Dirección unitaria (xyz) y cos interno (w) de focos extra.
    float extraSpotColorOuter[MAX_EXTRA_SPOT_LIGHTS][4]{};     ///< Color RGB y cos externo (w) de focos extra.
    float extraSpotIntensity[MAX_EXTRA_SPOT_LIGHTS]{0.0f, 0.0f}; ///< Intensidad de focos extra (0 = apagado).
    uint32_t extraSpotPad[2]{0u, 0u};                          ///< Relleno exacto a 512 bytes (múltiplo de 256 B).

    /** @brief Desactiva todas las luces puntuales del bloque. */
    void ClearPointLights() noexcept { activePointLights = 0; }

    /** @brief Desactiva todas las luces focales del bloque (principal y extras). */
    void ClearSpotLight() noexcept {
        spotLightIntensity = 0.0f;
        for (uint32_t i = 0u; i < MAX_EXTRA_SPOT_LIGHTS; ++i) {
            extraSpotIntensity[i] = 0.0f;
        }
    }

    /** @brief Alias explícito para desactivar las 3 luces focales del bloque. */
    void ClearAllSpotLights() noexcept { ClearSpotLight(); }

    /**
     * @brief Configura una luz focal por índice (0 = principal, 1..2 = adicionales).
     * @param index Índice de foco en [0, MAX_SPOT_LIGHTS).
     * @param pos Posición de la fuente en espacio mundo.
     * @param dir Dirección de apunte de la luz.
     * @param color Color RGB lineal.
     * @param intensity Intensidad luminosa.
     * @param range Alcance máximo en metros.
     * @param cosInnerCutoff Coseno del ángulo interior de penumbra.
     * @param cosOuterCutoff Coseno del ángulo exterior de corte.
     */
    void SetSpotLightAt(uint32_t index,
                        const Point3D& pos,
                        const Point3D& dir,
                        const Point3D& color,
                        float intensity,
                        float range = 28.0f,
                        float cosInnerCutoff = 0.94f,
                        float cosOuterCutoff = 0.84f) noexcept {
        if (index == 0u) {
            SetSpotLight(pos, dir, color, intensity, range, cosInnerCutoff, cosOuterCutoff);
            return;
        }
        const uint32_t e = index - 1u;
        if (e >= MAX_EXTRA_SPOT_LIGHTS) return;
        const Point3D n = dir.Normalized();
        extraSpotPosRange[e][0] = pos.x;
        extraSpotPosRange[e][1] = pos.y;
        extraSpotPosRange[e][2] = pos.z;
        extraSpotPosRange[e][3] = range;
        extraSpotDirInner[e][0] = n.x;
        extraSpotDirInner[e][1] = n.y;
        extraSpotDirInner[e][2] = n.z;
        extraSpotDirInner[e][3] = cosInnerCutoff;
        extraSpotColorOuter[e][0] = color.x;
        extraSpotColorOuter[e][1] = color.y;
        extraSpotColorOuter[e][2] = color.z;
        extraSpotColorOuter[e][3] = cosOuterCutoff;
        extraSpotIntensity[e] = intensity;
    }

    /** @brief Desactiva la luz de área esférica del bloque. */
    void ClearAreaLight() noexcept {
        areaLightPosRadius[3] = 0.0f;
        areaLightColorIntensity[3] = 0.0f;
    }

    /**
     * @brief Configura la luz de área esférica mediante punto representativo.
     * @param pos Posición del centro de la esfera emisora.
     * @param sphereRadius Radio de la esfera en metros.
     * @param color Color RGB lineal.
     * @param intensity Intensidad luminosa.
     */
    void SetSphereAreaLight(const Point3D& pos,
                            float sphereRadius,
                            const Point3D& color,
                            float intensity) noexcept {
        areaLightPosRadius[0] = pos.x;
        areaLightPosRadius[1] = pos.y;
        areaLightPosRadius[2] = pos.z;
        areaLightPosRadius[3] = (sphereRadius > 0.0f) ? sphereRadius : 0.0f;
        areaLightColorIntensity[0] = color.x;
        areaLightColorIntensity[1] = color.y;
        areaLightColorIntensity[2] = color.z;
        areaLightColorIntensity[3] = (intensity > 0.0f) ? intensity : 0.0f;
    }

    /**
     * @brief Configura los parámetros de la luz focal (spot light).
     * @param pos Posición de la fuente en espacio mundo.
     * @param dir Dirección de apunte de la luz.
     * @param color Color RGB lineal.
     * @param intensity Intensidad luminosa.
     * @param range Alcance máximo en metros.
     * @param cosInnerCutoff Coseno del ángulo interior de penumbra.
     * @param cosOuterCutoff Coseno del ángulo exterior de corte.
     */
    void SetSpotLight(const Point3D& pos,
                      const Point3D& dir,
                      const Point3D& color,
                      float intensity,
                      float range = 28.0f,
                      float cosInnerCutoff = 0.94f,
                      float cosOuterCutoff = 0.84f) noexcept {
        const Point3D n = dir.Normalized();
        spotLightPosRange[0] = pos.x;
        spotLightPosRange[1] = pos.y;
        spotLightPosRange[2] = pos.z;
        spotLightPosRange[3] = range;
        spotLightDirInner[0] = n.x;
        spotLightDirInner[1] = n.y;
        spotLightDirInner[2] = n.z;
        spotLightDirInner[3] = cosInnerCutoff;
        spotLightColorOuter[0] = color.x;
        spotLightColorOuter[1] = color.y;
        spotLightColorOuter[2] = color.z;
        spotLightColorOuter[3] = cosOuterCutoff;
        spotLightIntensity = intensity;
    }

    /**
     * @brief Agrega una luz puntual al bloque si hay espacio disponible.
     * @param pos Posición en espacio mundo.
     * @param radius Radio de atenuación en metros.
     * @param color Color RGB lineal.
     * @param intensity Intensidad luminosa.
     * @return true si se agregó; false si se alcanzó `MAX_POINT_LIGHTS`.
     */
    bool AddPointLight(const Point3D& pos, float radius, const Point3D& color, float intensity) noexcept {
        if (activePointLights >= MAX_POINT_LIGHTS) return false;
        const uint32_t i = activePointLights++;
        pointLightPosRadius[i][0] = pos.x;
        pointLightPosRadius[i][1] = pos.y;
        pointLightPosRadius[i][2] = pos.z;
        pointLightPosRadius[i][3] = radius;
        pointLightColorIntensity[i][0] = color.x;
        pointLightColorIntensity[i][1] = color.y;
        pointLightColorIntensity[i][2] = color.z;
        pointLightColorIntensity[i][3] = intensity;
        return true;
    }

    /**
     * @brief Configura la luz direccional principal del bloque.
     * @param dir Dirección hacia la fuente de luz.
     * @param color Color RGB lineal.
     * @param shininess Exponente de brillo especular por defecto.
     */
    void SetDirectionalLight(const Point3D& dir, const Point3D& color, float shininess = 32.0f) noexcept {
        const Point3D n = dir.Normalized();
        dirLightDir[0] = n.x;
        dirLightDir[1] = n.y;
        dirLightDir[2] = n.z;
        dirLightDir[3] = 1.0f;
        dirLightColor[0] = color.x;
        dirLightColor[1] = color.y;
        dirLightColor[2] = color.z;
        dirLightColor[3] = shininess;
    }
};
static_assert(alignof(LightBlockUBO) == 256, "LightBlockUBO debe alinearse a 256B para Latte GX2");
static_assert(sizeof(LightBlockUBO) == 512, "LightBlockUBO debe medir exactamente 512B");
static_assert((sizeof(LightBlockUBO) % 256) == 0, "LightBlockUBO debe ser multiplo de 256B");

using MaterialHandle = ResourceHandle<MaterialPropertyBlock>; ///< Handle generacional a un material registrado.

/**
 * @brief Registro generacional sin mutex en ruta caliente para materiales y luces.
 */
class MaterialRegistry {
public:
    static constexpr size_t MAX_MATERIALS = 128; ///< Capacidad máxima de materiales simultáneos.

    /** @brief Obtiene la instancia singleton del registro de materiales. @return Referencia única a MaterialRegistry. */
    static MaterialRegistry& Instance() noexcept;

    MaterialRegistry(const MaterialRegistry&) = delete;
    MaterialRegistry& operator=(const MaterialRegistry&) = delete;
    MaterialRegistry(MaterialRegistry&&) = delete;
    MaterialRegistry& operator=(MaterialRegistry&&) = delete;

    /**
     * @brief Crea un nuevo material en el registro a partir de un descriptor.
     * @param desc Propiedades iniciales del material.
     * @return Handle generacional válido o inválido si el registro está lleno.
     */
    [[nodiscard]] MaterialHandle CreateMaterial(const MaterialPropertyBlock& desc) noexcept;

    /**
     * @brief Obtiene un puntero mutable al material asociado al handle.
     * @param handle Handle generacional del material.
     * @return Puntero a `MaterialPropertyBlock` o `nullptr` si el handle es inválido.
     */
    [[nodiscard]] MaterialPropertyBlock* GetMaterial(MaterialHandle handle) noexcept;

    /**
     * @brief Obtiene un puntero constante al material asociado al handle.
     * @param handle Handle generacional del material.
     * @return Puntero constante a `MaterialPropertyBlock` o `nullptr` si el handle es inválido.
     */
    [[nodiscard]] const MaterialPropertyBlock* GetMaterial(MaterialHandle handle) const noexcept;

    /**
     * @brief Libera el slot del material indicado invalidando handles previos.
     * @param handle Handle generacional del material a destruir.
     */
    void DestroyMaterial(MaterialHandle handle) noexcept;

    /** @brief Elimina todos los materiales activos del registro. */
    void Clear() noexcept;

    /** @brief Obtiene el bloque de luces activo mutable. @return Referencia a `LightBlockUBO`. */
    [[nodiscard]] LightBlockUBO& GetActiveLightBlock() noexcept { return m_lightBlock; }
    /** @brief Obtiene el bloque de luces activo constante. @return Referencia constante a `LightBlockUBO`. */
    [[nodiscard]] const LightBlockUBO& GetActiveLightBlock() const noexcept { return m_lightBlock; }

    /** @brief Obtiene la cantidad de materiales activos en el registro. @return Número de materiales activos. */
    [[nodiscard]] size_t GetActiveCount() const noexcept { return m_activeCount; }

private:
    MaterialRegistry() noexcept = default;
    ~MaterialRegistry() noexcept = default;

    struct Slot {
        MaterialPropertyBlock data{};
        uint16_t generation{1};
        bool active{false};
    };

    std::array<Slot, MAX_MATERIALS> m_slots{};
    size_t m_activeCount{0};
    LightBlockUBO m_lightBlock{};
};

} // namespace Neleo
