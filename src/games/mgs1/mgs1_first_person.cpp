#include "mgs1_first_person.h"
#include "mgs1_first_person_generated.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>

uint32_t MGS1FirstPerson::Word(std::span<const unsigned char> ram, size_t offset)
{
    if (offset > ram.size() || ram.size() - offset < 4) {
        throw std::runtime_error("first-person patch is outside guest RAM");
    }
    uint32_t value;
    std::memcpy(&value, ram.data() + offset, sizeof(value));
    return value;
}

std::optional<MGS1FirstPerson::Installation> MGS1FirstPerson::Install(std::span<unsigned char> ram, bool enabled)
{
    if (!enabled) {
        return {};
    }
    if (ram.size() != 0x200000) {
        throw std::runtime_error("first-person extension requires a 2 MiB boot image");
    }
    uint32_t checksum = 0;
    for (size_t at = 0x10000; at < 0x10400; at += 4) {
        checksum += Word(ram, at);
    }
    const auto profile = std::find_if(Generated::Profiles.begin(), Generated::Profiles.end(),
        [&](const auto & candidate) { return candidate.checksum == checksum; });
    if (profile == Generated::Profiles.end()) {
        return {};
    }

    constexpr size_t Size = sizeof(Generated::Payload);
    std::array<unsigned char, Size> payload;
    std::memcpy(payload.data(), Generated::Payload.data(), Size);
    for (const auto & [at, value] : profile->data) {
        std::memcpy(payload.data() + at, &value, sizeof(value));
    }
    bool original = true, installed = true;
    for (const auto & edit : profile->edits) {
        const auto value = Word(ram, edit.offset);
        original &= value == edit.before;
        installed &= value == edit.after;
        if (value != edit.before && value != edit.after) {
            throw std::runtime_error("first-person patch conflicts at guest offset " + std::to_string(edit.offset));
        }
    }
    if (!original && !installed) {
        throw std::runtime_error("first-person extension is only partially installed");
    }
    const auto arena = ram.subspan(profile->arena, Size);
    if (installed) {
        for (size_t at = 0; at < Size; ++at) {
            if (at >= Generated::OwnerOffset && at < Generated::OwnerOffset + 4) {
                continue;
            }
            if (arena[at] != payload[at]) {
                throw std::runtime_error("installed first-person payload has changed");
            }
        }
        return Installation { profile->region, true };
    }
    if (std::any_of(arena.begin(), arena.end(), [](auto value) { return value != 0; })) {
        throw std::runtime_error("first-person code reservation is already occupied");
    }
    for (size_t heap = 0; heap < 3; ++heap) {
        for (size_t at = 0; at < 16; at += 4) {
            if (Word(ram, profile->heapSystem + heap * 0x1010 + at)) {
                throw std::runtime_error("cannot install first-person code after guest heap initialization");
            }
        }
    }
    std::copy(payload.begin(), payload.end(), arena.begin());
    for (const auto & edit : profile->edits) {
        std::memcpy(ram.data() + edit.offset, &edit.after, sizeof(edit.after));
    }
    return Installation { profile->region, false };
}
