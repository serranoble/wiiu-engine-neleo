#include "Net/NetSelfTest.hpp"
#include "Net/NetBitStream.hpp"
#include "Net/NetReplication.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace Neleo::Net {

namespace {

constexpr float PI_F = 3.14159265358979323846f;

[[nodiscard]] float AngularErrorRad(const Quaternion& a, const Quaternion& b) noexcept {
    const float dot = std::abs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
    const float clampedDot = (dot < 1.0f) ? dot : 1.0f;
    return 2.0f * std::acos(clampedDot);
}

[[nodiscard]] uint32_t NextLcg(uint32_t& state) noexcept {
    state = state * 1664525u + 1013904223u;
    return state;
}

[[nodiscard]] float LcgFloatUnit(uint32_t& state) noexcept {
    const uint32_t r = NextLcg(state) >> 8;
    return static_cast<float>(r) / static_cast<float>(0x00FFFFFFu);
}

void PredictionStepLinear(NetPredictedState& state, const NetInputCommand& input, void* /*userData*/) noexcept {
    state.velocity = Point3D{input.moveX * 5.0f, 0.0f, input.moveZ * 5.0f};
    state.position.x += state.velocity.x * input.dtSec;
    state.position.y += state.velocity.y * input.dtSec;
    state.position.z += state.velocity.z * input.dtSec;
}

[[nodiscard]] bool TestSmallestThreeQuat() noexcept {
    std::array<Quaternion, 70> cases{};
    size_t count = 0u;

    uint32_t rng = 0x1234567u;
    for (size_t i = 0u; i < 64u; ++i) {
        Point3D axis{
            LcgFloatUnit(rng) * 2.0f - 1.0f,
            LcgFloatUnit(rng) * 2.0f - 1.0f,
            LcgFloatUnit(rng) * 2.0f - 1.0f
        };
        const float axisLenSq = axis.x * axis.x + axis.y * axis.y + axis.z * axis.z;
        if (axisLenSq < 1e-6f) {
            axis = Point3D{0.0f, 1.0f, 0.0f};
        }
        const float angle = LcgFloatUnit(rng) * (2.0f * PI_F);
        cases[count++] = Quaternion::FromAxisAngle(axis, angle);
    }

    cases[count++] = Quaternion::Identity();
    cases[count++] = Quaternion{0.0f, 0.0f, 0.0f, -1.0f};
    cases[count++] = Quaternion{1.0f, 0.0f, 0.0f, 0.0f};
    cases[count++] = Quaternion{0.0f, 1.0f, 0.0f, 0.0f};
    cases[count++] = Quaternion{0.0f, 0.0f, 1.0f, 0.0f};
    cases[count++] = Quaternion{-0.9f, 0.1f, 0.2f, 0.3f}.Normalized();

    float sumError = 0.0f;
    float maxError = 0.0f;
    for (size_t i = 0u; i < count; ++i) {
        uint8_t buf[4]{};
        NetBitWriter writer(buf, sizeof(buf));
        if (!writer.WriteQuaternionSmallestThree(cases[i]) || writer.GetBytesWritten() != 4u) {
            return false;
        }

        NetBitReader reader(buf, sizeof(buf));
        Quaternion decoded{};
        if (!reader.ReadQuaternionSmallestThree(decoded) || reader.HasOverflowed()) {
            return false;
        }

        const float len = decoded.Length();
        if (!std::isfinite(len) || std::abs(len - 1.0f) >= 1e-4f) {
            return false;
        }

        const float err = AngularErrorRad(cases[i], decoded);
        if (!std::isfinite(err)) {
            return false;
        }
        sumError += err;
        maxError = std::max(maxError, err);
    }

    const float meanError = sumError / static_cast<float>(count);
    if (meanError >= 0.0015f || maxError >= 0.003f) {
        return false;
    }

    // Entrada NaN debe decodificarse como identidad
    uint8_t nanBuf[4]{};
    NetBitWriter nanWriter(nanBuf, sizeof(nanBuf));
    const Quaternion nanQuat{std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f, 1.0f};
    if (!nanWriter.WriteQuaternionSmallestThree(nanQuat)) {
        return false;
    }
    NetBitReader nanReader(nanBuf, sizeof(nanBuf));
    Quaternion nanDecoded{};
    if (!nanReader.ReadQuaternionSmallestThree(nanDecoded)) {
        return false;
    }
    return std::abs(nanDecoded.w) > 0.9999f;
}

[[nodiscard]] bool TestCompactSnapshot() noexcept {
    NetTransformSnapshot src{};
    src.netId = 513u;
    src.tick = 65534u;
    src.timestampSec = 12.75;
    src.position = Point3D{12.5f, -3.25f, 300.0f};
    src.rotation = Quaternion::FromAxisAngle(Point3D{0.3f, 0.8f, -0.5f}, 1.15f);
    src.velocity = Point3D{1.5f, -0.25f, -20.0f};

    uint8_t wire[32]{};
    NetBitWriter writer(wire, sizeof(wire));
    if (!SerializeSnapshotCompact(writer, src)) {
        return false;
    }
    if (writer.GetBytesWritten() != NetSnapshotQuantization::COMPACT_WIRE_BYTES) {
        return false;
    }

    NetBitReader reader(wire, writer.GetBytesWritten());
    NetTransformSnapshot dst{};
    if (!DeserializeSnapshotCompact(reader, dst) || reader.HasOverflowed()) {
        return false;
    }

    if (dst.netId != src.netId || dst.tick != src.tick || dst.timestampSec != src.timestampSec) {
        return false;
    }
    if (std::abs(dst.position.x - src.position.x) > 0.01f ||
        std::abs(dst.position.y - src.position.y) > 0.01f ||
        std::abs(dst.position.z - src.position.z) > 0.01f) {
        return false;
    }
    if (std::abs(dst.velocity.x - src.velocity.x) > 0.0015f ||
        std::abs(dst.velocity.y - src.velocity.y) > 0.0015f ||
        std::abs(dst.velocity.z - src.velocity.z) > 0.0015f) {
        return false;
    }
    if (AngularErrorRad(src.rotation, dst.rotation) >= 0.003f) {
        return false;
    }

    // Rechazo de netId fuera de 16 bits
    NetTransformSnapshot invalidId = src;
    invalidId.netId = 0x10000u;
    NetBitWriter invalidWriter(wire, sizeof(wire));
    if (SerializeSnapshotCompact(invalidWriter, invalidId)) {
        return false;
    }

    // Lectura truncada (23 B) debe fallar
    NetBitReader shortReader(wire, 23u);
    NetTransformSnapshot shortSnap{};
    if (DeserializeSnapshotCompact(shortReader, shortSnap)) {
        return false;
    }

    // Clamping fuera de rango de posición (900.0f -> ~512.0f)
    NetTransformSnapshot clampedSrc = src;
    clampedSrc.position.x = 900.0f;
    NetBitWriter clampWriter(wire, sizeof(wire));
    if (!SerializeSnapshotCompact(clampWriter, clampedSrc)) {
        return false;
    }
    NetBitReader clampReader(wire, clampWriter.GetBytesWritten());
    NetTransformSnapshot clampedDst{};
    if (!DeserializeSnapshotCompact(clampReader, clampedDst)) {
        return false;
    }
    return std::abs(clampedDst.position.x - 512.0f) <= 0.01f;
}

[[nodiscard]] bool TestClientPrediction() noexcept {
    ClientPredictionBuffer<64u> buffer;
    NetPredictedState current{};
    std::array<NetPredictedState, 10> history{};
    constexpr float dt = 1.0f / 60.0f;

    for (uint32_t i = 0u; i < 10u; ++i) {
        NetInputCommand cmd{};
        cmd.tick = static_cast<uint16_t>(65530u + i);
        cmd.moveX = 1.0f;
        cmd.moveZ = 0.5f;
        cmd.dtSec = dt;

        PredictionStepLinear(current, cmd, nullptr);
        history[i] = current;
        if (!buffer.Record(cmd, current)) {
            return false;
        }
    }

    // Caso A: Autoridad coincide en tick 65533 (i = 3)
    const NetPredictedState beforeA = current;
    const NetReconcileResult resA = buffer.ReconcileWithAuthority(
        65533u, history[3], &PredictionStepLinear, nullptr, current);
    if (resA.corrected || resA.discardedCount != 4u || buffer.GetCount() != 6u) {
        return false;
    }
    if (std::abs(current.position.x - beforeA.position.x) > 1e-6f ||
        std::abs(current.position.z - beforeA.position.z) > 1e-6f) {
        return false;
    }

    // Caso B: Autoridad diverge en tick 65535 (i = 5) con offset +0.5 en X
    NetPredictedState authB = history[5];
    authB.position.x += 0.5f;
    const NetReconcileResult resB = buffer.ReconcileWithAuthority(
        65535u, authB, &PredictionStepLinear, nullptr, current);
    if (!resB.corrected || resB.replayedCount != 4u || buffer.GetCount() != 4u) {
        return false;
    }
    if (std::abs(current.position.x - (history[9].position.x + 0.5f)) > 1e-4f ||
        std::abs(current.position.z - history[9].position.z) > 1e-4f) {
        return false;
    }

    // Caso C: Tick antiguo (2 < newest 3 tras wrap) rechazado
    NetInputCommand oldCmd{};
    oldCmd.tick = 2u;
    oldCmd.dtSec = dt;
    if (buffer.Record(oldCmd, current)) {
        return false;
    }

    // Caso E: step == nullptr no corrige ni modifica estado
    const NetPredictedState beforeNull = current;
    const NetReconcileResult resNull = buffer.ReconcileWithAuthority(
        0u, authB, nullptr, nullptr, current);
    if (resNull.corrected || std::abs(current.position.x - beforeNull.position.x) > 1e-6f) {
        return false;
    }

    // Caso F: authTick obsoleto/tardío (65535u < oldest 0u tras wrap) debe ignorarse sin modificar buffer ni estado
    const size_t countBeforeStale = buffer.GetCount();
    const NetPredictedState beforeStale = current;
    const NetReconcileResult resStale = buffer.ReconcileWithAuthority(
        65535u, history[0], &PredictionStepLinear, nullptr, current);
    if (resStale.corrected || resStale.discardedCount != 0u || resStale.replayedCount != 0u ||
        buffer.GetCount() != countBeforeStale ||
        std::abs(current.position.x - beforeStale.position.x) > 1e-6f) {
        return false;
    }

    // Caso G: authState con NaN debe rechazarse sin descartar ni corromper estado
    NetPredictedState nanAuth = authB;
    nanAuth.position.x = std::numeric_limits<float>::quiet_NaN();
    const NetReconcileResult resNan = buffer.ReconcileWithAuthority(
        0u, nanAuth, &PredictionStepLinear, nullptr, current);
    if (resNan.corrected || resNan.discardedCount != 0u ||
        buffer.GetCount() != countBeforeStale || !std::isfinite(current.position.x)) {
        return false;
    }

    // Caso D: Ring buffer al límite (70 entradas -> 64 retenidas, oldest == 6) reutilizando buffer para minimizar stack
    buffer.Reset();
    NetPredictedState ringState{};
    for (uint16_t t = 0u; t < 70u; ++t) {
        NetInputCommand cmd{t, 1.0f, 0.0f, 0u, dt};
        PredictionStepLinear(ringState, cmd, nullptr);
        if (!buffer.Record(cmd, ringState)) {
            return false;
        }
    }
    const auto* oldest = buffer.GetOldest();
    return (buffer.GetCount() == 64u) && (oldest != nullptr) && (oldest->input.tick == 6u);
}

} // namespace

void NetSelfTest::RunAll(Diagnostics::EngineSelfTestReport& outReport) {
    const bool qOk = TestSmallestThreeQuat();
    outReport.Record("NET", "NET_SMALLEST_THREE_QUAT", qOk,
                     qOk ? "4B/QUAT, ERR MEDIO <1.5 mrad OK" : "FALLO SMALLEST-THREE");

    const bool snapOk = TestCompactSnapshot();
    outReport.Record("NET", "NET_COMPACT_SNAPSHOT", snapOk,
                     snapOk ? "SNAPSHOT 24B QUANTIZADO OK" : "FALLO SNAPSHOT COMPACTO");

    const bool predOk = TestClientPrediction();
    outReport.Record("NET", "NET_CLIENT_PREDICTION", predOk,
                     predOk ? "RING 64 + RECONCILIACION WRAP OK" : "FALLO CLIENT PREDICTION");
}

} // namespace Neleo::Net
