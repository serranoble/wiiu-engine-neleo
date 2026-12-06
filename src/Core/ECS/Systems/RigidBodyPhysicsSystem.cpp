#include "Core/ECS/Systems/RigidBodyPhysicsSystem.hpp"
#include "Core/ECS/Systems/CollisionSystem.hpp"
#include <algorithm>
#include <cmath>

namespace Neleo {

namespace {

constexpr float kDefaultLinearSleepSq  = 0.008f; // (~0.09 m/s)^2
constexpr float kDefaultAngularSleepSq = 0.015f; // (~0.12 rad/s)^2
constexpr float kSleepTimeThreshold    = 0.85f;
constexpr float kBaumgarteBeta         = 0.22f;
constexpr float kPenetrationSlop       = 0.008f;
constexpr float kRestitutionVelSlop    = 1.15f;
constexpr float kMaxAngularSpeed       = 18.0f;
constexpr float kMaxLinearSpeed        = 45.0f;

[[nodiscard]] inline float ClampAbsSpeedSq(Point3D& v, float maxSpeed) noexcept {
    const float lenSq = Point3D::Dot(v, v);
    const float maxSq = maxSpeed * maxSpeed;
    if (lenSq > maxSq && lenSq > 1e-8f) {
        const float scale = maxSpeed * Point3D::FastInvSqrt(lenSq);
        v = v * scale;
        return maxSq;
    }
    return lenSq;
}

[[nodiscard]] inline Quaternion IntegrateQuaternion(const Quaternion& q, const Point3D& omega, float dt) noexcept {
    const Quaternion qNorm = q.Normalized();
    const Quaternion spin = Quaternion(omega.x, omega.y, omega.z, 0.0f) * qNorm;
    const float halfDt = 0.5f * dt;
    return Quaternion(
        qNorm.x + spin.x * halfDt,
        qNorm.y + spin.y * halfDt,
        qNorm.z + spin.z * halfDt,
        qNorm.w + spin.w * halfDt
    ).Normalized();
}

inline void BuildTangentBasis(const Point3D& n, Point3D& outT1, Point3D& outT2) noexcept {
    const Point3D ref = (std::abs(n.x) < 0.57735f) ? Point3D{1.0f, 0.0f, 0.0f} : Point3D{0.0f, 1.0f, 0.0f};
    outT1 = Point3D::Cross(n, ref).Normalized();
    outT2 = Point3D::Cross(n, outT1).Normalized();
}

[[nodiscard]] inline Point3D GetWorldPointVelocity(const RigidBodyComponent* rb, const Point3D& r) noexcept {
    if (!rb || rb->motionType == RigidBodyMotionType::Static) {
        return Point3D{0.0f, 0.0f, 0.0f};
    }
    return rb->linearVelocity + Point3D::Cross(rb->angularVelocity, r);
}

[[nodiscard]] inline float ComputeDirectionalInvMass(const RigidBodyComponent* rb,
                                                     const Point3D& r,
                                                     const Point3D& dir) noexcept {
    if (!rb || rb->motionType != RigidBodyMotionType::Dynamic || rb->invMass <= 0.0f) {
        return 0.0f;
    }
    const Point3D rCrossDir = Point3D::Cross(r, dir);
    const Point3D invIRCrossDir = rb->ComputeWorldInvInertia(rCrossDir);
    const float angularTerm = Point3D::Dot(Point3D::Cross(invIRCrossDir, r), dir);
    return rb->invMass + std::max(0.0f, angularTerm);
}

inline void ApplyImpulseSigned(RigidBodyComponent* rb,
                               const Point3D& r,
                               const Point3D& impulse) noexcept {
    if (!rb || rb->motionType != RigidBodyMotionType::Dynamic || rb->invMass <= 0.0f) {
        return;
    }
    rb->linearVelocity = rb->linearVelocity + (impulse * rb->invMass);
    rb->angularVelocity = rb->angularVelocity + rb->ComputeWorldInvInertia(Point3D::Cross(r, impulse));
}

[[nodiscard]] inline Point3D LocalToWorldPoint(const TransformComponent& tf,
                                               const RigidBodyComponent* rb,
                                               const Point3D& localOffset) noexcept {
    const Point3D rotated = rb ? rb->orientation.Normalized().Rotate(localOffset) : localOffset;
    return tf.position + rotated;
}

inline void WakeProxyIfDynamic(RigidBodyComponent* rb) noexcept {
    if (rb && rb->motionType == RigidBodyMotionType::Dynamic) {
        rb->WakeUp();
    }
}

inline float ReadAxis(const Point3D& v, int axis) noexcept {
    if (axis == 0) return v.x;
    if (axis == 1) return v.y;
    return v.z;
}

inline Point3D MakeAxisNormal(int axis, float sign) noexcept {
    if (axis == 0) return Point3D{sign, 0.0f, 0.0f};
    if (axis == 1) return Point3D{0.0f, sign, 0.0f};
    return Point3D{0.0f, 0.0f, sign};
}

[[nodiscard]] inline Point3D ComputeOrthogonalUnit(const Point3D& axis) noexcept {
    const Point3D n = axis.Normalized();
    const Point3D candidate = (std::abs(n.x) < 0.9f) ? Point3D{1.0f, 0.0f, 0.0f} : Point3D{0.0f, 0.0f, 1.0f};
    return Point3D::Cross(n, candidate).Normalized();
}

[[nodiscard]] inline Quaternion ResolveProxyOrientation(const ColliderComponent* col,
                                                        const RigidBodyComponent* rb) noexcept {
    if (rb != nullptr) {
        return rb->orientation.Normalized();
    }
    if (col != nullptr) {
        return col->orientation.Normalized();
    }
    return Quaternion::Identity();
}

[[nodiscard]] inline Point3D ComputeOBBWorldHalfExtents(const Point3D& halfExtents,
                                                        const Quaternion& orientation) noexcept {
    const Quaternion q = orientation.Normalized();
    const Point3D u0 = q.Rotate(Point3D{1.0f, 0.0f, 0.0f});
    const Point3D u1 = q.Rotate(Point3D{0.0f, 1.0f, 0.0f});
    const Point3D u2 = q.Rotate(Point3D{0.0f, 0.0f, 1.0f});
    return Point3D{
        std::abs(u0.x) * halfExtents.x + std::abs(u1.x) * halfExtents.y + std::abs(u2.x) * halfExtents.z,
        std::abs(u0.y) * halfExtents.x + std::abs(u1.y) * halfExtents.y + std::abs(u2.y) * halfExtents.z,
        std::abs(u0.z) * halfExtents.x + std::abs(u1.z) * halfExtents.y + std::abs(u2.z) * halfExtents.z
    };
}

[[nodiscard]] inline Point3D ComputeOBBSupportPoint(const Point3D& center,
                                                    const Point3D& halfExt,
                                                    const Quaternion& orient,
                                                    const Point3D& dir) noexcept {
    const Quaternion q = orient.Normalized();
    const Point3D u0 = q.Rotate(Point3D{1.0f, 0.0f, 0.0f});
    const Point3D u1 = q.Rotate(Point3D{0.0f, 1.0f, 0.0f});
    const Point3D u2 = q.Rotate(Point3D{0.0f, 0.0f, 1.0f});
    Point3D pt = center;
    pt = pt + u0 * ((Point3D::Dot(u0, dir) >= 0.0f) ? halfExt.x : -halfExt.x);
    pt = pt + u1 * ((Point3D::Dot(u1, dir) >= 0.0f) ? halfExt.y : -halfExt.y);
    pt = pt + u2 * ((Point3D::Dot(u2, dir) >= 0.0f) ? halfExt.z : -halfExt.z);
    return pt;
}

inline void ApplyAngularCorrection(TransformComponent& tf,
                                   RigidBodyComponent& rb,
                                   const Point3D& axis,
                                   float angleRad) noexcept {
    if (std::abs(angleRad) < 1e-6f) {
        return;
    }
    const Quaternion deltaQ = Quaternion::FromAxisAngle(axis, angleRad);
    rb.orientation = (deltaQ * rb.orientation.Normalized()).Normalized();
    tf.worldMatrix = Matrix4x4::FromTRS(tf.position, rb.orientation, tf.scale);
    tf.isDirty = false;
}

} // namespace

// =============================================================================
// Ciclo Principal y Configuración
// =============================================================================

void RigidBodyPhysicsSystem::Clear() noexcept {
    m_proxyCount = 0;
    m_contactCount = 0;
    m_constraintCount = 0;
    m_telemetry = PhysicsTelemetry{};
}

int32_t RigidBodyPhysicsSystem::AddConstraint(const PhysicsConstraint& constraint) noexcept {
    if (m_constraintCount >= MAX_CONSTRAINTS || !constraint.entityA.IsValid()) {
        return -1;
    }
    const size_t idx = m_constraintCount++;
    m_constraints[idx] = constraint;
    m_constraints[idx].active = true;
    return static_cast<int32_t>(idx);
}

void RigidBodyPhysicsSystem::Update(ECSWorld& world, float dt) noexcept {
    const float clampedDt = std::clamp(dt, 0.0f, 1.0f / 20.0f);
    if (clampedDt <= 0.0001f) {
        return;
    }

    BuildProxyList(world);
    const float subDt = clampedDt / static_cast<float>(m_substeps);

    for (uint32_t step = 0; step < m_substeps; ++step) {
        ApplySpringForces(subDt);
        IntegrateVelocities(subDt);
        GenerateContacts();
        ResolveKCCInteractions(world, subDt);
        SolveVelocityContacts(subDt);
        IntegratePositions(subDt);
        SolveXPBDConstraints(subDt);
    }

    UpdateSleepingAndClearAccumulators(world, clampedDt);
}

// =============================================================================
// Construcción de Proxies e Integración
// =============================================================================

void RigidBodyPhysicsSystem::BuildProxyList(ECSWorld& world) noexcept {
    m_proxyCount = 0;

    world.ForEach<TransformComponent, ColliderComponent>(
        [this, &world](Entity entity, TransformComponent& tf, ColliderComponent& col) {
            if (!col.isSolid || (col.layer & Layer_Trigger) != 0U || m_proxyCount >= MAX_BODY_PROXIES) {
                return;
            }

            RigidBodyComponent* rb = world.GetComponent<RigidBodyComponent>(entity);
            const bool isStaticEnv = ((col.layer & Layer_StaticWorld) != 0U);
            if (!rb && !isStaticEnv) {
                return;
            }

            BodyProxy& proxy = m_proxies[m_proxyCount++];
            proxy.entity = entity;
            proxy.transform = &tf;
            proxy.collider = &col;
            proxy.rigidBody = rb;
            proxy.isDynamic = (rb != nullptr && rb->motionType == RigidBodyMotionType::Dynamic && rb->invMass > 0.0f);
            proxy.isStaticImmovable = !proxy.isDynamic;
        }
    );
}

int32_t RigidBodyPhysicsSystem::FindProxyIndex(Entity entity) const noexcept {
    if (!entity.IsValid()) {
        return -1;
    }
    for (size_t i = 0; i < m_proxyCount; ++i) {
        if (m_proxies[i].entity == entity) {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

void RigidBodyPhysicsSystem::ApplySpringForces(float /*dt*/) noexcept {
    for (size_t i = 0; i < m_constraintCount; ++i) {
        const PhysicsConstraint& c = m_constraints[i];
        if (!c.active || c.type != PhysicsConstraintType::Spring) {
            continue;
        }

        const int32_t idxA = FindProxyIndex(c.entityA);
        if (idxA < 0) continue;
        BodyProxy& pA = m_proxies[static_cast<size_t>(idxA)];

        const int32_t idxB = FindProxyIndex(c.entityB);
        if (c.entityB.IsValid() && idxB < 0) continue;
        BodyProxy* pB = (idxB >= 0) ? &m_proxies[static_cast<size_t>(idxB)] : nullptr;

        const Point3D wA = LocalToWorldPoint(*pA.transform, pA.rigidBody, c.localAnchorA);
        const Point3D wB = pB ? LocalToWorldPoint(*pB->transform, pB->rigidBody, c.localAnchorB) : c.localAnchorB;

        const Point3D delta = wB - wA;
        const float dist = delta.Length();
        if (dist < 1e-5f) {
            continue;
        }

        const Point3D dir = delta * (1.0f / dist);
        const float stretch = dist - c.restLength;
        if (std::abs(stretch) > 0.02f) {
            WakeProxyIfDynamic(pA.rigidBody);
            if (pB) WakeProxyIfDynamic(pB->rigidBody);
        }

        const Point3D rA = wA - pA.transform->position;
        const Point3D rB = pB ? (wB - pB->transform->position) : Point3D{0.0f, 0.0f, 0.0f};
        const Point3D velA = GetWorldPointVelocity(pA.rigidBody, rA);
        const Point3D velB = pB ? GetWorldPointVelocity(pB->rigidBody, rB) : Point3D{0.0f, 0.0f, 0.0f};
        const float relVelAlongDir = Point3D::Dot(velB - velA, dir);

        // Fuerza sobre A en dirección A -> B: Hooke (+k*stretch) + Amortiguamiento (+c*v_rel)
        const float springForceMag = c.stiffness * stretch + c.damping * relVelAlongDir;
        const Point3D forceOnA = dir * springForceMag;

        if (pA.isDynamic && !pA.rigidBody->isSleeping) {
            pA.rigidBody->ApplyForceAtPoint(forceOnA, wA, pA.transform->position);
        }
        if (pB && pB->isDynamic && !pB->rigidBody->isSleeping) {
            pB->rigidBody->ApplyForceAtPoint(forceOnA * -1.0f, wB, pB->transform->position);
        }
    }
}

void RigidBodyPhysicsSystem::IntegrateVelocities(float dt) noexcept {
    for (size_t i = 0; i < m_proxyCount; ++i) {
        BodyProxy& p = m_proxies[i];
        if (!p.isDynamic || p.rigidBody->isSleeping) {
            continue;
        }

        RigidBodyComponent& rb = *p.rigidBody;
        const Point3D linAccel = (m_gravity * rb.gravityScale) + (rb.forceAccum * rb.invMass);
        const Point3D angAccel = rb.ComputeWorldInvInertia(rb.torqueAccum);

        const float linDampFactor = 1.0f / (1.0f + rb.linearDamping * dt);
        const float angDampFactor = 1.0f / (1.0f + rb.angularDamping * dt);

        rb.linearVelocity  = (rb.linearVelocity + (linAccel * dt)) * linDampFactor;
        rb.angularVelocity = (rb.angularVelocity + (angAccel * dt)) * angDampFactor;

        (void)ClampAbsSpeedSq(rb.linearVelocity, kMaxLinearSpeed);
        (void)ClampAbsSpeedSq(rb.angularVelocity, kMaxAngularSpeed);
    }
}

// =============================================================================
// Generación de Contactos Analíticos
// =============================================================================

void RigidBodyPhysicsSystem::GenerateContacts() noexcept {
    m_contactCount = 0;
    if (m_proxyCount < 2) return;

    // [OPT-275] Fase Ancha (Broadphase) mediante SpatialHashGrid Zero-Alloc O(N) amortizado
    m_broadphaseGrid.Clear();
    for (size_t i = 0; i < m_proxyCount; ++i) {
        const BodyProxy& p = m_proxies[i];
        const Point3D c = p.transform->position + p.collider->localOffset;
        if (p.collider->shape == ColliderShape::Sphere) {
            m_broadphaseGrid.InsertSphere(static_cast<uint32_t>(i), c, p.collider->radius);
        } else if (p.collider->shape == ColliderShape::OBB) {
            const Quaternion orient = ResolveProxyOrientation(p.collider, p.rigidBody);
            const Point3D worldHalf = ComputeOBBWorldHalfExtents(p.collider->halfExtents, orient);
            m_broadphaseGrid.Insert(static_cast<uint32_t>(i), c - worldHalf, c + worldHalf);
        } else {
            m_broadphaseGrid.Insert(static_cast<uint32_t>(i),
                                    c - p.collider->halfExtents,
                                    c + p.collider->halfExtents);
        }
    }

    uint32_t candidates[MAX_BODY_PROXIES]{};

    for (size_t i = 0; i < m_proxyCount; ++i) {
        const BodyProxy& a = m_proxies[i];
        const Point3D centerA = a.transform->position + a.collider->localOffset;
        const Quaternion orientA = ResolveProxyOrientation(a.collider, a.rigidBody);

        size_t candCount = 0;
        if (a.collider->shape == ColliderShape::Sphere) {
            candCount = m_broadphaseGrid.QuerySphere(centerA, a.collider->radius, candidates, MAX_BODY_PROXIES);
        } else if (a.collider->shape == ColliderShape::OBB) {
            const Point3D worldHalfA = ComputeOBBWorldHalfExtents(a.collider->halfExtents, orientA);
            candCount = m_broadphaseGrid.QueryAABB(centerA - worldHalfA,
                                                   centerA + worldHalfA,
                                                   candidates, MAX_BODY_PROXIES);
        } else {
            candCount = m_broadphaseGrid.QueryAABB(centerA - a.collider->halfExtents,
                                                   centerA + a.collider->halfExtents,
                                                   candidates, MAX_BODY_PROXIES);
        }

        for (size_t ci = 0; ci < candCount; ++ci) {
            const size_t j = static_cast<size_t>(candidates[ci]);
            if (j <= i || j >= m_proxyCount) {
                continue;
            }
            if (m_contactCount >= MAX_CONTACTS) {
                return;
            }

            const BodyProxy& b = m_proxies[j];
            if (a.isStaticImmovable && b.isStaticImmovable) {
                continue;
            }

            const bool sleepA = a.isDynamic && a.rigidBody->isSleeping;
            const bool sleepB = b.isDynamic && b.rigidBody->isSleeping;
            if ((sleepA && (sleepB || b.isStaticImmovable)) ||
                (sleepB && a.isStaticImmovable)) {
                continue;
            }

            const bool layersMatch =
                ((a.collider->layer & b.collider->collisionMask) != 0U) &&
                ((b.collider->layer & a.collider->collisionMask) != 0U);
            if (!layersMatch) {
                continue;
            }

            const Point3D centerB = b.transform->position + b.collider->localOffset;
            const Quaternion orientB = ResolveProxyOrientation(b.collider, b.rigidBody);

            Point3D normalAB{0.0f, 1.0f, 0.0f};
            Point3D contactPt{0.0f, 0.0f, 0.0f};
            float penetration = 0.0f;
            bool hit = false;

            const ColliderShape shapeA = a.collider->shape;
            const ColliderShape shapeB = b.collider->shape;

            if (shapeA == ColliderShape::Sphere && shapeB == ColliderShape::Sphere) {
                hit = IntersectSphereSphere(centerA, a.collider->radius, centerB, b.collider->radius,
                                            normalAB, contactPt, penetration);
            } else if (shapeA == ColliderShape::Sphere && shapeB == ColliderShape::AABB) {
                hit = IntersectSphereAABB(centerA, a.collider->radius, centerB, b.collider->halfExtents,
                                          normalAB, contactPt, penetration);
            } else if (shapeA == ColliderShape::AABB && shapeB == ColliderShape::Sphere) {
                hit = IntersectSphereAABB(centerB, b.collider->radius, centerA, a.collider->halfExtents,
                                          normalAB, contactPt, penetration);
                if (hit) normalAB = normalAB * -1.0f;
            } else if (shapeA == ColliderShape::Sphere && shapeB == ColliderShape::OBB) {
                hit = IntersectSphereOBB(centerA, a.collider->radius, centerB, b.collider->halfExtents, orientB,
                                         normalAB, contactPt, penetration);
            } else if (shapeA == ColliderShape::OBB && shapeB == ColliderShape::Sphere) {
                hit = IntersectSphereOBB(centerB, b.collider->radius, centerA, a.collider->halfExtents, orientA,
                                         normalAB, contactPt, penetration);
                if (hit) normalAB = normalAB * -1.0f;
            } else if (shapeA == ColliderShape::OBB && shapeB == ColliderShape::OBB) {
                hit = IntersectOBBOBB(centerA, a.collider->halfExtents, orientA,
                                      centerB, b.collider->halfExtents, orientB,
                                      normalAB, contactPt, penetration);
            } else if (shapeA == ColliderShape::OBB && shapeB == ColliderShape::AABB) {
                hit = IntersectOBBAABB(centerA, a.collider->halfExtents, orientA,
                                       centerB, b.collider->halfExtents,
                                       normalAB, contactPt, penetration);
            } else if (shapeA == ColliderShape::AABB && shapeB == ColliderShape::OBB) {
                hit = IntersectOBBAABB(centerB, b.collider->halfExtents, orientB,
                                       centerA, a.collider->halfExtents,
                                       normalAB, contactPt, penetration);
                if (hit) normalAB = normalAB * -1.0f;
            } else {
                hit = IntersectAABBAABB(centerA, a.collider->halfExtents, centerB, b.collider->halfExtents,
                                        normalAB, contactPt, penetration);
            }

            if (hit && penetration > 0.0f) {
                if (a.isDynamic && b.isDynamic) {
                    if (sleepA && Point3D::Dot(b.rigidBody->linearVelocity, b.rigidBody->linearVelocity) > 0.04f) {
                        a.rigidBody->WakeUp();
                    }
                    if (sleepB && Point3D::Dot(a.rigidBody->linearVelocity, a.rigidBody->linearVelocity) > 0.04f) {
                        b.rigidBody->WakeUp();
                    }
                }

                RigidBodyContact& c = m_contacts[m_contactCount++];
                c.entityA = a.entity;
                c.entityB = b.entity;
                c.proxyIdxA = static_cast<int16_t>(i);
                c.proxyIdxB = static_cast<int16_t>(j);
                c.normal = normalAB;
                c.contactPoint = contactPt;
                c.penetration = penetration;
                c.normalImpulseSum = 0.0f;
                c.tangentImpulseSum1 = 0.0f;
                c.tangentImpulseSum2 = 0.0f;
            }
        }
    }
}

void RigidBodyPhysicsSystem::UpdateKinematicCharactersFlat(ECSWorld& world, float dt, float groundY) noexcept {
    const float stepDt = std::clamp(dt, 0.0f, 0.05f);
    if (stepDt <= 0.0001f) {
        return;
    }

    world.ForEach<TransformComponent, KinematicCharacterComponent>(
        [stepDt, groundY](Entity /*entity*/, TransformComponent& tf, KinematicCharacterComponent& kcc) {
            if (kcc.jumpRequested) {
                if (kcc.isGrounded) {
                    kcc.velocity.y = kcc.jumpSpeed;
                    kcc.isGrounded = false;
                    kcc.isJumping = true;
                }
                kcc.jumpRequested = false;
            }

            const float accelRate = kcc.isGrounded ? 18.0f : 6.0f;
            const float smooth = std::clamp(accelRate * stepDt, 0.0f, 1.0f);
            kcc.velocity.x += (kcc.desiredMove.x - kcc.velocity.x) * smooth;
            kcc.velocity.z += (kcc.desiredMove.z - kcc.velocity.z) * smooth;
            kcc.horizontalSpeed = std::sqrt(kcc.velocity.x * kcc.velocity.x + kcc.velocity.z * kcc.velocity.z);

            if (kcc.horizontalSpeed > 0.15f) {
                kcc.facingAngle = std::atan2(kcc.velocity.x, kcc.velocity.z);
            }

            if (!kcc.isGrounded) {
                kcc.velocity.y -= std::abs(kcc.gravity) * stepDt;
                kcc.velocity.y = std::max(kcc.velocity.y, -24.0f);
            }

            tf.position = tf.position + (kcc.velocity * stepDt);

            const float halfH = kcc.capsuleHeight * 0.5f;
            const float feetY = tf.position.y - halfH;
            kcc.groundDistance = feetY - groundY;

            if (feetY <= groundY + 0.03f && kcc.velocity.y <= 0.05f) {
                tf.position.y = groundY + halfH;
                kcc.velocity.y = 0.0f;
                kcc.isGrounded = true;
                kcc.isJumping = false;
            } else {
                kcc.isGrounded = false;
            }

            tf.rotation.y = kcc.facingAngle;
            tf.isDirty = true;
        }
    );
}

void RigidBodyPhysicsSystem::ResolveKCCInteractions(ECSWorld& world, float /*dt*/) noexcept {
    world.ForEach<TransformComponent, KinematicCharacterComponent>(
        [this](Entity /*kccEntity*/, TransformComponent& kccTf, KinematicCharacterComponent& kcc) {
            const float kccRadius = kcc.capsuleRadius;
            const float halfH = kcc.capsuleHeight * 0.5f;
            const float segMinY = kccTf.position.y - halfH + kccRadius;
            const float segMaxY = std::max(segMinY, kccTf.position.y + halfH - kccRadius);

            for (size_t i = 0; i < m_proxyCount; ++i) {
                BodyProxy& p = m_proxies[i];
                if (!p.isDynamic || p.rigidBody == nullptr) {
                    continue;
                }

                const Point3D bodyCenter = p.transform->position + p.collider->localOffset;
                const Point3D kccClosest{
                    kccTf.position.x,
                    std::clamp(bodyCenter.y, segMinY, segMaxY),
                    kccTf.position.z
                };

                Point3D normalKB{0.0f, 1.0f, 0.0f};
                Point3D contactPt{0.0f, 0.0f, 0.0f};
                float penetration = 0.0f;
                bool hit = false;

                if (p.collider->shape == ColliderShape::Sphere) {
                    hit = IntersectSphereSphere(kccClosest, kccRadius, bodyCenter, p.collider->radius,
                                                normalKB, contactPt, penetration);
                } else if (p.collider->shape == ColliderShape::OBB) {
                    hit = IntersectSphereOBB(kccClosest, kccRadius, bodyCenter, p.collider->halfExtents,
                                             p.rigidBody->orientation, normalKB, contactPt, penetration);
                } else {
                    hit = IntersectSphereAABB(kccClosest, kccRadius, bodyCenter, p.collider->halfExtents,
                                              normalKB, contactPt, penetration);
                }

                if (!hit || penetration <= 0.001f) {
                    continue;
                }

                p.rigidBody->WakeUp();

                // Empuje bidireccional: personaje cede parcialmente ante cuerpos muy pesados e impulsa al rígido
                const float bodyWeightRatio = std::clamp(p.rigidBody->mass / 8.0f, 0.08f, 0.55f);
                kccTf.position.x -= normalKB.x * (penetration * bodyWeightRatio);
                kccTf.position.z -= normalKB.z * (penetration * bodyWeightRatio);
                kccTf.MarkDirty();

                const Point3D kccHorizVel{kcc.velocity.x, 0.0f, kcc.velocity.z};
                const float pushAlongN = std::max(0.0f, Point3D::Dot(kccHorizVel - p.rigidBody->linearVelocity, normalKB));
                const float impulseMag = (pushAlongN * 1.15f + penetration * 4.5f) * std::min(p.rigidBody->mass, 4.0f);
                const Point3D impulse = normalKB * impulseMag;
                const Point3D rBody = contactPt - p.transform->position;
                p.rigidBody->ApplyImpulseAtOffset(impulse, rBody);
            }
        }
    );
}

// =============================================================================
// Solver Iterativo Sequential Impulses + Fricción de Coulomb
// =============================================================================

void RigidBodyPhysicsSystem::SolveVelocityContacts(float dt) noexcept {
    if (m_contactCount == 0 || dt <= 1e-6f) {
        return;
    }

    const float invDt = 1.0f / dt;

    for (uint32_t iter = 0; iter < m_solverIterations; ++iter) {
        for (size_t ci = 0; ci < m_contactCount; ++ci) {
            RigidBodyContact& c = m_contacts[ci];
            const int32_t idxA = (c.proxyIdxA >= 0 && static_cast<size_t>(c.proxyIdxA) < m_proxyCount)
                                 ? static_cast<int32_t>(c.proxyIdxA) : FindProxyIndex(c.entityA);
            const int32_t idxB = (c.proxyIdxB >= 0 && static_cast<size_t>(c.proxyIdxB) < m_proxyCount)
                                 ? static_cast<int32_t>(c.proxyIdxB) : FindProxyIndex(c.entityB);
            if (idxA < 0 || idxB < 0) continue;

            BodyProxy& pA = m_proxies[static_cast<size_t>(idxA)];
            BodyProxy& pB = m_proxies[static_cast<size_t>(idxB)];

            const Point3D rA = c.contactPoint - pA.transform->position;
            const Point3D rB = c.contactPoint - pB.transform->position;

            // 1. Impulso Normal + Estabilización de Baumgarte
            const float invMassN = ComputeDirectionalInvMass(pA.rigidBody, rA, c.normal) +
                                   ComputeDirectionalInvMass(pB.rigidBody, rB, c.normal);
            if (invMassN > 1e-6f) {
                const Point3D vA = GetWorldPointVelocity(pA.rigidBody, rA);
                const Point3D vB = GetWorldPointVelocity(pB.rigidBody, rB);
                const float sepVel = Point3D::Dot(vB - vA, c.normal);

                const float restA = pA.rigidBody ? pA.rigidBody->restitution : 0.3f;
                const float restB = pB.rigidBody ? pB.rigidBody->restitution : 0.3f;
                const float combinedRest = (sepVel < -kRestitutionVelSlop) ? std::max(restA, restB) : 0.0f;

                const float penetrationBias = (kBaumgarteBeta * invDt) * std::max(0.0f, c.penetration - kPenetrationSlop);
                const float rawDeltaLambda = (-(1.0f + combinedRest) * sepVel + penetrationBias) / invMassN;

                const float oldSum = c.normalImpulseSum;
                c.normalImpulseSum = std::max(0.0f, oldSum + rawDeltaLambda);
                const float appliedLambda = c.normalImpulseSum - oldSum;

                if (appliedLambda != 0.0f) {
                    const Point3D normalImpulse = c.normal * appliedLambda;
                    ApplyImpulseSigned(pA.rigidBody, rA, normalImpulse * -1.0f);
                    ApplyImpulseSigned(pB.rigidBody, rB, normalImpulse);
                }
            }

            // 2. Impulsos Tangenciales (Cono de Fricción de Coulomb 2D)
            const float fricA = pA.rigidBody ? pA.rigidBody->friction : 0.6f;
            const float fricB = pB.rigidBody ? pB.rigidBody->friction : 0.6f;
            const float mu = std::sqrt(std::max(0.0f, fricA * fricB));
            const float maxFriction = mu * c.normalImpulseSum;
            if (maxFriction <= 1e-6f) {
                continue;
            }

            Point3D t1{}, t2{};
            BuildTangentBasis(c.normal, t1, t2);

            auto solveTangentAxis = [&](const Point3D& tAxis, float& tangentSum) {
                const float invMassT = ComputeDirectionalInvMass(pA.rigidBody, rA, tAxis) +
                                       ComputeDirectionalInvMass(pB.rigidBody, rB, tAxis);
                if (invMassT <= 1e-6f) return;

                const Point3D rv = GetWorldPointVelocity(pB.rigidBody, rB) - GetWorldPointVelocity(pA.rigidBody, rA);
                const float vt = Point3D::Dot(rv, tAxis);
                const float rawDeltaJt = -vt / invMassT;

                const float oldJt = tangentSum;
                tangentSum = std::clamp(oldJt + rawDeltaJt, -maxFriction, maxFriction);
                const float appliedJt = tangentSum - oldJt;
                if (appliedJt != 0.0f) {
                    const Point3D frictionImpulse = tAxis * appliedJt;
                    ApplyImpulseSigned(pA.rigidBody, rA, frictionImpulse * -1.0f);
                    ApplyImpulseSigned(pB.rigidBody, rB, frictionImpulse);
                }
            };

            solveTangentAxis(t1, c.tangentImpulseSum1);
            solveTangentAxis(t2, c.tangentImpulseSum2);
        }
    }
}

void RigidBodyPhysicsSystem::IntegratePositions(float dt) noexcept {
    for (size_t i = 0; i < m_proxyCount; ++i) {
        BodyProxy& p = m_proxies[i];
        if (!p.isDynamic || p.rigidBody->isSleeping) {
            continue;
        }

        RigidBodyComponent& rb = *p.rigidBody;
        TransformComponent& tf = *p.transform;

        const Point3D prevPos = tf.position;
        Point3D nextPos = prevPos + (rb.linearVelocity * dt);

        if (rb.enableCCD && p.collider && p.collider->shape == ColliderShape::Sphere && p.collider->radius > 0.0f) {
            const Point3D delta = nextPos - prevPos;
            const float distSq = Point3D::Dot(delta, delta);
            const float thresh = (std::isfinite(rb.ccdMotionThreshold) && rb.ccdMotionThreshold >= 0.0f)
                                     ? rb.ccdMotionThreshold
                                     : 0.25f;
            if (distSq > thresh * thresh) {
                const Point3D startCenter = prevPos + p.collider->localOffset;
                const Point3D endCenter = nextPos + p.collider->localOffset;
                const float sphereRadius = p.collider->radius;

                bool hasBestHit = false;
                SweptSphereHit bestHit{};
                bestHit.toi = 1.0f;

                for (size_t j = 0; j < m_proxyCount; ++j) {
                    if (j == i) continue;
                    const BodyProxy& other = m_proxies[j];
                    if (other.isDynamic || !other.collider || !other.collider->isSolid || !other.transform) {
                        continue;
                    }
                    if ((p.collider->layer & other.collider->collisionMask) == 0u ||
                        (other.collider->layer & p.collider->collisionMask) == 0u) {
                        continue;
                    }

                    const Point3D otherCenter = other.transform->position + other.collider->localOffset;
                    SweptSphereHit hit{};
                    bool hitOk = false;
                    if (other.collider->shape == ColliderShape::AABB) {
                        const Point3D bMin = otherCenter - other.collider->halfExtents;
                        const Point3D bMax = otherCenter + other.collider->halfExtents;
                        hitOk = CollisionSystem::SweepSphereAABB(startCenter, endCenter, sphereRadius, bMin, bMax, hit);
                    } else if (other.collider->shape == ColliderShape::OBB) {
                        const Quaternion otherOrient = ResolveProxyOrientation(other.collider, other.rigidBody);
                        hitOk = CollisionSystem::SweepSphereOBB(startCenter, endCenter, sphereRadius,
                                                                otherCenter, other.collider->halfExtents,
                                                                otherOrient, hit);
                    } else if (other.collider->shape == ColliderShape::Sphere && other.collider->radius > 0.0f) {
                        const float sumR = sphereRadius + other.collider->radius;
                        const Point3D m = startCenter - otherCenter;
                        const float b = Point3D::Dot(m, delta);
                        const float c = Point3D::Dot(m, m) - sumR * sumR;
                        const float a = distSq;
                        if (c <= 0.0f) {
                            Point3D n{0.0f, 1.0f, 0.0f};
                            float pen = 0.0f;
                            (void)CollisionSystem::IntersectSphereSphere(startCenter, sphereRadius, otherCenter, other.collider->radius, n, pen);
                            hit = {true, 0.0f, startCenter - (n * std::max(0.0f, sphereRadius - pen)), n};
                            hitOk = true;
                        } else if (b < 0.0f && a > 1e-10f) {
                            const float discr = b * b - a * c;
                            if (discr >= 0.0f) {
                                const float t = (-b - std::sqrt(discr)) / a;
                                if (t >= 0.0f && t <= 1.0f) {
                                    const Point3D hc = startCenter + (delta * t);
                                    const Point3D diff = hc - otherCenter;
                                    const float len = diff.Length();
                                    const Point3D n = (len > 1e-6f) ? (diff * (1.0f / len)) : Point3D{0.0f, 1.0f, 0.0f};
                                    hit = {true, t, hc - (n * sphereRadius), n};
                                    hitOk = true;
                                }
                            }
                        }
                    }
                    if (hitOk && hit.toi < bestHit.toi) {
                        bestHit = hit;
                        hasBestHit = true;
                    }
                }

                if (hasBestHit) {
                    const float clampedToi = std::max(0.0f, bestHit.toi - 1e-3f);
                    nextPos = prevPos + (delta * clampedToi);
                    const float vn = Point3D::Dot(rb.linearVelocity, bestHit.contactNormal);
                    if (vn < 0.0f) {
                        const float e = std::clamp(rb.restitution, 0.0f, 1.0f);
                        rb.linearVelocity = rb.linearVelocity - (bestHit.contactNormal * ((1.0f + e) * vn));
                    }
                }
            }
        }

        tf.position = nextPos;
        rb.orientation = IntegrateQuaternion(rb.orientation, rb.angularVelocity, dt);
        if (p.collider && p.collider->shape == ColliderShape::OBB) {
            p.collider->orientation = rb.orientation;
        }

        tf.worldMatrix = Matrix4x4::FromTRS(tf.position, rb.orientation, tf.scale);
        tf.isDirty = false;
    }
}

// =============================================================================
// Solver Posicional XPBD (Distance & BallSocketPin)
// =============================================================================

void RigidBodyPhysicsSystem::SolveXPBDConstraints(float dt) noexcept {
    if (m_constraintCount == 0 || dt <= 1e-6f) {
        return;
    }

    const float invDtSq = 1.0f / (dt * dt);
    const uint32_t xpbdPasses = 4U;

    for (uint32_t pass = 0; pass < xpbdPasses; ++pass) {
        for (size_t i = 0; i < m_constraintCount; ++i) {
            const PhysicsConstraint& c = m_constraints[i];
            if (!c.active || c.type == PhysicsConstraintType::Spring) {
                continue;
            }

            const int32_t idxA = FindProxyIndex(c.entityA);
            if (idxA < 0) continue;
            BodyProxy& pA = m_proxies[static_cast<size_t>(idxA)];

            const int32_t idxB = FindProxyIndex(c.entityB);
            if (c.entityB.IsValid() && idxB < 0) continue;
            BodyProxy* pB = (idxB >= 0) ? &m_proxies[static_cast<size_t>(idxB)] : nullptr;

            const Point3D wA = LocalToWorldPoint(*pA.transform, pA.rigidBody, c.localAnchorA);
            const Point3D wB = pB ? LocalToWorldPoint(*pB->transform, pB->rigidBody, c.localAnchorB) : c.localAnchorB;

            const Point3D diff = wB - wA;
            const float dist = diff.Length();
            const bool isPinOrHinge = (c.type == PhysicsConstraintType::BallSocketPin ||
                                       c.type == PhysicsConstraintType::Hinge);
            const float targetDist = isPinOrHinge ? 0.0f : c.restLength;
            const float error = dist - targetDist;

            if (std::abs(error) >= 1e-5f) {
                WakeProxyIfDynamic(pA.rigidBody);
                if (pB) WakeProxyIfDynamic(pB->rigidBody);

                const Point3D n = (dist > 1e-5f) ? (diff * (1.0f / dist)) : Point3D{0.0f, 1.0f, 0.0f};
                const Point3D rA = wA - pA.transform->position;
                const Point3D rB = pB ? (wB - pB->transform->position) : Point3D{0.0f, 0.0f, 0.0f};

                const float wSum = ComputeDirectionalInvMass(pA.rigidBody, rA, n) +
                                   (pB ? ComputeDirectionalInvMass(pB->rigidBody, rB, n) : 0.0f) +
                                   (c.compliance * invDtSq);
                if (wSum > 1e-6f) {
                    // A debe moverse en +n y B en -n para reducir error = dist - targetDist
                    const float posImpulse = error / wSum;
                    const Point3D deltaP = n * posImpulse;

                    if (pA.isDynamic) {
                        pA.transform->position = pA.transform->position + (deltaP * pA.rigidBody->invMass);
                        const Point3D angPos = pA.rigidBody->ComputeWorldInvInertia(Point3D::Cross(rA, deltaP));
                        pA.rigidBody->orientation = IntegrateQuaternion(pA.rigidBody->orientation, angPos, 1.0f);
                        if (pA.collider && pA.collider->shape == ColliderShape::OBB) {
                            pA.collider->orientation = pA.rigidBody->orientation;
                        }
                        pA.transform->worldMatrix = Matrix4x4::FromTRS(pA.transform->position, pA.rigidBody->orientation, pA.transform->scale);
                        pA.transform->isDirty = false;
                    }
                    if (pB && pB->isDynamic) {
                        pB->transform->position = pB->transform->position - (deltaP * pB->rigidBody->invMass);
                        const Point3D angPosB = pB->rigidBody->ComputeWorldInvInertia(Point3D::Cross(rB, deltaP * -1.0f));
                        pB->rigidBody->orientation = IntegrateQuaternion(pB->rigidBody->orientation, angPosB, 1.0f);
                        if (pB->collider && pB->collider->shape == ColliderShape::OBB) {
                            pB->collider->orientation = pB->rigidBody->orientation;
                        }
                        pB->transform->worldMatrix = Matrix4x4::FromTRS(pB->transform->position, pB->rigidBody->orientation, pB->transform->scale);
                        pB->transform->isDirty = false;
                    }

                    // Proyección bilateral de velocidad a lo largo de la restricción en la última iteración
                    if (pass + 1U == xpbdPasses) {
                        const Point3D vA = GetWorldPointVelocity(pA.rigidBody, rA);
                        const Point3D vB = pB ? GetWorldPointVelocity(pB->rigidBody, rB) : Point3D{0.0f, 0.0f, 0.0f};
                        const float relVelN = Point3D::Dot(vB - vA, n);
                        const float invMassOnly = ComputeDirectionalInvMass(pA.rigidBody, rA, n) +
                                                  (pB ? ComputeDirectionalInvMass(pB->rigidBody, rB, n) : 0.0f);
                        if (invMassOnly > 1e-6f) {
                            const Point3D velCorr = n * ((relVelN * 0.65f) / invMassOnly);
                            ApplyImpulseSigned(pA.rigidBody, rA, velCorr);
                            if (pB) ApplyImpulseSigned(pB->rigidBody, rB, velCorr * -1.0f);
                        }
                    }
                }
            }

            if (c.type != PhysicsConstraintType::Hinge) {
                continue;
            }

            // -----------------------------------------------------------------
            // Restricción Angular Hinge (2 DOF Swing + 1 DOF Límites de Giro)
            // Ref: Jason Gregory (Cap. 14.5) & XPBD Angular Constraints
            // -----------------------------------------------------------------
            const Quaternion qA0 = pA.rigidBody ? pA.rigidBody->orientation.Normalized() : Quaternion::Identity();
            const Quaternion qB0 = (pB && pB->rigidBody) ? pB->rigidBody->orientation.Normalized() : Quaternion::Identity();
            const Point3D aWorld = qA0.Rotate(c.localAxisA).Normalized();
            const Point3D bWorld = (pB ? qB0.Rotate(c.localAxisB) : c.localAxisB).Normalized();

            const Point3D crossAB = Point3D::Cross(aWorld, bWorld);
            const float sinAlign = crossAB.Length();
            const float cosAlign = std::clamp(Point3D::Dot(aWorld, bWorld), -1.0f, 1.0f);

            if (sinAlign > 1e-5f || cosAlign < 0.0f) {
                const Point3D alignAxis = (sinAlign > 1e-5f)
                                          ? (crossAB * (1.0f / sinAlign))
                                          : ComputeOrthogonalUnit(aWorld);
                const float alignAngle = std::atan2(sinAlign, cosAlign);

                const float wAngA = pA.isDynamic ? std::max(0.0f, Point3D::Dot(alignAxis, pA.rigidBody->ComputeWorldInvInertia(alignAxis))) : 0.0f;
                const float wAngB = (pB && pB->isDynamic) ? std::max(0.0f, Point3D::Dot(alignAxis, pB->rigidBody->ComputeWorldInvInertia(alignAxis))) : 0.0f;
                const float wSumAng = wAngA + wAngB + (c.compliance * invDtSq);

                if (wSumAng > 1e-6f && std::abs(alignAngle) > 1e-5f) {
                    WakeProxyIfDynamic(pA.rigidBody);
                    if (pB) WakeProxyIfDynamic(pB->rigidBody);
                    const float deltaLambda = alignAngle / wSumAng;
                    if (pA.isDynamic) {
                        ApplyAngularCorrection(*pA.transform, *pA.rigidBody, alignAxis, wAngA * deltaLambda);
                    }
                    if (pB && pB->isDynamic) {
                        ApplyAngularCorrection(*pB->transform, *pB->rigidBody, alignAxis, -wAngB * deltaLambda);
                    }
                }
            }

            const Quaternion qA1 = pA.rigidBody ? pA.rigidBody->orientation.Normalized() : Quaternion::Identity();
            const Quaternion qB1 = (pB && pB->rigidBody) ? pB->rigidBody->orientation.Normalized() : Quaternion::Identity();
            const Point3D hingeAxis = (pB ? qB1.Rotate(c.localAxisB) : c.localAxisB).Normalized();

            auto projectOntoHingePlane = [&](const Point3D& v) noexcept -> Point3D {
                Point3D proj = v - hingeAxis * Point3D::Dot(v, hingeAxis);
                const float lenSq = Point3D::Dot(proj, proj);
                if (lenSq < 1e-6f) {
                    return ComputeOrthogonalUnit(hingeAxis);
                }
                return proj * Point3D::FastInvSqrt(lenSq);
            };

            const Point3D refAWorld = projectOntoHingePlane(qA1.Rotate(c.localRefAxisA));
            const Point3D refBWorld = projectOntoHingePlane(pB ? qB1.Rotate(c.localRefAxisB) : c.localRefAxisB);
            const float theta = std::atan2(Point3D::Dot(Point3D::Cross(refBWorld, refAWorld), hingeAxis),
                                           std::clamp(Point3D::Dot(refBWorld, refAWorld), -1.0f, 1.0f));

            const float minLim = std::min(c.minAngleRad, c.maxAngleRad);
            const float maxLim = std::max(c.minAngleRad, c.maxAngleRad);

            if (c.enableLimits && (theta < minLim || theta > maxLim)) {
                const float corrAngle = (theta < minLim) ? (minLim - theta) : (maxLim - theta);
                const float wTwistA = pA.isDynamic ? std::max(0.0f, Point3D::Dot(hingeAxis, pA.rigidBody->ComputeWorldInvInertia(hingeAxis))) : 0.0f;
                const float wTwistB = (pB && pB->isDynamic) ? std::max(0.0f, Point3D::Dot(hingeAxis, pB->rigidBody->ComputeWorldInvInertia(hingeAxis))) : 0.0f;
                const float wSumTwist = wTwistA + wTwistB + (c.compliance * invDtSq);
                if (wSumTwist > 1e-6f) {
                    WakeProxyIfDynamic(pA.rigidBody);
                    if (pB) WakeProxyIfDynamic(pB->rigidBody);
                    const float deltaLambda = corrAngle / wSumTwist;
                    if (pA.isDynamic) {
                        ApplyAngularCorrection(*pA.transform, *pA.rigidBody, hingeAxis, wTwistA * deltaLambda);
                    }
                    if (pB && pB->isDynamic) {
                        ApplyAngularCorrection(*pB->transform, *pB->rigidBody, hingeAxis, -wTwistB * deltaLambda);
                    }
                }
            }

            if (pA.isDynamic && pA.collider && pA.collider->shape == ColliderShape::OBB) {
                pA.collider->orientation = pA.rigidBody->orientation;
            }
            if (pB && pB->isDynamic && pB->collider && pB->collider->shape == ColliderShape::OBB) {
                pB->collider->orientation = pB->rigidBody->orientation;
            }

            // Proyección de velocidad angular en la última pasada XPBD
            if (pass + 1U == xpbdPasses) {
                const Point3D omegaA = pA.isDynamic ? pA.rigidBody->angularVelocity : Point3D{0.0f, 0.0f, 0.0f};
                const Point3D omegaB = (pB && pB->isDynamic) ? pB->rigidBody->angularVelocity : Point3D{0.0f, 0.0f, 0.0f};
                const Point3D omegaRel = omegaB - omegaA;

                // 1) Amortiguar rotación relativa fuera del eje de bisagra (swing)
                const Point3D swingVel = omegaRel - hingeAxis * Point3D::Dot(omegaRel, hingeAxis);
                const float swingLenSq = Point3D::Dot(swingVel, swingVel);
                if (swingLenSq > 1e-8f) {
                    const Point3D swingDir = swingVel * Point3D::FastInvSqrt(swingLenSq);
                    const float wSwing = (pA.isDynamic ? Point3D::Dot(swingDir, pA.rigidBody->ComputeWorldInvInertia(swingDir)) : 0.0f) +
                                         ((pB && pB->isDynamic) ? Point3D::Dot(swingDir, pB->rigidBody->ComputeWorldInvInertia(swingDir)) : 0.0f);
                    if (wSwing > 1e-6f) {
                        const Point3D angImp = swingVel * (0.85f / wSwing);
                        if (pA.isDynamic) pA.rigidBody->ApplyAngularImpulse(angImp);
                        if (pB && pB->isDynamic) pB->rigidBody->ApplyAngularImpulse(angImp * -1.0f);
                    }
                }

                // 2) Cancelar velocidad de giro que siga violando el límite angular activo
                if (c.enableLimits) {
                    const float twistVel = Point3D::Dot(omegaA - omegaB, hingeAxis);
                    const bool hitLowLimit = (theta <= minLim + 1e-3f) && (twistVel < 0.0f);
                    const bool hitHighLimit = (theta >= maxLim - 1e-3f) && (twistVel > 0.0f);
                    if (hitLowLimit || hitHighLimit) {
                        const float wTwist = (pA.isDynamic ? Point3D::Dot(hingeAxis, pA.rigidBody->ComputeWorldInvInertia(hingeAxis)) : 0.0f) +
                                             ((pB && pB->isDynamic) ? Point3D::Dot(hingeAxis, pB->rigidBody->ComputeWorldInvInertia(hingeAxis)) : 0.0f);
                        if (wTwist > 1e-6f) {
                            const Point3D twistImp = hingeAxis * (-twistVel / wTwist);
                            if (pA.isDynamic) pA.rigidBody->ApplyAngularImpulse(twistImp);
                            if (pB && pB->isDynamic) pB->rigidBody->ApplyAngularImpulse(twistImp * -1.0f);
                        }
                    }
                }
            }
        }
    }
}

// =============================================================================
// Hibernación (Sleeping), Limpieza de Acumuladores y Telemetría
// =============================================================================

void RigidBodyPhysicsSystem::UpdateSleepingAndClearAccumulators(ECSWorld& world, float dt) noexcept {
    uint32_t activeCount = 0;
    uint32_t sleepCount = 0;

    world.ForEach<TransformComponent, RigidBodyComponent>(
        [&](Entity /*entity*/, TransformComponent& tf, RigidBodyComponent& rb) {
            rb.forceAccum = Point3D{0.0f, 0.0f, 0.0f};
            rb.torqueAccum = Point3D{0.0f, 0.0f, 0.0f};

            if (rb.motionType != RigidBodyMotionType::Dynamic) {
                return;
            }

            const float linSq = Point3D::Dot(rb.linearVelocity, rb.linearVelocity);
            const float angSq = Point3D::Dot(rb.angularVelocity, rb.angularVelocity);

            if (rb.canSleep) {
                if (linSq < kDefaultLinearSleepSq && angSq < kDefaultAngularSleepSq) {
                    rb.sleepTimer += dt;
                    if (rb.sleepTimer >= kSleepTimeThreshold) {
                        rb.isSleeping = true;
                        rb.linearVelocity = Point3D{0.0f, 0.0f, 0.0f};
                        rb.angularVelocity = Point3D{0.0f, 0.0f, 0.0f};
                    }
                } else {
                    rb.sleepTimer = 0.0f;
                    rb.isSleeping = false;
                }
            } else {
                rb.isSleeping = false;
            }

            if (rb.isSleeping) {
                ++sleepCount;
            } else {
                ++activeCount;
            }

            tf.worldMatrix = Matrix4x4::FromTRS(tf.position, rb.orientation, tf.scale);
            tf.isDirty = false;
        }
    );

    uint32_t activeConstraintCount = 0;
    for (size_t i = 0; i < m_constraintCount; ++i) {
        if (m_constraints[i].active) {
            ++activeConstraintCount;
        }
    }

    m_telemetry.activeBodies = activeCount;
    m_telemetry.sleepingBodies = sleepCount;
    m_telemetry.activeContacts = static_cast<uint32_t>(m_contactCount);
    m_telemetry.activeConstraints = activeConstraintCount;
    m_telemetry.solverIterations = m_solverIterations;
    m_telemetry.substeps = m_substeps;
}

// =============================================================================
// Utilidades de Gameplay y Pruebas Analíticas Estrechas
// =============================================================================

void RigidBodyPhysicsSystem::WakeAllBodies(ECSWorld& world) noexcept {
    world.ForEach<RigidBodyComponent>([](Entity /*e*/, RigidBodyComponent& rb) {
        rb.WakeUp();
    });
}

void RigidBodyPhysicsSystem::ApplyRadialExplosion(ECSWorld& world,
                                                  const Point3D& center,
                                                  float radius,
                                                  float peakImpulse,
                                                  float upwardBoost) noexcept {
    if (radius <= 0.01f) {
        return;
    }

    const float radiusSq = radius * radius;

    world.ForEach<TransformComponent, RigidBodyComponent>(
        [&](Entity /*entity*/, TransformComponent& tf, RigidBodyComponent& rb) {
            if (rb.motionType != RigidBodyMotionType::Dynamic || rb.invMass <= 0.0f) {
                return;
            }

            const Point3D delta = tf.position - center;
            const float distSq = Point3D::Dot(delta, delta);
            if (distSq > radiusSq) {
                return;
            }

            const float dist = std::sqrt(distSq);
            Point3D dir = (dist > 1e-4f) ? (delta * (1.0f / dist)) : Point3D{0.0f, 1.0f, 0.0f};
            dir.y += upwardBoost;
            dir = dir.Normalized();

            const float falloff = 1.0f - (dist / radius);
            const float impulseMag = peakImpulse * falloff;
            rb.WakeUp();

            // Aplicamos un pequeño offset inferior para inducir giro físico realista por torque
            const Point3D leverOffset{0.0f, -0.22f, 0.0f};
            rb.ApplyImpulseAtOffset(dir * impulseMag, leverOffset);
        }
    );
}

bool RigidBodyPhysicsSystem::IntersectSphereSphere(const Point3D& centerA, float radiusA,
                                                   const Point3D& centerB, float radiusB,
                                                   Point3D& outNormalAB,
                                                   Point3D& outContactPoint,
                                                   float& outPenetration) noexcept {
    const Point3D diff = centerB - centerA;
    const float sumRadii = radiusA + radiusB;
    const float distSq = Point3D::Dot(diff, diff);

    if (distSq >= sumRadii * sumRadii) {
        return false;
    }

    const float dist = std::sqrt(distSq);
    if (dist > 1e-5f) {
        outNormalAB = diff * (1.0f / dist);
    } else {
        outNormalAB = Point3D{0.0f, 1.0f, 0.0f};
    }

    outPenetration = sumRadii - dist;
    outContactPoint = centerA + (outNormalAB * (radiusA - outPenetration * 0.5f));
    return true;
}

bool RigidBodyPhysicsSystem::IntersectSphereAABB(const Point3D& sphereCenter, float sphereRadius,
                                                 const Point3D& boxCenter, const Point3D& boxHalfExtents,
                                                 Point3D& outNormalAB,
                                                 Point3D& outContactPoint,
                                                 float& outPenetration) noexcept {
    const Point3D boxMin = boxCenter - boxHalfExtents;
    const Point3D boxMax = boxCenter + boxHalfExtents;

    const Point3D closest{
        std::clamp(sphereCenter.x, boxMin.x, boxMax.x),
        std::clamp(sphereCenter.y, boxMin.y, boxMax.y),
        std::clamp(sphereCenter.z, boxMin.z, boxMax.z)
    };

    const Point3D diffBoxToSphere = sphereCenter - closest;
    const float distSq = Point3D::Dot(diffBoxToSphere, diffBoxToSphere);

    if (distSq > 1e-8f) {
        if (distSq >= sphereRadius * sphereRadius) {
            return false;
        }
        const float dist = std::sqrt(distSq);
        outNormalAB = (closest - sphereCenter) * (1.0f / dist);
        outPenetration = sphereRadius - dist;
        outContactPoint = closest;
        return true;
    }

    // Centro de la esfera contenido en el AABB: elegir cara de menor escape
    const Point3D local = sphereCenter - boxCenter;
    int bestAxis = 1;
    float bestDist = 1e30f;
    float bestSignAB = -1.0f;

    for (int axis = 0; axis < 3; ++axis) {
        const float extent = ReadAxis(boxHalfExtents, axis);
        const float coord = ReadAxis(local, axis);
        const float distPos = extent - coord;
        const float distNeg = extent + coord;

        if (distPos < bestDist) {
            bestDist = distPos;
            bestAxis = axis;
            bestSignAB = -1.0f; // Escape hacia +axis implica A -> B = -axis
        }
        if (distNeg < bestDist) {
            bestDist = distNeg;
            bestAxis = axis;
            bestSignAB = 1.0f;  // Escape hacia -axis implica A -> B = +axis
        }
    }

    outNormalAB = MakeAxisNormal(bestAxis, bestSignAB);
    outPenetration = bestDist + sphereRadius;
    outContactPoint = closest;
    return true;
}

bool RigidBodyPhysicsSystem::IntersectAABBAABB(const Point3D& centerA, const Point3D& halfExtA,
                                               const Point3D& centerB, const Point3D& halfExtB,
                                               Point3D& outNormalAB,
                                               Point3D& outContactPoint,
                                               float& outPenetration) noexcept {
    const Point3D delta = centerB - centerA;
    const float ox = (halfExtA.x + halfExtB.x) - std::abs(delta.x);
    if (ox <= 0.0f) return false;
    const float oy = (halfExtA.y + halfExtB.y) - std::abs(delta.y);
    if (oy <= 0.0f) return false;
    const float oz = (halfExtA.z + halfExtB.z) - std::abs(delta.z);
    if (oz <= 0.0f) return false;

    int bestAxis = 1;
    float minOverlap = oy;
    if (ox < minOverlap) {
        minOverlap = ox;
        bestAxis = 0;
    }
    if (oz < minOverlap) {
        minOverlap = oz;
        bestAxis = 2;
    }

    const float axisDelta = ReadAxis(delta, bestAxis);
    const float sign = (axisDelta >= 0.0f) ? 1.0f : -1.0f;
    outNormalAB = MakeAxisNormal(bestAxis, sign);
    outPenetration = minOverlap;

    // Punto representativo de contacto en el centro de la región de solapamiento AABB
    const Point3D minA = centerA - halfExtA;
    const Point3D maxA = centerA + halfExtA;
    const Point3D minB = centerB - halfExtB;
    const Point3D maxB = centerB + halfExtB;

    outContactPoint = Point3D{
        0.5f * (std::max(minA.x, minB.x) + std::min(maxA.x, maxB.x)),
        0.5f * (std::max(minA.y, minB.y) + std::min(maxA.y, maxB.y)),
        0.5f * (std::max(minA.z, minB.z) + std::min(maxA.z, maxB.z))
    };
    return true;
}

bool RigidBodyPhysicsSystem::IntersectSphereOBB(const Point3D& sphereCenter, float sphereRadius,
                                                const Point3D& obbCenter, const Point3D& obbHalfExtents,
                                                const Quaternion& obbOrientation,
                                                Point3D& outNormalAB,
                                                Point3D& outContactPoint,
                                                float& outPenetration) noexcept {
    const Quaternion q = obbOrientation.Normalized();
    const Quaternion qInv = q.Conjugate();
    const Point3D localSphere = qInv.Rotate(sphereCenter - obbCenter);

    Point3D localNormalAB{0.0f, 1.0f, 0.0f};
    Point3D localContact{0.0f, 0.0f, 0.0f};
    if (!IntersectSphereAABB(localSphere, sphereRadius,
                             Point3D{0.0f, 0.0f, 0.0f}, obbHalfExtents,
                             localNormalAB, localContact, outPenetration)) {
        return false;
    }

    outNormalAB = q.Rotate(localNormalAB).Normalized();
    outContactPoint = obbCenter + q.Rotate(localContact);
    return true;
}

bool RigidBodyPhysicsSystem::IntersectOBBOBB(const Point3D& centerA, const Point3D& halfExtA,
                                             const Quaternion& orientA,
                                             const Point3D& centerB, const Point3D& halfExtB,
                                             const Quaternion& orientB,
                                             Point3D& outNormalAB,
                                             Point3D& outContactPoint,
                                             float& outPenetration) noexcept {
    Point3D normalBA{0.0f, 1.0f, 0.0f};
    if (!CollisionSystem::IntersectOBBOBB(centerA, halfExtA, orientA,
                                          centerB, halfExtB, orientB,
                                          normalBA, outPenetration)) {
        return false;
    }

    // RigidBodyPhysicsSystem usa convención estricta A -> B
    outNormalAB = (normalBA * -1.0f).Normalized();

    const Point3D supportA = ComputeOBBSupportPoint(centerA, halfExtA, orientA, outNormalAB);
    const Point3D supportB = ComputeOBBSupportPoint(centerB, halfExtB, orientB, outNormalAB * -1.0f);
    outContactPoint = (supportA + supportB) * 0.5f;
    return true;
}

bool RigidBodyPhysicsSystem::IntersectOBBAABB(const Point3D& obbCenter, const Point3D& obbHalfExtents,
                                              const Quaternion& obbOrientation,
                                              const Point3D& aabbCenter, const Point3D& aabbHalfExtents,
                                              Point3D& outNormalAB,
                                              Point3D& outContactPoint,
                                              float& outPenetration) noexcept {
    return IntersectOBBOBB(obbCenter, obbHalfExtents, obbOrientation,
                           aabbCenter, aabbHalfExtents, Quaternion::Identity(),
                           outNormalAB, outContactPoint, outPenetration);
}

} // namespace Neleo
