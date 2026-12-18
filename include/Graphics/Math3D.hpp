#pragma once

/**
 * @file Math3D.hpp
 * @ingroup engine_graphics
 * @brief Tipos matemáticos 3D (Point3D, Matrix4x4, Quaternion, frustum y utilidades).
 */

#include <cmath>
#include <cstdint>

namespace Neleo {

/**
 * @brief Vector o punto tridimensional en espacio cartesiano.
 */
struct Point3D {
    float x{0.0f}; ///< Componente X.
    float y{0.0f}; ///< Componente Y.
    float z{0.0f}; ///< Componente Z.

    /** @brief Resta vectorial. @param o Vector sustraendo. @return Vector diferencia. */
    Point3D operator-(const Point3D& o) const {
        return Point3D{x - o.x, y - o.y, z - o.z};
    }

    /** @brief Suma vectorial. @param o Vector sumando. @return Vector suma. */
    Point3D operator+(const Point3D& o) const {
        return Point3D{x + o.x, y + o.y, z + o.z};
    }

    /** @brief Multiplicación por escalar. @param s Factor escalar. @return Vector escalado. */
    Point3D operator*(float s) const {
        return Point3D{x * s, y * s, z * s};
    }

    /** @brief Calcula la longitud euclidiana del vector. @return Magnitud del vector. */
    float Length() const {
        return std::sqrt(x * x + y * y + z * z);
    }
    /** @brief Alias de Length(). @return Magnitud del vector. */
    float length() const { return Length(); }

    /**
     * @brief Raíz cuadrada inversa. Con `-ffast-math` en devkitPPC se reduce a la instrucción `frsqrte`.
     * @param number Valor positivo de entrada.
     * @return `1.0f / sqrt(number)`.
     */
    static inline float FastInvSqrt(float number) noexcept {
        return 1.0f / std::sqrt(number);
    }
    /** @brief Alias de FastInvSqrt(). @param number Valor positivo. @return Raíz cuadrada inversa. */
    static inline float fastInvSqrt(float number) noexcept { return FastInvSqrt(number); }

    /** @brief Devuelve una copia normalizada del vector (o vector nulo si la longitud es cercana a cero). @return Vector unitario. */
    Point3D Normalized() const {
        const float lenSq = x * x + y * y + z * z;
        if (lenSq < 0.00001f) return Point3D{0.0f, 0.0f, 0.0f};
        const float invLen = FastInvSqrt(lenSq);
        return Point3D{x * invLen, y * invLen, z * invLen};
    }
    /** @brief Alias de Normalized(). @return Vector unitario. */
    Point3D normalized() const { return Normalized(); }

    /** @brief Producto escalar entre dos vectores. @param a Primer vector. @param b Segundo vector. @return Producto punto. */
    static float Dot(const Point3D& a, const Point3D& b) {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }
    /** @brief Alias de Dot(). @param a Primer vector. @param b Segundo vector. @return Producto punto. */
    static float dot(const Point3D& a, const Point3D& b) { return Dot(a, b); }

    /** @brief Producto vectorial entre dos vectores 3D. @param a Primer vector. @param b Segundo vector. @return Vector perpendicular. */
    static Point3D Cross(const Point3D& a, const Point3D& b) {
        return Point3D{
            a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x
        };
    }
    /** @brief Alias de Cross(). @param a Primer vector. @param b Segundo vector. @return Vector perpendicular. */
    static Point3D cross(const Point3D& a, const Point3D& b) { return Cross(a, b); }
};

/**
 * @brief Punto proyectado en pantalla 2D con profundidad Z asociada.
 */
struct Point2D {
    float x{0.0f};      ///< Coordenada X en pantalla.
    float y{0.0f};      ///< Coordenada Y en pantalla.
    float depthZ{0.0f}; ///< Profundidad Z tras la proyección.
};

/**
 * @brief Cuaternión para rotaciones 3D e interpolación esquelética en SO(3).
 *
 * Implementa Slerp y Nlerp analíticos para animación continua de keyframes.
 */
struct Quaternion {
    float x{0.0f}; ///< Componente imaginaria X.
    float y{0.0f}; ///< Componente imaginaria Y.
    float z{0.0f}; ///< Componente imaginaria Z.
    float w{1.0f}; ///< Componente escalar W.

    /** @brief Constructor por defecto (cuaternión identidad). */
    constexpr Quaternion() noexcept = default;
    /** @brief Constructor por componentes. @param qx X. @param qy Y. @param qz Z. @param qw W. */
    constexpr Quaternion(float qx, float qy, float qz, float qw) noexcept
        : x(qx), y(qy), z(qz), w(qw) {}

    /** @brief Devuelve el cuaternión identidad (sin rotación). @return Cuaternión identidad. */
    static constexpr Quaternion Identity() noexcept {
        return Quaternion{0.0f, 0.0f, 0.0f, 1.0f};
    }

    /** @brief Construye un cuaternión a partir de eje y ángulo. @param axis Eje de rotación. @param angleRad Ángulo en radianes. @return Cuaternión unitario. */
    static Quaternion FromAxisAngle(const Point3D& axis, float angleRad) noexcept {
        float halfAngle = angleRad * 0.5f;
        float s = std::sin(halfAngle);
        Point3D normAxis = axis.Normalized();
        return Quaternion{
            normAxis.x * s,
            normAxis.y * s,
            normAxis.z * s,
            std::cos(halfAngle)
        };
    }

    /** @brief Construye un cuaternión desde ángulos Euler en radianes. @param pitchRad Pitch. @param yawRad Yaw. @param rollRad Roll. @return Cuaternión resultante. */
    static Quaternion FromEuler(float pitchRad, float yawRad, float rollRad) noexcept {
        float cp = std::cos(pitchRad * 0.5f);
        float sp = std::sin(pitchRad * 0.5f);
        float cy = std::cos(yawRad * 0.5f);
        float sy = std::sin(yawRad * 0.5f);
        float cr = std::cos(rollRad * 0.5f);
        float sr = std::sin(rollRad * 0.5f);

        return Quaternion{
            sp * cy * cr - cp * sy * sr,
            cp * sy * cr + sp * cy * sr,
            cp * cy * sr - sp * sy * cr,
            cp * cy * cr + sp * sy * sr
        };
    }

    /** @brief Calcula la norma al cuadrado del cuaternión. @return Norma al cuadrado. */
    [[nodiscard]] float LengthSq() const noexcept {
        return x * x + y * y + z * z + w * w;
    }

    /** @brief Calcula la norma euclidiana del cuaternión. @return Longitud. */
    [[nodiscard]] float Length() const noexcept {
        return std::sqrt(LengthSq());
    }

    /** @brief Devuelve una copia normalizada del cuaternión. @return Cuaternión unitario. */
    [[nodiscard]] Quaternion Normalized() const noexcept {
        float lenSq = LengthSq();
        if (lenSq < 1e-6f) return Identity();
        float invLen = Point3D::FastInvSqrt(lenSq);
        return Quaternion{x * invLen, y * invLen, z * invLen, w * invLen};
    }

    /** @brief Calcula el conjugado del cuaternión (inverso si es unitario). @return Cuaternión conjugado. */
    [[nodiscard]] Quaternion Conjugate() const noexcept {
        return Quaternion{-x, -y, -z, w};
    }

    /** @brief Composición de rotaciones mediante producto de cuaterniones. @param rhs Cuaternión derecho. @return Cuaternión producto. */
    [[nodiscard]] Quaternion operator*(const Quaternion& rhs) const noexcept {
        return Quaternion{
            w * rhs.x + x * rhs.w + y * rhs.z - z * rhs.y,
            w * rhs.y - x * rhs.z + y * rhs.w + z * rhs.x,
            w * rhs.z + x * rhs.y - y * rhs.x + z * rhs.w,
            w * rhs.w - x * rhs.x - y * rhs.y - z * rhs.z
        };
    }

    /** @brief Rota un vector 3D aplicando este cuaternión. @param v Vector de entrada. @return Vector rotado. */
    [[nodiscard]] Point3D Rotate(const Point3D& v) const noexcept {
        Point3D r{x, y, z};
        Point3D t = Point3D::Cross(r, v) * 2.0f;
        return v + (t * w) + Point3D::Cross(r, t);
    }

    /** @brief Producto escalar entre dos cuaterniones. @param a Primero. @param b Segundo. @return Producto punto. */
    static float Dot(const Quaternion& a, const Quaternion& b) noexcept {
        return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    }

    /** @brief Interpolación lineal normalizada (Nlerp) con camino más corto. @param a Origen. @param b Destino. @param t Factor [0, 1]. @return Cuaternión interpolado. */
    static Quaternion Nlerp(const Quaternion& a, const Quaternion& b, float t) noexcept {
        float cosTheta = Dot(a, b);
        float sign = (cosTheta < 0.0f) ? -1.0f : 1.0f;
        Quaternion res{
            a.x + (b.x * sign - a.x) * t,
            a.y + (b.y * sign - a.y) * t,
            a.z + (b.z * sign - a.z) * t,
            a.w + (b.w * sign - a.w) * t
        };
        return res.Normalized();
    }

    /** @brief Interpolación esférica (Slerp) con camino más corto. @param a Origen. @param b Destino. @param t Factor [0, 1]. @return Cuaternión interpolado. */
    static Quaternion Slerp(const Quaternion& a, const Quaternion& b, float t) noexcept {
        float cosTheta = Dot(a, b);
        float sign = 1.0f;
        if (cosTheta < 0.0f) {
            cosTheta = -cosTheta;
            sign = -1.0f;
        }

        if (cosTheta > 0.9995f) {
            return Nlerp(a, b, t);
        }

        float theta = std::acos(cosTheta);
        float sinTheta = std::sin(theta);
        float wA = std::sin((1.0f - t) * theta) / sinTheta;
        float wB = std::sin(t * theta) / sinTheta * sign;

        return Quaternion{
            a.x * wA + b.x * wB,
            a.y * wA + b.y * wB,
            a.z * wA + b.z * wB,
            a.w * wA + b.w * wB
        }.Normalized();
    }

    /**
     * @brief Shortest-arc quaternion rotating direction `fromDir` onto `toDir`.
     * Ref: Gregory, Game Engine Architecture (3rd Ed.), Cap. 4.4 & 12.5.
     * @param fromDir Vector de direccion de origen.
     * @param toDir Vector de direccion de destino.
     * @return Cuaternion normalizado que rota `fromDir` hacia `toDir`.
     */
    static Quaternion FromToRotation(const Point3D& fromDir, const Point3D& toDir) noexcept {
        const float fromLenSq = Point3D::Dot(fromDir, fromDir);
        const float toLenSq = Point3D::Dot(toDir, toDir);
        if (fromLenSq < 1e-6f || toLenSq < 1e-6f) {
            return Identity();
        }

        const Point3D u = fromDir * Point3D::FastInvSqrt(fromLenSq);
        const Point3D v = toDir * Point3D::FastInvSqrt(toLenSq);
        const float d = Point3D::Dot(u, v);

        if (d >= 0.99995f) {
            return Identity();
        }

        if (d <= -0.99995f) {
            Point3D axis = Point3D::Cross(Point3D{1.0f, 0.0f, 0.0f}, u);
            if (Point3D::Dot(axis, axis) < 1e-4f) {
                axis = Point3D::Cross(Point3D{0.0f, 1.0f, 0.0f}, u);
            }
            const Point3D normAxis = axis.Normalized();
            return Quaternion{normAxis.x, normAxis.y, normAxis.z, 0.0f};
        }

        const float s = std::sqrt((1.0f + d) * 2.0f);
        const float invS = 1.0f / s;
        const Point3D c = Point3D::Cross(u, v);
        return Quaternion{c.x * invS, c.y * invS, c.z * invS, s * 0.5f}.Normalized();
    }
};

/**
 * @brief Precomputed 3D Euler rotation matrix for fast vertex transformations.
 */
struct RotationMatrix {
    float cx; ///< Coseno de rotación en X.
    float sx; ///< Seno de rotación en X.
    float cy; ///< Coseno de rotación en Y.
    float sy; ///< Seno de rotación en Y.
    float cz; ///< Coseno de rotación en Z.
    float sz; ///< Seno de rotación en Z.

    /** @brief Construye la matriz desde ángulos Euler en grados. @param rotX X en grados. @param rotY Y en grados. @param rotZ Z en grados. @return Matriz precalculada. */
    static RotationMatrix FromEuler(float rotX, float rotY, float rotZ) {
        constexpr float DEG_TO_RAD = 3.14159265f / 180.0f;
        const float radX = rotX * DEG_TO_RAD;
        const float radY = rotY * DEG_TO_RAD;
        const float radZ = rotZ * DEG_TO_RAD;
        return RotationMatrix{
            std::cos(radX), std::sin(radX),
            std::cos(radY), std::sin(radY),
            std::cos(radZ), std::sin(radZ)
        };
    }

    /** @brief Rota un punto 3D usando los senos y cosenos precalculados. @param p Punto de entrada. @return Punto rotado. */
    Point3D Transform(const Point3D& p) const {
        const float y1 = p.y * cx - p.z * sx;
        const float z1 = p.y * sx + p.z * cx;

        const float x2 = p.x * cy + z1 * sy;
        const float z2 = -p.x * sy + z1 * cy;

        const float x3 = x2 * cz - y1 * sz;
        const float y3 = x2 * sz + y1 * cz;

        return Point3D{x3, y3, z2};
    }
    /** @brief Alias de Transform(). @param p Punto de entrada. @return Punto rotado. */
    Point3D transform(const Point3D& p) const { return Transform(p); }
};

/** @brief Proyecta un punto 3D ya transformado a coordenadas de pantalla 2D. @param transformedP Punto transformado. @param zOffset Desplazamiento en Z. @param centerX Centro X de pantalla. @param centerY Centro Y de pantalla. @param scaleFactor Factor de escala. @return Punto proyectado 2D. */
inline Point2D ProjectTransformed3D(const Point3D& transformedP, float zOffset, 
                                    float centerX, float centerY, float scaleFactor) {
    float finalZ = transformedP.z + zOffset;
    if (finalZ < 0.1f) finalZ = 0.1f;

    const float invZ = 1.0f / finalZ;
    const float screenX = centerX + (transformedP.x * invZ) * scaleFactor;
    const float screenY = centerY - (transformedP.y * invZ) * scaleFactor;

    return Point2D{screenX, screenY, finalZ};
}
/** @brief Alias de ProjectTransformed3D(). @param transformedP Punto. @param zOffset Desplazamiento Z. @param centerX Centro X. @param centerY Centro Y. @param scaleFactor Escala. @return Punto proyectado 2D. */
inline Point2D projectTransformed3D(const Point3D& transformedP, float zOffset, 
                                    float centerX, float centerY, float scaleFactor) {
    return ProjectTransformed3D(transformedP, zOffset, centerX, centerY, scaleFactor);
}

/** @brief Rota y proyecta un punto 3D a coordenadas de pantalla 2D. @param p Punto local. @param rotX Rotación X (grados). @param rotY Rotación Y (grados). @param rotZ Rotación Z (grados). @param zOffset Desplazamiento Z. @param centerX Centro X. @param centerY Centro Y. @param scaleFactor Escala. @return Punto proyectado 2D. */
inline Point2D Project3D(const Point3D& p, float rotX, float rotY, float rotZ, 
                         float zOffset, float centerX, float centerY, float scaleFactor) {
    const RotationMatrix rot = RotationMatrix::FromEuler(rotX, rotY, rotZ);
    const Point3D t = rot.Transform(p);
    return ProjectTransformed3D(t, zOffset, centerX, centerY, scaleFactor);
}
/** @brief Alias de Project3D(). @param p Punto local. @param rotX Rotación X. @param rotY Rotación Y. @param rotZ Rotación Z. @param zOffset Desplazamiento Z. @param centerX Centro X. @param centerY Centro Y. @param scaleFactor Escala. @return Punto proyectado 2D. */
inline Point2D project3D(const Point3D& p, float rotX, float rotY, float rotZ, 
                         float zOffset, float centerX, float centerY, float scaleFactor) {
    return Project3D(p, rotX, rotY, rotZ, zOffset, centerX, centerY, scaleFactor);
}

/**
 * @brief 4x4 Transformation Matrix with column-major memory layout
 * matching standard GLSL / CafeGLSL uniform registers (KC2[0 .. 3]).
 */
struct Matrix4x4 {
    float m[16]{}; ///< Elementos de la matriz 4x4 en orden column-major.

    /** @brief Devuelve la matriz identidad 4x4. @return Matriz identidad. */
    static constexpr Matrix4x4 Identity() noexcept {
        Matrix4x4 res{};
        res.m[0] = 1.0f; res.m[5] = 1.0f; res.m[10] = 1.0f; res.m[15] = 1.0f;
        return res;
    }

    /** @brief Construye una matriz de traslación. @param tx X. @param ty Y. @param tz Z. @return Matriz de traslación. */
    static Matrix4x4 Translation(float tx, float ty, float tz) noexcept {
        Matrix4x4 res = Identity();
        res.m[12] = tx;
        res.m[13] = ty;
        res.m[14] = tz;
        return res;
    }

    /** @brief Construye una matriz de escala. @param sx Escala X. @param sy Escala Y. @param sz Escala Z. @return Matriz de escala. */
    static Matrix4x4 Scale(float sx, float sy, float sz) noexcept {
        Matrix4x4 res{};
        res.m[0] = sx;
        res.m[5] = sy;
        res.m[10] = sz;
        res.m[15] = 1.0f;
        return res;
    }

    /** @brief Construye una matriz de rotación alrededor del eje X. @param rad Ángulo en radianes. @return Matriz de rotación. */
    static Matrix4x4 RotationX(float rad) noexcept {
        Matrix4x4 res = Identity();
        float c = std::cos(rad);
        float s = std::sin(rad);
        res.m[5]  = c;
        res.m[6]  = s;
        res.m[9]  = -s;
        res.m[10] = c;
        return res;
    }

    /** @brief Construye una matriz de rotación alrededor del eje Y. @param rad Ángulo en radianes. @return Matriz de rotación. */
    static Matrix4x4 RotationY(float rad) noexcept {
        Matrix4x4 res = Identity();
        float c = std::cos(rad);
        float s = std::sin(rad);
        res.m[0]  = c;
        res.m[2]  = -s;
        res.m[8]  = s;
        res.m[10] = c;
        return res;
    }

    /** @brief Construye una matriz de rotación alrededor del eje Z. @param rad Ángulo en radianes. @return Matriz de rotación. */
    static Matrix4x4 RotationZ(float rad) noexcept {
        Matrix4x4 res = Identity();
        float c = std::cos(rad);
        float s = std::sin(rad);
        res.m[0] = c;
        res.m[1] = s;
        res.m[4] = -s;
        res.m[5] = c;
        return res;
    }

    /** @brief Construye una matriz de proyección en perspectiva. @param fovYRad FOV vertical en radianes. @param aspect Relación de aspecto. @param nearZ Plano cercano. @param farZ Plano lejano. @return Matriz de perspectiva. */
    static Matrix4x4 Perspective(float fovYRad, float aspect, float nearZ, float farZ) noexcept {
        Matrix4x4 res{};
        float tanHalfFov = std::tan(fovYRad * 0.5f);
        res.m[0] = 1.0f / (aspect * tanHalfFov);
        res.m[5] = 1.0f / tanHalfFov;
        res.m[10] = -(farZ + nearZ) / (farZ - nearZ);
        res.m[11] = -1.0f;
        res.m[14] = -(2.0f * farZ * nearZ) / (farZ - nearZ);
        return res;
    }

    /** @brief Construye una matriz de proyección ortográfica. @param left Izquierda. @param right Derecha. @param bottom Abajo. @param top Arriba. @param nearZ Plano cercano. @param farZ Plano lejano. @return Matriz ortográfica. */
    static Matrix4x4 Orthographic(float left, float right, float bottom, float top, float nearZ = -1.0f, float farZ = 1.0f) noexcept {
        Matrix4x4 res{};
        res.m[0] = 2.0f / (right - left);
        res.m[5] = 2.0f / (top - bottom);
        res.m[10] = -2.0f / (farZ - nearZ);
        res.m[12] = -(right + left) / (right - left);
        res.m[13] = -(top + bottom) / (top - bottom);
        res.m[14] = -(farZ + nearZ) / (farZ - nearZ);
        res.m[15] = 1.0f;
        return res;
    }

    /** @brief Construye una matriz de vista LookAt. @param eye Posición de cámara. @param target Punto objetivo. @param up Vector arriba. @return Matriz de vista. */
    static Matrix4x4 LookAt(const Point3D& eye, const Point3D& target, const Point3D& up) noexcept {
        Point3D f = (target - eye).Normalized();
        Point3D r = Point3D::Cross(f, up).Normalized();
        Point3D u = Point3D::Cross(r, f);

        Matrix4x4 res{};
        res.m[0] = r.x;
        res.m[4] = r.y;
        res.m[8] = r.z;

        res.m[1] = u.x;
        res.m[5] = u.y;
        res.m[9] = u.z;

        res.m[2] = -f.x;
        res.m[6] = -f.y;
        res.m[10] = -f.z;

        res.m[12] = -Point3D::Dot(r, eye);
        res.m[13] = -Point3D::Dot(u, eye);
        res.m[14] = Point3D::Dot(f, eye);
        res.m[15] = 1.0f;
        return res;
    }

    /** @brief Convierte un cuaternión unitario a matriz de rotación 4x4. @param q Cuaternión de entrada. @return Matriz de rotación. */
    static Matrix4x4 FromQuaternion(const Quaternion& q) noexcept {
        Matrix4x4 res = Identity();
        float xx = q.x * q.x;
        float yy = q.y * q.y;
        float zz = q.z * q.z;
        float xy = q.x * q.y;
        float xz = q.x * q.z;
        float yz = q.y * q.z;
        float wx = q.w * q.x;
        float wy = q.w * q.y;
        float wz = q.w * q.z;

        res.m[0]  = 1.0f - 2.0f * (yy + zz);
        res.m[1]  = 2.0f * (xy + wz);
        res.m[2]  = 2.0f * (xz - wy);

        res.m[4]  = 2.0f * (xy - wz);
        res.m[5]  = 1.0f - 2.0f * (xx + zz);
        res.m[6]  = 2.0f * (yz + wx);

        res.m[8]  = 2.0f * (xz + wy);
        res.m[9]  = 2.0f * (yz - wx);
        res.m[10] = 1.0f - 2.0f * (xx + yy);

        return res;
    }

    /** @brief Construye una matriz de transformación desde Traslación, Rotación y Escala (TRS). @param t Traslación. @param r Rotación. @param s Escala. @return Matriz TRS. */
    static Matrix4x4 FromTRS(const Point3D& t, const Quaternion& r, const Point3D& s) noexcept {
        Matrix4x4 rot = FromQuaternion(r);
        Matrix4x4 res{};
        res.m[0]  = rot.m[0] * s.x;
        res.m[1]  = rot.m[1] * s.x;
        res.m[2]  = rot.m[2] * s.x;
        res.m[3]  = 0.0f;

        res.m[4]  = rot.m[4] * s.y;
        res.m[5]  = rot.m[5] * s.y;
        res.m[6]  = rot.m[6] * s.y;
        res.m[7]  = 0.0f;

        res.m[8]  = rot.m[8] * s.z;
        res.m[9]  = rot.m[9] * s.z;
        res.m[10] = rot.m[10] * s.z;
        res.m[11] = 0.0f;

        res.m[12] = t.x;
        res.m[13] = t.y;
        res.m[14] = t.z;
        res.m[15] = 1.0f;
        return res;
    }

    /** @brief Invierte una matriz afín rígida (rotación ortogonal + traslación). @param m Matriz de entrada. @return Matriz inversa. */
    static Matrix4x4 InvertAffine(const Matrix4x4& m) noexcept {
        Matrix4x4 inv = Identity();
        inv.m[0] = m.m[0]; inv.m[1] = m.m[4]; inv.m[2] = m.m[8];
        inv.m[4] = m.m[1]; inv.m[5] = m.m[5]; inv.m[6] = m.m[9];
        inv.m[8] = m.m[2]; inv.m[9] = m.m[6]; inv.m[10] = m.m[10];

        inv.m[12] = -(inv.m[0] * m.m[12] + inv.m[4] * m.m[13] + inv.m[8] * m.m[14]);
        inv.m[13] = -(inv.m[1] * m.m[12] + inv.m[5] * m.m[13] + inv.m[9] * m.m[14]);
        inv.m[14] = -(inv.m[2] * m.m[12] + inv.m[6] * m.m[13] + inv.m[10] * m.m[14]);
        inv.m[15] = 1.0f;
        return inv;
    }

    /** @brief Extrae el vector de traslación de la matriz. @return Vector de traslación (m12, m13, m14). */
    [[nodiscard]] Point3D GetTranslation() const noexcept {
        return Point3D{m[12], m[13], m[14]};
    }

    /** @brief Asigna el vector de traslación de la matriz. @param t Nueva traslación. */
    void SetTranslation(const Point3D& t) noexcept {
        m[12] = t.x;
        m[13] = t.y;
        m[14] = t.z;
    }

    /** @brief Transforma un punto 3D (con w=1). @param p Punto de entrada. @return Punto transformado. */
    [[nodiscard]] Point3D TransformPoint(const Point3D& p) const noexcept {
        return Point3D{
            m[0] * p.x + m[4] * p.y + m[8]  * p.z + m[12],
            m[1] * p.x + m[5] * p.y + m[9]  * p.z + m[13],
            m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]
        };
    }

    /** @brief Transforma un vector de dirección 3D (con w=0, sin traslación). @param v Vector dirección. @return Dirección transformada. */
    [[nodiscard]] Point3D TransformDirection(const Point3D& v) const noexcept {
        return Point3D{
            m[0] * v.x + m[4] * v.y + m[8]  * v.z,
            m[1] * v.x + m[5] * v.y + m[9]  * v.z,
            m[2] * v.x + m[6] * v.y + m[10] * v.z
        };
    }

    /**
     * @brief Extracts the normalized rotation quaternion from the upper 3x3 submatrix.
     * @return Cuaternion de rotacion normalizado extraido de la submatriz 3x3 superior.
     */
    [[nodiscard]] Quaternion ToQuaternion() const noexcept {
        Point3D col0{m[0], m[1], m[2]};
        Point3D col1{m[4], m[5], m[6]};
        Point3D col2{m[8], m[9], m[10]};

        const float len0Sq = Point3D::Dot(col0, col0);
        const float len1Sq = Point3D::Dot(col1, col1);
        const float len2Sq = Point3D::Dot(col2, col2);
        if (len0Sq < 1e-8f || len1Sq < 1e-8f || len2Sq < 1e-8f) {
            return Quaternion::Identity();
        }

        col0 = col0 * Point3D::FastInvSqrt(len0Sq);
        col1 = col1 * Point3D::FastInvSqrt(len1Sq);
        col2 = col2 * Point3D::FastInvSqrt(len2Sq);

        // Column-major elements: m00=col0.x, m10=col0.y, m20=col0.z, etc.
        const float m00 = col0.x, m10 = col0.y, m20 = col0.z;
        const float m01 = col1.x, m11 = col1.y, m21 = col1.z;
        const float m02 = col2.x, m12 = col2.y, m22 = col2.z;

        const float trace = m00 + m11 + m22;
        Quaternion q{};
        if (trace > 0.0f) {
            const float s = std::sqrt(trace + 1.0f) * 2.0f;
            const float invS = 1.0f / s;
            q.w = 0.25f * s;
            q.x = (m21 - m12) * invS;
            q.y = (m02 - m20) * invS;
            q.z = (m10 - m01) * invS;
        } else if (m00 > m11 && m00 > m22) {
            const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
            const float invS = 1.0f / s;
            q.w = (m21 - m12) * invS;
            q.x = 0.25f * s;
            q.y = (m01 + m10) * invS;
            q.z = (m02 + m20) * invS;
        } else if (m11 > m22) {
            const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
            const float invS = 1.0f / s;
            q.w = (m02 - m20) * invS;
            q.x = (m01 + m10) * invS;
            q.y = 0.25f * s;
            q.z = (m12 + m21) * invS;
        } else {
            const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
            const float invS = 1.0f / s;
            q.w = (m10 - m01) * invS;
            q.x = (m02 + m20) * invS;
            q.y = (m12 + m21) * invS;
            q.z = 0.25f * s;
        }
        return q.Normalized();
    }

    /** @brief Multiplica esta matriz por otra matriz 4x4. @param rhs Matriz derecha. @return Matriz producto. */
    Matrix4x4 operator*(const Matrix4x4& rhs) const noexcept {
        Matrix4x4 out{};
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                out.m[c * 4 + r] =
                    m[0 * 4 + r] * rhs.m[c * 4 + 0] +
                    m[1 * 4 + r] * rhs.m[c * 4 + 1] +
                    m[2 * 4 + r] * rhs.m[c * 4 + 2] +
                    m[3 * 4 + r] * rhs.m[c * 4 + 3];
            }
        }
        return out;
    }
};

} // namespace Neleo
