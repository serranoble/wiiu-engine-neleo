#pragma once

/**
 * @file CryptoHMAC.hpp
 * @ingroup engine_core
 * @brief Primitivas criptográficas SHA-256 (FIPS 180-4) y HMAC-SHA256 (RFC 2104) sin heap.
 */

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Neleo {

/**
 * @brief Primitivas criptográficas FIPS 180-4 (SHA-256) y RFC 2104 (HMAC-SHA256).
 *
 * Implementación C++20 pura sin dependencias externas, independiente de endianness
 * (compatible con PowerPC Big-Endian de Wii U y x86/x64 Little-Endian) y con
 * cero asignaciones en heap.
 */
class CryptoHMAC {
public:
    static constexpr size_t SHA256_DIGEST_SIZE = 32; ///< Tamaño del resumen SHA-256 en bytes.
    static constexpr size_t SHA256_BLOCK_SIZE  = 64; ///< Tamaño del bloque interno SHA-256 en bytes.

    /// @brief Tipo de arreglo fijo de 32 bytes para resúmenes SHA-256 y HMAC.
    using Digest = std::array<uint8_t, SHA256_DIGEST_SIZE>;

    /// @brief Contexto incremental para el cálculo por partes de SHA-256.
    struct Sha256Context {
        uint32_t state[8]{};               ///< Estado interno de 256 bits (8 palabras de 32 bits).
        uint64_t bitCount{0};              ///< Contador total de bits procesados.
        uint8_t buffer[SHA256_BLOCK_SIZE]{}; ///< Búfer de bloque parcial pendiente.
        size_t bufferLen{0};               ///< Bytes válidos actualmente en buffer.
    };

    /**
     * @brief Inicializa un contexto SHA-256 con las constantes estándar FIPS 180-4.
     * @param ctx Contexto a inicializar.
     */
    static void Sha256Init(Sha256Context& ctx) noexcept;

    /**
     * @brief Alimenta un bloque de datos al cálculo incremental de SHA-256.
     * @param ctx Contexto activo.
     * @param data Puntero a los bytes de entrada.
     * @param len Longitud en bytes de data.
     */
    static void Sha256Update(Sha256Context& ctx, const uint8_t* data, size_t len) noexcept;

    /**
     * @brief Finaliza el cálculo SHA-256 aplicando padding y escribe el resumen.
     * @param ctx Contexto activo.
     * @param outDigest Arreglo destino de 32 bytes.
     */
    static void Sha256Final(Sha256Context& ctx, Digest& outDigest) noexcept;

    /**
     * @brief Calcula el resumen SHA-256 de un bloque de memoria en una sola llamada.
     * @param data Puntero a los datos de entrada.
     * @param len Longitud en bytes.
     * @return Resumen SHA-256 de 32 bytes.
     */
    [[nodiscard]] static Digest ComputeSha256(const void* data, size_t len) noexcept;

    /**
     * @brief Calcula el código de autenticación HMAC-SHA256 (RFC 2104).
     * @param key Puntero a la clave secreta.
     * @param keyLen Longitud de la clave en bytes.
     * @param data Puntero a los datos a autenticar.
     * @param dataLen Longitud de los datos en bytes.
     * @return Etiqueta HMAC-SHA256 de 32 bytes.
     */
    [[nodiscard]] static Digest ComputeHmacSha256(const void* key, size_t keyLen,
                                                  const void* data, size_t dataLen) noexcept;

    /**
     * @brief Sobrecarga de conveniencia de HMAC-SHA256 aceptando clave como std::string_view.
     * @param key Clave secreta.
     * @param data Puntero a los datos a autenticar.
     * @param dataLen Longitud de los datos en bytes.
     * @return Etiqueta HMAC-SHA256 de 32 bytes.
     */
    [[nodiscard]] static Digest ComputeHmacSha256(std::string_view key,
                                                  const void* data, size_t dataLen) noexcept {
        return ComputeHmacSha256(key.data(), key.size(), data, dataLen);
    }

    /**
     * @brief Comparación en tiempo constante para evitar ataques de temporización.
     * @param a Primer resumen a comparar.
     * @param b Segundo resumen a comparar.
     * @return true si ambos resúmenes son idénticos.
     */
    [[nodiscard]] static bool ConstantTimeEqual(const Digest& a, const Digest& b) noexcept;
};

} // namespace Neleo
