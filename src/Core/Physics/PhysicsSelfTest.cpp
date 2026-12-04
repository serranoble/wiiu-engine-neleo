#include "Core/Physics/PhysicsSelfTest.hpp"
#include "Core/Physics/SpatialHashGrid.hpp"
#include "Core/Spatial/SpatialBVH.hpp"
#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Systems/CollisionSystem.hpp"
#include "Core/ECS/Systems/RigidBodyPhysicsSystem.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>

namespace Neleo::Physics {

void PhysicsSelfTest::RunAll(Diagnostics::EngineSelfTestReport& outReport) {
    // 1. SpatialHashGrid: inserción de esferas, consulta sin duplicados y limpieza O(1)
    {
        SpatialHashGrid grid(4.0f);
        grid.Clear();
        grid.InsertSphere(1u, Point3D{0.0f, 0.0f, 0.0f}, 1.5f);
        grid.InsertSphere(2u, Point3D{2.0f, 0.0f, 0.0f}, 1.5f);
        grid.InsertSphere(3u, Point3D{40.0f, 0.0f, 0.0f}, 1.0f);

        uint32_t outIds[8]{};
        const size_t countNear = grid.QuerySphere(Point3D{1.0f, 0.0f, 0.0f}, 2.0f, outIds, 8u);
        bool has1 = false;
        bool has2 = false;
        bool has3 = false;
        for (size_t i = 0; i < countNear; ++i) {
            if (outIds[i] == 1u) has1 = true;
            if (outIds[i] == 2u) has2 = true;
            if (outIds[i] == 3u) has3 = true;
        }

        grid.Clear();
        const size_t countAfterClear = grid.QuerySphere(Point3D{1.0f, 0.0f, 0.0f}, 2.0f, outIds, 8u);
        const bool ok = has1 && has2 && !has3 && (countNear == 2u) && (countAfterClear == 0u);
        outReport.Record("PHYS", "SPATIAL_HASH_GRID", ok,
                         ok ? "BROADPHASE O(1) OK" : "FALLO SPATIAL HASH GRID");
    }

    // 2. Intersección AABB / Esfera y acotamiento finito
    {
        SpatialAABB a(Point3D{-2.0f, 0.0f, -2.0f}, Point3D{2.0f, 4.0f, 2.0f});
        SpatialAABB b(Point3D{1.5f, 1.0f, 1.5f}, Point3D{3.5f, 3.0f, 3.5f});
        SpatialAABB c(Point3D{10.0f, 10.0f, 10.0f}, Point3D{12.0f, 12.0f, 12.0f});

        Point3D pos{0.0f, 10.0f, 0.0f};
        Point3D vel{0.0f, 0.0f, 0.0f};
        constexpr float dt = 1.0f / 60.0f;
        constexpr float gravity = -9.81f;
        for (int i = 0; i < 60; ++i) {
            vel.y += gravity * dt;
            pos.y += vel.y * dt;
        }

        const bool ok = a.IntersectsAABB(b) && !a.IntersectsAABB(c) &&
                        std::isfinite(pos.y) && (pos.y < 6.0f) && (pos.y > 4.0f);
        outReport.Record("PHYS", "PHYSICS_AABB_BOUNDS", ok,
                         ok ? "AABB + INTEGRACION OK" : "FALLO COLISION/INTEGRACION");
    }

    // 3. [Fase 3] OBB SAT 15 ejes (OBB-OBB, OBB-Sphere, OBB-AABB + resolucion MTV)
    {
        const Quaternion rot45Y = Quaternion::FromAxisAngle(Point3D{0.0f, 1.0f, 0.0f}, 0.78539816f);
        const Quaternion rot30Z = Quaternion::FromAxisAngle(Point3D{0.0f, 0.0f, 1.0f}, 0.52359878f);
        const Point3D halfExt{1.0f, 0.5f, 0.5f};

        Point3D normal{0.0f, 0.0f, 0.0f};
        float pen = 0.0f;

        // OBB-OBB separados vs solapados + separacion por MTV
        const bool sepOBB = !CollisionSystem::IntersectOBBOBB(
            Point3D{0.0f, 0.0f, 0.0f}, halfExt, rot45Y,
            Point3D{2.5f, 0.0f, 0.0f}, halfExt, rot30Z,
            normal, pen);

        const Point3D centerA{0.0f, 0.0f, 0.0f};
        const Point3D centerB{1.2f, 0.0f, 0.0f};
        const bool hitOBB = CollisionSystem::IntersectOBBOBB(
            centerA, halfExt, rot45Y,
            centerB, halfExt, rot30Z,
            normal, pen);
        const float normalLen = normal.Length();
        bool separatedAfterMTV = false;
        if (hitOBB && pen > 0.0f && std::abs(normalLen - 1.0f) < 1e-3f) {
            const Point3D resolvedA = centerA + (normal * (pen + 0.002f));
            Point3D dummyN{};
            float dummyP = 0.0f;
            separatedAfterMTV = !CollisionSystem::IntersectOBBOBB(
                resolvedA, halfExt, rot45Y,
                centerB, halfExt, rot30Z,
                dummyN, dummyP);
        }

        // Sphere-OBB
        Point3D sNorm{};
        float sPen = 0.0f;
        const bool hitSphere = CollisionSystem::IntersectSphereOBB(
            Point3D{0.6f, 0.0f, 0.6f}, 0.5f,
            Point3D{0.0f, 0.0f, 0.0f}, Point3D{1.0f, 0.5f, 0.5f}, rot45Y,
            sNorm, sPen);
        const bool sepSphere = !CollisionSystem::IntersectSphereOBB(
            Point3D{2.2f, 0.0f, 2.2f}, 0.4f,
            Point3D{0.0f, 0.0f, 0.0f}, Point3D{1.0f, 0.5f, 0.5f}, rot45Y,
            sNorm, sPen);

        // OBB-AABB
        Point3D oaNorm{};
        float oaPen = 0.0f;
        const bool hitOA = CollisionSystem::IntersectOBBAABB(
            Point3D{0.0f, 0.0f, 0.0f}, halfExt, rot45Y,
            Point3D{0.6f, -0.5f, -0.5f}, Point3D{1.6f, 0.5f, 0.5f},
            oaNorm, oaPen);
        const bool sepOA = !CollisionSystem::IntersectOBBAABB(
            Point3D{0.0f, 0.0f, 0.0f}, halfExt, rot45Y,
            Point3D{2.2f, -0.5f, -0.5f}, Point3D{3.2f, 0.5f, 0.5f},
            oaNorm, oaPen);

        const bool ok = sepOBB && hitOBB && separatedAfterMTV && hitSphere && sepSphere && hitOA && sepOA;
        outReport.Record("PHYS", "OBB_SAT_COLLISION", ok,
                         ok ? "OBB SAT 15-EJES + MTV OK" : "FALLO OBB SAT COLLISION");
    }

    // 4. [Fase 3] Raycast analitico en espacio local del OBB
    {
        const Quaternion rot45Y = Quaternion::FromAxisAngle(Point3D{0.0f, 1.0f, 0.0f}, 0.78539816f);
        const Point3D obbCenter{0.0f, 0.0f, 0.0f};
        const Point3D halfExt{1.0f, 0.5f, 0.5f};

        RaycastHit hitFront{};
        const bool okFront = CollisionSystem::RaycastOBB(
            Point3D{-3.0f, 0.0f, 0.0f}, Point3D{1.0f, 0.0f, 0.0f}, 10.0f,
            obbCenter, halfExt, rot45Y, hitFront) &&
            hitFront.hit &&
            (hitFront.distance > 1.5f && hitFront.distance < 2.6f) &&
            (std::abs(hitFront.normal.Length() - 1.0f) < 1e-3f) &&
            (hitFront.normal.x < -0.5f);

        // Rayo vertical que atraviesa la esquina del AABB envolvente pero falla el OBB rotado 45 grados
        RaycastHit hitMiss{};
        const bool okMiss = !CollisionSystem::RaycastOBB(
            Point3D{0.9f, -2.0f, 0.9f}, Point3D{0.0f, 1.0f, 0.0f}, 10.0f,
            obbCenter, halfExt, rot45Y, hitMiss);

        // Rayo con origen interior al OBB -> distance == 0 y normal unitaria
        RaycastHit hitInside{};
        const bool okInside = CollisionSystem::RaycastOBB(
            Point3D{0.1f, 0.1f, 0.0f}, Point3D{0.0f, 1.0f, 0.0f}, 5.0f,
            obbCenter, halfExt, rot45Y, hitInside) &&
            hitInside.hit &&
            (hitInside.distance == 0.0f) &&
            (std::abs(hitInside.normal.Length() - 1.0f) < 1e-3f);

        const bool ok = okFront && okMiss && okInside;
        outReport.Record("PHYS", "OBB_RAYCAST_LOCAL", ok,
                         ok ? "RAYCAST OBB LOCAL + MISS + INSIDE OK" : "FALLO OBB RAYCAST");
    }

    // 5. [Fase 3] Articulacion Hinge Joint con alineacion de eje y limites angulares [-pi/4, +pi/4]
    {
        auto hingeWorld = std::make_unique<ECSWorld>();
        auto hingePhys = std::make_unique<RigidBodyPhysicsSystem>();
        hingePhys->SetGravity(Point3D{0.0f, 0.0f, 0.0f});

        const Entity door = hingeWorld->CreateEntity();
        hingeWorld->AddComponent<TransformComponent>(door, Point3D{0.5f, 2.0f, 0.0f});
        hingeWorld->AddComponent<ColliderComponent>(
            door, ColliderComponent::MakeOBB(Point3D{0.5f, 0.8f, 0.1f}, Quaternion::Identity(),
                                             Point3D{0.0f, 0.0f, 0.0f}, false, Layer_DynamicBody, "Door"));
        auto& rb = hingeWorld->AddComponent<RigidBodyComponent>(
            door, RigidBodyComponent::MakeDynamicBox(2.0f, Point3D{0.5f, 0.8f, 0.1f}, 0.1f, 0.4f));
        rb.canSleep = false;
        rb.angularDamping = 0.05f;
        rb.linearDamping = 0.05f;

        // Bisagra anclada al pivote mundial (0, 2, 0) sobre el eje Y con limites [-45 deg, +45 deg]
        constexpr float kPiQuarter = 0.78539816f;
        const PhysicsConstraint hinge = PhysicsConstraint::MakeHinge(
            door,
            Entity::Null,
            Point3D{-0.5f, 0.0f, 0.0f},
            Point3D{0.0f, 2.0f, 0.0f},
            Point3D{0.0f, 1.0f, 0.0f},
            Point3D{0.0f, 1.0f, 0.0f},
            true,
            -kPiQuarter,
            kPiQuarter,
            0.0f);
        const int32_t cIdx = hingePhys->AddConstraint(hinge);

        // Impulso con componente fuera de eje (swing) y giro excesivo en +Y (twist)
        rb.angularVelocity = Point3D{2.5f, 8.0f, -2.0f};
        rb.linearVelocity = Point3D{0.0f, 1.5f, 2.0f};

        for (int frame = 0; frame < 60; ++frame) {
            hingePhys->Update(*hingeWorld, 1.0f / 60.0f);
        }

        const auto* tf = hingeWorld->GetComponent<TransformComponent>(door);
        const auto* rbAfter = hingeWorld->GetComponent<RigidBodyComponent>(door);
        bool hingeOk = (cIdx >= 0) && tf && rbAfter;
        if (hingeOk) {
            const Quaternion qA = rbAfter->orientation.Normalized();
            const Point3D anchorWorld = tf->position + qA.Rotate(Point3D{-0.5f, 0.0f, 0.0f});
            const float anchorErr = (anchorWorld - Point3D{0.0f, 2.0f, 0.0f}).Length();

            const Point3D axisAWorld = qA.Rotate(Point3D{0.0f, 1.0f, 0.0f}).Normalized();
            const float axisDot = Point3D::Dot(axisAWorld, Point3D{0.0f, 1.0f, 0.0f});

            const Point3D worldRef = qA.Rotate(hinge.localRefAxisA);
            Point3D projRef = worldRef - Point3D{0.0f, 1.0f, 0.0f} * worldRef.y;
            projRef = projRef.Normalized();
            const Point3D refB = hinge.localRefAxisB.Normalized();
            const float theta = std::atan2(
                Point3D::Dot(Point3D::Cross(refB, projRef), Point3D{0.0f, 1.0f, 0.0f}),
                std::clamp(Point3D::Dot(refB, projRef), -1.0f, 1.0f));

            hingeOk = (anchorErr < 0.05f) &&
                      (axisDot > 0.98f) &&
                      (theta >= -kPiQuarter - 0.06f) &&
                      (theta <= kPiQuarter + 0.06f);
        }

        hingePhys->Clear();
        hingeWorld->Clear();

        outReport.Record("PHYS", "HINGE_JOINT_LIMITS", hingeOk,
                         hingeOk ? "HINGE ANCLAJE + EJE + LIMITES OK" : "FALLO HINGE JOINT LIMITS");
    }
}

} // namespace Neleo::Physics
