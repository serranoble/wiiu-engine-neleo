#include "Core/Physics/RaycastVehicle3D.hpp"
#include <algorithm>
#include <cmath>

namespace Neleo::Physics {

namespace {

float QueryHeightfieldAdapter(float x, float z, Point3D* outNormal, void* userData) noexcept {
    const auto* grid = static_cast<const HeightfieldGrid*>(userData);
    if (!grid || !grid->IsReady()) {
        if (outNormal) *outNormal = Point3D{0.0f, 1.0f, 0.0f};
        return 0.0f;
    }
    if (outNormal) {
        *outNormal = grid->SampleNormal(x, z);
    }
    return grid->SampleHeight(x, z);
}

Point3D RotateEulerYXZ(const Point3D& v, float yaw, float pitch, float roll) noexcept {
    const float cy = std::cos(yaw);
    const float sy = std::sin(yaw);
    const float cp = std::cos(pitch);
    const float sp = std::sin(pitch);
    const float cr = std::cos(roll);
    const float sr = std::sin(roll);

    // Roll (Z) -> Pitch (X) -> Yaw (Y)
    const float x1 = v.x * cr - v.y * sr;
    const float y1 = v.x * sr + v.y * cr;
    const float z1 = v.z;

    const float x2 = x1;
    const float y2 = y1 * cp - z1 * sp;
    const float z2 = y1 * sp + z1 * cp;

    return Point3D{
        x2 * cy + z2 * sy,
        y2,
        -x2 * sy + z2 * cy
    };
}

} // namespace

RaycastVehicle3D::RaycastVehicle3D() noexcept {
    Configure(VehicleChassisConfig{}, 4u);
    m_wheelConfigs[0] = VehicleWheelConfig{{-0.85f, 0.15f,  1.35f}, 0.48f, 0.28f, 0.34f, 28000.0f, 3600.0f, 4200.0f, 1.15f, true,  true};
    m_wheelConfigs[1] = VehicleWheelConfig{{ 0.85f, 0.15f,  1.35f}, 0.48f, 0.28f, 0.34f, 28000.0f, 3600.0f, 4200.0f, 1.15f, true,  true};
    m_wheelConfigs[2] = VehicleWheelConfig{{-0.85f, 0.15f, -1.35f}, 0.48f, 0.28f, 0.34f, 28000.0f, 3600.0f, 4200.0f, 1.15f, false, true};
    m_wheelConfigs[3] = VehicleWheelConfig{{ 0.85f, 0.15f, -1.35f}, 0.48f, 0.28f, 0.34f, 28000.0f, 3600.0f, 4200.0f, 1.15f, false, true};
}

void RaycastVehicle3D::Configure(const VehicleChassisConfig& chassis, uint32_t wheelCount) noexcept {
    m_chassis = chassis;
    if (m_chassis.massKg < 100.0f) m_chassis.massKg = 100.0f;
    m_wheelCount = std::clamp(wheelCount, 1u, kMaxWheels);
}

void RaycastVehicle3D::SetWheelConfig(uint32_t index, const VehicleWheelConfig& cfg) noexcept {
    if (index < kMaxWheels) {
        m_wheelConfigs[index] = cfg;
    }
}

void RaycastVehicle3D::Reset(const Point3D& position, float yawRad) noexcept {
    m_position = position;
    m_linearVel = Point3D{0.0f, 0.0f, 0.0f};
    m_angularVel = Point3D{0.0f, 0.0f, 0.0f};
    m_pitch = 0.0f;
    m_yaw = yawRad;
    m_roll = 0.0f;
    m_wheelStates.fill(VehicleWheelState{});
    m_prevCompression.fill(0.0f);
}

void RaycastVehicle3D::Step(float dt, const VehicleControlInput& input, const HeightfieldGrid& ground) noexcept {
    Step(dt, input, QueryHeightfieldAdapter, const_cast<HeightfieldGrid*>(&ground));
}

void RaycastVehicle3D::Step(float dt,
                            const VehicleControlInput& input,
                            VehicleGroundQueryFn queryFn,
                            void* userData) noexcept {
    const float clampedDt = std::clamp(dt, 0.0f, 0.05f);
    if (clampedDt <= 0.0f || !queryFn) {
        return;
    }

    const float invMass = 1.0f / m_chassis.massKg;
    const Point3D rightAxis = RotateEulerYXZ(Point3D{1.0f, 0.0f, 0.0f}, m_yaw, m_pitch, m_roll);
    const Point3D upAxis = RotateEulerYXZ(Point3D{0.0f, 1.0f, 0.0f}, m_yaw, m_pitch, m_roll);
    const Point3D fwdAxis = RotateEulerYXZ(Point3D{0.0f, 0.0f, 1.0f}, m_yaw, m_pitch, m_roll);

    Point3D totalForce{0.0f, -m_chassis.massKg * m_chassis.gravity, 0.0f};
    float torquePitch = 0.0f;
    float torqueYaw = 0.0f;
    float torqueRoll = 0.0f;

    const float steerAngle = std::clamp(input.steer, -1.0f, 1.0f) * m_chassis.maxSteerRad;
    const float throttle = std::clamp(input.throttle, 0.0f, 1.0f);
    const float brake = std::clamp(input.brake, 0.0f, 1.0f);
    const float handbrake = std::clamp(input.handbrake, 0.0f, 1.0f);

    uint32_t drivenCount = 0u;
    for (uint32_t i = 0u; i < m_wheelCount; ++i) {
        if (m_wheelConfigs[i].driven) ++drivenCount;
    }
    const float perWheelDriveForce = (drivenCount > 0u) ? (m_chassis.engineForceN * throttle / static_cast<float>(drivenCount)) : 0.0f;
    const float perWheelBrakeForce = m_chassis.brakeForceN * brake / static_cast<float>(m_wheelCount);

    uint32_t contactCount = 0u;

    for (uint32_t i = 0u; i < m_wheelCount; ++i) {
        const auto& cfg = m_wheelConfigs[i];
        auto& st = m_wheelStates[i];

        const Point3D anchorWorld = m_position + RotateEulerYXZ(cfg.localAnchor, m_yaw, m_pitch, m_roll);
        Point3D groundNormal{0.0f, 1.0f, 0.0f};
        const float groundY = queryFn(anchorWorld.x, anchorWorld.z, &groundNormal, userData);

        const float maxRayLen = cfg.restLength + cfg.wheelRadius;
        const float distToGround = (anchorWorld.y - groundY) / std::max(groundNormal.y, 0.35f);

        if (distToGround <= maxRayLen) {
            st.inContact = true;
            ++contactCount;
            st.contactPoint = Point3D{anchorWorld.x, groundY, anchorWorld.z};
            st.contactNormal = groundNormal.Normalized();

            const float rawComp = maxRayLen - distToGround;
            const float comp = std::clamp(rawComp, 0.0f, cfg.maxCompression + 0.12f);
            const float compVel = (comp - m_prevCompression[i]) / clampedDt;
            m_prevCompression[i] = comp;
            st.compression = comp;

            const float damper = (compVel >= 0.0f) ? cfg.damperCompression : cfg.damperRebound;
            float suspForce = comp * cfg.springStiffness + compVel * damper;

            // Hard bump-stop impulse when compressed past maxCompression
            if (rawComp > cfg.maxCompression) {
                const float overshoot = rawComp - cfg.maxCompression;
                suspForce += overshoot * cfg.springStiffness * 4.5f;
            }
            if (suspForce < 0.0f) suspForce = 0.0f;
            st.suspensionForce = suspForce;

            totalForce = totalForce + st.contactNormal * suspForce;
            torquePitch -= cfg.localAnchor.z * suspForce;
            torqueRoll  += cfg.localAnchor.x * suspForce;

            // Wheel basis accounting for steering
            const float wSteer = cfg.steerable ? steerAngle : 0.0f;
            const float cs = std::cos(wSteer);
            const float ss = std::sin(wSteer);
            const Point3D wheelFwd = fwdAxis * cs + rightAxis * ss;
            const Point3D wheelRight = rightAxis * cs - fwdAxis * ss;

            const float vLong = m_linearVel.x * wheelFwd.x + m_linearVel.y * wheelFwd.y + m_linearVel.z * wheelFwd.z;
            const float vLat  = m_linearVel.x * wheelRight.x + m_linearVel.y * wheelRight.y + m_linearVel.z * wheelRight.z;
            st.wheelSpinRad += (vLong / std::max(cfg.wheelRadius, 0.1f)) * clampedDt;

            // Combined friction circle
            const float maxTireForce = suspForce * cfg.tireGrip;
            float longForce = cfg.driven ? perWheelDriveForce : 0.0f;
            if (brake > 0.01f) {
                longForce -= (vLong >= 0.0f ? 1.0f : -1.0f) * perWheelBrakeForce;
            }
            float latGripScale = (handbrake > 0.1f && !cfg.steerable) ? 0.30f : 1.0f;
            float latForce = -vLat * m_chassis.massKg * (2.6f * latGripScale) / static_cast<float>(m_wheelCount);

            const float combinedSq = longForce * longForce + latForce * latForce;
            if (combinedSq > maxTireForce * maxTireForce && combinedSq > 1e-4f) {
                const float scale = maxTireForce / std::sqrt(combinedSq);
                longForce *= scale;
                latForce *= scale;
            }

            const Point3D tireForce = wheelFwd * longForce + wheelRight * latForce;
            totalForce = totalForce + tireForce;
            torqueYaw += (cfg.localAnchor.z * latForce - cfg.localAnchor.x * longForce);
        } else {
            st.inContact = false;
            st.compression = 0.0f;
            st.suspensionForce = 0.0f;
            m_prevCompression[i] = 0.0f;
        }
    }

    // Anti-roll bars (front pair 0/1, rear pair 2/3)
    if (m_wheelCount >= 4u) {
        const float frontDiff = m_wheelStates[0].compression - m_wheelStates[1].compression;
        torqueRoll -= frontDiff * m_chassis.antiRollFront;
        const float rearDiff = m_wheelStates[2].compression - m_wheelStates[3].compression;
        torqueRoll -= rearDiff * m_chassis.antiRollRear;
    }

    // Linear drag
    totalForce = totalForce - m_linearVel * (m_chassis.linearDrag * m_chassis.massKg);

    // Semi-implicit Euler integration
    m_linearVel = m_linearVel + totalForce * (invMass * clampedDt);
    m_position = m_position + m_linearVel * clampedDt;

    // Simple inertia approximation for responsive 6-DOF pitch/roll/yaw
    const float invIx = 1.0f / (m_chassis.massKg * 1.9f);
    const float invIy = 1.0f / (m_chassis.massKg * 2.4f);
    const float invIz = 1.0f / (m_chassis.massKg * 1.1f);

    m_angularVel.x += torquePitch * invIx * clampedDt;
    m_angularVel.y += torqueYaw * invIy * clampedDt;
    m_angularVel.z += torqueRoll * invIz * clampedDt;

    const float damp = std::exp(-m_chassis.angularDamping * clampedDt);
    m_angularVel.x *= damp;
    m_angularVel.y *= damp;
    m_angularVel.z *= damp;

    m_pitch = std::clamp(m_pitch + m_angularVel.x * clampedDt, -0.45f, 0.45f);
    m_yaw   += m_angularVel.y * clampedDt;
    m_roll  = std::clamp(m_roll + m_angularVel.z * clampedDt, -0.45f, 0.45f);

    (void)upAxis;
    (void)contactCount;
}

} // namespace Neleo::Physics
