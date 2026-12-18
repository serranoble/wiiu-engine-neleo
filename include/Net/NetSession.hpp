#pragma once

/**
 * @file NetSession.hpp
 * @ingroup engine_net
 * @brief Sesión de red cliente dual con canal UDP en tiempo real y TCP de control.
 */

#include "Net/NetTypes.hpp"
#include "Net/NetSocket.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Neleo {

/** @brief Tipo de función callback invocada al recibir un paquete UDP válido. */
using UdpPacketCallback = void(*)(const NetPacketHeader& header, const uint8_t* payload, size_t payloadSize, void* userData);
/** @brief Tipo de función callback invocada al recibir un mensaje TCP completo. */
using TcpMessageCallback = void(*)(const uint8_t* payload, size_t payloadSize, void* userData);

/**
 * @brief Estados posibles del ciclo de vida de una sesión de red.
 */
enum class NetSessionState : uint8_t {
    Disconnected = 0, ///< Sesión cerrada o sin iniciar.
    Connecting = 1,   ///< Conexión TCP/UDP en progreso.
    Connected = 2,    ///< Sesión activa con intercambio de paquetes.
    TimedOut = 3      ///< Sesión expirada por falta de respuesta del servidor.
};

/**
 * @brief [Jason Gregory Cap. 20.1 & 20.3] Sesión Cliente Dual (UDP Tiempo Real + TCP Control).
 *
 * - Canal UDP: secuencias de 16 bits, ventana ACK deslizante de 32 bits, cálculo en vivo
 *   de RTT, jitter, packet loss % y heartbeats automáticos sin alocaciones dinámicas.
 * - Canal TCP: conexión no bloqueante con framing [uint16_t length][payload] sobre buffer fijo.
 */
class NetSession {
public:
    static constexpr size_t SENT_WINDOW_SIZE = 64u;       ///< Tamaño de la ventana deslizante de paquetes UDP enviados.
    static constexpr size_t TCP_BUFFER_CAPACITY = 2048u;  ///< Capacidad fija en bytes de los búferes TCP RX/TX.
    static constexpr float HEARTBEAT_INTERVAL_SEC = 0.5f; ///< Intervalo en segundos entre latidos automáticos.
    static constexpr float CONNECTION_TIMEOUT_SEC = 5.0f; ///< Tiempo límite sin recepción antes de marcar timeout.

    /** @brief Constructor por defecto. */
    NetSession() noexcept = default;
    /** @brief Destructor que cierra la sesión activa. */
    ~NetSession() noexcept { Disconnect(); }

    NetSession(const NetSession&) = delete;
    NetSession& operator=(const NetSession&) = delete;
    NetSession(NetSession&&) = delete;
    NetSession& operator=(NetSession&&) = delete;

    /**
     * @brief Inicia la sesión contra el servidor remoto (abre UDP local y conecta TCP no bloqueante).
     * @param udpRemote Dirección remota del canal UDP.
     * @param tcpRemote Dirección remota del canal TCP.
     * @param localUdpPort Puerto UDP local (`0` para asignación efímera).
     * @return true si ambos canales iniciaron correctamente.
     */
    bool Connect(const NetAddress& udpRemote, const NetAddress& tcpRemote, uint16_t localUdpPort = 0) noexcept;

    /** @brief Cierra los sockets UDP/TCP y reinicia el estado de la sesión. */
    void Disconnect() noexcept;

    /**
     * @brief Bombea recepción/envío UDP y TCP, actualiza RTT/loss y emite heartbeats (0 heap allocs).
     * @param dt Tiempo transcurrido desde el último fotograma en segundos.
     */
    void Update(float dt) noexcept;

    /**
     * @brief Envía un paquete UDP con cabecera de protocolo y seguimiento de secuencia/ACK.
     * @param type Tipo de mensaje del protocolo.
     * @param payload Puntero a la carga útil (puede ser nulo si `payloadSize == 0`).
     * @param payloadSize Tamaño de la carga útil en bytes.
     * @param tick Tick de simulación asociado.
     * @return Resultado del envío.
     */
    NetResult SendUdpPacket(NetMessageType type, const uint8_t* payload, size_t payloadSize, uint16_t tick = 0) noexcept;

    /**
     * @brief Envía un mensaje de control por TCP con prefijo de longitud de 2 bytes (Network Byte Order).
     * @param payload Puntero a la carga útil.
     * @param payloadSize Tamaño de la carga útil en bytes.
     * @return Resultado del envío.
     */
    NetResult SendTcpMessage(const uint8_t* payload, size_t payloadSize) noexcept;

    /**
     * @brief Envía una cadena de texto por el canal TCP enmarcado.
     * @param text Vista de texto a enviar.
     * @return Resultado del envío.
     */
    NetResult SendTcpText(std::string_view text) noexcept;

    /**
     * @brief Registra el callback para paquetes UDP entrantes.
     * @param cb Función callback.
     * @param userData Puntero opaco de usuario.
     */
    void SetUdpCallback(UdpPacketCallback cb, void* userData) noexcept {
        m_udpCallback = cb;
        m_udpUserData = userData;
    }

    /**
     * @brief Registra el callback para mensajes TCP entrantes.
     * @param cb Función callback.
     * @param userData Puntero opaco de usuario.
     */
    void SetTcpCallback(TcpMessageCallback cb, void* userData) noexcept {
        m_tcpCallback = cb;
        m_tcpUserData = userData;
    }

    /** @brief Obtiene el estado actual de la sesión. @return Estado de conexión de la sesión. */
    [[nodiscard]] NetSessionState GetState() const noexcept { return m_state; }
    /** @brief Indica si el canal TCP está conectado. @return true si la conexión TCP está activa. */
    [[nodiscard]] bool IsTcpConnected() const noexcept { return m_tcpSocket.IsConnected(); }
    /** @brief Indica si el socket UDP está abierto. @return true si el socket UDP está abierto. */
    [[nodiscard]] bool IsUdpOpen() const noexcept { return m_udpSocket.IsOpen(); }
    /** @brief Obtiene las estadísticas acumuladas de red. @return Referencia constante a las estadísticas. */
    [[nodiscard]] const NetStats& GetStats() const noexcept { return m_stats; }
    /** @brief Obtiene el último número de secuencia local enviado. @return Número de secuencia local. */
    [[nodiscard]] uint16_t GetLocalSequence() const noexcept { return m_localSequence; }
    /** @brief Obtiene el último número de secuencia remoto recibido. @return Número de secuencia remoto. */
    [[nodiscard]] uint16_t GetRemoteSequence() const noexcept { return m_remoteSequence; }

private:
    struct SentPacketRecord {
        uint16_t sequence{0};
        double sentTimeSec{0.0};
        bool active{false};
        bool acked{false};
    };

    void PollUdpReceive() noexcept;
    void PollTcp() noexcept;
    void FlushTcpTx() noexcept;
    void ProcessAck(uint16_t ackSeq, uint32_t ackBits) noexcept;
    void RecordAckedPacket(SentPacketRecord& rec) noexcept;
    void UpdateRemoteAckState(uint16_t incomingSeq) noexcept;
    void EvaluateLostPackets() noexcept;

    UdpSocket m_udpSocket;
    TcpSocket m_tcpSocket;
    NetAddress m_udpRemote{};
    NetAddress m_tcpRemote{};
    NetSessionState m_state{NetSessionState::Disconnected};

    double m_sessionTimeSec{0.0};
    double m_lastReceiveTimeSec{0.0};
    float m_heartbeatTimer{0.0f};

    uint16_t m_localSequence{0};
    uint16_t m_remoteSequence{0};
    uint32_t m_remoteAckBitfield{0};
    bool m_hasRemoteSequence{false};

    std::array<SentPacketRecord, SENT_WINDOW_SIZE> m_sentWindow{};
    NetPacketBuffer m_rxScratchBuffer{};
    NetPacketBuffer m_txScratchBuffer{};

    std::array<uint8_t, TCP_BUFFER_CAPACITY> m_tcpRxBuffer{};
    size_t m_tcpRxSize{0};
    std::array<uint8_t, TCP_BUFFER_CAPACITY> m_tcpTxBuffer{};
    size_t m_tcpTxSize{0};

    NetStats m_stats{};
    UdpPacketCallback m_udpCallback{nullptr};
    void* m_udpUserData{nullptr};
    TcpMessageCallback m_tcpCallback{nullptr};
    void* m_tcpUserData{nullptr};
};

} // namespace Neleo
