#pragma once

#include "ketchup_rom.h"
#include <memory>

namespace Ketchup::GB::Memory
{
    struct Binding
    {
        unsigned char *& owner;
        uint64_t &address, &length;
        uint32_t & declaredSize;
    };

    template<class Allocate, class Release>
    void Publish(std::span<const unsigned char> image, std::span<unsigned char> baseline, Binding binding,
        Allocate allocate, Release release)
    {
        if (baseline.size() < 0x8000 || binding.owner != baseline.data()
            || binding.address != reinterpret_cast<uintptr_t>(baseline.data()) || binding.length != baseline.size()
            || binding.declaredSize != baseline.size() || image.size() < baseline.size()
            || image.size() > Ketchup::Cartridges::ImageLimit) {
            throw std::invalid_argument("Cartridge allocation/publication bindings do not match the original image");
        }
        if (image.size() == baseline.size()) {
            std::copy(image.begin(), image.end(), baseline.begin());
            return;
        }
        std::unique_ptr<unsigned char, Release> next(nullptr, release);
        next.reset(static_cast<unsigned char *>(allocate(image.size())));
        if (!next) {
            throw std::bad_alloc();
        }
        std::copy(image.begin(), image.end(), next.get());
        auto *previous = binding.owner;
        binding.owner = next.release();
        binding.address = reinterpret_cast<uintptr_t>(binding.owner);
        binding.length = image.size();
        binding.declaredSize = static_cast<uint32_t>(image.size());
        release(previous);
    }
} // namespace Ketchup::GB::Memory
