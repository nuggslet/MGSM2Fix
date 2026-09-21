#include "mgs1_first_person.h"
#include "mgs1_first_person_generated.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

using namespace MGS1FirstPerson;

static void Put(std::vector<unsigned char> &ram, size_t at, uint32_t value)
{
    assert(at + 4 <= ram.size());
    std::memcpy(ram.data() + at, &value, sizeof(value));
}

static void Rejected(std::vector<unsigned char> ram)
{
    const auto original = ram;
    bool rejected = false;
    try { (void)Install(ram, true); }
    catch (const std::runtime_error &) { rejected = true; }
    assert(rejected && ram == original);
}

static void Check(const Generated::Profile &profile, std::vector<unsigned char> ram)
{
    const auto original = ram;
    assert(!Install(ram, false) && ram == original);
    auto installed = Install(ram, true);
    assert(installed && installed->region == profile.region && !installed->alreadyInstalled);
    for (const auto &edit : profile.edits) assert(Word(ram, edit.offset) == edit.after);
    assert(Word(ram, profile.arena) == 0x32435046);
    assert(Word(ram, profile.arena + 8) == (profile.region == "int" ? 0xA74u : 0xA70u));
    const auto scratch = std::find_if(profile.edits.begin(), profile.edits.end(),
        [](const auto &edit) { return (edit.before & 0xFFFF0000u) == 0x34840000u; });
    assert(scratch != profile.edits.end());
    assert((scratch->after & 0xFFFFu) == ((profile.arena + sizeof(Generated::Payload)) & 0xFFFFu));
    assert(std::equal(original.begin() + 0x10000, original.begin() + 0x10400, ram.begin() + 0x10000));
    const auto patched = ram;
    installed = Install(ram, true);
    assert(installed && installed->alreadyInstalled && ram == patched);
    Put(ram, profile.arena + Generated::OwnerOffset, 0x800F0000);
    const auto withPlayer = ram;
    installed = Install(ram, true);
    assert(installed && installed->alreadyInstalled && ram == withPlayer);
    Put(ram, profile.arena + 0x200, Word(ram, profile.arena + 0x200) ^ 1);
    Rejected(ram);

    ram = original;
    Put(ram, profile.edits.front().offset, 0xFFFFFFFF);
    Rejected(ram);
    ram = original;
    Put(ram, scratch->offset, scratch->before ^ 1);
    Rejected(ram);
    ram = original;
    Put(ram, profile.edits.front().offset, profile.edits.front().after);
    Rejected(ram);
    ram = original;
    ram[profile.arena + 100] = 1;
    Rejected(ram);
    for (size_t heap = 0; heap < 3; ++heap) {
        ram = original;
        Put(ram, profile.heapSystem + heap * 0x1010 + 4, 1);
        Rejected(ram);
    }
}

int main(int argc, char **argv)
{
    std::vector<unsigned char> empty;
    assert(!Install(empty, false));
    Rejected(empty);
    for (const auto &profile : Generated::Profiles) {
        std::vector<unsigned char> synthetic(0x200000);
        Put(synthetic, 0x10000, profile.checksum);
        for (const auto &edit : profile.edits) Put(synthetic, edit.offset, edit.before);
        Check(profile, std::move(synthetic));
        if (argc > 1) {
            const auto path = std::filesystem::path(argv[1]) / ("mgs_r3000_" + std::string(profile.region) + ".bin");
            std::ifstream input(path, std::ios::binary);
            assert(input);
            std::vector<unsigned char> ram((std::istreambuf_iterator<char>(input)), {});
            Check(profile, std::move(ram));
            std::cout << profile.region << ": original-image installation and rejection tests passed.\n";
        }
    }
    std::vector<unsigned char> unsupported(0x200000);
    const auto original = unsupported;
    assert(!Install(unsupported, true) && unsupported == original);
    std::cout << "First-person disabled identity, atomic preflight, heap reservation and idempotence passed.\n";
}
