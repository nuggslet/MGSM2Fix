#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <stdexcept>

namespace MGS1FreecamCamera
{
    inline constexpr double Pi = 3.14159265358979323846;
    inline constexpr double Scale = 4096.0;
    inline constexpr double PositionLimit = 32760.0;

    inline void FilterKeyboard(
        std::span<unsigned char, 256> keys, const std::array<unsigned char, 8> & scanCodes, bool active)
    {
        if (active) {
            for (const auto scan : scanCodes) {
                keys[scan] &= 0x7F;
            }
        }
    }

    inline bool CapturesMouseMessage(unsigned message, bool active)
    {
        // WM_LBUTTONUP must still release any pre-capture game input.
        return active && (message == 0x0201 || message == 0x0203);
    }

    struct MovementInput
    {
        int forward, right, up;
        bool fast;
    };

    template<typename KeyDown>
    MovementInput ReadMovement(KeyDown down)
    {
        return {
            static_cast<int>(down('W')) - static_cast<int>(down('S')),
            static_cast<int>(down('D')) - static_cast<int>(down('A')),
            static_cast<int>(down('E')) - static_cast<int>(down('Q')),
            down(0x10) // VK_SHIFT
        };
    }

    struct Vector
    {
        double x = 0, y = 0, z = 0;
        Vector operator+(Vector b) const { return { x + b.x, y + b.y, z + b.z }; }
        Vector operator*(double n) const { return { x * n, y * n, z * n }; }
        double Dot(Vector b) const { return x * b.x + y * b.y + z * b.z; }
    };

    struct Matrix
    {
        std::array<int16_t, 9> rotation {};
        int16_t padding = 0;
        std::array<int32_t, 3> position {};
    };
    static_assert(sizeof(Matrix) == 32 && offsetof(Matrix, position) == 20);

    struct View
    {
        Matrix inverse, eye;
    };
    static_assert(sizeof(View) == 64);

    class Camera
    {
    public:
        Vector position;
        double yaw = 0, pitch = 0, roll = 0;

        Vector Forward() const
        {
            return { -std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch) };
        }

        std::array<Vector, 3> Basis() const
        {
            const Vector right { -std::cos(yaw), 0, -std::sin(yaw) };
            const Vector down { -std::sin(yaw) * std::sin(pitch), -std::cos(pitch), std::cos(yaw) * std::sin(pitch) };
            return { right * std::cos(roll) + down * std::sin(roll), down * std::cos(roll) + right * -std::sin(roll),
                Forward() };
        }

        static Camera Capture(const Matrix & eye)
        {
            std::array<Vector, 3> columns;
            for (size_t i = 0; i < columns.size(); ++i) {
                columns[i] = { eye.rotation[i] / Scale, eye.rotation[3 + i] / Scale, eye.rotation[6 + i] / Scale };
            }
            for (size_t i = 0; i < columns.size(); ++i) {
                if (std::abs(columns[i].Dot(columns[i]) - 1) > 0.02) {
                    throw std::runtime_error("world camera rotation is not initialized");
                }
                for (size_t j = 0; j < i; ++j) {
                    if (std::abs(columns[i].Dot(columns[j])) > 0.02) {
                        throw std::runtime_error("world camera rotation is not orthogonal");
                    }
                }
            }
            Camera camera;
            for (const auto value : eye.position) {
                if (value < -32768 || value > 32767) {
                    throw std::runtime_error("world camera position is outside the original coordinate range");
                }
            }
            camera.position = { static_cast<double>(eye.position[0]), static_cast<double>(eye.position[1]),
                static_cast<double>(eye.position[2]) };
            const auto forward = columns[2] * (1.0 / std::sqrt(columns[2].Dot(columns[2])));
            camera.yaw = std::atan2(-forward.x, forward.z);
            camera.pitch = std::asin(std::clamp(forward.y, -1.0, 1.0));
            const auto basis = camera.Basis();
            camera.roll = std::atan2(columns[0].Dot(basis[1]), columns[0].Dot(basis[0]));
            return camera;
        }

        void Aim(double dx, double dy, double degreesPerPixel)
        {
            yaw = std::remainder(yaw + dx * degreesPerPixel * Pi / 180.0, 2 * Pi);
            pitch = std::clamp(pitch - dy * degreesPerPixel * Pi / 180.0, -Pi / 2 + 0.001, Pi / 2 - 0.001);
        }

        void Move(double forward, double right, double up, double seconds, double speed, bool fast)
        {
            const auto basis = Basis();
            const auto direction = basis[2] * forward + basis[0] * right + Vector { 0, up, 0 };
            const auto length = std::sqrt(direction.Dot(direction));
            if (length == 0) {
                return;
            }
            const auto distance = std::clamp(seconds, 0.0, 0.1) * speed * (fast ? 4.0 : 1.0);
            position = position + direction * (distance / length);
            position.x = std::clamp(position.x, -PositionLimit, PositionLimit);
            position.y = std::clamp(position.y, -PositionLimit, PositionLimit);
            position.z = std::clamp(position.z, -PositionLimit, PositionLimit);
        }

        View Matrices() const
        {
            View view;
            const auto basis = Basis();
            for (size_t column = 0; column < 3; ++column) {
                const std::array<double, 3> values { basis[column].x, basis[column].y, basis[column].z };
                for (size_t row = 0; row < 3; ++row) {
                    const auto value = static_cast<int16_t>(std::lround(values[row] * Scale));
                    view.eye.rotation[row * 3 + column] = value;
                    view.inverse.rotation[column * 3 + row] = value;
                }
            }
            view.eye.position = { static_cast<int32_t>(std::lround(position.x)),
                static_cast<int32_t>(std::lround(position.y)), static_cast<int32_t>(std::lround(position.z)) };
            for (size_t row = 0; row < 3; ++row) {
                int64_t value = 0;
                for (size_t column = 0; column < 3; ++column) {
                    value -= int64_t { view.inverse.rotation[row * 3 + column] } * view.eye.position[column];
                }
                view.inverse.position[row] = static_cast<int32_t>(std::floor(static_cast<double>(value) / Scale));
            }
            return view;
        }
    };

    class Toggle
    {
    public:
        bool Pressed(bool focused, bool down)
        {
            const bool pressed = focused && down && !held;
            held = !focused || down;
            return pressed;
        }

    private:
        bool held = true;
    };

    inline uint32_t Word(std::span<const unsigned char> ram, size_t offset)
    {
        uint32_t value;
        std::memcpy(&value, ram.data() + offset, sizeof(value));
        return value;
    }

    struct Pipeline
    {
        uint32_t begin, end, channel;
        unsigned counter;
    };

    // Both original compiler layouts of DG_SortChanlSystem. No executable RVAs or regional globals.
    inline std::optional<Pipeline> Probe(std::span<const unsigned char> ram, uint32_t at)
    {
        if (at < 16 || at % 4 || at > ram.size() || ram.size() - at < 72) {
            return {};
        }
        const auto word = [&](int offset) {
            return Word(ram, static_cast<size_t>(int64_t { at } + offset));
        };
        if (word(-12) != 0x3C04F200 || word(-8) >> 26 != 3 || word(-4) != 0x34840001) {
            return {};
        }
        const bool integral = word(0) == 0xA6220000 && word(4) == 0x26310002 && (word(8) & 0xFFFF0000) == 0x26640000
            && word(12) == 0x02802821 && word(16) == 0x8E420000 && word(20) == 0x26520004 && word(24) == 0x0040F809
            && word(28) == 0x2610FFFF && word(32) == 0x1E00FFF4 && word(36) == 0
            && (word(-16) & 0xFFFF0000) == 0x3C130000;
        const bool western = word(0) == 0xA6020000 && word(4) == 0x26100002 && (word(8) & 0xFFFF0000) == 0x3C040000
            && (word(12) & 0xFFFF0000) == 0x24840000 && word(16) == 0x02602821 && word(20) == 0x8E420000
            && word(24) == 0x26520004 && word(28) == 0x0040F809 && word(32) == 0x2631FFFF && word(36) == 0x1E20FFF3
            && word(40) == 0;
        if (!integral && !western) {
            return {};
        }
        const int tail = integral ? 40 : 44;
        if (word(tail) != 0x3C04F200 || word(tail + 4) != word(-8) || word(tail + 8) != 0x34840001
            || word(tail + 12) != word(0) || word(tail + 16) != word(4)) {
            return {};
        }
        const auto high = (integral ? word(-16) : word(8)) << 16;
        const auto low = static_cast<int16_t>(integral ? word(8) : word(12));
        const auto channel = (high + static_cast<uint32_t>(low)) & 0x1FFFFFFF;
        if (channel > ram.size() || ram.size() - channel < 0x58) {
            return {};
        }
        return Pipeline { at, at + static_cast<uint32_t>(tail + 12), channel, integral ? 16u : 17u };
    }

    inline std::optional<Pipeline> FindPipeline(std::span<const unsigned char> ram)
    {
        std::optional<Pipeline> result;
        for (size_t at = 16; at + 72 <= ram.size(); at += 4) {
            if (Word(ram, at) != 0xA6220000 && Word(ram, at) != 0xA6020000) {
                continue;
            }
            const auto candidate = Probe(ram, static_cast<uint32_t>(at));
            if (!candidate) {
                continue;
            }
            if (result) {
                throw std::runtime_error("world render boundary is ambiguous");
            }
            result = candidate;
        }
        return result;
    }

    inline View ReadView(std::span<const unsigned char> ram, uint32_t channel)
    {
        if (channel > ram.size() || ram.size() - channel < 0x50) {
            throw std::runtime_error("world camera is outside guest RAM");
        }
        View view;
        std::memcpy(&view, ram.data() + channel + 0x10, sizeof(view));
        return view;
    }

    class RenderView
    {
    public:
        bool Begin(unsigned count)
        {
            if (remaining == 0) {
                if (count != 1 && count != 7) {
                    throw std::runtime_error("unexpected render unit count");
                }
                remaining = count;
                return true;
            }
            if (count == 0 || count != remaining - 1) {
                throw std::runtime_error("world render unit sequence changed");
            }
            remaining = count;
            return false;
        }

        void End()
        {
            if (remaining != 1) {
                throw std::runtime_error("world render frame ended out of sequence");
            }
            Restore();
        }

        void Apply(std::span<unsigned char> ram, uint32_t channel, const View & view)
        {
            if (!target.empty()) {
                throw std::runtime_error("world camera override is already in a frame");
            }
            original = ReadView(ram, channel);
            target = ram.subspan(channel + 0x10, sizeof(view));
            std::memcpy(target.data(), &view, sizeof(view));
        }

        void Restore() noexcept
        {
            if (!target.empty()) {
                std::memcpy(target.data(), &original, sizeof(original));
            }
            target = {};
            remaining = 0;
        }

    private:
        std::span<unsigned char> target;
        View original;
        unsigned remaining = 0;
    };
} // namespace MGS1FreecamCamera
