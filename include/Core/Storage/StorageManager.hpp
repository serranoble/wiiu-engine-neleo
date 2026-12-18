#pragma once

/**
 * @file StorageManager.hpp
 * @ingroup engine_core
 * @brief Declaraciones públicas de StorageManager.
 */

#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
#include <cstddef>

namespace Neleo {

/**
 * @brief Capa de Abstracción de Almacenamiento (SAL) y Sistema de Archivos Virtual (VFS).
 *
 * Centraliza la resolución de rutas de guardado, desacopla el motor del silicio específico
 * (Wii U SD/MLC, PC Windows/Linux) e implementa el patrón "Shadow Copying"
 * de salvaguarda atómica para prevenir corrupción de datos.
 */
class StorageManager {
public:
    StorageManager() = delete;

    /**
     * @brief Configura el nombre de la carpeta de aplicación para rutas de guardado.
     * @param folderName Nombre de la carpeta de aplicación.
     */
    static void SetAppFolderName(std::string_view folderName) noexcept;

    /// @brief Inicializa el subsistema de almacenamiento y asegura el directorio raíz.
    static void Initialize();

    /// @brief Finaliza el subsistema de almacenamiento esperando tareas pendientes.
    static void Shutdown();

    /// @brief Indica si StorageManager fue inicializado.
    /// @return true si Initialize() se ejecutó correctamente.
    [[nodiscard]] static bool IsInitialized() noexcept;

    // Prefijos de montaje lógicos canónicos
    static constexpr std::string_view VFS_PREFIX_SAVE = "save:/";       ///< Prefijo lógico para el espacio de guardado.
    static constexpr std::string_view VFS_PREFIX_CONTENT = "content:/"; ///< Prefijo lógico para contenido de solo lectura.

    /**
     * @brief Resuelve una ruta lógica ("save:/config.ini") o relativa a la ruta física de guardado.
     * Retorna std::string (para uso fuera del bucle caliente a 60 FPS).
     */
    [[nodiscard]] static std::string ResolveSavePath(std::string_view relativePath);

    /**
     * @brief Versión de resolución de ruta en búfer de pila (0 alocaciones dinámicas).
     * @return true si la ruta cupo en el búfer; false si se truncó.
     */
    static bool ResolveSavePath(std::string_view relativePath, char* outBuf, size_t maxLen) noexcept;

    /**
     * @brief Retorna la raíz física del directorio de guardado para la plataforma activa.
     */
    [[nodiscard]] static const char* GetSaveRoot() noexcept;

    /**
     * @brief Asegura que la jerarquía de directorios de una ruta exista en disco.
     */
    static bool EnsureDirectoryExists(std::string_view fullPath);

    /**
     * @brief Comprueba si un archivo existe en el espacio de guardado.
     */
    [[nodiscard]] static bool SaveFileExists(std::string_view relativePath);

    /**
     * @brief Patrón de salvaguarda atómica (Shadow Copying).
     * Escribe a `<path>.tmp`, sincroniza búferes a disco (fflush/fsync) y renombra atómicamente.
     * @param relativePath Ruta lógica o relativa del archivo de guardado.
     * @param data Puntero a los datos a escribir.
     * @param size Tamaño en bytes de los datos.
     * @return true si el guardado atómico fue exitoso.
     */
    static bool SaveFileAtomic(std::string_view relativePath, const void* data, size_t size);

    /**
     * @brief Versión de conveniencia para cadenas de texto (ej. INI, texto estructurado).
     */
    static bool SaveStringAtomic(std::string_view relativePath, std::string_view content);

    /**
     * @brief Carga completa de un archivo de guardado a un búfer en memoria.
     */
    static bool LoadSaveFile(std::string_view relativePath, std::vector<uint8_t>& outBuffer);

    /**
     * @brief [OPT-398] Guarda datos de forma atomica con envoltura criptografica HMAC-SHA256.
     */
    static bool SaveFileVerifiedAtomic(std::string_view relativePath, const void* data, size_t size,
                                       std::string_view hmacKey = DEFAULT_SAVE_HMAC_KEY);

    /**
     * @brief [OPT-398] Carga y valida integridad HMAC-SHA256 en tiempo constante.
     */
    static bool LoadSaveFileVerified(std::string_view relativePath, std::vector<uint8_t>& outPayload,
                                     std::string_view hmacKey = DEFAULT_SAVE_HMAC_KEY);

    /**
     * @brief [OPT-397] Despacha un guardado no bloqueante a Core 2 usando doble bufer ping-pong.
     * @return true si el trabajo fue aceptado en una ranura libre; false si ambos buferes estan ocupados.
     */
    static bool SaveFileAsync(std::string_view relativePath, const void* data, size_t size,
                              bool signWithHmac = false,
                              std::string_view hmacKey = DEFAULT_SAVE_HMAC_KEY);

    /**
     * @brief Indica si hay un guardado asíncrono en curso.
     * @return true si existe una operación asíncrona pendiente.
     */
    [[nodiscard]] static bool IsAsyncSavePending() noexcept;

    /** @brief Espera de forma bloqueante a que finalicen todos los guardados asíncronos pendientes. */
    static void WaitForAsyncSaves() noexcept;

    /**
     * @brief Consulta si el último guardado asíncrono finalizó con éxito.
     * @return true si la última operación asíncrona fue exitosa.
     */
    [[nodiscard]] static bool GetLastAsyncSaveSuccess() noexcept;

    /// @brief Clave HMAC-SHA256 por defecto para verificación de integridad de archivos de guardado.
    static constexpr std::string_view DEFAULT_SAVE_HMAC_KEY = "WiiU_Engine_C++20_SaveIntegrity_v1";

private:
    static bool s_initialized;
    static char s_saveRoot[256];
};

} // namespace Neleo
