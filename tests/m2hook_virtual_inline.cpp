#include "m2hook.h"

namespace
{
    M2Hook Hooks;
    unsigned VirtualCalls = 0;

    void Require(bool condition, const char *message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    struct CdeclTarget
    {
        __declspec(noinline) virtual int __cdecl Value(int a, int b, int c, int d, int e, int f)
        {
            return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6;
        }
    };

    struct StdcallTarget
    {
        __declspec(noinline) virtual int __stdcall Value(int a, int b, int c, int d, int e, int f)
        {
            return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6;
        }
    };

    struct FastcallTarget
    {
        __declspec(noinline) virtual int __fastcall Value(int a, int b, int c, int d, int e, int f)
        {
            return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6;
        }
    };

    int __cdecl CdeclReplacement(CdeclTarget *self, int a, int b, int c, int d, int e, int f)
    {
        ++VirtualCalls;
        return Hooks.VirtualInvoke<int>(CdeclReplacement, self, a, b, c, d, e, f) + 10;
    }

    int __stdcall StdcallReplacement(StdcallTarget *self, int a, int b, int c, int d, int e, int f)
    {
        ++VirtualCalls;
        return Hooks.VirtualInvoke<int>(StdcallReplacement, self, a, b, c, d, e, f) + 10;
    }

    int __fastcall FastcallReplacement(FastcallTarget *self, int a, int b, int c, int d, int e, int f)
    {
        ++VirtualCalls;
        return Hooks.VirtualInvoke<int>(FastcallReplacement, self, a, b, c, d, e, f) + 10;
    }

    void __stdcall NoexceptCallback(StdcallTarget *) noexcept {}
    using NoexceptAdapter = M2VirtualInlineAdapter<0, NoexceptCallback>;
    static_assert(std::is_same_v<std::remove_cv_t<decltype(NoexceptAdapter::Call)>, decltype(&NoexceptCallback)>);

    template<typename Target>
    __declspec(noinline) int CallVirtual(Target *target)
    {
        return target->Value(1, 2, 3, 4, 5, 6);
    }

    template<typename Target, auto Function>
    void TestVirtualConvention()
    {
        using Adapter = M2VirtualInlineAdapter<0, Function>;
        static_assert(std::is_same_v<std::remove_cv_t<decltype(Adapter::Call)>, decltype(Function)>);
        Target one, two;
        auto *vtable = *reinterpret_cast<void ***>(&one);
        VirtualCalls = 0;
        Require(CallVirtual(&one) == 91, "Calling-convention baseline failed");
        Require(Hooks.VirtualInlineHook<0, Function>(&one, &Target::Value), "Typed adapter installation failed");
        Require(*reinterpret_cast<void ***>(&one) == vtable && *reinterpret_cast<void ***>(&two) == vtable,
            "Typed adapter replaced an original vtable");
        for (unsigned i = 0; i < 4096; ++i) {
            Require(CallVirtual(&one) == 101 && CallVirtual(&two) == 101,
                "Typed adapter register/stack arguments or native forwarding failed");
        }
        Require(VirtualCalls == 8192, "Typed adapter lost/duplicated calls");
        Hooks.ClearHooks();
        Require(CallVirtual(&one) == 91 && CallVirtual(&two) == 91, "Typed adapter cleanup failed");
    }
}

int main()
{
    try {
        TestVirtualConvention<CdeclTarget, CdeclReplacement>();
        TestVirtualConvention<StdcallTarget, StdcallReplacement>();
        TestVirtualConvention<FastcallTarget, FastcallReplacement>();
        std::cout << "Virtual-inline cdecl/stdcall/fastcall adapter types, register/stack forwarding and cleanup passed\n";
        return 0;
    }
    catch (const std::exception &error) {
        Hooks.ClearHooks();
        std::cerr << error.what() << '\n';
        return 1;
    }
}
