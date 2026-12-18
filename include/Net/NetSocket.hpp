#pragma once

/**
 * @file NetSocket.hpp
 * @ingroup engine_net
 * @brief Capa HAL de inicialización de red y sockets multiplataforma (nsysnet / Winsock2).
 */

#include "Net/NetTypes.hpp"
#include <cstddef>
#include <cstdint>

namespace Neleo {

/**
 * @brief [Jason Gregory Cap. 20.1] Capa de ciclo de vida del subsistema de red (HAL).
 * Encapsula Cafe OS nsysnet (Wii U) y Winsock2 (Windows PC) sin filtrar cabeceras del OS.
 */
class NetPlatform {
public:
    /**
     * @brief Inicializa la pila de red nativa de la plataforma.
     * @return true si el subsistema de red quedó operativo.
     */
    static bool Initialize() noexcept;

    /** @brief Cierra la pila de red nativa y libera sus recursos. */
    static void Shutdown() noexcept;

    /**
     * @brief Indica si el subsistema de red está inicializado.
     * @return true si está inicializado.
     */
    [[nodiscard]] static bool IsInitialized() noexcept;

    /**
     * @brief Autodiagnóstico determinista sin tráfico externo (BitStream, Endianness,
     * aritmética de secuencias, NetAddress::ParseIPv4 y SnapshotInterpolator).
     * @return true si todas las comprobaciones pasaron.
     */
    [[nodiscard]] static bool VerifyNetIntegrity() noexcept;
};

/**
 * @brief Socket UDP IPv4 no bloqueante (move-only, Rule of 5, cero heap).
 */
class UdpSocket {
public:
    /** @brief Constructor por defecto (socket cerrado). */
    UdpSocket() noexcept = default;
    /** @brief Destructor que cierra el socket si permanece abierto. */
    ~UdpSocket() noexcept;

    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;
    /** @brief Constructor por movimiento. @param other Socket de origen. */
    UdpSocket(UdpSocket&& other) noexcept;
    /** @brief Operador de asignación por movimiento. @param other Socket de origen. @return Referencia a este socket. */
    UdpSocket& operator=(UdpSocket&& other) noexcept;

    /**
     * @brief Abre un socket UDP IPv4 no bloqueante y opcionalmente lo enlaza a un puerto local.
     * @param bindPort Puerto local (`0` para asignación efímera del sistema).
     * @return Resultado de la operación.
     */
    NetResult Open(uint16_t bindPort = 0) noexcept;

    /** @brief Cierra el socket UDP si está abierto. */
    void Close() noexcept;

    /** @brief Indica si el socket UDP está abierto. @return true si el descriptor es válido. */
    [[nodiscard]] bool IsOpen() const noexcept { return m_handle != INVALID_HANDLE; }

    /** @brief Obtiene el puerto local enlazado por el socket. @return Número de puerto local. */
    [[nodiscard]] uint16_t GetBoundPort() const noexcept { return m_boundPort; }

    /**
     * @brief Envía un datagrama UDP hacia una dirección remota.
     * @param dest Dirección de destino.
     * @param data Puntero al búfer de datos.
     * @param size Tamaño del datagrama en bytes.
     * @param outSent Bytes efectivamente enviados.
     * @return Resultado de la operación.
     */
    NetResult SendTo(const NetAddress& dest, const uint8_t* data, size_t size, size_t& outSent) noexcept;

    /**
     * @brief Recibe un datagrama UDP sin bloquear.
     * @param outFrom Dirección del remitente.
     * @param outBuf Búfer de destino.
     * @param bufCap Capacidad máxima del búfer en bytes.
     * @param outReceived Bytes recibidos en el datagrama.
     * @return Resultado de la operación (`NetResult::WouldBlock` si no hay datos).
     */
    NetResult ReceiveFrom(NetAddress& outFrom, uint8_t* outBuf, size_t bufCap, size_t& outReceived) noexcept;

private:
    static constexpr intptr_t INVALID_HANDLE = -1;
    intptr_t m_handle{INVALID_HANDLE};
    uint16_t m_boundPort{0};
};

/**
 * @brief Socket TCP IPv4 no bloqueante (move-only, Rule of 5, cero heap).
 */
class TcpSocket {
public:
    /** @brief Constructor por defecto (socket cerrado). */
    TcpSocket() noexcept = default;
    /** @brief Destructor que cierra el socket si permanece abierto. */
    ~TcpSocket() noexcept;

    TcpSocket(const TcpSocket&) = delete;
    TcpSocket& operator=(const TcpSocket&) = delete;
    /** @brief Constructor por movimiento. @param other Socket de origen. */
    TcpSocket(TcpSocket&& other) noexcept;
    /** @brief Operador de asignación por movimiento. @param other Socket de origen. @return Referencia a este socket. */
    TcpSocket& operator=(TcpSocket&& other) noexcept;

    /**
     * @brief Inicia una conexión TCP no bloqueante hacia un servidor remoto.
     * @param remote Dirección IPv4 y puerto del servidor.
     * @return Resultado de la operación (`NetResult::WouldBlock` si la conexión está en curso).
     */
    NetResult ConnectNonBlocking(const NetAddress& remote) noexcept;

    /**
     * @brief Sondea el estado de una conexión TCP no bloqueante en progreso.
     * @param outConnected Se establece en true cuando la conexión se completa.
     * @return Resultado del sondeo.
     */
    NetResult PollConnect(bool& outConnected) noexcept;

    /** @brief Cierra el socket TCP y reinicia el estado de conexión. */
    void Close() noexcept;

    /** @brief Indica si el descriptor de socket está abierto. @return true si el descriptor es válido. */
    [[nodiscard]] bool IsOpen() const noexcept { return m_handle != INVALID_HANDLE; }
    /** @brief Indica si la conexión TCP está establecida. @return true si está conectado. */
    [[nodiscard]] bool IsConnected() const noexcept { return m_connected; }
    /** @brief Indica si hay un intento de conexión TCP en curso. @return true si hay una conexión pendiente. */
    [[nodiscard]] bool IsConnecting() const noexcept { return m_connecting; }

    /**
     * @brief Envía bytes a través del flujo TCP conectado.
     * @param data Puntero a los datos a enviar.
     * @param size Longitud en bytes.
     * @param outSent Bytes efectivamente aceptados por el socket.
     * @return Resultado de la operación.
     */
    NetResult Send(const uint8_t* data, size_t size, size_t& outSent) noexcept;

    /**
     * @brief Recibe bytes del flujo TCP sin bloquear.
     * @param outBuf Búfer de destino.
     * @param bufCap Capacidad del búfer en bytes.
     * @param outReceived Bytes leídos del socket.
     * @return Resultado de la operación.
     */
    NetResult Receive(uint8_t* outBuf, size_t bufCap, size_t& outReceived) noexcept;

private:
    static constexpr intptr_t INVALID_HANDLE = -1;
    intptr_t m_handle{INVALID_HANDLE};
    bool m_connecting{false};
    bool m_connected{false};
};

} // namespace Neleo
