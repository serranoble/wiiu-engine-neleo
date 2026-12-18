#pragma once

/**
 * @file CVarRegistry.hpp
 * @ingroup engine_core
 * @brief Registro de variables de consola (CVars) tipadas sin asignaciones dinámicas.
 */

#include "Core/StackString.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Neleo {

class EngineConfig;

namespace Diagnostics {
class CoreSelfTest;
}

/// @brief Tipos de datos soportados por una variable de consola (CVar).
enum class CVarType : uint8_t {
    Bool = 0, ///< Valor booleano (true/false).
    Int,      ///< Entero de 32 bits con signo.
    Float,    ///< Número de punto flotante de 32 bits.
    String    ///< Cadena de texto de longitud fija.
};

/**
 * @brief Callback invocado cuando cambia el valor de una CVar.
 * @param name Nombre de la CVar modificada.
 * @param userData Puntero opaco de usuario registrado con la CVar.
 */
using CVarChangeCallback = void (*)(std::string_view name, void* userData);

/**
 * @brief Entrada individual del registro de Console Variables (CVar).
 * Almacenamiento contiguo sin asignaciones dinámicas con respaldo de valor por defecto y límites.
 */
struct CVarEntry {
    StackString<48> name{};             ///< Nombre único de la variable de consola.
    StackString<96> description{};      ///< Descripción breve de la variable.
    uint32_t nameHash{0};               ///< Hash FNV-1a de 32 bits del nombre.
    CVarType type{CVarType::Float};     ///< Tipo de dato almacenado.

    /// @brief Valor actual para tipos escalares (bool, int32_t, float).
    union {
        bool b;    ///< Valor booleano actual.
        int32_t i; ///< Valor entero actual.
        float f;   ///< Valor flotante actual.
    } value{};

    /// @brief Valor por defecto para tipos escalares (bool, int32_t, float).
    union {
        bool b;    ///< Valor booleano por defecto.
        int32_t i; ///< Valor entero por defecto.
        float f;   ///< Valor flotante por defecto.
    } defaultValue{};

    StackString<64> strValue{};         ///< Valor actual cuando type == CVarType::String.
    StackString<64> defaultStrValue{};  ///< Valor por defecto cuando type == CVarType::String.

    float minVal{-1.0e9f};              ///< Límite inferior para tipo Float.
    float maxVal{1.0e9f};               ///< Límite superior para tipo Float.
    int32_t minInt{-2147483647};        ///< Límite inferior para tipo Int.
    int32_t maxInt{2147483647};         ///< Límite superior para tipo Int.
    bool hasRange{false};               ///< Indica si se aplican límites mínimo y máximo.
    bool inUse{false};                  ///< Indica si la ranura está ocupada.

    CVarChangeCallback onChanged{nullptr}; ///< Callback opcional ejecutado al modificar el valor.
    void* userData{nullptr};               ///< Puntero opaco pasado al callback onChanged.
};

/**
 * @brief Registro dinámico de Console Variables (CVars) y procesador de comandos in-game.
 *
 * - Cero asignaciones dinámicas en consulta, modificación y ejecución de comandos.
 * - Búsqueda por hash FNV-1a de 32 bits sobre arreglo plano en memoria estática.
 * - Soporta comandos textuales: `"get <var>"`, `"set <var> <val>"`, `"toggle <var>"`, `"reset <var>"`, `"list"`.
 */
class CVarRegistry {
public:
    static constexpr size_t MAX_CVARS = 64; ///< Capacidad máxima de CVars registradas.

    /**
     * @brief Obtiene la instancia singleton del registro de CVars.
     * @return Referencia a la instancia única de CVarRegistry.
     */
    static CVarRegistry& Instance() noexcept;

    CVarRegistry(const CVarRegistry&) = delete;
    CVarRegistry& operator=(const CVarRegistry&) = delete;
    CVarRegistry(CVarRegistry&&) = delete;
    CVarRegistry& operator=(CVarRegistry&&) = delete;

    /// @brief Elimina todas las CVars registradas y reinicia el contador.
    void Clear() noexcept;

    /// @brief Registra el conjunto estándar de CVars del motor.
    void RegisterDefaultEngineCVars() noexcept;

    /**
     * @brief Vincula el registro de CVars con una instancia de EngineConfig para sincronización bidireccional.
     * @param config Instancia de configuración del motor a vincular.
     */
    void BindEngineConfig(EngineConfig& config) noexcept;

    /// @brief Desvincula la instancia de EngineConfig previamente enlazada.
    void UnbindEngineConfig() noexcept;

    /**
     * @brief Registra una CVar de tipo booleano.
     * @param name Nombre único de la variable.
     * @param defaultVal Valor inicial por defecto.
     * @param description Descripción opcional.
     * @param cb Callback opcional al cambiar de valor.
     * @param userData Puntero opaco para el callback.
     * @return Puntero a la entrada registrada, o nullptr si el registro está lleno.
     */
    CVarEntry* RegisterBool(std::string_view name, bool defaultVal,
                            std::string_view description = "",
                            CVarChangeCallback cb = nullptr, void* userData = nullptr) noexcept;

    /**
     * @brief Registra una CVar de tipo entero con rango opcional.
     * @param name Nombre único de la variable.
     * @param defaultVal Valor inicial por defecto.
     * @param minVal Valor mínimo permitido.
     * @param maxVal Valor máximo permitido.
     * @param description Descripción opcional.
     * @param cb Callback opcional al cambiar de valor.
     * @param userData Puntero opaco para el callback.
     * @return Puntero a la entrada registrada, o nullptr si el registro está lleno.
     */
    CVarEntry* RegisterInt(std::string_view name, int32_t defaultVal,
                           int32_t minVal = -2147483647, int32_t maxVal = 2147483647,
                           std::string_view description = "",
                           CVarChangeCallback cb = nullptr, void* userData = nullptr) noexcept;

    /**
     * @brief Registra una CVar de tipo flotante con rango opcional.
     * @param name Nombre único de la variable.
     * @param defaultVal Valor inicial por defecto.
     * @param minVal Valor mínimo permitido.
     * @param maxVal Valor máximo permitido.
     * @param description Descripción opcional.
     * @param cb Callback opcional al cambiar de valor.
     * @param userData Puntero opaco para el callback.
     * @return Puntero a la entrada registrada, o nullptr si el registro está lleno.
     */
    CVarEntry* RegisterFloat(std::string_view name, float defaultVal,
                             float minVal = -1.0e9f, float maxVal = 1.0e9f,
                             std::string_view description = "",
                             CVarChangeCallback cb = nullptr, void* userData = nullptr) noexcept;

    /**
     * @brief Registra una CVar de tipo cadena de texto.
     * @param name Nombre único de la variable.
     * @param defaultVal Valor inicial por defecto.
     * @param description Descripción opcional.
     * @param cb Callback opcional al cambiar de valor.
     * @param userData Puntero opaco para el callback.
     * @return Puntero a la entrada registrada, o nullptr si el registro está lleno.
     */
    CVarEntry* RegisterString(std::string_view name, std::string_view defaultVal,
                              std::string_view description = "",
                              CVarChangeCallback cb = nullptr, void* userData = nullptr) noexcept;

    /**
     * @brief Busca una CVar por nombre (mutable).
     * @param name Nombre de la CVar.
     * @return Puntero a la entrada si existe, o nullptr.
     */
    [[nodiscard]] CVarEntry* Find(std::string_view name) noexcept;

    /**
     * @brief Busca una CVar por nombre (constante).
     * @param name Nombre de la CVar.
     * @return Puntero constante a la entrada si existe, o nullptr.
     */
    [[nodiscard]] const CVarEntry* Find(std::string_view name) const noexcept;

    /**
     * @brief Obtiene el valor booleano de una CVar o un valor de respaldo.
     * @param name Nombre de la CVar.
     * @param fallback Valor devuelto si no existe o no es booleana.
     * @return Valor booleano actual o fallback.
     */
    [[nodiscard]] bool GetBool(std::string_view name, bool fallback = false) const noexcept;

    /**
     * @brief Obtiene el valor entero de una CVar o un valor de respaldo.
     * @param name Nombre de la CVar.
     * @param fallback Valor devuelto si no existe o no es entera.
     * @return Valor entero actual o fallback.
     */
    [[nodiscard]] int32_t GetInt(std::string_view name, int32_t fallback = 0) const noexcept;

    /**
     * @brief Obtiene el valor flotante de una CVar o un valor de respaldo.
     * @param name Nombre de la CVar.
     * @param fallback Valor devuelto si no existe o no es flotante.
     * @return Valor flotante actual o fallback.
     */
    [[nodiscard]] float GetFloat(std::string_view name, float fallback = 0.0f) const noexcept;

    /**
     * @brief Obtiene el valor de texto de una CVar o un valor de respaldo.
     * @param name Nombre de la CVar.
     * @param fallback Valor devuelto si no existe o no es cadena.
     * @return Vista de cadena actual o fallback.
     */
    [[nodiscard]] std::string_view GetString(std::string_view name, std::string_view fallback = "") const noexcept;

    /**
     * @brief Asigna un nuevo valor booleano a una CVar existente.
     * @param name Nombre de la CVar.
     * @param val Nuevo valor booleano.
     * @return true si se actualizó correctamente.
     */
    bool SetBool(std::string_view name, bool val) noexcept;

    /**
     * @brief Asigna un nuevo valor entero a una CVar existente respetando sus límites.
     * @param name Nombre de la CVar.
     * @param val Nuevo valor entero.
     * @return true si se actualizó correctamente.
     */
    bool SetInt(std::string_view name, int32_t val) noexcept;

    /**
     * @brief Asigna un nuevo valor flotante a una CVar existente respetando sus límites.
     * @param name Nombre de la CVar.
     * @param val Nuevo valor flotante.
     * @return true si se actualizó correctamente.
     */
    bool SetFloat(std::string_view name, float val) noexcept;

    /**
     * @brief Asigna un nuevo valor de texto a una CVar existente.
     * @param name Nombre de la CVar.
     * @param val Nuevo valor de texto.
     * @return true si se actualizó correctamente.
     */
    bool SetString(std::string_view name, std::string_view val) noexcept;

    /**
     * @brief Restaura una CVar a su valor por defecto.
     * @param name Nombre de la CVar.
     * @return true si la CVar existía y fue restaurada.
     */
    bool Reset(std::string_view name) noexcept;

    /// @brief Restaura todas las CVars registradas a sus valores por defecto.
    void ResetAll() noexcept;

    /**
     * @brief Ejecuta un comando de consola ("set r.shadows 1", "toggle r.earlyz", "get phys.gravity").
     * @param commandLine Línea de comando a interpretar.
     * @param outResponse Búfer en pila donde se escribe la respuesta del comando.
     * @return true si el comando se ejecutó con éxito.
     */
    bool ExecuteCommand(std::string_view commandLine, StackString<256>& outResponse) noexcept;

    /// @brief Devuelve la cantidad de CVars registradas actualmente.
    /// @return Número de entradas activas.
    [[nodiscard]] size_t GetCount() const noexcept { return m_count; }

    /**
     * @brief Obtiene una entrada de CVar por su índice lineal.
     * @param index Índice en el rango [0, GetCount()).
     * @return Puntero constante a la entrada, o nullptr si está fuera de rango.
     */
    [[nodiscard]] const CVarEntry* GetByIndex(size_t index) const noexcept {
        return (index < m_count) ? &m_entries[index] : nullptr;
    }

    /**
     * @brief Calcula el hash FNV-1a de 32 bits de un nombre de CVar.
     * @param s Cadena de entrada.
     * @return Valor hash de 32 bits.
     */
    [[nodiscard]] static constexpr uint32_t HashName(std::string_view s) noexcept {
        uint32_t h = 2166136261u;
        for (char c : s) {
            h ^= static_cast<uint8_t>(c);
            h *= 16777619u;
        }
        return h;
    }

private:
    friend class Diagnostics::CoreSelfTest;

    CVarRegistry() noexcept = default;
    ~CVarRegistry() noexcept = default;

    CVarEntry* AllocateOrFind(std::string_view name, CVarType type, std::string_view description,
                              CVarChangeCallback cb, void* userData) noexcept;

    static void OnSysTierCVarChanged(std::string_view name, void* userData);
    static void OnEngineConfigChanged(const EngineConfig& cfg, void* userData);

    std::array<CVarEntry, MAX_CVARS> m_entries{};
    size_t m_count{0};
    EngineConfig* m_boundConfig{nullptr};
    uint32_t m_configObserverId{0};
    bool m_syncingTier{false};
};

} // namespace Neleo
