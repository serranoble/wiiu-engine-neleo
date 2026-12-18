#pragma once

/**
 * @file LocalizationManager.hpp
 * @ingroup engine_core
 * @brief Gestor de localización e idiomas con tablas de texto sin asignaciones en caliente.
 */

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Neleo {

/**
 * @brief Hash FNV-1a de 64 bits evaluable en tiempo de compilación para claves de localización.
 * @param key Clave textual de localización.
 * @return Hash de 64 bits distinto de cero.
 */
[[nodiscard]] constexpr uint64_t HashLocKey(std::string_view key) noexcept {
    uint64_t hash = 14695981039346656037ULL;
    for (const char c : key) {
        hash ^= static_cast<uint64_t>(static_cast<unsigned char>(c));
        hash *= 1099511628211ULL;
    }
    return (hash == 0ULL) ? 1ULL : hash;
}

/**
 * @brief Variante consteval (C++20) que garantiza cálculo en tiempo de compilación incluso en -O0.
 * @param key Clave textual literal.
 * @return Hash de 64 bits calculado en compilación.
 */
[[nodiscard]] consteval uint64_t HashLocKeyLiteral(std::string_view key) noexcept {
    return HashLocKey(key);
}

/**
 * @brief Descriptor de un idioma registrado en el manifiesto (assets/lang/languages.cfg).
 */
struct LanguageDescriptor {
    char code[16]{};        ///< Código ISO corto del idioma (ej. "es", "en", "fr").
    char displayName[48]{}; ///< Nombre visible en UI (ej. "ESPANOL", "ENGLISH").
    char virtualPath[96]{}; ///< Ruta virtual VFS del archivo de idioma (ej. "content:/lang/es.lang").
};

/**
 * @brief Tabla de traducción autocontenida y Zero-Alloc en consulta (O(1) open addressing).
 *
 * Almacena todas las cadenas terminadas en '\0' dentro de un buffer plano contiguo,
 * garantizando 0 alocaciones dinámicas durante el renderizado a 60 FPS.
 */
class LocalizationTable {
public:
    static constexpr size_t HASH_TABLE_CAPACITY  = 1024u;  ///< Capacidad de la tabla hash (potencia de 2).
    static constexpr size_t TEXT_BUFFER_CAPACITY = 32768u; ///< Capacidad del búfer contiguo de textos en bytes.

    /// @brief Construye una tabla de localización vacía.
    LocalizationTable() noexcept = default;
    LocalizationTable(const LocalizationTable&) = delete;
    LocalizationTable& operator=(const LocalizationTable&) = delete;
    LocalizationTable(LocalizationTable&&) = delete;
    LocalizationTable& operator=(LocalizationTable&&) = delete;

    /// @brief Vacía todas las entradas y reinicia el búfer de texto.
    void Clear() noexcept;

    /**
     * @brief Parsea un archivo de texto plano formato `clave=valor` (comentarios `#` o `;`).
     * @param content Vista sobre el contenido completo del archivo en memoria.
     * @return Número de entradas válidas cargadas.
     */
    size_t ParseFromMemory(std::string_view content) noexcept;

    /**
     * @brief Inserta o actualiza una entrada individual.
     * @param key Clave de localización.
     * @param value Texto traducido asociado.
     * @return true si se insertó o actualizó correctamente.
     */
    bool Insert(std::string_view key, std::string_view value) noexcept;

    /**
     * @brief Busca una cadena C terminada en nulo por hash de clave.
     * @param keyHash Hash FNV-1a de 64 bits de la clave.
     * @param outLength Puntero opcional para recibir la longitud en bytes.
     * @return Puntero a la cadena traducida, o nullptr si no existe.
     */
    [[nodiscard]] const char* FindCStr(uint64_t keyHash, size_t* outLength = nullptr) const noexcept;

    /**
     * @brief Busca una vista de cadena por hash de clave.
     * @param keyHash Hash FNV-1a de 64 bits de la clave.
     * @return std::string_view con la traducción, o vista vacía si no existe.
     */
    [[nodiscard]] std::string_view Find(uint64_t keyHash) const noexcept;

    /// @brief Devuelve el número de entradas almacenadas en la tabla.
    /// @return Cantidad de entradas en la tabla.
    [[nodiscard]] size_t GetEntryCount() const noexcept { return m_entryCount; }
    /// @brief Devuelve los bytes ocupados en el búfer de texto.
    /// @return Bytes utilizados en el búfer.
    [[nodiscard]] size_t GetTextBytesUsed() const noexcept { return m_textUsed; }
    /// @brief Indica si la tabla no contiene entradas.
    /// @return true si la tabla está vacía.
    [[nodiscard]] bool IsEmpty() const noexcept { return m_entryCount == 0u; }

private:
    struct EntrySlot {
        uint64_t hash{0ULL};
        uint32_t offset{0u};
        uint16_t length{0u};
        uint16_t reserved{0u};
    };

    std::array<EntrySlot, HASH_TABLE_CAPACITY> m_slots{};
    std::array<char, TEXT_BUFFER_CAPACITY> m_textBuffer{};
    size_t m_entryCount{0u};
    size_t m_textUsed{0u};
};

/**
 * @brief Callback invocado al cambiar el idioma activo.
 * @param newLanguageCode Código ISO del nuevo idioma activo.
 * @param userData Puntero opaco de usuario registrado.
 */
using LanguageChangeCallback = void(*)(std::string_view newLanguageCode, void* userData);

/**
 * @brief Gestor central de localización (i18n) del motor en engine_core.
 *
 * - Carga archivos de idioma vía VirtualFileSystem (`content:/lang/<code>.lang`).
 * - Mantiene un catálogo fallback (`"es"`) para que nunca exista una cadena vacía o nula.
 * - Soporta registro dinámico de nuevos idiomas desde `content:/lang/languages.cfg`.
 * - Notifica cambios a escenas y modales activos mediante observadores pasivos sin asignaciones.
 */
class LocalizationManager {
public:
    static constexpr size_t MAX_LANGUAGES = 16u;                    ///< Máximo de idiomas registrables.
    static constexpr size_t MAX_OBSERVERS = 16u;                    ///< Máximo de observadores de cambio de idioma.
    static constexpr std::string_view DEFAULT_FALLBACK_LANG = "es"; ///< Idioma de respaldo por defecto.

    /// @brief Obtiene la instancia singleton del gestor de localización.
    /// @return Referencia a la instancia única de LocalizationManager.
    static LocalizationManager& Instance() noexcept {
        static LocalizationManager instance;
        return instance;
    }

    LocalizationManager(const LocalizationManager&) = delete;
    LocalizationManager& operator=(const LocalizationManager&) = delete;
    LocalizationManager(LocalizationManager&&) = delete;
    LocalizationManager& operator=(LocalizationManager&&) = delete;

    /**
     * @brief Inicializa el subsistema, carga el manifiesto de idiomas y activa el idioma solicitado.
     * @param initialLanguage Código ISO del idioma inicial.
     * @return true si se inicializó correctamente.
     */
    bool Initialize(std::string_view initialLanguage = DEFAULT_FALLBACK_LANG) noexcept;

    /**
     * @brief Libera tablas y observadores de forma determinista antes de Engine::Shutdown().
     */
    void Shutdown() noexcept;

    /**
     * @brief Carga el manifiesto de idiomas disponibles (formato: `codigo|NOMBRE|content:/lang/codigo.lang`).
     * @param manifestVirtualPath Ruta VFS del manifiesto.
     * @return true si el manifiesto se cargó correctamente.
     */
    bool LoadLanguageManifest(std::string_view manifestVirtualPath = "content:/lang/languages.cfg") noexcept;

    /**
     * @brief Registra un idioma manualmente.
     * @param code Código ISO corto del idioma.
     * @param displayName Nombre legible para interfaz.
     * @param virtualPath Ruta VFS al archivo de traducciones.
     * @return true si se registró correctamente.
     */
    bool RegisterLanguage(std::string_view code,
                          std::string_view displayName,
                          std::string_view virtualPath) noexcept;

    /**
     * @brief Cambia el idioma activo en caliente y notifica a los observadores registrados.
     * @param code Código ISO del idioma a activar.
     * @return true si el idioma existía y se activó.
     */
    bool SetLanguage(std::string_view code) noexcept;

    /**
     * @brief Avanza cíclicamente al siguiente idioma registrado.
     * @return true si se cambió al siguiente idioma.
     */
    bool CycleLanguage() noexcept;

    /// @brief Devuelve el código ISO del idioma activo.
    /// @return Vista de cadena con el código ISO del idioma.
    [[nodiscard]] std::string_view GetCurrentLanguageCode() const noexcept;
    /// @brief Devuelve el nombre legible del idioma activo.
    /// @return Vista de cadena con el nombre del idioma.
    [[nodiscard]] std::string_view GetCurrentLanguageDisplayName() const noexcept;
    /**
     * @brief Indica si el código proporcionado corresponde al idioma activo.
     * @param code Código ISO a comprobar.
     * @return true si coincide con el idioma activo.
     */
    [[nodiscard]] bool IsCurrentLanguage(std::string_view code) const noexcept;
    /// @brief Devuelve la cantidad de idiomas registrados.
    /// @return Número de idiomas disponibles.
    [[nodiscard]] size_t GetLanguageCount() const noexcept { return m_languageCount; }
    /**
     * @brief Obtiene el descriptor de idioma en el índice indicado.
     * @param index Índice en [0, GetLanguageCount()).
     * @return Puntero constante al descriptor, o nullptr si está fuera de rango.
     */
    [[nodiscard]] const LanguageDescriptor* GetLanguageAt(size_t index) const noexcept;
    /**
     * @brief Indica si un idioma está registrado.
     * @param code Código ISO a consultar.
     * @return true si existe en el registro.
     */
    [[nodiscard]] bool HasLanguage(std::string_view code) const noexcept;

    /**
     * @brief Consulta O(1) sin asignaciones por hash precalculado en tiempo de compilación.
     * @param keyHash Hash FNV-1a de 64 bits de la clave.
     * @param fallback Texto de respaldo si no se encuentra la clave.
     * @return Vista a la cadena traducida o al fallback.
     */
    [[nodiscard]] std::string_view Get(uint64_t keyHash, std::string_view fallback) const noexcept;

    /**
     * @brief Consulta O(1) sin asignaciones calculando el hash en tiempo de ejecución.
     * @param key Clave textual a traducir.
     * @return Vista a la cadena traducida o a la propia clave si no existe.
     */
    [[nodiscard]] std::string_view Get(std::string_view key) const noexcept;

    /**
     * @brief Consulta O(1) sin asignaciones devolviendo puntero terminado en nulo.
     * @param keyHash Hash FNV-1a de 64 bits de la clave.
     * @param fallback Cadena C de respaldo.
     * @return Puntero constante a la cadena traducida o al fallback.
     */
    [[nodiscard]] const char* GetCStr(uint64_t keyHash, const char* fallback) const noexcept;

    /**
     * @brief Consulta O(1) sin asignaciones devolviendo puntero terminado en nulo.
     * @param key Clave textual C a traducir.
     * @return Puntero constante a la cadena traducida o a key si no existe.
     */
    [[nodiscard]] const char* GetCStr(const char* key) const noexcept;

    /**
     * @brief Registra un observador de cambios de idioma.
     * @param cb Función callback a invocar al cambiar el idioma.
     * @param userData Puntero opaco de usuario.
     * @return Identificador del observador, o 0 si no hay ranuras libres.
     */
    uint32_t RegisterChangeCallback(LanguageChangeCallback cb, void* userData) noexcept;

    /**
     * @brief Elimina un observador previamente registrado.
     * @param observerId Identificador devuelto por RegisterChangeCallback().
     */
    void UnregisterChangeCallback(uint32_t observerId) noexcept;

    /// @brief Devuelve el número de entradas en la tabla del idioma activo.
    /// @return Cantidad de entradas del idioma activo.
    [[nodiscard]] size_t GetActiveEntryCount() const noexcept;
    /// @brief Devuelve el número de entradas en la tabla de respaldo.
    /// @return Cantidad de entradas en la tabla de respaldo.
    [[nodiscard]] size_t GetFallbackEntryCount() const noexcept { return m_fallbackTable.GetEntryCount(); }
    /// @brief Indica si el gestor de localización está inicializado.
    /// @return true si el gestor fue inicializado.
    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized; }

    /**
     * @brief Autodiagnóstico aislado sin disparar observadores del singleton vivo.
     * @param outFailureReason Puntero opcional para recibir la causa en caso de fallo.
     * @return true si todas las comprobaciones de integridad pasan.
     */
    [[nodiscard]] static bool VerifyIntegrity(const char** outFailureReason = nullptr) noexcept;

private:
    LocalizationManager() noexcept = default;
    ~LocalizationManager() noexcept = default;

    struct ObserverSlot {
        uint32_t id{0u};
        LanguageChangeCallback callback{nullptr};
        void* userData{nullptr};
    };

    const LanguageDescriptor* FindLanguageDescriptor(std::string_view code) const noexcept;
    bool LoadTableFromVirtualPath(std::string_view virtualPath, LocalizationTable& outTable) noexcept;
    void NotifyObservers() noexcept;

    std::array<LanguageDescriptor, MAX_LANGUAGES> m_languages{};
    size_t m_languageCount{0u};
    size_t m_activeLanguageIndex{0u};

    LocalizationTable m_fallbackTable{};
    LocalizationTable m_activeTable{};
    bool m_activeIsFallback{true};

    std::array<ObserverSlot, MAX_OBSERVERS> m_observers{};
    uint32_t m_nextObserverId{1u};
    bool m_initialized{false};
};

/// @brief Funciones auxiliares de traducción directa.
namespace Loc {

/**
 * @brief Traduce una clave textual devolviendo una vista de cadena.
 * @param key Clave de localización.
 * @return Vista a la cadena traducida.
 */
[[nodiscard]] inline std::string_view Tr(std::string_view key) noexcept {
    return LocalizationManager::Instance().Get(key);
}

/**
 * @brief Traduce una clave textual devolviendo una cadena C terminada en nulo.
 * @param key Clave de localización.
 * @return Puntero constante a la cadena traducida.
 */
[[nodiscard]] inline const char* TrCStr(const char* key) noexcept {
    return LocalizationManager::Instance().GetCStr(key);
}

} // namespace Loc

} // namespace Neleo

/// @brief Macro de traducción O(1) con hash calculado en tiempo de compilación (devuelve std::string_view).
#define NELEO_LOC(keyLiteral) \
    (::Neleo::LocalizationManager::Instance().Get(::Neleo::HashLocKeyLiteral(keyLiteral), (keyLiteral)))

/// @brief Macro de traducción O(1) con hash calculado en tiempo de compilación (devuelve const char*).
#define NELEO_LOC_CSTR(keyLiteral) \
    (::Neleo::LocalizationManager::Instance().GetCStr(::Neleo::HashLocKeyLiteral(keyLiteral), (keyLiteral)))
