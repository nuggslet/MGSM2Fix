#include "sqjson.h"
#include "sq_lifetime_trace.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <iostream>

// Use a local allocator instead of the game's caller-cleanup Win32 allocation ABI.
void *sq_vm_malloc(SQUnsignedInteger size) { return std::malloc(size); }
void *sq_vm_realloc(void *value, SQUnsignedInteger, SQUnsignedInteger size) { return std::realloc(value, size); }
void sq_vm_free(void *value, SQUnsignedInteger) { std::free(value); }
void SQUtils::Print(const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    std::vfprintf(stderr, format, arguments);
    va_end(arguments);
}
void SQLifetimeTrace::Event(const char *, int, const void *, const void *,
    const void *, long long, const void *, const void *) noexcept {}

static void Require(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

template<Squirk Q>
static nlohmann::json Read(HSQUIRRELVM<Q> v)
{
    switch (sq_gettype(v, -1))
    {
    case OT_NULL: return nullptr;
    case OT_BOOL:
    {
        SQBool value = SQFalse;
        Require(SQ_SUCCEEDED(sq_getbool(v, -1, &value)), "Cannot read boolean");
        return value != SQFalse;
    }
    case OT_INTEGER:
    {
        SQInteger value = 0;
        Require(SQ_SUCCEEDED(sq_getinteger(v, -1, &value)), "Cannot read integer");
        return value;
    }
    case OT_FLOAT:
    {
        SQFloat value = 0;
        Require(SQ_SUCCEEDED(sq_getfloat(v, -1, &value)), "Cannot read float");
        return value;
    }
    case OT_STRING:
    {
        const SQChar *value = nullptr;
        Require(SQ_SUCCEEDED(sq_getstring(v, -1, &value)), "Cannot read string");
        return std::string(value, static_cast<size_t>(sq_getsize(v, -1)));
    }
    case OT_ARRAY:
    {
        auto value = nlohmann::json::array();
        const auto size = sq_getsize(v, -1);
        for (SQInteger i = 0; i < size; ++i)
        {
            sq_pushinteger(v, i);
            Require(SQ_SUCCEEDED(sq_get(v, -2)), "Cannot read array entry");
            value.push_back(Read(v));
            sq_pop(v, 1);
        }
        return value;
    }
    case OT_TABLE:
    {
        auto value = nlohmann::json::object();
        sq_pushnull(v);
        while (SQ_SUCCEEDED(sq_next(v, -2)))
        {
            const SQChar *key = nullptr;
            Require(SQ_SUCCEEDED(sq_getstring(v, -2, &key)), "Cannot read object key");
            value[std::string(key, static_cast<size_t>(sq_getsize(v, -2)))] = Read(v);
            sq_pop(v, 2);
        }
        sq_pop(v, 1);
        return value;
    }
    default: throw std::runtime_error("Unexpected Squirrel JSON type");
    }
}

enum class NativeResult { Success, Pending, Error, Binary, InvalidCount };
static NativeResult nativeResult;
static int calls = 0;

template<Squirk Q>
static SQInteger Original(HSQUIRRELVM<Q> v)
{
    ++calls;
    if (nativeResult == NativeResult::Error) return sq_throwerror(v, "original error");
    if (nativeResult == NativeResult::InvalidCount) return 0;
    if (nativeResult == NativeResult::Pending) sq_pushnull(v);
    else
    {
        sq_newtable(v);
        if (nativeResult == NativeResult::Success)
        {
            sq_pushstring(v, "root", -1);
            sq_pushstring(v, "original", -1);
            Require(SQ_SUCCEEDED(sq_newslot(v, -3, SQFalse)), "Cannot prepare original result");
        }
    }
    return 1;
}

template<Squirk Q>
static void Test()
{
    auto root = nlohmann::json::parse(R"({"a":[null,true,false,-2147483648,2147483647,1.25,{},[]],"n\u0000k":"caf\u00e9\u0000end"})");
    Ketchup::Assets::Validate(root);
    for (int lifetime = 0; lifetime < 2; ++lifetime)
    {
        const auto v = sq_open<Q>(32);
        Require(v != nullptr, "Cannot create test VM");
        struct Close { HSQUIRRELVM<Q> v; ~Close() { sq_close(v); } } close {v};
        const auto initial = sq_gettop(v);
        for (const auto &value : {root, nlohmann::json(nullptr), nlohmann::json(7), nlohmann::json::array()})
        {
            SQPushJson(v, value);
            Require(sq_gettop(v) == initial + 1 && Read(v) == value, "Native JSON conversion changed value or stack shape");
            sq_pop(v, 1);
        }
        for (const auto mode : {NativeResult::Success, NativeResult::Pending, NativeResult::Error,
            NativeResult::Binary, NativeResult::InvalidCount})
        {
            nativeResult = mode;
            calls = 0;
            int errors = 0;
            const auto result = SQFindJson(v, Original<Q>, root, "example.psb",
                [&](const std::string &message) {
                    Require(message.find("example.psb") != std::string::npos, "Overlay error lost target context");
                    ++errors;
                });
            Require(calls == 1, "Resource.find did not call original exactly once");
            if (mode == NativeResult::Success)
            {
                Require(result == 1 && sq_gettop(v) == initial + 1 && errors == 0,
                    "Replacement result count or stack shape changed");
                Require(Read(v) == nlohmann::json{{"root", root}}, "Replacement did not publish complete root");
            }
            else if (mode == NativeResult::Pending)
                Require(result == 1 && sq_gettype(v, -1) == OT_NULL && errors == 0, "Pending native find was overwritten");
            else
            {
                Require(result < 0 && sq_gettop(v) == initial
                    && errors == (mode == NativeResult::Error ? 0 : 1), "Failure stack or native error changed");
                sq_getlasterror(v);
                const auto message = Read(v).template get<std::string>();
                Require(mode != NativeResult::Error || message == "original error", "Native error was replaced");
                sq_pop(v, 1);
            }
            sq_settop(v, initial);
        }
        nativeResult = NativeResult::Success;
        Require(SQFindJson(v, Original<Q>, nlohmann::json::binary({1}), "bad.psb",
            [](const std::string &) {}) < 0 && sq_gettop(v) == initial, "Conversion failure leaked a partial root");
        SQPushJson(v, root);
        sq_pushstring(v, "missing", -1);
        Require(SQ_FAILED(sq_get(v, -2)), "Missing JSON key was created");
        Require(Read(v) == root, "Missing-key access mutated JSON table");
        sq_pop(v, 1);
    }
}

// Squirrel numbers are 32-bit in the collections; equality must ignore whatever a register held before.
template<Squirk Q>
static void TestNumberEquality()
{
    const auto v = sq_open<Q>(32);
    Require(v != nullptr, "Cannot create test VM");
    struct Close { HSQUIRRELVM<Q> v; ~Close() { sq_close(v); } } close {v};
    const std::string script =
        "function g(x) { local t = {}; return x; }\n"
        "function f(...) { g(\"a \" + vargc);\n"
        "return [vargc == 1, vargc != 1, 1.5 == 1.5]; }\n"
        "return f(5);";
    Require(SQ_SUCCEEDED(sq_compilebuffer(v, script.c_str(), static_cast<SQInteger>(script.size()), "eq", SQTrue)),
        "Number equality script did not compile");
    sq_pushroottable(v);
    Require(SQ_SUCCEEDED(sq_call(v, 1, SQTrue, SQTrue)), "Number equality script failed");
    Require(Read(v) == nlohmann::json::array({true, false, true}), "Number equality read stale value bits");
}

int main()
{
    try
    {
        Test<Squirk::Standard>();
        Test<Squirk::AlignObject>();
        Test<Squirk::StandardShared>();
        Test<Squirk::AlignObjectShared>();
        TestNumberEquality<Squirk::Standard>();
        TestNumberEquality<Squirk::AlignObject>();
        TestNumberEquality<Squirk::StandardShared>();
        TestNumberEquality<Squirk::AlignObjectShared>();
        std::cout << "Ketchup JSON publication passed for all four Squirrel layouts and VM lifetimes\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
