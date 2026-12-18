#pragma once

/**
 * @file StorageManager.hpp
 * @ingroup engine_core
 * @brief Capa de abstracción de almacenamiento (SAL) y guardado atómico/asíncrono con HMAC-SHA256.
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
     * @param relativePath Ruta lógica o relativa de entrada.
     * @return Ruta física resuelta en el sistema de archivos.
     */
    [[nodiscard]] static std::string ResolveSavePath(std::string_view relativePath);

    /**
     * @brief Versión de resolución de ruta en búfer de pila (0 alocaciones dinámicas).
     * @param relativePath Ruta lógica o relativa de entrada.
     * @param outBuf Búfer de salida para la ruta física.
     * @param maxLen Capacidad máxima de `outBuf` en bytes.
     * @return true si la ruta cupo en el búfer; false si se truncó.
     */
    static bool ResolveSavePath(std::string_view relativePath, char* outBuf, size_t maxLen) noexcept;

    /**
     * @brief Retorna la raíz física del directorio de guardado para la plataforma activa.
     * @return Cadena constante con la ruta raíz de guardado.
     */
    [[nodiscard]] static const char* GetSaveRoot() noexcept;

    /**
     * @brief Asegura que la jerarquía de directorios de una ruta exista en disco.
     * @param fullPath Ruta completa del archivo o directorio.
     * @return true si la jerarquía existe o se creó correctamente.
     */
    static bool EnsureDirectoryExists(std::string_view fullPath);

    /**
     * @brief Comprueba si un archivo existe en el espacio de guardado.
     * @param relativePath Ruta lógica o relativa del archivo.
     * @return true si el archivo existe y es accesible.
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
     * @param relativePath Ruta lógica o relativa del archivo de guardado.
     * @param content Contenido textual a escribir de forma atómica.
     * @return true si el guardado atómico fue exitoso.
     */
    static bool SaveStringAtomic(std::string_view relativePath, std::string_view content);

    /**
     * @brief Carga completa de un archivo de guardado a un búfer en memoria.
     * @param relativePath Ruta lógica o relativa del archivo a cargar.
     * @param outBuffer Vector de salida donde se almacenan los bytes leídos.
     * @return true si la lectura fue exitosa.
     */
    static bool LoadSaveFile(std::string_view relativePath, std::vector<uint8_t>& outBuffer);

    /**
     * @brief Guarda datos de forma atómica con envoltura criptográfica HMAC-SHA256.
     * @param relativePath Ruta lógica o relativa del archivo de guardado.
     * @param data Puntero a los datos a escribir.
     * @param size Tamaño en bytes de los datos.
     * @param hmacKey Clave secreta HMAC-SHA256 para firmar el archivo.
     * @return true si el guardado firmado fue exitoso.
     */
    static bool SaveFileVerifiedAtomic(std::string_view relativePath, const void* data, size_t size,
                                       std::string_view hmacKey = DEFAULT_SAVE_HMAC_KEY);

    /**
     * @brief Carga y valida integridad HMAC-SHA256 en tiempo constante.
     * @param relativePath Ruta lógica o relativa del archivo a cargar.
     * @param outPayload Vector de salida con el payload verificado.
     * @param hmacKey Clave secreta HMAC-SHA256 esperada.
     * @return true si el archivo existe y su firma HMAC-SHA256 es válida.
     */
    static bool LoadSaveFileVerified(std::string_view relativePath, std::vector<uint8_t>& outPayload,
                                     std::string_view hmacKey = DEFAULT_SAVE_HMAC_KEY);

    /**
     * @brief Despacha un guardado no bloqueante a Core 2 usando doble búfer ping-pong.
     * @param relativePath Ruta lógica o relativa del archivo de guardado.
     * @param data Puntero a los datos a copiar y escribir.
     * @param size Tamaño en bytes de los datos.
     * @param signWithHmac Indica si debe firmarse con HMAC-SHA256.
     * @param hmacKey Clave secreta HMAC-SHA256 si `signWithHmac` es true.
     * @return true si el trabajo fue aceptado en una ranura libre; false si ambos búferes están ocupados.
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
