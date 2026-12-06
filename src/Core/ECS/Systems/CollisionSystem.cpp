#include "Core/ECS/Systems/CollisionSystem.hpp"
#include "Core/Physics/SpatialHashGrid.hpp"
#include <array>
#include <cmath>
#include <algorithm>

namespace Neleo {

namespace {

[[nodiscard]] inline float ReadVecAxis(const Point3D& v, int axis) noexcept {
    if (axis == 0) return v.x;
    if (axis == 1) return v.y;
    return v.z;
}

[[nodiscard]] inline Point3D MakeLocalAxisNormal(int axis, float sign) noexcept {
    if (axis == 0) return Point3D{sign, 0.0f, 0.0f};
    if (axis == 1) return Point3D{0.0f, sign, 0.0f};
    return Point3D{0.0f, 0.0f, sign};
}

inline void ExtractOBBAxes(const Quaternion& orientation, Point3D outAxes[3]) noexcept {
    const Quaternion q = orientation.Normalized();
    outAxes[0] = q.Rotate(Point3D{1.0f, 0.0f, 0.0f}).Normalized();
    outAxes[1] = q.Rotate(Point3D{0.0f, 1.0f, 0.0f}).Normalized();
    outAxes[2] = q.Rotate(Point3D{0.0f, 0.0f, 1.0f}).Normalized();
}

[[nodiscard]] inline Point3D ComputeOBBWorldHalfExtents(const Point3D& halfExtents,
                                                        const Quaternion& orientation) noexcept {
    Point3D axes[3]{};
    ExtractOBBAxes(orientation, axes);
    return Point3D{
        std::abs(axes[0].x) * halfExtents.x + std::abs(axes[1].x) * halfExtents.y + std::abs(axes[2].x) * halfExtents.z,
        std::abs(axes[0].y) * halfExtents.x + std::abs(axes[1].y) * halfExtents.y + std::abs(axes[2].y) * halfExtents.z,
        std::abs(axes[0].z) * halfExtents.x + std::abs(axes[1].z) * halfExtents.y + std::abs(axes[2].z) * halfExtents.z
    };
}

} // namespace

bool CollisionSystem::IntersectSphereSphere(const Point3D& centerA, float radiusA,
                                            const Point3D& centerB, float radiusB,
                                            Point3D& outNormal, float& outPenetration) noexcept {
    // -------------------------------------------------------------------------
    // ALGORITMO: Intersección Esfera vs Esfera
    // Fuente: Christer Ericson (Real-Time Collision Detection, Cap. 4.3.1)
    // -------------------------------------------------------------------------
    // 1. Vector de desplazamiento relativo entre centros: d = cA - cB
    float dx = centerA.x - centerB.x;
    float dy = centerA.y - centerB.y;
    float dz = centerA.z - centerB.z;
    float distSq = dx * dx + dy * dy + dz * dz;
    float sumRadius = radiusA + radiusB;

    // Comprobación de corte temprana con distancia al cuadrado:
    // Si distSq >= (rA + rB)^2, no hay solapamiento geométrico posible.
    if (distSq >= sumRadius * sumRadius) {
        return false;
    }

    // 2. Cálculo de la distancia euclídea y vector normal unitario
    float dist = std::sqrt(distSq);
    if (dist > 1e-5f) {
        float invDist = 1.0f / dist;
        // Vector normal apuntando de B hacia A (dirección de expulsión para A)
        outNormal = Point3D{dx * invDist, dy * invDist, dz * invDist};
        outPenetration = sumRadius - dist;
    } else {
        // Caso degenerado: Centros coincidentes -> normal de escape por defecto hacia +Z
        outNormal = Point3D{0.0f, 0.0f, 1.0f};
        outPenetration = sumRadius;
    }
    return true;
}

bool CollisionSystem::IntersectSphereAABB(const Point3D& sphereCenter, float sphereRadius,
                                          const Point3D& boxMin, const Point3D& boxMax,
                                          Point3D& outNormal, float& outPenetration) noexcept {
    // -------------------------------------------------------------------------
    // ALGORITMO: Punto Más Cercano en AABB e Intersección con Esfera
    // Fuente: James Arvo (Graphics Gems 1990) & Christer Ericson (Cap. 5.1.3)
    // -------------------------------------------------------------------------
    // 1. Proyectar ortogonalmente el centro de la esfera sobre los límites del AABB:
    //    q_i = clamp(c_i, min_i, max_i) para cada eje X, Y, Z.
    float closestX = std::clamp(sphereCenter.x, boxMin.x, boxMax.x);
    float closestY = std::clamp(sphereCenter.y, boxMin.y, boxMax.y);
    float closestZ = std::clamp(sphereCenter.z, boxMin.z, boxMax.z);

    // Vector desde el punto más cercano al centro de la esfera: d = c - q
    float dx = sphereCenter.x - closestX;
    float dy = sphereCenter.y - closestY;
    float dz = sphereCenter.z - closestZ;
    float distSq = dx * dx + dy * dy + dz * dz;

    // Descarte temprano si la distancia al cuadrado excede el radio al cuadrado
    if (distSq > sphereRadius * sphereRadius) {
        return false;
    }

    // -------------------------------------------------------------------------
    // CASO A: El centro de la esfera está fuera del AABB pero su corteza solapa
    // -------------------------------------------------------------------------
    if (distSq > 1e-6f) {
        float dist = std::sqrt(distSq);
        float invDist = 1.0f / dist;
        // Normal apuntando desde el punto de contacto en la superficie de la caja hacia la esfera
        outNormal = Point3D{dx * invDist, dy * invDist, dz * invDist};
        outPenetration = sphereRadius - dist;
        return true;
    }

    // -------------------------------------------------------------------------
    // CASO B: El centro de la esfera penetró dentro del volumen interno del AABB
    // Se calcula la distancia mínima a cada una de las 6 caras y se expulsa
    // por la cara más próxima (Minimum Translation Vector - MTV).
    // Fuente: Christer Ericson (Cap. 7.1 "Penetration Depth Estimation")
    // -------------------------------------------------------------------------
    float dLeft   = sphereCenter.x - boxMin.x; // Distancia a cara X-min
    float dRight  = boxMax.x - sphereCenter.x; // Distancia a cara X-max
    float dBottom = sphereCenter.y - boxMin.y; // Distancia a cara Y-min
    float dTop    = boxMax.y - sphereCenter.y; // Distancia a cara Y-max
    float dFront  = sphereCenter.z - boxMin.z; // Distancia a cara Z-min
    float dBack   = boxMax.z - sphereCenter.z; // Distancia a cara Z-max

    float minDist = std::min({dLeft, dRight, dBottom, dTop, dFront, dBack});
    if (minDist == dLeft) {
        outNormal = Point3D{-1.0f, 0.0f, 0.0f};
        outPenetration = dLeft + sphereRadius;
    } else if (minDist == dRight) {
        outNormal = Point3D{1.0f, 0.0f, 0.0f};
        outPenetration = dRight + sphereRadius;
    } else if (minDist == dBottom) {
        outNormal = Point3D{0.0f, -1.0f, 0.0f};
        outPenetration = dBottom + sphereRadius;
    } else if (minDist == dTop) {
        outNormal = Point3D{0.0f, 1.0f, 0.0f};
        outPenetration = dTop + sphereRadius;
    } else if (minDist == dFront) {
        outNormal = Point3D{0.0f, 0.0f, -1.0f};
        outPenetration = dFront + sphereRadius;
    } else {
        outNormal = Point3D{0.0f, 0.0f, 1.0f};
        outPenetration = dBack + sphereRadius;
    }
    return true;
}

bool CollisionSystem::IntersectSphereOBB(const Point3D& sphereCenter, float sphereRadius,
                                         const Point3D& obbCenter, const Point3D& obbHalfExtents,
                                         const Quaternion& obbOrientation,
                                         Point3D& outNormal, float& outPenetration) noexcept {
    const Quaternion q = obbOrientation.Normalized();
    const Quaternion qInv = q.Conjugate();
    const Point3D localSphereCenter = qInv.Rotate(sphereCenter - obbCenter);

    Point3D localNormal{0.0f, 1.0f, 0.0f};
    if (!IntersectSphereAABB(localSphereCenter, sphereRadius,
                             obbHalfExtents * -1.0f, obbHalfExtents,
                             localNormal, outPenetration)) {
        return false;
    }

    outNormal = q.Rotate(localNormal).Normalized();
    return true;
}

bool CollisionSystem::IntersectOBBOBB(const Point3D& centerA, const Point3D& halfExtA,
                                      const Quaternion& orientA,
                                      const Point3D& centerB, const Point3D& halfExtB,
                                      const Quaternion& orientB,
                                      Point3D& outNormal, float& outPenetration) noexcept {
    // -------------------------------------------------------------------------
    // ALGORITMO: Teorema de Ejes Separadores (SAT 15 ejes para OBB vs OBB)
    // Fuente: Gottschalk (OBBTree 1996) & Christer Ericson (Cap. 4.4.1)
    // -------------------------------------------------------------------------
    Point3D A[3]{};
    Point3D B[3]{};
    ExtractOBBAxes(orientA, A);
    ExtractOBBAxes(orientB, B);

    const float eA[3] = {halfExtA.x, halfExtA.y, halfExtA.z};
    const float eB[3] = {halfExtB.x, halfExtB.y, halfExtB.z};

    float R[3][3]{};
    float absR[3][3]{};
    constexpr float kParallelEpsilon = 1e-5f;

    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            R[i][j] = Point3D::Dot(A[i], B[j]);
            absR[i][j] = std::abs(R[i][j]) + kParallelEpsilon;
        }
    }

    const Point3D tWorld = centerB - centerA;
    const float tA[3] = {
        Point3D::Dot(tWorld, A[0]),
        Point3D::Dot(tWorld, A[1]),
        Point3D::Dot(tWorld, A[2])
    };

    float minPenetration = 1.0e30f;
    Point3D bestAxis{0.0f, 1.0f, 0.0f};

    // 1. Tres ejes de caras de A: L = A_i
    for (int i = 0; i < 3; ++i) {
        const float ra = eA[i];
        const float rb = eB[0] * absR[i][0] + eB[1] * absR[i][1] + eB[2] * absR[i][2];
        const float dist = std::abs(tA[i]);
        const float overlap = (ra + rb) - dist;
        if (overlap <= 0.0f) {
            return false;
        }
        if (overlap < minPenetration) {
            minPenetration = overlap;
            bestAxis = A[i];
        }
    }

    // 2. Tres ejes de caras de B: L = B_j
    for (int j = 0; j < 3; ++j) {
        const float ra = eA[0] * absR[0][j] + eA[1] * absR[1][j] + eA[2] * absR[2][j];
        const float rb = eB[j];
        const float proj = tA[0] * R[0][j] + tA[1] * R[1][j] + tA[2] * R[2][j];
        const float overlap = (ra + rb) - std::abs(proj);
        if (overlap <= 0.0f) {
            return false;
        }
        if (overlap < minPenetration) {
            minPenetration = overlap;
            bestAxis = B[j];
        }
    }

    // 3. Nueve ejes de productos cruzados entre aristas: L = A_i x B_j
    for (int i = 0; i < 3; ++i) {
        const int i1 = (i + 1) % 3;
        const int i2 = (i + 2) % 3;
        for (int j = 0; j < 3; ++j) {
            const int j1 = (j + 1) % 3;
            const int j2 = (j + 2) % 3;

            const Point3D crossAxis = Point3D::Cross(A[i], B[j]);
            const float lenSq = Point3D::Dot(crossAxis, crossAxis);
            if (lenSq < 1e-6f) {
                // Aristas casi paralelas: cubierto por los 6 ejes de caras
                continue;
            }

            const float ra = eA[i1] * absR[i2][j] + eA[i2] * absR[i1][j];
            const float rb = eB[j1] * absR[i][j2] + eB[j2] * absR[i][j1];
            const float proj = tA[i2] * R[i1][j] - tA[i1] * R[i2][j];
            const float rawOverlap = (ra + rb) - std::abs(proj);
            if (rawOverlap <= 0.0f) {
                return false;
            }

            const float invLen = Point3D::FastInvSqrt(lenSq);
            const float metricPenetration = rawOverlap * invLen;
            // Ligera preferencia por ejes de caras ante empates numéricos (anti-jitter)
            if (metricPenetration < minPenetration * 0.999f) {
                minPenetration = metricPenetration;
                bestAxis = crossAxis * invLen;
            }
        }
    }

    // Convención CollisionSystem: outNormal apunta desde B hacia A
    const Point3D bToA = centerA - centerB;
    if (Point3D::Dot(bestAxis, bToA) < 0.0f) {
        bestAxis = bestAxis * -1.0f;
    }

    outNormal = bestAxis.Normalized();
    outPenetration = minPenetration;
    return true;
}

bool CollisionSystem::IntersectOBBAABB(const Point3D& obbCenter, const Point3D& obbHalfExtents,
                                       const Quaternion& obbOrientation,
                                       const Point3D& aabbMin, const Point3D& aabbMax,
                                       Point3D& outNormal, float& outPenetration) noexcept {
    const Point3D aabbCenter = (aabbMin + aabbMax) * 0.5f;
    const Point3D aabbHalfExt = (aabbMax - aabbMin) * 0.5f;
    return IntersectOBBOBB(obbCenter, obbHalfExtents, obbOrientation,
                           aabbCenter, aabbHalfExt, Quaternion::Identity(),
                           outNormal, outPenetration);
}

bool CollisionSystem::RaycastOBB(const Point3D& rayOrigin, const Point3D& rayDir, float maxDist,
                                 const Point3D& obbCenter, const Point3D& obbHalfExtents,
                                 const Quaternion& obbOrientation,
                                 RaycastHit& outHit) noexcept {
    outHit = RaycastHit{};
    if (maxDist < 0.0f) {
        return false;
    }

    const float dirLenSq = Point3D::Dot(rayDir, rayDir);
    if (dirLenSq < 1e-8f) {
        return false;
    }
    const Point3D dirNorm = rayDir * Point3D::FastInvSqrt(dirLenSq);

    const Quaternion q = obbOrientation.Normalized();
    const Quaternion qInv = q.Conjugate();
    const Point3D localOrigin = qInv.Rotate(rayOrigin - obbCenter);
    const Point3D localDir = qInv.Rotate(dirNorm);

    float tMin = -1.0e30f;
    float tMax = maxDist;
    int hitAxis = 0;
    float hitSign = 1.0f;

    for (int axis = 0; axis < 3; ++axis) {
        const float orig = ReadVecAxis(localOrigin, axis);
        const float dir = ReadVecAxis(localDir, axis);
        const float ext = ReadVecAxis(obbHalfExtents, axis);

        if (std::abs(dir) < 1e-6f) {
            if (orig < -ext || orig > ext) {
                return false;
            }
            continue;
        }

        const float invD = 1.0f / dir;
        float t1 = (-ext - orig) * invD;
        float t2 = (ext - orig) * invD;
        float nSign = -1.0f;
        if (t1 > t2) {
            std::swap(t1, t2);
            nSign = 1.0f;
        }

        if (t1 > tMin) {
            tMin = t1;
            hitAxis = axis;
            hitSign = nSign;
        }
        if (t2 < tMax) {
            tMax = t2;
        }
        if (tMin > tMax || tMax < 0.0f) {
            return false;
        }
    }

    if (tMin > maxDist) {
        return false;
    }

    Point3D localNormal{0.0f, 1.0f, 0.0f};
    float hitDist = 0.0f;

    if (tMin >= 0.0f) {
        hitDist = tMin;
        localNormal = MakeLocalAxisNormal(hitAxis, hitSign);
    } else {
        // Origen contenido dentro del OBB: distancia 0 y normal hacia la cara más cercana
        hitDist = 0.0f;
        float bestFaceDist = 1.0e30f;
        int bestAxis = 0;
        float bestSign = 1.0f;
        for (int axis = 0; axis < 3; ++axis) {
            const float coord = ReadVecAxis(localOrigin, axis);
            const float ext = ReadVecAxis(obbHalfExtents, axis);
            const float dPos = ext - coord;
            const float dNeg = ext + coord;
            if (dPos < bestFaceDist) {
                bestFaceDist = dPos;
                bestAxis = axis;
                bestSign = 1.0f;
            }
            if (dNeg < bestFaceDist) {
                bestFaceDist = dNeg;
                bestAxis = axis;
                bestSign = -1.0f;
            }
        }
        localNormal = MakeLocalAxisNormal(bestAxis, bestSign);
    }

    outHit.hit = true;
    outHit.distance = hitDist;
    outHit.point = rayOrigin + (dirNorm * hitDist);
    outHit.normal = q.Rotate(localNormal).Normalized();
    return true;
}

bool CollisionSystem::SweepSphereAABB(const Point3D& startCenter,
                                      const Point3D& endCenter,
                                      float radius,
                                      const Point3D& boxMin,
                                      const Point3D& boxMax,
                                      SweptSphereHit& outHit) noexcept {
    outHit = SweptSphereHit{};
    auto isFinitePt = [](const Point3D& p) noexcept {
        return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
    };
    if (!isFinitePt(startCenter) || !isFinitePt(endCenter) ||
        !isFinitePt(boxMin) || !isFinitePt(boxMax) ||
        !std::isfinite(radius) || radius <= 0.0f) {
        return false;
    }

    const Point3D safeMin{
        std::min(boxMin.x, boxMax.x),
        std::min(boxMin.y, boxMax.y),
        std::min(boxMin.z, boxMax.z)
    };
    const Point3D safeMax{
        std::max(boxMin.x, boxMax.x),
        std::max(boxMin.y, boxMax.y),
        std::max(boxMin.z, boxMax.z)
    };

    Point3D initialNormal{0.0f, 1.0f, 0.0f};
    float initialPen = 0.0f;
    if (IntersectSphereAABB(startCenter, radius, safeMin, safeMax, initialNormal, initialPen)) {
        outHit.hit = true;
        outHit.toi = 0.0f;
        outHit.contactNormal = initialNormal;
        outHit.contactPoint = startCenter - (initialNormal * std::max(0.0f, radius - initialPen));
        return true;
    }

    const Point3D delta = endCenter - startCenter;
    const float dist = delta.Length();
    if (!std::isfinite(dist) || dist <= 1e-6f) {
        return false;
    }

    const Point3D boxCenter = (safeMin + safeMax) * 0.5f;
    const Point3D boxHalf = (safeMax - safeMin) * 0.5f;
    const Point3D expandedHalf{boxHalf.x + radius, boxHalf.y + radius, boxHalf.z + radius};

    RaycastHit rayHit{};
    if (!RaycastOBB(startCenter, delta * (1.0f / dist), dist, boxCenter, expandedHalf, Quaternion::Identity(), rayHit)) {
        return false;
    }

    const float tLow = std::clamp(rayHit.distance / dist, 0.0f, 1.0f);
    Point3D hitNormal{0.0f, 1.0f, 0.0f};
    float hitPen = 0.0f;
    float tFinal = tLow;

    if (!IntersectSphereAABB(startCenter + (delta * tLow), radius, safeMin, safeMax, hitNormal, hitPen)) {
        // Conservative Advancement acotado en la region redondeada de esquina/arista
        constexpr int kMaxCAIterations = 24;
        float tCur = tLow;
        bool foundHit = false;
        for (int iter = 0; iter < kMaxCAIterations; ++iter) {
            const Point3D c = startCenter + (delta * tCur);
            const Point3D closest{
                std::clamp(c.x, safeMin.x, safeMax.x),
                std::clamp(c.y, safeMin.y, safeMax.y),
                std::clamp(c.z, safeMin.z, safeMax.z)
            };
            const Point3D diff = c - closest;
            const float centerDist = diff.Length();
            const float sepDist = centerDist - radius;

            if (sepDist <= 1e-4f) {
                hitNormal = (centerDist > 1e-6f) ? (diff * (1.0f / centerDist)) : Point3D{0.0f, 1.0f, 0.0f};
                hitPen = std::max(0.0f, -sepDist);
                tFinal = tCur;
                foundHit = true;
                break;
            }

            if (tCur >= 1.0f) {
                break;
            }

            const float dtStep = std::max(1e-4f, sepDist / dist);
            tCur = std::min(1.0f, tCur + dtStep);
        }

        if (!foundHit) {
            return false;
        }
    }

    const Point3D hitCenter = startCenter + (delta * tFinal);
    outHit.hit = true;
    outHit.toi = tFinal;
    outHit.contactNormal = hitNormal;
    outHit.contactPoint = hitCenter - (hitNormal * std::max(0.0f, radius - hitPen));
    return true;
}

bool CollisionSystem::SweepSphereOBB(const Point3D& startCenter,
                                     const Point3D& endCenter,
                                     float radius,
                                     const Point3D& obbCenter,
                                     const Point3D& obbHalfExtents,
                                     const Quaternion& obbOrientation,
                                     SweptSphereHit& outHit) noexcept {
    outHit = SweptSphereHit{};
    if (!std::isfinite(obbHalfExtents.x) || !std::isfinite(obbHalfExtents.y) || !std::isfinite(obbHalfExtents.z) ||
        obbHalfExtents.x <= 0.0f || obbHalfExtents.y <= 0.0f || obbHalfExtents.z <= 0.0f) {
        return false;
    }

    const Quaternion q = obbOrientation.Normalized();
    const Quaternion invQ = q.Conjugate();
    const Point3D localStart = invQ.Rotate(startCenter - obbCenter);
    const Point3D localEnd = invQ.Rotate(endCenter - obbCenter);
    const Point3D localMin{-obbHalfExtents.x, -obbHalfExtents.y, -obbHalfExtents.z};
    const Point3D localMax{obbHalfExtents.x, obbHalfExtents.y, obbHalfExtents.z};

    SweptSphereHit localHit{};
    if (!SweepSphereAABB(localStart, localEnd, radius, localMin, localMax, localHit)) {
        return false;
    }

    outHit.hit = true;
    outHit.toi = localHit.toi;
    outHit.contactPoint = obbCenter + q.Rotate(localHit.contactPoint);
    outHit.contactNormal = q.Rotate(localHit.contactNormal).Normalized();
    return true;
}

void CollisionSystem::Update(ECSWorld& world, float /*dt*/) noexcept {
    // -------------------------------------------------------------------------
    // ETAPA 1: Reiniciar el estado de contacto por frame en todos los colisionadores
    // -------------------------------------------------------------------------
    world.ForEach<ColliderComponent>([](Entity /*ent*/, ColliderComponent& col) {
        col.isColliding = false;
        col.penetrationDepth = 0.0f;
        col.collidedEntity = Entity::Null;
    });

    // -------------------------------------------------------------------------
    // ETAPA 2: [OPT-275] Indexacion Broadphase SpatialHashGrid + Resolucion Fisica
    // -------------------------------------------------------------------------
    struct StaticColliderEntry {
        Entity entity{Entity::Null};
        const TransformComponent* trans{nullptr};
        ColliderComponent* col{nullptr};
    };

    static constexpr size_t MAX_STATIC_COLLIDERS = 256;
    std::array<StaticColliderEntry, MAX_STATIC_COLLIDERS> staticEntries{};
    size_t staticCount = 0;
    static SpatialHashGrid s_staticGrid{4.0f};
    s_staticGrid.Clear();

    world.ForEach<TransformComponent, ColliderComponent>(
        [&](Entity statEnt, TransformComponent& statTrans, ColliderComponent& statCol) {
            if (!statCol.isStatic || !statCol.isSolid || staticCount >= MAX_STATIC_COLLIDERS) {
                return;
            }
            const uint32_t idx = static_cast<uint32_t>(staticCount++);
            staticEntries[idx] = StaticColliderEntry{statEnt, &statTrans, &statCol};

            const Point3D c = statTrans.position + statCol.localOffset;
            if (statCol.shape == ColliderShape::Sphere) {
                const Point3D minP{c.x - statCol.radius, statTrans.position.y - 0.5f, c.z - statCol.radius};
                const Point3D maxP{c.x + statCol.radius, statTrans.position.y + 4.2f, c.z + statCol.radius};
                s_staticGrid.Insert(idx, minP, maxP);
            } else if (statCol.shape == ColliderShape::OBB) {
                const Point3D worldHalf = ComputeOBBWorldHalfExtents(statCol.halfExtents, statCol.orientation);
                s_staticGrid.Insert(idx, c - worldHalf, c + worldHalf);
            } else {
                s_staticGrid.Insert(idx, c - statCol.halfExtents, c + statCol.halfExtents);
            }
        }
    );

    uint32_t queryIds[MAX_STATIC_COLLIDERS]{};

    world.ForEach<TransformComponent, ColliderComponent>(
        [&](Entity dynEnt, TransformComponent& dynTrans, ColliderComponent& dynCol) {
            // Solo procesar entidades móviles sólidas (ej. Personaje Jugador)
            if (dynCol.isStatic || !dynCol.isSolid) {
                return;
            }

            Point3D dynCenter = dynTrans.position + dynCol.localOffset;
            float dynRadius = dynCol.radius;

            const size_t candCount = s_staticGrid.QuerySphere(dynCenter, dynRadius + 0.5f,
                                                              queryIds, MAX_STATIC_COLLIDERS);

            for (size_t ci = 0; ci < candCount; ++ci) {
                const StaticColliderEntry& entry = staticEntries[queryIds[ci]];
                const Entity statEnt = entry.entity;
                const TransformComponent& statTrans = *entry.trans;
                ColliderComponent& statCol = *entry.col;

                if (dynEnt == statEnt) {
                    continue;
                }
                if ((dynCol.collisionMask & statCol.layer) == 0) {
                    continue;
                }

                Point3D normal{0.0f, 0.0f, 0.0f};
                float penetration = 0.0f;
                bool hit = false;

                if (statCol.shape == ColliderShape::Sphere) {
                    Point3D statCenter = statTrans.position + statCol.localOffset;
                    if (dynCenter.y + dynRadius > statTrans.position.y - 0.5f &&
                        dynCenter.y - dynRadius < statTrans.position.y + 4.2f) {
                        Point3D flatA{dynCenter.x, 0.0f, dynCenter.z};
                        Point3D flatB{statCenter.x, 0.0f, statCenter.z};
                        hit = IntersectSphereSphere(flatA, dynRadius, flatB, statCol.radius, normal, penetration);
                    }
                } else if (statCol.shape == ColliderShape::AABB) {
                    Point3D boxCenter = statTrans.position + statCol.localOffset;
                    Point3D boxMin = boxCenter - statCol.halfExtents;
                    Point3D boxMax = boxCenter + statCol.halfExtents;
                    hit = IntersectSphereAABB(dynCenter, dynRadius, boxMin, boxMax, normal, penetration);
                } else if (statCol.shape == ColliderShape::OBB) {
                    Point3D boxCenter = statTrans.position + statCol.localOffset;
                    hit = IntersectSphereOBB(dynCenter, dynRadius, boxCenter,
                                             statCol.halfExtents, statCol.orientation,
                                             normal, penetration);
                }

                if (hit && penetration > 0.0f) {
                    Point3D slideNormal{normal.x, 0.0f, normal.z};
                    float lenSq = slideNormal.x * slideNormal.x + slideNormal.z * slideNormal.z;
                    if (lenSq > 1e-5f) {
                        float invLen = 1.0f / std::sqrt(lenSq);
                        slideNormal.x *= invLen;
                        slideNormal.z *= invLen;
                    } else {
                        slideNormal = normal;
                    }

                    dynTrans.position.x += slideNormal.x * penetration;
                    dynTrans.position.z += slideNormal.z * penetration;
                    dynTrans.MarkDirty();
                    dynCenter = dynTrans.position + dynCol.localOffset;

                    if (auto* kcc = world.GetComponent<KinematicCharacterComponent>(dynEnt)) {
                        float vn = kcc->velocity.x * slideNormal.x + kcc->velocity.z * slideNormal.z;
                        if (vn < 0.0f) {
                            kcc->velocity.x -= vn * slideNormal.x;
                            kcc->velocity.z -= vn * slideNormal.z;
                        }
                    }

                    dynCol.isColliding = true;
                    dynCol.contactNormal = slideNormal;
                    dynCol.penetrationDepth = penetration;
                    dynCol.collidedEntity = statEnt;

                    statCol.isColliding = true;
                    statCol.contactNormal = slideNormal * -1.0f;
                    statCol.penetrationDepth = penetration;
                    statCol.collidedEntity = dynEnt;
                }
            }
        }
    );

    // -------------------------------------------------------------------------
    // ETAPA 3: Evaluación de Volúmenes Trigger Espaciales (Autómata de Flancos)
    // Fuente: Jason Gregory (Cap. 16 "Gameplay Foundation & Trigger Volumes")
    // -------------------------------------------------------------------------
    world.ForEach<TransformComponent, TriggerComponent>(
        [&world](Entity /*trigEnt*/, const TransformComponent& trigTrans, TriggerComponent& trig) {
            // Actualizar historial de estado
            trig.wasInside = trig.isInside;
            trig.isInside = false;
            trig.enteredThisFrame = false;
            trig.exitedThisFrame = false;
            trig.triggeringEntity = Entity::Null;

            if (!trig.isActive) {
                return;
            }

            Point3D trigCenter = trigTrans.position + trig.localOffset;

            // Comprobar solapamiento con cualquier entidad perteneciente a Layer_Player
            world.ForEach<TransformComponent, ColliderComponent>(
                [&](Entity actorEnt, const TransformComponent& actorTrans, const ColliderComponent& actorCol) {
                    if (actorCol.isStatic || (actorCol.layer & Layer_Player) == 0) {
                        return;
                    }

                    Point3D actorCenter = actorTrans.position + actorCol.localOffset;
                    Point3D dummyNormal{};
                    float dummyPen = 0.0f;

                    if (IntersectSphereSphere(actorCenter, actorCol.radius, trigCenter, trig.radius, dummyNormal, dummyPen)) {
                        trig.isInside = true;
                        trig.triggeringEntity = actorEnt;
                    }
                }
            );

            // Flanco de Subida (OnTriggerEnter): No estaba dentro en t-1 y está dentro en t
            if (trig.isInside && !trig.wasInside) {
                trig.enteredThisFrame = true;
                ++trig.activationCount;

                // Comportamiento semántico para plataformas de salto (BouncePad)
                if (trig.type == TriggerType::BouncePad && trig.triggeringEntity != Entity::Null) {
                    if (auto* kcc = world.GetComponent<KinematicCharacterComponent>(trig.triggeringEntity)) {
                        kcc->velocity.y = trig.bounceImpulse;
                        kcc->isGrounded = false;
                        kcc->isJumping = true;
                    }
                }

                // Comportamiento semántico para coleccionables de un solo uso (One-Shot)
                if (trig.type == TriggerType::Collectible && trig.oneShot) {
                    trig.isCollected = true;
                    trig.isActive = false;
                }
            } 
            // Flanco de Bajada (OnTriggerExit): Estaba dentro en t-1 y ya no está dentro en t
            else if (!trig.isInside && trig.wasInside) {
                trig.exitedThisFrame = true;
            }
        }
    );
}

} // namespace Neleo
