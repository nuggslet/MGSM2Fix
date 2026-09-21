#pragma once

#include "mgs1_freecam_camera.h"
#include <limits>

namespace MGS1FrameMath
{
    struct Vector
    {
        double x = 0, y = 0, z = 0;
        Vector operator+(Vector b) const { return { x + b.x, y + b.y, z + b.z }; }
        Vector operator-(Vector b) const { return { x - b.x, y - b.y, z - b.z }; }
        Vector operator*(double n) const { return { x * n, y * n, z * n }; }
        double Dot(Vector b) const { return x * b.x + y * b.y + z * b.z; }
        Vector Cross(Vector b) const { return { y * b.z - z * b.y, z * b.x - x * b.z, x * b.y - y * b.x }; }
        double Length() const { return std::sqrt(Dot(*this)); }
        Vector Unit() const
        {
            const auto length = Length();
            if (!std::isfinite(length) || length < 1e-10) {
                throw std::runtime_error("degenerate render basis");
            }
            return *this * (1 / length);
        }
    };

    inline Vector Lerp(Vector a, Vector b, double t)
    {
        return a * (1 - t) + b * t;
    }

    struct Quaternion
    {
        double x = 0, y = 0, z = 0, w = 1;
        double Dot(Quaternion b) const { return x * b.x + y * b.y + z * b.z + w * b.w; }
        Quaternion operator*(double n) const { return { x * n, y * n, z * n, w * n }; }
        Quaternion operator+(Quaternion b) const { return { x + b.x, y + b.y, z + b.z, w + b.w }; }
        Quaternion Unit() const { return *this * (1 / std::sqrt(Dot(*this))); }

        static Quaternion Rotation(const std::array<double, 9> & m)
        {
            Quaternion q;
            if (const double trace = m[0] + m[4] + m[8]; trace > 0) {
                const auto s = 2 * std::sqrt(trace + 1);
                q = { (m[7] - m[5]) / s, (m[2] - m[6]) / s, (m[3] - m[1]) / s, s / 4 };
            } else {
                const unsigned i = m[0] > m[4] ? (m[0] > m[8] ? 0u : 2u) : (m[4] > m[8] ? 1u : 2u);
                const unsigned j = (i + 1) % 3, k = (i + 2) % 3;
                const auto s = 2 * std::sqrt(1 + m[i * 3 + i] - m[j * 3 + j] - m[k * 3 + k]);
                std::array<double, 3> v {};
                v[i] = s / 4;
                v[j] = (m[j * 3 + i] + m[i * 3 + j]) / s;
                v[k] = (m[k * 3 + i] + m[i * 3 + k]) / s;
                q = { v[0], v[1], v[2], (m[k * 3 + j] - m[j * 3 + k]) / s };
            }
            return q.Unit();
        }

        std::array<double, 9> Matrix() const
        {
            return { 1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w),
                1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 2 * (x * z - y * w), 2 * (y * z + x * w),
                1 - 2 * (x * x + y * y) };
        }
    };

    inline Quaternion Slerp(Quaternion a, Quaternion b, double t)
    {
        double dot = a.Dot(b);
        if (dot < 0) {
            b = b * -1;
            dot = -dot;
        }
        if (dot > 0.9995) {
            return (a * (1 - t) + b * t).Unit();
        }
        const auto angle = std::acos(std::clamp(dot, 0.0, 1.0));
        return (a * (std::sin((1 - t) * angle) / std::sin(angle)) + b * (std::sin(t * angle) / std::sin(angle))).Unit();
    }

    struct Transform
    {
        std::array<double, 9> r { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
        Vector t;

        static Transform From(const MGS1FreecamCamera::Matrix & matrix)
        {
            Transform result;
            for (size_t i = 0; i < result.r.size(); ++i) {
                result.r[i] = matrix.rotation[i] / 4096.0;
            }
            result.t = { double(matrix.position[0]), double(matrix.position[1]), double(matrix.position[2]) };
            return result;
        }

        Vector Rotate(Vector v) const
        {
            return { r[0] * v.x + r[1] * v.y + r[2] * v.z, r[3] * v.x + r[4] * v.y + r[5] * v.z,
                r[6] * v.x + r[7] * v.y + r[8] * v.z };
        }
        Vector Point(Vector v) const { return Rotate(v) + t; }
        Transform operator*(const Transform & b) const
        {
            Transform out;
            for (size_t row = 0; row < 3; ++row) {
                for (size_t col = 0; col < 3; ++col) {
                    out.r[row * 3 + col] = 0;
                    for (size_t k = 0; k < 3; ++k) {
                        out.r[row * 3 + col] += r[row * 3 + k] * b.r[k * 3 + col];
                    }
                }
            }
            out.t = Point(b.t);
            return out;
        }
        double Determinant() const
        {
            return Vector { r[0], r[3], r[6] }.Dot(Vector { r[1], r[4], r[7] }.Cross({ r[2], r[5], r[8] }));
        }
        Transform Inverse() const
        {
            const auto det = Determinant();
            if (!std::isfinite(det) || std::abs(det) < 1e-12) {
                throw std::runtime_error("singular render transform");
            }
            Transform out;
            const auto x = Vector { r[1], r[4], r[7] }.Cross({ r[2], r[5], r[8] }) * (1 / det);
            const auto y = Vector { r[2], r[5], r[8] }.Cross({ r[0], r[3], r[6] }) * (1 / det);
            const auto z = Vector { r[0], r[3], r[6] }.Cross({ r[1], r[4], r[7] }) * (1 / det);
            out.r = { x.x, x.y, x.z, y.x, y.y, y.z, z.x, z.y, z.z };
            out.t = out.Rotate(t) * -1;
            return out;
        }

        std::pair<Quaternion, Transform> Factors() const
        {
            Vector x { r[0], r[3], r[6] }, y { r[1], r[4], r[7] }, z { r[2], r[5], r[8] };
            if (x.Length() < 1e-10) {
                x = y.Cross(z);
            }
            if (x.Length() < 1e-10) {
                x = { 1, 0, 0 };
            }
            x = x.Unit();
            y = y - x * x.Dot(y);
            if (y.Length() < 1e-10) {
                y = z.Cross(x);
            }
            if (y.Length() < 1e-10) {
                y = (std::abs(x.x) < 0.9 ? Vector { 1, 0, 0 } : Vector { 0, 1, 0 }).Cross(x);
            }
            y = y.Unit();
            z = x.Cross(y);
            Transform rotation;
            rotation.r = { x.x, y.x, z.x, x.y, y.y, z.y, x.z, y.z, z.z };
            Transform transpose;
            transpose.r = { x.x, x.y, x.z, y.x, y.y, y.z, z.x, z.y, z.z };
            auto stretch = transpose * *this;
            stretch.t = {};
            return { Quaternion::Rotation(rotation.r), stretch };
        }
    };

    inline Transform Linear(const Transform & a, const Transform & b, double t)
    {
        Transform out;
        for (size_t i = 0; i < out.r.size(); ++i) {
            out.r[i] = a.r[i] * (1 - t) + b.r[i] * t;
        }
        out.t = Lerp(a.t, b.t, t);
        return out;
    }

    inline Transform Interpolate(const Transform & a, const Transform & b, double t)
    {
        if (!std::isfinite(t) || t < 0 || t > 1) {
            throw std::invalid_argument("render interpolation phase outside [0,1]");
        }
        if (t == 0) {
            return a;
        }
        if (t == 1) {
            return b;
        }
        const auto [qa, sa] = a.Factors();
        const auto [qb, sb] = b.Factors();
        Transform rotation;
        rotation.r = Slerp(qa, qb, t).Matrix();
        auto out = rotation * Linear(sa, sb, t);
        out.t = Lerp(a.t, b.t, t);
        return out;
    }

    inline bool CanProject(Vector point, double screen)
    {
        return std::isfinite(point.z) && point.z > screen / 2;
    }

    inline Vector Project(Vector point, double screen, double scaleX)
    {
        if (!CanProject(point, screen)) {
            throw std::runtime_error("interpolated vertex crossed the GTE near plane");
        }
        return { 16 * screen * scaleX * point.x / point.z, 16 * screen * point.y / point.z, point.z / 2 };
    }
} // namespace MGS1FrameMath
