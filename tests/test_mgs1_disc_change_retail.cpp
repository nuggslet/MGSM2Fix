#include "mgs1_disc_change.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

static void Check(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

static void RegistrationTests()
{
    const auto path = std::filesystem::path(__FILE__).parent_path()
        / ".." / "src" / "games" / "mgs1.h";
    std::ifstream input(path);
    Check(input.is_open(), "Cannot open the production MGS1 hook tables");
    const std::string source(std::istreambuf_iterator<char>(input), {});
    Check(!input.bad(), "Cannot read the production MGS1 hook tables");
    for (const auto &[region, entry] : std::array {
        std::pair {"Integral", "{0x800CE34C, MGS1DiscChange::RetailLogo}"},
        std::pair {"ES", "{0x800D03B4, MGS1DiscChange::RetailLogo}"},
        std::pair {"DE", "{0x800D06E8, MGS1DiscChange::RetailLogo}"},
        std::pair {"IT", "{0x800D02E4, MGS1DiscChange::RetailLogo}"},
        std::pair {"FR", "{0x800D080C, MGS1DiscChange::RetailLogo}"},
        std::pair {"UK", "{0x800D0210, MGS1DiscChange::RetailLogo}"},
        std::pair {"US", "{0x800D1910, MGS1DiscChange::RetailLogo}"},
        std::pair {"JP", "{0x800C83F0, MGS1DiscChange::RetailLogo}"},
    }) {
        const auto begin = source.find(std::string("MGS1_ModuleTable_") + region + " = {");
        const auto end = source.find("\n    };", begin);
        const auto registration = source.find(entry, begin);
        if (begin == std::string::npos || end == std::string::npos
            || registration == std::string::npos || registration >= end)
            throw std::runtime_error(std::string("Missing retail disc-change hook for ") + region);
    }
}

struct Fixture
{
    std::vector<unsigned char> ram = std::vector<unsigned char>(0x200000);
    M2_EmuR3000 cpu {};
    unsigned doorbell = 0, next = 0, cycles = 0, executions = 0, writes = 0;
    static inline Fixture *active = nullptr;

    Fixture()
    {
        active = this;
        cpu.BufferDRAM = ram.data();
        cpu.PC0 = 0x800D0210;
        cpu.Reg[31] = 0x801F0000;
        cpu.Read32 = [](M2_EmuR3000 *, unsigned address) {
            Check(address == MGS1DiscChange::Doorbell, "Read outside the command word");
            return active->doorbell;
        };
        cpu.Write32 = [](M2_EmuR3000 *, unsigned address, unsigned value) {
            Check(address == MGS1DiscChange::Doorbell, "Write outside the command word");
            Check(active->doorbell == 0, "Overwrote another frontend command");
            active->doorbell = value;
            ++active->writes;
        };
        cpu.Step = [](M2_EmuR3000 *, int cycle, unsigned address) {
            active->cycles = static_cast<unsigned>(cycle);
            active->next = address;
            return 123;
        };
        cpu.Execute = [](M2_EmuR3000 *, int cycle, unsigned address) {
            ++active->executions;
            active->cycles = static_cast<unsigned>(cycle);
            active->next = address;
            return 456;
        };
    }

    void Word(size_t at, unsigned value)
    {
        std::memcpy(ram.data() + at, &value, sizeof(value));
    }

    void Actor(unsigned at, unsigned enable, unsigned disc)
    {
        cpu.Reg[18] = 0x80000000 | at;
        cpu.Reg[4] = cpu.Reg[18] + enable;
        Word(at, 0x800B68D8);
        Word(at + 4, 0x80180000);
        Word(at + 8, 0x800C9594);
        Word(at + 12, 0x800C9660);
        Word(at + 0x14, 0x800D06BC);
        Word(0xB68DC, 0x80000000 | at);
        Word(0x180000, 0x80000000 | at);
        std::memcpy(ram.data() + 0xD06BC, "ab_ch.c", sizeof("ab_ch.c"));
        Word(at + enable + 8, disc);
    }
};

static void RetailTests()
{
    using namespace MGS1DiscChange;
    for (unsigned enable : {0x8CCu, 0x9D8u}) {
        for (unsigned at : {0x12A848u, 0x12E848u, 0x151000u}) {
            for (unsigned disc : {1u, 2u}) {
                Fixture f;
                f.Actor(at, enable, disc);
                const auto before = f.ram;
                Check(RetailLogo(&f.cpu, 7, 0x800D0210) == 123, "Did not return through Step");
                Check(f.executions == 0 && f.writes == 1, "Save-load request was not published once");
                Check(f.doorbell == MGS1_DISC_CHANGE_REQUEST(at + enable - 4, 0),
                    "Request did not carry the actor-owned state");
                Check(f.next == f.cpu.Reg[31] && f.cycles == 8, "Logo bypass changed continuation");
                Check(f.ram == before, "Producer wrote guest RAM outside the command word");
                Bridge bridge {{0x12B110, 0x11B190}};
                Check(bridge.Receive(f.doorbell) == Reception::Accepted, "Retail request rejected");
                unsigned acknowledgement = bridge.Legacy[0];
                Check(bridge.Redirect(8, acknowledgement, 5) && acknowledgement == at + enable - 4,
                    "Retail acknowledgement used the fixed heap address");
                f.ram[acknowledgement] = 5;
                auto expected = before;
                expected[acknowledgement] = 5;
                Check(f.ram == expected && bridge.State == 0, "Acknowledgement changed unrelated data");
            }
        }
    }
    for (unsigned segment : {0u, 0x80000000u, 0xA0000000u}) {
        Fixture f;
        f.Actor(0x12E848, 0x8CC, 2);
        f.cpu.Reg[18] = segment | 0x12E848;
        f.cpu.Reg[4] = segment | 0x12F114;
        Check(RetailRequest(f.ram, f.cpu.Reg[18], f.cpu.Reg[4]).has_value(), "Guest alias rejected");
    }
    for (unsigned busy : {1u, 2u, 3u, MGS1_DISC_CHANGE_REQUEST(0x150000, 1)}) {
        Fixture f;
        f.Actor(0x12E848, 0x8CC, 2);
        f.doorbell = busy;
        Check(RetailLogo(&f.cpu, 7, 0x800D0210) == 123, "Busy request did not yield");
        Check(f.next == 0x800D0210 && f.cycles == 8 && f.executions == 0
            && f.writes == 0 && f.doorbell == busy, "Busy command was overwritten or logo was created");
        f.doorbell = 0;
        RetailLogo(&f.cpu, 8, f.next);
        Check(f.writes == 1 && f.next == f.cpu.Reg[31], "Idle retry did not publish and return");
    }
    for (unsigned invalid = 0; invalid < 14; ++invalid) {
        Fixture f;
        f.Actor(0x12A848, 0x8CC, 2);
        switch (invalid) {
        case 0: std::memcpy(f.ram.data() + 0xD06BC, "change.c", sizeof("change.c")); break;
        case 1: f.Word(0x12A85C, 0); break;
        case 2: f.Word(0x12A85C, 0x1FFFFF); break;
        case 3: f.Word(0xB68DC, 0); break;
        case 4: f.Word(0x180000, 0); break;
        case 5: f.Word(0x12A848, 0x801FFFFF); break;
        case 6: f.Word(0x12A84C, 0x40180000); break;
        case 7: f.Word(0x12B11C, 0); break;
        case 8: f.Word(0x12B11C, 3); break;
        case 9: f.cpu.Reg[18] += 4; break;
        case 10: f.cpu.Reg[4] += 1; break;
        case 11: f.cpu.Reg[4] = 0x40000000 | 0x12B114; break;
        case 12: f.cpu.Reg[18] = 0xFFFFFFFF; break;
        case 13: f.cpu.Reg[4] = 0x801FFFFC; break;
        }
        const auto before = f.ram;
        Check(RetailLogo(&f.cpu, 7, 0x800D0210) == 456, "Unrelated logo did not execute original guest code");
        Check(f.executions == 1 && f.writes == 0 && f.cycles == 7
            && f.next == 0x800D0210 && f.ram == before, "Unrelated or stale owner was claimed");
    }
    Fixture f;
    f.Actor(0x12E848, 0x8CC, 2);
    Check(!RetailRequest(std::span(f.ram).first(0x100000), f.cpu.Reg[18], f.cpu.Reg[4]),
        "Truncated RAM accepted");
}

int main(int argc, char **argv)
try
{
    if (argc != 1) {
        Check(argc == 9 && std::string(argv[1]) == "--retail",
            "Usage: --retail RAM actor logo legacy doorbell PC return-PC");
        Fixture f;
        std::ifstream input(argv[2], std::ios::binary);
        Check(input.is_open(), "Cannot open the original RAM fixture");
        f.ram.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
        Check(!input.bad() && f.ram.size() == 0x200000, "Fixture must contain exactly 2 MiB");
        const auto number = [&](int index) { return static_cast<unsigned>(std::stoul(argv[index], nullptr, 0)); };
        f.cpu.BufferDRAM = f.ram.data();
        f.cpu.Reg[18] = number(3);
        f.cpu.Reg[4] = number(4);
        f.cpu.Reg[31] = number(8);
        f.cpu.PC0 = number(7);
        f.doorbell = number(6);
        MGS1DiscChange::RetailLogo(&f.cpu, 7, number(7));
        unsigned acknowledgement = 0;
        if (f.writes) {
            MGS1DiscChange::Bridge bridge {{number(5), number(5)}};
            Check(bridge.Receive(f.doorbell) == MGS1DiscChange::Reception::Accepted, "Native request rejected");
            acknowledgement = bridge.Acknowledgement;
            Check(bridge.Redirect(8, acknowledgement, 5) && bridge.State == 0, "Acknowledgement not consumed");
        }
        std::cout << f.doorbell << ' ' << f.next << ' ' << f.cycles << ' '
            << f.executions << ' ' << f.writes << ' ' << acknowledgement << '\n';
        return 0;
    }
    RegistrationTests();
    RetailTests();
    std::cout << "MGS1 retail disc-change ownership and callback tests passed\n";
}
catch (const std::exception &error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
