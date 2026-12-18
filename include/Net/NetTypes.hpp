#pragma once

/**
 * @file NetTypes.hpp
 * @ingroup engine_net
 * @brief Constantes de protocolo, códigos de resultado y tipos base de red Zero-Alloc.
 */

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Neleo {

/**
 * @brief [Jason Gregory Cap. 20: "Multiplayer & Networking"]
 * Tipos base, constantes de protocolo y métricas de red sin asignaciones dinámicas.
 */

/**
 * @brief Constantes globales del protocolo de red de Neleo.
 */
struct NetProtocol {
    static constexpr uint32_t MAGIC = 0x57554E31u;                    ///< Identificador mágico del protocolo (`"WUN1"`).
    static constexpr uint8_t VERSION = 1u;                            ///< Versión actual del protocolo de red.
    static constexpr size_t HEADER_BYTES = 16u;                       ///< Tamaño fijo de la cabecera de paquete en bytes.
    static constexpr size_t MAX_PACKET_BYTES = 1200u;                 ///< Tamaño máximo de paquete seguro bajo MTU IPv4 estándar (1500 B).
    static constexpr size_t MAX_PAYLOAD_BYTES = MAX_PACKET_BYTES - HEADER_BYTES; ///< Capacidad máxima de carga útil por paquete.
    static constexpr uint16_t DEFAULT_TCP_PORT = 7777u;               ///< Puerto TCP por defecto.
    static constexpr uint16_t DEFAULT_UDP_PORT = 7778u;               ///< Puerto UDP por defecto.
};

/**
 * @brief Códigos de resultado de operaciones de socket y transporte de red.
 */
enum class NetResult : uint8_t {
    Ok = 0,             ///< Operación completada con éxito.
    WouldBlock = 1,     ///< El socket no bloqueante no tiene datos o espacio inmediato.
    Disconnected = 2,   ///< El par remoto cerró la conexión.
    InvalidAddress = 3, ///< Dirección IP o puerto inválido.
    NotInitialized = 4, ///< El socket o subsistema de red no está inicializado.
    BufferTooSmall = 5, ///< El búfer proporcionado es insuficiente.
    SocketError = 6     ///< Error genérico del socket de plataforma.
};

/**
 * @brief Tipos de mensaje soportados en la cabecera del protocolo.
 */
enum class NetMessageType : uint8_t {
    Heartbeat = 0,     ///< Latido de mantenimiento de conexión.
    Ping = 1,          ///< Solicitud de medición de latencia.
    Pong = 2,          ///< Respuesta a una solicitud Ping.
    ClientHello = 3,   ///< Saludo inicial enviado por el cliente.
    ServerWelcome = 4, ///< Confirmación de conexión enviada por el servidor.
    InputCommand = 5,  ///< Comando de entrada del jugador.
    WorldSnapshot = 6, ///< Instantánea de estado del mundo replicado.
    ControlText = 7,   ///< Mensaje textual de control o depuración.
    Disconnect = 8     ///< Notificación explícita de desconexión.
};

/**
 * @brief Dirección IPv4 + puerto almacenada de forma portable sin heap ni cabeceras del OS.
 */
struct NetAddress {
    uint8_t octets[4]{0, 0, 0, 0}; ///< Octetos de la dirección IPv4 (`a.b.c.d`).
    uint16_t port{0};              ///< Puerto en orden de host.

    /**
     * @brief Construye una dirección IPv4 a partir de sus cuatro octetos y puerto.
     * @param a Primer octeto.
     * @param b Segundo octeto.
     * @param c Tercer octeto.
     * @param d Cuarto octeto.
     * @param p Puerto en orden de host.
     * @return Instancia NetAddress resultante.
     */
    [[nodiscard]] static constexpr NetAddress FromIPv4(uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint16_t p) noexcept {
        return NetAddress{{a, b, c, d}, p};
    }

    /**
     * @brief Construye la dirección de loopback local (`127.0.0.1`) con el puerto indicado.
     * @param p Puerto en orden de host.
     * @return Instancia NetAddress apuntando a localhost.
     */
    [[nodiscard]] static constexpr NetAddress Loopback(uint16_t p) noexcept {
        return FromIPv4(127, 0, 0, 1, p);
    }

    /**
     * @brief Parsea una cadena IPv4 en formato decimal con puntos.
     * @param ipStr Cadena con la dirección IPv4.
     * @param p Puerto en orden de host.
     * @param outAddr Dirección de salida si el parseo es exitoso.
     * @return true si la cadena representa una IPv4 válida.
     */
    [[nodiscard]] static bool ParseIPv4(std::string_view ipStr, uint16_t p, NetAddress& outAddr) noexcept;

    /**
     * @brief Convierte la dirección IPv4 a un entero de 32 bits en orden de host.
     * @return Entero de 32 bits empaquetado.
     */
    [[nodiscard]] constexpr uint32_t ToHostU32() const noexcept {
        return (static_cast<uint32_t>(octets[0]) << 24) |
               (static_cast<uint32_t>(octets[1]) << 16) |
               (static_cast<uint32_t>(octets[2]) << 8) |
               static_cast<uint32_t>(octets[3]);
    }

    /**
     * @brief Indica si la dirección tiene un puerto y al menos un octeto distinto de cero.
     * @return true si la dirección es válida.
     */
    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return port != 0 && (octets[0] != 0 || octets[1] != 0 || octets[2] != 0 || octets[3] != 0);
    }

    /**
     * @brief Operador de igualdad.
     * @param other Dirección de red con la que comparar.
     * @return true si ambos octetos y puertos coinciden.
     */
    [[nodiscard]] constexpr bool operator==(const NetAddress& other) const noexcept {
        return octets[0] == other.octets[0] &&
               octets[1] == other.octets[1] &&
               octets[2] == other.octets[2] &&
               octets[3] == other.octets[3] &&
               port == other.port;
    }

    /**
     * @brief Operador de desigualdad.
     * @param other Dirección de red con la que comparar.
     * @return true si difieren en algún octeto o puerto.
     */
    [[nodiscard]] constexpr bool operator!=(const NetAddress& other) const noexcept {
        return !(*this == other);
    }

    /**
     * @brief Formatea la dirección IPv4 y el puerto en un búfer de texto (`"a.b.c.d:port"`).
     * @param outBuf Búfer de destino.
     * @param bufSize Capacidad del búfer en bytes.
     */
    void Format(char* outBuf, size_t bufSize) const noexcept;
};

/**
 * @brief Cabecera fija de 16 bytes en cable (Network Byte Order / Big-Endian).
 */
struct NetPacketHeader {
    uint32_t magic{NetProtocol::MAGIC};               ///< Identificador mágico del protocolo.
    uint8_t version{NetProtocol::VERSION};            ///< Versión del protocolo.
    NetMessageType type{NetMessageType::Heartbeat};   ///< Tipo de mensaje contenido en el paquete.
    uint16_t sequence{0};                             ///< Número de secuencia del paquete enviado.
    uint16_t ack{0};                                  ///< Último número de secuencia confirmado del par remoto.
    uint32_t ackBitfield{0};                          ///< Campo de bits de confirmaciones previas respecto a `ack`.
    uint16_t tick{0};                                 ///< Tick de simulación asociado al paquete.
};

/**
 * @brief Telemetría de enlace UDP/TCP para diagnóstico en tiempo real.
 */
struct NetStats {
    float rttMs{0.0f};            ///< Tiempo de ida y vuelta instantáneo en milisegundos.
    float smoothedRttMs{0.0f};    ///< Tiempo de ida y vuelta suavizado en milisegundos.
    float jitterMs{0.0f};         ///< Variación de latencia (jitter) en milisegundos.
    float packetLossPct{0.0f};    ///< Porcentaje estimado de pérdida de paquetes.
    uint32_t packetsSent{0};      ///< Total de paquetes enviados.
    uint32_t packetsReceived{0};  ///< Total de paquetes recibidos.
    uint32_t packetsAcked{0};     ///< Total de paquetes confirmados.
    uint32_t packetsLost{0};      ///< Total de paquetes considerados perdidos.
    uint64_t bytesSent{0};        ///< Total de bytes enviados.
    uint64_t bytesReceived{0};    ///< Total de bytes recibidos.
};

/** @brief Búfer de tamaño fijo para un paquete de red completo. */
using NetPacketBuffer = std::array<uint8_t, NetProtocol::MAX_PACKET_BYTES>;

/**
 * @brief Comparación modular de números de secuencia de 16 bits (maneja wrap-around en 65535 -> 0).
 * @param s1 Primer número de secuencia.
 * @param s2 Segundo número de secuencia.
 * @return true si `s1` es lógicamente más reciente que `s2`.
 */
[[nodiscard]] inline constexpr bool SequenceGreaterThan(uint16_t s1, uint16_t s2) noexcept {
    return ((s1 > s2) && (static_cast<uint16_t>(s1 - s2) <= 32768u)) ||
           ((s1 < s2) && (static_cast<uint16_t>(s2 - s1) > 32768u));
}

} // namespace Neleo
