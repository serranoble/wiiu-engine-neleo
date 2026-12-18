#pragma once

/**
 * @file NetBitStream.hpp
 * @ingroup engine_net
 * @brief Escritor y lector binario determinista en Network Byte Order (Big-Endian).
 */

#include "Graphics/Math3D.hpp"
#include "Net/NetTypes.hpp"
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Neleo {

/**
 * @brief [Jason Gregory Cap. 20.2] Escritor binario determinista en Network Byte Order (Big-Endian).
 * Totalmente independiente de la endianness de la CPU (PowerPC Big-Endian vs x86-64 Little-Endian)
 * y con cero asignaciones dinámicas en heap.
 */
class NetBitWriter {
public:
    /**
     * @brief Construye un escritor binario sobre un búfer externo.
     * @param buffer Puntero al búfer de salida.
     * @param capacity Capacidad total del búfer en bytes.
     */
    NetBitWriter(uint8_t* buffer, size_t capacity) noexcept
        : m_buffer(buffer), m_capacity(capacity) {}

    /** @brief Escribe un entero sin signo de 8 bits. @param value Valor a escribir. @return true si hubo espacio. */
    bool WriteU8(uint8_t value) noexcept;
    /** @brief Escribe un entero sin signo de 16 bits en Big-Endian. @param value Valor a escribir. @return true si hubo espacio. */
    bool WriteU16(uint16_t value) noexcept;
    /** @brief Escribe un entero sin signo de 32 bits en Big-Endian. @param value Valor a escribir. @return true si hubo espacio. */
    bool WriteU32(uint32_t value) noexcept;
    /** @brief Escribe un entero con signo de 16 bits en Big-Endian. @param value Valor a escribir. @return true si hubo espacio. */
    bool WriteI16(int16_t value) noexcept;
    /** @brief Escribe un entero con signo de 32 bits en Big-Endian. @param value Valor a escribir. @return true si hubo espacio. */
    bool WriteI32(int32_t value) noexcept;
    /** @brief Escribe un flotante IEEE-754 de 32 bits en Big-Endian. @param value Valor a escribir. @return true si hubo espacio. */
    bool WriteFloat(float value) noexcept;
    /**
     * @brief Cuantiza y escribe un flotante en 16 bits dentro de un rango acotado.
     * @param value Valor flotante a cuantizar.
     * @param minVal Límite inferior del rango.
     * @param maxVal Límite superior del rango.
     * @return true si hubo espacio.
     */
    bool WriteQuantizedFloat16(float value, float minVal, float maxVal) noexcept;
    /**
     * @brief Comprime y escribe un cuaternión usando el método Smallest-Three en 4 bytes.
     * @param q Cuaternión unitario a serializar.
     * @return true si hubo espacio.
     */
    bool WriteQuaternionSmallestThree(const Quaternion& q) noexcept;
    /**
     * @brief Escribe un bloque de bytes sin formato.
     * @param data Puntero a los datos de origen.
     * @param length Cantidad de bytes a escribir.
     * @return true si hubo espacio.
     */
    bool WriteBytes(const uint8_t* data, size_t length) noexcept;
    /**
     * @brief Escribe una cadena prefijada por su longitud.
     * @param str Vista de cadena a serializar.
     * @return true si hubo espacio.
     */
    bool WriteString(std::string_view str) noexcept;
    /**
     * @brief Escribe una cabecera de paquete NetPacketHeader en Big-Endian.
     * @param header Cabecera a serializar.
     * @return true si hubo espacio.
     */
    bool WriteHeader(const NetPacketHeader& header) noexcept;

    /** @brief Obtiene el número de bytes escritos hasta el momento. @return Cantidad de bytes escritos. */
    [[nodiscard]] size_t GetBytesWritten() const noexcept { return m_offset; }
    /** @brief Obtiene los bytes disponibles restantes en el búfer. @return Cantidad de bytes disponibles. */
    [[nodiscard]] size_t GetBytesRemaining() const noexcept { return (m_offset <= m_capacity) ? (m_capacity - m_offset) : 0u; }
    /** @brief Indica si ocurrió un desbordamiento durante la escritura. @return true si hubo desbordamiento. */
    [[nodiscard]] bool HasOverflowed() const noexcept { return m_overflowed; }
    /** @brief Obtiene el puntero al inicio del búfer de escritura. @return Puntero constante al búfer de bytes. */
    [[nodiscard]] const uint8_t* GetData() const noexcept { return m_buffer; }

private:
    uint8_t* m_buffer{nullptr};
    size_t m_capacity{0};
    size_t m_offset{0};
    bool m_overflowed{false};
};

/**
 * @brief [Jason Gregory Cap. 20.2] Lector binario determinista en Network Byte Order (Big-Endian).
 */
class NetBitReader {
public:
    /**
     * @brief Construye un lector binario sobre un búfer externo.
     * @param buffer Puntero al búfer de entrada.
     * @param size Tamaño total de datos válidos en bytes.
     */
    NetBitReader(const uint8_t* buffer, size_t size) noexcept
        : m_buffer(buffer), m_size(size) {}

    /** @brief Lee un entero sin signo de 8 bits. @param outValue Variable de salida. @return true si había datos suficientes. */
    bool ReadU8(uint8_t& outValue) noexcept;
    /** @brief Lee un entero sin signo de 16 bits desde Big-Endian. @param outValue Variable de salida. @return true si había datos suficientes. */
    bool ReadU16(uint16_t& outValue) noexcept;
    /** @brief Lee un entero sin signo de 32 bits desde Big-Endian. @param outValue Variable de salida. @return true si había datos suficientes. */
    bool ReadU32(uint32_t& outValue) noexcept;
    /** @brief Lee un entero con signo de 16 bits desde Big-Endian. @param outValue Variable de salida. @return true si había datos suficientes. */
    bool ReadI16(int16_t& outValue) noexcept;
    /** @brief Lee un entero con signo de 32 bits desde Big-Endian. @param outValue Variable de salida. @return true si había datos suficientes. */
    bool ReadI32(int32_t& outValue) noexcept;
    /** @brief Lee un flotante IEEE-754 de 32 bits desde Big-Endian. @param outValue Variable de salida. @return true si había datos suficientes. */
    bool ReadFloat(float& outValue) noexcept;
    /**
     * @brief Lee y descuantiza un flotante de 16 bits dentro de un rango acotado.
     * @param minVal Límite inferior del rango.
     * @param maxVal Límite superior del rango.
     * @param outValue Variable de salida con el flotante reconstruido.
     * @return true si había datos suficientes.
     */
    bool ReadQuantizedFloat16(float minVal, float maxVal, float& outValue) noexcept;
    /**
     * @brief Lee y reconstruye un cuaternión comprimido con Smallest-Three.
     * @param outQ Cuaternión unitario reconstruido.
     * @return true si había datos suficientes.
     */
    bool ReadQuaternionSmallestThree(Quaternion& outQ) noexcept;
    /**
     * @brief Lee un bloque de bytes sin formato.
     * @param outData Búfer de destino.
     * @param length Cantidad de bytes a leer.
     * @return true si había datos suficientes.
     */
    bool ReadBytes(uint8_t* outData, size_t length) noexcept;
    /**
     * @brief Lee una cadena prefijada por su longitud en un búfer acotado.
     * @param outBuf Búfer de destino terminado en nulo.
     * @param outBufCapacity Capacidad del búfer de destino en bytes.
     * @param outLen Longitud real de la cadena leída.
     * @return true si había datos suficientes y cupo en el búfer.
     */
    bool ReadString(char* outBuf, size_t outBufCapacity, size_t& outLen) noexcept;
    /**
     * @brief Lee una cabecera de paquete NetPacketHeader desde Big-Endian.
     * @param outHeader Estructura de cabecera de salida.
     * @return true si había datos suficientes.
     */
    bool ReadHeader(NetPacketHeader& outHeader) noexcept;

    /** @brief Obtiene el número de bytes leídos hasta el momento. @return Cantidad de bytes leídos. */
    [[nodiscard]] size_t GetBytesRead() const noexcept { return m_offset; }
    /** @brief Obtiene los bytes restantes por leer en el búfer. @return Cantidad de bytes por leer. */
    [[nodiscard]] size_t GetBytesRemaining() const noexcept { return (m_offset <= m_size) ? (m_size - m_offset) : 0u; }
    /** @brief Indica si ocurrió un desbordamiento durante la lectura. @return true si hubo desbordamiento. */
    [[nodiscard]] bool HasOverflowed() const noexcept { return m_overflowed; }

private:
    const uint8_t* m_buffer{nullptr};
    size_t m_size{0};
    size_t m_offset{0};
    bool m_overflowed{false};
};

} // namespace Neleo
