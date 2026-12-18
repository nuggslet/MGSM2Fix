#include "stdafx.h"
#include "ketchup_scripts.h"
#include "ketchup_package.h"
#include "ketchup_sha256.h"
#include "m2fix.h"
#include "sqemutask.h"
#include "sqsystemdata.h"
#include "sqjson.h"

namespace
{
    constexpr size_t ScriptLimit = 4 * 1024 * 1024;
    constexpr size_t DataLimit = 16 * 1024 * 1024;
    constexpr int MaxFixedArity = 16;
    constexpr int ChainLimit = 64;
    constexpr const char * Events[] = { "start", "end", "update", "script" };

    // A strong reference held by the shared state's root VM.
    template <Squirk Q>
    class Ref
    {
    public:
        Ref() { sq_resetobject(&object); }
        Ref(HSQUIRRELVM<Q> v, const HSQOBJECT<Q> & value) : vm(v), object(value) { sq_addref(vm, &object); }
        Ref(const Ref & other) : Ref() { *this = other; }
        Ref & operator=(const Ref & other)
        {
            if (this != &other) {
                Reset();
                vm = other.vm;
                object = other.object;
                if (vm) sq_addref(vm, &object);
            }
            return *this;
        }
        ~Ref() { Reset(); }

        void Reset()
        {
            if (vm) sq_release(vm, &object);
            vm = nullptr;
            sq_resetobject(&object);
        }
        const HSQOBJECT<Q> & Get() const { return object; }
        bool Null() const { return sq_isnull(object); }

    private:
        HSQUIRRELVM<Q> vm = nullptr;
        HSQOBJECT<Q> object;
    };

    struct Mod
    {
        std::string id, label;
        std::filesystem::path directory;
        std::vector<std::string> sources;
        bool game;
        bool active = true;
    };

    template <Squirk Q>
    struct Hook
    {
        int id;
        size_t mod;
        std::string path;
        std::vector<std::string> parts;
        bool replace;
        Ref<Q> state, wrapper;
        int arity = 0;
        bool applied = false, warned = false;
    };

    template <Squirk Q>
    struct Handler
    {
        int id;
        size_t mod;
        std::string event;
        Ref<Q> function;
    };

    template <Squirk Q>
    struct VMState
    {
        HSQUIRRELVM<Q> vm;
        bool booted = false;
        Ref<Q> gate;
        std::map<std::pair<int, bool>, Ref<Q>> factories;
        std::vector<Mod> mods;
        std::vector<Hook<Q>> hooks;
        std::vector<Handler<Q>> handlers;
        int nextId = 1;
        unsigned depth = 0;
        bool rankingAttack = false;
        std::string pendingError;
    };

    // Released by Shutdown while the game's script state is alive; never destroyed at process exit,
    // when the game has already freed it.
    template <Squirk Q>
    auto & States()
    {
        static auto & states = *new std::map<SQSharedState<Q> *, std::unique_ptr<VMState<Q>>>;
        return states;
    }

    template <Squirk Q>
    auto & ReservedNames()
    {
        static std::set<std::string> names;
        return names;
    }

    std::string & CompileError()
    {
        static std::string error;
        return error;
    }

    std::filesystem::path Utf8Path(const std::string & text)
    {
        return std::u8string(text.begin(), text.end());
    }

    std::string Utf8(const std::filesystem::path & path)
    {
        const auto text = path.generic_u8string();
        return { text.begin(), text.end() };
    }

    std::filesystem::path ModsRoot()
    {
        return M2Hook::GetInstance().ModuleLocation().parent_path() / L"mods";
    }

    bool Enabled()
    {
        return M2Config::bKetchupScripts && M2Fix::Game() != M2FixGame::MGS1in4;
    }

    // Tells the player about installed script mods that are not running because Scripts is off.
    void ReportDisabled(std::span<const std::filesystem::path> roots)
    {
        if (M2Config::bKetchupScripts || M2Fix::Game() == M2FixGame::MGS1in4) return;
        size_t count = 0;
        try {
            count = Ketchup::Packages::DiscoverScripts(roots).size();
        } catch (const std::exception &) {
            return;
        }
        if (!count) return;
        spdlog::info("[Ketchup] [Scripts] Found {} script mod{}. Set Scripts = true under [Ketchup] in "
            "MGSM2Fix.ini to run {}.", count, count == 1 ? "" : "s", count == 1 ? "it" : "them");
    }

    template <Squirk Q>
    VMState<Q> * Find(HSQUIRRELVM<Q> v)
    {
        auto found = States<Q>().find(_ss(v));
        return found == States<Q>().end() ? nullptr : found->second.get();
    }

    template <Squirk Q>
    bool Same(const HSQOBJECT<Q> & a, const HSQOBJECT<Q> & b)
    {
        return a._type == b._type && _rawval(a) == _rawval(b);
    }

    template <Squirk Q>
    bool IsFunction(const HSQOBJECT<Q> & value)
    {
        return sq_isclosure(value) || sq_isnativeclosure(value);
    }

    template <Squirk Q>
    std::string Text(HSQUIRRELVM<Q> v, SQInteger index)
    {
        const auto top = sq_gettop(v);
        const SQChar * text = nullptr;
        std::string result = "(unprintable value)";
        sq_tostring(v, index);
        if (SQ_SUCCEEDED(sq_getstring(v, -1, &text)) && text) {
            result = text;
        }
        sq_settop(v, top);
        return result;
    }

    template <Squirk Q>
    std::string LastError(HSQUIRRELVM<Q> v)
    {
        sq_getlasterror(v);
        auto error = Text(v, -1);
        sq_pop(v, 1);
        sq_reseterror(v);
        return error;
    }

    template <Squirk Q>
    HSQOBJECT<Q> GetSlot(HSQUIRRELVM<Q> v, const HSQOBJECT<Q> & table, const char * key)
    {
        HSQOBJECT<Q> value;
        sq_resetobject(&value);
        sq_pushobject(v, table);
        sq_pushstring(v, key, -1);
        if (SQ_SUCCEEDED(sq_rawget(v, -2))) {
            sq_getstackobj(v, -1, &value);
            sq_pop(v, 1);
        }
        sq_pop(v, 1);
        return value;
    }

    // Looks a member up the way script does, through delegates, classes and instances.
    template <Squirk Q>
    bool Lookup(HSQUIRRELVM<Q> v, const HSQOBJECT<Q> & from, const char * key, HSQOBJECT<Q> & value)
    {
        sq_pushobject(v, from);
        sq_pushstring(v, key, -1);
        const bool found = SQ_SUCCEEDED(sq_get(v, -2));
        if (found) {
            sq_getstackobj(v, -1, &value);
            sq_pop(v, 1);
        }
        sq_pop(v, 1);
        sq_reseterror(v);
        return found;
    }

    template <Squirk Q>
    void SetSlot(HSQUIRRELVM<Q> v, const HSQOBJECT<Q> & table, const char * key, const HSQOBJECT<Q> & value)
    {
        sq_pushobject(v, table);
        sq_pushstring(v, key, -1);
        sq_pushobject(v, value);
        sq_rawset(v, -3);
        sq_pop(v, 1);
    }

    template <Squirk Q>
    void SetBool(HSQUIRRELVM<Q> v, const HSQOBJECT<Q> & table, const char * key, bool value)
    {
        sq_pushobject(v, table);
        sq_pushstring(v, key, -1);
        sq_pushbool(v, value);
        sq_rawset(v, -3);
        sq_pop(v, 1);
    }

    template <Squirk Q>
    void PushSlot(HSQUIRRELVM<Q> v, const char * key, const std::string & value)
    {
        sq_pushstring(v, key, -1);
        sq_pushstring(v, value.data(), static_cast<SQInteger>(value.size()));
        sq_newslot(v, -3, SQFalse);
    }

    template <Squirk Q>
    void PushSlot(HSQUIRRELVM<Q> v, const char * key, std::optional<SQInteger> value)
    {
        sq_pushstring(v, key, -1);
        if (value) sq_pushinteger(v, *value);
        else sq_pushnull(v);
        sq_newslot(v, -3, SQFalse);
    }

    template <Squirk Q>
    HSQOBJECT<Q> Root(HSQUIRRELVM<Q> v)
    {
        return v->_roottable;
    }

    // -1 means the wrapper must take varargs to accept every call the original accepts.
    template <Squirk Q>
    int Arity(const HSQOBJECT<Q> & function)
    {
        if (sq_isclosure(function)) {
            const auto * proto = _funcproto(_closure(function)->_function);
            const auto parameters = static_cast<int>(proto->_nparameters) - 1;
            if (proto->_varparams || proto->_ndefaultparams || parameters > MaxFixedArity) return -1;
            return parameters;
        }
        const auto check = static_cast<int>(_nativeclosure(function)->_nparamscheck);
        return check > 0 && check - 1 <= MaxFixedArity ? check - 1 : -1;
    }

    // How many arguments, besides `this`, a handler can take.
    template <Squirk Q>
    int Accepts(const HSQOBJECT<Q> & function)
    {
        if (sq_isclosure(function)) {
            const auto * proto = _funcproto(_closure(function)->_function);
            return proto->_varparams ? INT_MAX : static_cast<int>(proto->_nparameters) - 1;
        }
        const auto check = static_cast<int>(_nativeclosure(function)->_nparamscheck);
        return check > 0 ? check - 1 : INT_MAX;
    }

    template <Squirk Q>
    void OnCompileError(HSQUIRRELVM<Q>, const SQChar * description, const SQChar * source, SQInteger line,
        SQInteger column)
    {
        CompileError() = fmt::format("{}:{}:{}: {}", source ? source : "?", line, column,
            description ? description : "syntax error");
    }

    template <Squirk Q>
    SQInteger OnRuntimeError(HSQUIRRELVM<Q> v)
    {
        auto * state = Find(v);
        if (!state) return 0;
        auto message = Text(v, 2);
        SQStackInfos info;
        for (SQInteger level = 1; level < 32 && SQ_SUCCEEDED(sq_stackinfos(v, level, &info)); ++level) {
            if (info.source && strcmp(info.source, "NATIVE") != 0) {
                message = fmt::format("{}:{}: {}", info.source, info.line, message);
                break;
            }
        }
        state->pendingError = std::move(message);
        return 0;
    }

    template <Squirk Q>
    bool Compile(VMState<Q> & state, HSQUIRRELVM<Q> v, std::string_view text, const std::string & name,
        Ref<Q> & function, std::string & error)
    {
        const auto saved = _ss(v)->_compilererrorhandler;
        CompileError().clear();
        sq_setcompilererrorhandler(v, OnCompileError<Q>);
        const bool compiled = SQ_SUCCEEDED(
            sq_compilebuffer(v, text.data(), static_cast<SQInteger>(text.size()), name.c_str(), SQTrue));
        _ss(v)->_compilererrorhandler = saved;
        if (!compiled) {
            error = CompileError().empty() ? LastError(v) : CompileError();
            sq_reseterror(v);
            return false;
        }
        HSQOBJECT<Q> object;
        sq_getstackobj(v, -1, &object);
        function = Ref<Q>(state.vm, object);
        sq_pop(v, 1);
        return true;
    }

    // Calls `function` with the root table as `this`; `push` pushes the arguments and returns their count.
    template <Squirk Q, class Push>
    bool Invoke(VMState<Q> & state, HSQUIRRELVM<Q> v, const HSQOBJECT<Q> & function, Push push,
        std::string & error, Ref<Q> * result = nullptr)
    {
        const auto top = sq_gettop(v);
        SQObjectPtr<Q> handler = v->_errorhandler;
        sq_newclosure(v, OnRuntimeError<Q>, 0);
        sq_seterrorhandler(v);
        state.pendingError.clear();
        sq_pushobject(v, function);
        sq_pushroottable(v);
        const SQInteger count = 1 + push(v);
        const bool called = SQ_SUCCEEDED(sq_call(v, count, result ? SQTrue : SQFalse, SQTrue));
        v->_errorhandler = handler;
        if (called && result) {
            HSQOBJECT<Q> object;
            sq_getstackobj(v, -1, &object);
            *result = Ref<Q>(state.vm, object);
        }
        if (!called) {
            error = state.pendingError.empty() ? LastError(v) : state.pendingError;
            sq_reseterror(v);
        }
        sq_settop(v, top);
        return called;
    }

    constexpr auto NoArguments = [](auto) -> SQInteger { return 0; };

    std::optional<size_t> CallerOf(const std::vector<Mod> & mods, const char * source)
    {
        // A game mod reloaded for a later session reuses its source names; the newest entry is the live one.
        for (size_t index = mods.size(); index--;) {
            const auto & sources = mods[index].sources;
            if (std::find(sources.begin(), sources.end(), source) != sources.end()) return index;
        }
        return std::nullopt;
    }

    // The mod whose code called the current native, found by the source name its scripts were compiled with.
    template <Squirk Q>
    std::optional<size_t> Caller(VMState<Q> & state, HSQUIRRELVM<Q> v)
    {
        SQStackInfos info;
        for (SQInteger level = 1; level < 64 && SQ_SUCCEEDED(sq_stackinfos(v, level, &info)); ++level) {
            if (!info.source || strcmp(info.source, "NATIVE") == 0) continue;
            if (auto mod = CallerOf(state.mods, info.source)) return mod;
        }
        return std::nullopt;
    }

    template <Squirk Q>
    Mod & RunningCaller(VMState<Q> & state, HSQUIRRELVM<Q> v)
    {
        const auto mod = Caller(state, v);
        if (!mod || !state.mods[*mod].active) {
            throw std::runtime_error("only a running mod script can call this");
        }
        return state.mods[*mod];
    }

    // Where a hooked function lives: a table slot, or a class method (patched in place, which also
    // reaches classes the game has locked and every existing instance).
    template <Squirk Q>
    struct Site
    {
        HSQOBJECT<Q> table;
        SQClass<Q> * type = nullptr;
    };

    template <Squirk Q>
    bool Read(HSQUIRRELVM<Q> v, const Site<Q> & site, const std::string & key, HSQOBJECT<Q> & value)
    {
        if (site.type) {
            sq_pushstring(v, key.data(), static_cast<SQInteger>(key.size()));
            SQObjectPtr<Q> name = v->GetUp(-1);
            sq_pop(v, 1);
            SQObjectPtr<Q> member;
            if (!site.type->_members->Get(name, member) || !_ismethod(member)) return false;
            value = site.type->_methods[_member_idx(member)].val;
            return true;
        }
        value = GetSlot(v, site.table, key.c_str());
        return !sq_isnull(value);
    }

    template <Squirk Q>
    void Write(HSQUIRRELVM<Q> v, const Site<Q> & site, const std::string & key, const HSQOBJECT<Q> & value)
    {
        if (site.type) {
            sq_pushstring(v, key.data(), static_cast<SQInteger>(key.size()));
            SQObjectPtr<Q> name = v->GetUp(-1);
            sq_pop(v, 1);
            SQObjectPtr<Q> member;
            if (site.type->_members->Get(name, member) && _ismethod(member)) {
                site.type->_methods[_member_idx(member)].val = SQObjectPtr<Q>(value);
            }
            return;
        }
        SetSlot(v, site.table, key.c_str(), value);
    }

    template <Squirk Q>
    std::optional<Site<Q>> Container(HSQUIRRELVM<Q> v, const std::vector<std::string> & parts)
    {
        HSQOBJECT<Q> current = Root(v);
        for (size_t index = 0; index + 1 < parts.size(); ++index) {
            HSQOBJECT<Q> next;
            if (!Lookup(v, current, parts[index].c_str(), next)) return std::nullopt;
            current = next;
        }
        if (sq_istable(current)) return Site<Q> { current, nullptr };
        if (sq_isclass(current)) return Site<Q> { current, _class(current) };
        if (sq_isinstance(current)) return Site<Q> { current, _instance(current)->_class };
        return std::nullopt;
    }

    // Classes in the root table that inherit from `type`; they copied its methods when created.
    template <Squirk Q>
    std::vector<SQClass<Q> *> Subclasses(HSQUIRRELVM<Q> v, SQClass<Q> * type)
    {
        std::vector<SQClass<Q> *> result;
        sq_pushroottable(v);
        sq_pushnull(v);
        while (SQ_SUCCEEDED(sq_next(v, -2))) {
            HSQOBJECT<Q> value;
            sq_getstackobj(v, -1, &value);
            if (sq_isclass(value)) {
                for (auto * base = _class(value)->_base; base; base = base->_base) {
                    if (base == type) {
                        result.push_back(_class(value));
                        break;
                    }
                }
            }
            sq_pop(v, 2);
        }
        sq_pop(v, 2);
        return result;
    }

    template <Squirk Q>
    Hook<Q> * HookByWrapper(VMState<Q> & state, const HSQOBJECT<Q> & value)
    {
        for (auto & hook : state.hooks) {
            if (!hook.wrapper.Null() && Same(hook.wrapper.Get(), value)) return &hook;
        }
        return nullptr;
    }

    // Whether `value` is `wrapper` or a stack of wrappers that ends up calling it.
    template <Squirk Q>
    bool Reaches(VMState<Q> & state, HSQUIRRELVM<Q> v, HSQOBJECT<Q> value, const HSQOBJECT<Q> & wrapper)
    {
        for (int step = 0; step < ChainLimit; ++step) {
            if (Same(value, wrapper)) return true;
            const auto * hook = HookByWrapper(state, value);
            if (!hook) return false;
            value = GetSlot(v, hook->state.Get(), "original");
        }
        return false;
    }

    // Statement storing `callee(prefix, <the current function's arguments>)` in `target`. Arguments are
    // forwarded with plain calls, not acall: a native in between would stop the game's own functions
    // from suspending with wait().
    std::string CallStatement(int arity, const std::string & target, const std::string & callee,
        const std::string & prefix)
    {
        const auto call = [&](int count, bool varargs) {
            std::string arguments = prefix;
            for (int index = 0; index < count; ++index) {
                if (!arguments.empty()) arguments += ", ";
                arguments += (varargs ? "vargv[" : "p") + std::to_string(index) + (varargs ? "]" : "");
            }
            return target + " = " + callee + "(" + arguments + ");";
        };
        if (arity >= 0) return call(arity, false) + "\n";
        std::string text;
        for (int count = 0; count <= MaxFixedArity; ++count) {
            text += "if (vargc < " + std::to_string(count + 1) + ") " + call(count, true) + "\nelse ";
        }
        return text + "{\n"
                      "local forwarded = [this" + (prefix.empty() ? "" : ", " + prefix) + "];\n"
                      "for (local i = 0; i < vargc; i += 1) forwarded.push(vargv[i]);\n"
                      + target + " = " + callee + ".acall(forwarded);\n"
                      "}\n";
    }

    // In wrap mode the handler gets a guarded original: if the game's function raises, the error is the
    // game's and passes through; if the handler fails after calling it, it does not run a second time.
    std::string WrapperSource(int arity, bool replace)
    {
        const bool varargs = arity < 0;
        std::string parameters = varargs ? "..." : "";
        for (int index = 0; index < arity; ++index) {
            parameters += (index ? ", p" : "p") + std::to_string(index);
        }
        const auto callOriginal = CallStatement(arity, "result", "original", "") + "return result;\n";
        std::string body = "local original = state.original;\n"
                           "local result = null;\n"
                           "if (!state.on || state.gate.off) {\n" + callOriginal + "}\n"
                           "local handler = state.handler;\n";
        const auto replaceBody = "try {\n" + CallStatement(arity, "result", "handler", "") + "return result;\n"
                                 "} catch (e) { state.fault(e); }\n" + callOriginal;
        const auto wrapBody =
            "local call = { called = false, failed = false, error = null, result = null };\n"
            "local guarded = function(" + parameters + ") : (original, call) {\n"
            "call.called = true;\n"
            "local result = null;\n"
            "try {\n" + CallStatement(arity, "result", "original", "") + "}\n"
            "catch (e) { call.failed = true; call.error = e; throw e; }\n"
            "call.result = result;\n"
            "return result;\n"
            "};\n"
            "try {\n" + CallStatement(arity, "result", "handler", "guarded") + "return result;\n"
            "} catch (e) {\n"
            "if (call.failed && e == call.error) throw e;\n"
            "state.fault(e);\n"
            "if (call.called) return call.result;\n"
            "}\n" + callOriginal;
        if (varargs) {
            body += "if (state.replace) {\n" + replaceBody + "}\n" + wrapBody;
        } else {
            body += replace ? replaceBody : wrapBody;
        }
        return "return function(state) { return function(" + parameters + ") : (state) {\n" + body + "} }";
    }

    template <Squirk Q>
    bool MakeWrapper(VMState<Q> & state, HSQUIRRELVM<Q> v, Hook<Q> & hook, int arity, std::string & error)
    {
        const std::pair key { arity, arity >= 0 && hook.replace };
        auto factory = state.factories.find(key);
        if (factory == state.factories.end()) {
            Ref<Q> main, made;
            if (!Compile(state, v, WrapperSource(arity, key.second), "M2Fix", main, error)
                || !Invoke(state, v, main.Get(), NoArguments, error, &made)) {
                return false;
            }
            factory = state.factories.emplace(key, made).first;
        }
        Ref<Q> wrapper;
        const auto & hookState = hook.state.Get();
        if (!Invoke(state, v, factory->second.Get(), [&](HSQUIRRELVM<Q> vm) -> SQInteger {
                sq_pushobject(vm, hookState);
                return 1;
            }, error, &wrapper)) {
            return false;
        }
        hook.wrapper = wrapper;
        hook.arity = arity;
        return true;
    }

    template <Squirk Q>
    std::vector<Site<Q>> Sites(HSQUIRRELVM<Q> v, const Hook<Q> & hook)
    {
        std::vector<Site<Q>> sites;
        const auto primary = Container(v, hook.parts);
        if (!primary) return sites;
        sites.push_back(*primary);
        if (primary->type) {
            for (auto * type : Subclasses(v, primary->type)) {
                sites.push_back({ primary->table, type });
            }
        }
        return sites;
    }

    // Puts the hook's wrapper in place, again if the game has since redefined the function.
    template <Squirk Q>
    void Apply(VMState<Q> & state, HSQUIRRELVM<Q> v, Hook<Q> & hook)
    {
        const auto sites = Sites(v, hook);
        if (sites.empty()) return;
        const auto & key = hook.parts.back();
        const auto & mod = state.mods[hook.mod];
        HSQOBJECT<Q> current;
        if (!Read(v, sites.front(), key, current)) return;
        if (!IsFunction(current)) {
            if (!hook.warned) {
                spdlog::warn("[Ketchup] [Scripts] {}: {} is not a function, so it cannot be changed.", mod.label,
                    hook.path);
                hook.warned = true;
            }
            return;
        }
        if (hook.wrapper.Null() || !Reaches(state, v, current, hook.wrapper.Get())) {
            const auto arity = Arity(current);
            std::string error;
            if ((hook.wrapper.Null() || arity != hook.arity) && !MakeWrapper(state, v, hook, arity, error)) {
                spdlog::error("[Ketchup] [Scripts] Could not wrap {}: {}.", hook.path, error);
                return;
            }
            SetSlot(v, hook.state.Get(), "original", current);
            Write(v, sites.front(), key, hook.wrapper.Get());
            if (!hook.applied) {
                spdlog::debug("[Ketchup] [Scripts] {}: {} {}.", mod.label, hook.replace ? "Replaced" : "Wrapped",
                    hook.path);
            }
            hook.applied = true;
        }
        const auto original = GetSlot(v, hook.state.Get(), "original");
        for (size_t index = 1; index < sites.size(); ++index) {
            HSQOBJECT<Q> inherited;
            if (Read(v, sites[index], key, inherited) && Same(inherited, original)) {
                Write(v, sites[index], key, hook.wrapper.Get());
            }
        }
    }

    template <Squirk Q>
    void Reapply(VMState<Q> & state, HSQUIRRELVM<Q> v)
    {
        for (size_t index = 0; index < state.hooks.size(); ++index) {
            Apply(state, v, state.hooks[index]);
        }
    }

    // Takes the hook's wrapper out of every place it was put, or out of the stack of later wrappers.
    template <Squirk Q>
    void Remove(VMState<Q> & state, HSQUIRRELVM<Q> v, Hook<Q> & hook)
    {
        SetBool(v, hook.state.Get(), "on", false);
        if (hook.wrapper.Null()) return;
        const auto original = GetSlot(v, hook.state.Get(), "original");
        const auto & key = hook.parts.back();
        for (const auto & site : Sites(v, hook)) {
            HSQOBJECT<Q> current;
            if (!Read(v, site, key, current)) continue;
            if (Same(current, hook.wrapper.Get())) {
                Write(v, site, key, original);
                continue;
            }
            for (int step = 0; step < ChainLimit; ++step) {
                const auto * later = HookByWrapper(state, current);
                if (!later) break;
                const auto next = GetSlot(v, later->state.Get(), "original");
                if (Same(next, hook.wrapper.Get())) {
                    SetSlot(v, later->state.Get(), "original", original);
                    break;
                }
                current = next;
            }
        }
    }

    template <Squirk Q>
    void Unload(VMState<Q> & state, HSQUIRRELVM<Q> v, size_t mod)
    {
        state.mods[mod].active = false;
        for (size_t index = state.hooks.size(); index-- > 0;) {
            if (state.hooks[index].mod != mod) continue;
            Remove(state, v, state.hooks[index]);
            state.hooks.erase(state.hooks.begin() + static_cast<ptrdiff_t>(index));
        }
        std::erase_if(state.handlers, [mod](const Handler<Q> & handler) { return handler.mod == mod; });
    }

    template <Squirk Q>
    bool Gated(VMState<Q> & state, HSQUIRRELVM<Q> v)
    {
        HSQOBJECT<Q> off = GetSlot(v, state.gate.Get(), "off");
        return sq_isbool(off) && _integer(off);
    }

    template <Squirk Q, class Push>
    void Dispatch(VMState<Q> & state, HSQUIRRELVM<Q> v, std::string_view event, int count, Push push)
    {
        std::vector<int> ids;
        for (const auto & handler : state.handlers) {
            if (handler.event == event) ids.push_back(handler.id);
        }
        for (const int id : ids) {
            const auto found = std::find_if(state.handlers.begin(), state.handlers.end(),
                [id](const Handler<Q> & handler) { return handler.id == id; });
            if (found == state.handlers.end()) continue;
            const auto function = found->function;
            const auto mod = found->mod;
            const int accepted = std::min(count, Accepts(function.Get()));
            std::string error;
            if (Invoke(state, v, function.Get(), [&](HSQUIRRELVM<Q> vm) { return push(vm, accepted); }, error)) {
                continue;
            }
            spdlog::error("[Ketchup] [Scripts] {}: The \"{}\" handler failed: {}. It has been removed.",
                state.mods[mod].label, event, error);
            std::erase_if(state.handlers, [id](const Handler<Q> & handler) { return handler.id == id; });
        }
    }

    struct Identity
    {
        std::string title, version;
        std::optional<SQInteger> id, disc;
    };

    template <Squirk Q>
    Identity Current(HSQUIRRELVM<Q> v)
    {
        Identity identity;
        const auto root = Root(v);
        HSQOBJECT<Q> profile, title, name, value;
        if (Lookup(v, root, "s_current_title_prof", profile) && Lookup(v, profile, "title", title)
            && Lookup(v, title, "dev_name", name) && sq_isstring(name)) {
            identity.title = _stringval(name);
        }
        if (Lookup(v, root, "s_current_title_dev_id", value) && sq_isinteger(value)) identity.id = _integer(value);
        if (Lookup(v, root, "s_now_disk_no", value) && sq_isinteger(value)) identity.disc = _integer(value);
        if (Lookup(v, root, "g_systemdata", value) && !sq_isnull(value)) {
            identity.version = SQSystemData<Q>::SettingETC::GetVersion();
        }
        return identity;
    }

    // The game mod folders whose packages load when this game starts.
    std::vector<std::filesystem::path> GameRoots(const Identity & identity)
    {
        if (identity.title.empty()) return {};
        const auto title = ModsRoot() / Utf8Path(identity.title);
        std::vector<std::filesystem::path> roots { title };
        const auto version = identity.version.empty() ? title : title / Utf8Path(identity.version);
        if (!identity.version.empty()) roots.push_back(version);
        if (identity.disc) {
            const auto disc = std::to_wstring(*identity.disc);
            roots.push_back(title / disc);
            if (!identity.version.empty()) roots.push_back(version / disc);
        }
        return roots;
    }

    template <Squirk Q>
    void PushIdentity(HSQUIRRELVM<Q> v, const Identity & identity)
    {
        sq_newtable(v);
        if (identity.title.empty()) PushSlot(v, "title", std::nullopt);
        else PushSlot(v, "title", identity.title);
        PushSlot(v, "id", identity.id);
        if (identity.version.empty()) PushSlot(v, "version", std::nullopt);
        else PushSlot(v, "version", identity.version);
        PushSlot(v, "disc", identity.disc);
    }

    template <Squirk Q>
    bool Run(VMState<Q> & state, HSQUIRRELVM<Q> v, const Ketchup::Packages::Package & package, bool game)
    {
        const auto index = state.mods.size();
        state.mods.push_back({ package.id, Ketchup::Packages::Describe(package), package.directory, {}, game });
        const auto base = ModsRoot().parent_path();
        try {
            for (const auto & script : package.scripts) {
                const auto bytes = Ketchup::Packages::ReadBytes(script.file, ScriptLimit);
                if (!script.sha256.empty()
                    && Ketchup::Sha256Of(bytes) != Ketchup::NormalizeSha256(script.sha256)) {
                    throw std::invalid_argument(
                        "A script does not match its sha256");
                }
                const auto relative = script.file.lexically_relative(base);
                state.mods[index].sources.push_back(Utf8(relative.empty() ? script.file : relative));
                Ref<Q> function;
                std::string error;
                if (!Compile(state, v,
                        std::string_view(reinterpret_cast<const char *>(bytes.data()), bytes.size()),
                        state.mods[index].sources.back(), function, error)
                    || !Invoke(state, v, function.Get(), NoArguments, error)) {
                    throw std::runtime_error(error);
                }
            }
        } catch (const std::exception & error) {
            spdlog::error("[Ketchup] [Scripts] {}: {}. The mod has been switched off.", state.mods[index].label,
                error.what());
            Unload(state, v, index);
            return false;
        }
        spdlog::info("[Ketchup] [Scripts] Loaded {}.", state.mods[index].label);
        return true;
    }

    template <Squirk Q>
    void RunAll(VMState<Q> & state, HSQUIRRELVM<Q> v, std::span<const std::filesystem::path> roots, bool game)
    {
        std::vector<Ketchup::Packages::Package> packages;
        try {
            packages = Ketchup::Packages::DiscoverScripts(roots);
        } catch (const std::exception & error) {
            spdlog::error("[Ketchup] [Scripts] Could not load script mods: {}. Fix or remove the mod and restart.",
                error.what());
            return;
        }
        for (const auto & package : packages) {
            Run(state, v, package, game);
        }
        Reapply(state, v);
    }

    template <Squirk Q>
    VMState<Q> & Ensure(HSQUIRRELVM<Q> v);

    // Natives of the M2Fix table. Each reports failures to the calling script as errors.
    template <Squirk Q, class Body>
    SQInteger Native(HSQUIRRELVM<Q> v, Body body)
    {
        try {
            auto * state = Find(v);
            if (!state) throw std::runtime_error("M2Fix is not ready");
            return body(*state);
        } catch (const std::exception & error) {
            return sq_throwerror(v, "%s", error.what());
        }
    }

    template <Squirk Q, int Level>
    SQInteger Log(HSQUIRRELVM<Q> v)
    {
        return Native(v, [&](VMState<Q> & state) -> SQInteger {
            const auto mod = Caller(state, v);
            const auto label = mod ? state.mods[*mod].id : std::string("script");
            const auto text = Text(v, 2);
            if constexpr (Level == 0) spdlog::info("[Ketchup] [Scripts] {}: {}", label, text);
            else if constexpr (Level == 1) spdlog::warn("[Ketchup] [Scripts] {}: {}", label, text);
            else spdlog::error("[Ketchup] [Scripts] {}: {}", label, text);
            return 0;
        });
    }

    template <Squirk Q>
    SQInteger On(HSQUIRRELVM<Q> v)
    {
        return Native(v, [&](VMState<Q> & state) -> SQInteger {
            const auto & mod = RunningCaller(state, v);
            const SQChar * event = nullptr;
            sq_getstring(v, 2, &event);
            if (std::find_if(std::begin(Events), std::end(Events),
                    [&](const char * name) { return strcmp(name, event) == 0; })
                == std::end(Events)) {
                throw std::invalid_argument(fmt::format("unknown event \"{}\"", event));
            }
            HSQOBJECT<Q> function;
            sq_getstackobj(v, 3, &function);
            state.handlers.push_back({ state.nextId++, static_cast<size_t>(&mod - state.mods.data()), event,
                Ref<Q>(state.vm, function) });
            return 0;
        });
    }

    template <Squirk Q>
    SQInteger Fault(HSQUIRRELVM<Q> v)
    {
        return Native(v, [&](VMState<Q> & state) -> SQInteger {
            SQInteger id = 0;
            sq_getinteger(v, sq_gettop(v), &id);
            const auto hook = std::find_if(
                state.hooks.begin(), state.hooks.end(), [id](const Hook<Q> & hook) { return hook.id == id; });
            if (hook == state.hooks.end()) return 0;
            const auto mod = hook->mod;
            spdlog::error("[Ketchup] [Scripts] {}: {} failed: {}. The mod has been switched off and the game's "
                          "own function used instead.",
                state.mods[mod].label, hook->path, Text(v, 2));
            Unload(state, v, mod);
            return 0;
        });
    }

    std::vector<std::string> SplitPath(std::string_view path)
    {
        std::vector<std::string> parts;
        size_t start = 0;
        while (true) {
            const auto end = path.find('.', start);
            const auto part = path.substr(start, end == std::string_view::npos ? path.size() - start : end - start);
            if (part.empty() || part.size() > 128 || std::isdigit(static_cast<unsigned char>(part.front()))
                || !std::all_of(part.begin(), part.end(),
                    [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; })) {
                throw std::invalid_argument(fmt::format("\"{}\" is not a function name like name or Class.method",
                    std::string(path)));
            }
            parts.emplace_back(part);
            if (end == std::string_view::npos) break;
            start = end + 1;
        }
        if (parts.size() > 8) throw std::invalid_argument("function names have at most 8 parts");
        return parts;
    }

    template <Squirk Q, bool Replace>
    SQInteger Change(HSQUIRRELVM<Q> v)
    {
        return Native(v, [&](VMState<Q> & state) -> SQInteger {
            const auto & mod = RunningCaller(state, v);
            const auto modIndex = static_cast<size_t>(&mod - state.mods.data());
            const SQChar * path = nullptr;
            sq_getstring(v, 2, &path);
            auto parts = SplitPath(path);
            HSQOBJECT<Q> handler;
            sq_getstackobj(v, 3, &handler);

            Hook<Q> hook { state.nextId++, modIndex, path, std::move(parts), Replace };
            sq_newtable(v);
            HSQOBJECT<Q> table;
            sq_getstackobj(v, -1, &table);
            hook.state = Ref<Q>(state.vm, table);
            sq_pop(v, 1);
            SetSlot(v, table, "handler", handler);
            SetSlot(v, table, "gate", state.gate.Get());
            SetBool(v, table, "on", true);
            SetBool(v, table, "replace", Replace);
            sq_pushinteger(v, hook.id);
            sq_newclosure(v, Fault<Q>, 1);
            HSQOBJECT<Q> fault;
            sq_getstackobj(v, -1, &fault);
            SetSlot(v, table, "fault", fault);
            sq_pop(v, 1);

            if (Replace && ReservedNames<Q>().contains(hook.parts.back())) {
                spdlog::warn("[Ketchup] [Scripts] {}: Replacing {} stops MGSM2Fix's own changes to it; "
                             "M2Fix.wrap keeps them.",
                    mod.label, hook.path);
            }
            state.hooks.push_back(std::move(hook));
            Apply(state, v, state.hooks.back());
            return 0;
        });
    }

    template <Squirk Q>
    bool EmulatorRunning(HSQUIRRELVM<Q> v)
    {
        HSQOBJECT<Q> task;
        return Lookup(v, Root(v), "g_emu_task", task) && !sq_isnull(task);
    }

    template <Squirk Q, int Width>
    SQInteger ReadRam(HSQUIRRELVM<Q> v)
    {
        return Native(v, [&](VMState<Q> &) -> SQInteger {
            SQInteger address = 0;
            sq_getinteger(v, 2, &address);
            if (address < 0) throw std::invalid_argument("addresses cannot be negative");
            if (!EmulatorRunning(v)) throw std::runtime_error("no game is running");
            auto value = SQEmuTask<Q>::GetRamValue(Width, address);
            if constexpr (Width < 32) value &= (SQInteger(1) << Width) - 1;
            sq_pushinteger(v, value);
            return 1;
        });
    }

    template <Squirk Q, int Width>
    SQInteger WriteRam(HSQUIRRELVM<Q> v)
    {
        return Native(v, [&](VMState<Q> &) -> SQInteger {
            SQInteger address = 0, value = 0;
            sq_getinteger(v, 2, &address);
            sq_getinteger(v, 3, &value);
            if (address < 0) throw std::invalid_argument("addresses cannot be negative");
            if (!EmulatorRunning(v)) throw std::runtime_error("no game is running");
            SQEmuTask<Q>::SetRamValue(Width, address, value);
            return 0;
        });
    }

    template <Squirk Q>
    std::vector<unsigned char> ReadModFile(VMState<Q> & state, HSQUIRRELVM<Q> v)
    {
        const auto & mod = RunningCaller(state, v);
        const SQChar * file = nullptr;
        sq_getstring(v, 2, &file);
        return Ketchup::Packages::ReadBytes(
            Ketchup::Packages::AssetPath(mod.directory / L"ketchup.json", file), DataLimit);
    }

    template <Squirk Q>
    SQInteger ReadText(HSQUIRRELVM<Q> v)
    {
        return Native(v, [&](VMState<Q> & state) -> SQInteger {
            const auto bytes = ReadModFile(state, v);
            sq_pushstring(v, reinterpret_cast<const SQChar *>(bytes.data()), static_cast<SQInteger>(bytes.size()));
            return 1;
        });
    }

    template <Squirk Q>
    SQInteger ReadJson(HSQUIRRELVM<Q> v)
    {
        return Native(v, [&](VMState<Q> & state) -> SQInteger {
            const auto bytes = ReadModFile(state, v);
            const auto top = sq_gettop(v);
            try {
                SQPushJson(v, nlohmann::json::parse(bytes.begin(), bytes.end()));
            } catch (...) {
                sq_settop(v, top);
                throw;
            }
            return 1;
        });
    }

    template <Squirk Q>
    SQInteger Game(HSQUIRRELVM<Q> v)
    {
        return Native(v, [&](VMState<Q> &) -> SQInteger {
            PushIdentity(v, Current(v));
            return 1;
        });
    }

    template <Squirk Q>
    SQInteger ModInfo(HSQUIRRELVM<Q> v)
    {
        return Native(v, [&](VMState<Q> & state) -> SQInteger {
            const auto & mod = RunningCaller(state, v);
            sq_newtable(v);
            PushSlot(v, "id", mod.id);
            PushSlot(v, "name", mod.label);
            PushSlot(v, "folder", Utf8(mod.directory.lexically_relative(ModsRoot())));
            return 1;
        });
    }

    template <Squirk Q>
    void AddNative(HSQUIRRELVM<Q> v, const char * name, SQFUNCTION<Q> function, SQInteger parameters,
        const char * types)
    {
        sq_pushstring(v, name, -1);
        sq_newclosure(v, function, 0);
        sq_setparamscheck(v, parameters, types);
        sq_setnativeclosurename(v, -1, name);
        sq_newslot(v, -3, SQFalse);
    }

    template <Squirk Q>
    void InstallApi(HSQUIRRELVM<Q> v)
    {
        sq_pushroottable(v);
        sq_pushstring(v, "M2Fix", -1);
        sq_newtable(v);
        PushSlot(v, "version", M2Fix::FixVersion());
        PushSlot(v, "api", std::optional<SQInteger>(Ketchup::Packages::ScriptApi));
        AddNative(v, "log", Log<Q, 0>, 2, "..");
        AddNative(v, "warn", Log<Q, 1>, 2, "..");
        AddNative(v, "error", Log<Q, 2>, 2, "..");
        AddNative(v, "on", On<Q>, 3, ".sc");
        AddNative(v, "wrap", Change<Q, false>, 3, ".sc");
        AddNative(v, "replace", Change<Q, true>, 3, ".sc");
        AddNative(v, "game", Game<Q>, 1, ".");
        AddNative(v, "mod", ModInfo<Q>, 1, ".");
        AddNative(v, "read8", ReadRam<Q, 8>, 2, ".i");
        AddNative(v, "read16", ReadRam<Q, 16>, 2, ".i");
        AddNative(v, "read32", ReadRam<Q, 32>, 2, ".i");
        AddNative(v, "write8", WriteRam<Q, 8>, 3, ".ii");
        AddNative(v, "write16", WriteRam<Q, 16>, 3, ".ii");
        AddNative(v, "write32", WriteRam<Q, 32>, 3, ".ii");
        AddNative(v, "readText", ReadText<Q>, 2, ".s");
        AddNative(v, "readJson", ReadJson<Q>, 2, ".s");
        sq_newslot(v, -3, SQFalse);
        sq_pop(v, 1);
    }

    template <Squirk Q>
    VMState<Q> & Ensure(HSQUIRRELVM<Q> v)
    {
        auto & slot = States<Q>()[_ss(v)];
        if (!slot) {
            slot = std::make_unique<VMState<Q>>();
            slot->vm = _thread(_ss(v)->_root_vm);
            sq_newtable(v);
            HSQOBJECT<Q> gate;
            sq_getstackobj(v, -1, &gate);
            slot->gate = Ref<Q>(slot->vm, gate);
            sq_pop(v, 1);
            SetBool(v, gate, "off", false);
            InstallApi(v);
        }
        return *slot;
    }
}

template <Squirk Q>
void KetchupScripts<Q>::SetReservedNames(std::vector<std::string> names)
{
    ReservedNames<Q>() = { std::make_move_iterator(names.begin()), std::make_move_iterator(names.end()) };
}

template <Squirk Q>
void KetchupScripts<Q>::Boot(HSQUIRRELVM<Q> v)
{
    const std::filesystem::path roots[] { ModsRoot() / L"SCRIPTS" };
    if (!Enabled()) {
        static bool reported = false;
        if (!std::exchange(reported, true)) ReportDisabled(roots);
        return;
    }
    auto & state = Ensure(v);
    if (state.booted) return;
    state.booted = true;
    RunAll(state, v, roots, false);
}

template <Squirk Q>
std::vector<std::filesystem::path> KetchupScripts<Q>::GameFolders(HSQUIRRELVM<Q> v)
{
    return GameRoots(Current(v));
}

template <Squirk Q>
void KetchupScripts<Q>::BeginGameplay(HSQUIRRELVM<Q> v, bool rankingAttack)
{
    if (!Enabled()) {
        if (!rankingAttack) ReportDisabled(GameRoots(Current(v)));
        return;
    }
    Boot(v);
    auto & state = Ensure(v);
    if (state.depth++) return;
    state.rankingAttack = rankingAttack;
    if (rankingAttack) {
        // Leaderboard runs stay unmodified: no game scripts, and every hook calls straight through.
        SetBool(v, state.gate.Get(), "off", true);
        return;
    }
    const auto identity = Current(v);
    const auto roots = GameRoots(identity);
    if (!roots.empty()) RunAll(state, v, roots, true);
    Dispatch(state, v, "start", 1, [&](HSQUIRRELVM<Q> vm, int count) -> SQInteger {
        if (count) PushIdentity(vm, identity);
        return count;
    });
}

template <Squirk Q>
void KetchupScripts<Q>::EndGameplay(HSQUIRRELVM<Q> v)
{
    auto * state = Find(v);
    if (!state || !state->depth || --state->depth) return;
    if (state->rankingAttack) {
        state->rankingAttack = false;
        SetBool(v, state->gate.Get(), "off", false);
        return;
    }
    Dispatch(*state, v, "end", 0, [](HSQUIRRELVM<Q>, int) -> SQInteger { return 0; });
    for (size_t index = 0; index < state->mods.size(); ++index) {
        if (!state->mods[index].game || !state->mods[index].active) continue;
        Unload(*state, v, index);
        spdlog::info("[Ketchup] [Scripts] Unloaded {}.", state->mods[index].label);
    }
}

template <Squirk Q>
void KetchupScripts<Q>::Update(HSQUIRRELVM<Q> v)
{
    auto * state = Find(v);
    if (!state || state->handlers.empty() || Gated(*state, v)) return;
    Dispatch(*state, v, "update", 0, [](HSQUIRRELVM<Q>, int) -> SQInteger { return 0; });
}

template <Squirk Q>
void KetchupScripts<Q>::ScriptsLoaded(HSQUIRRELVM<Q> v, const std::vector<std::string> & names)
{
    auto * state = Find(v);
    if (!state) return;
    Reapply(*state, v);
    if (Gated(*state, v)) return;
    Dispatch(*state, v, "script", 1, [&](HSQUIRRELVM<Q> vm, int count) -> SQInteger {
        if (!count) return 0;
        sq_newarray(vm, 0);
        for (const auto & name : names) {
            sq_pushstring(vm, name.data(), static_cast<SQInteger>(name.size()));
            sq_arrayappend(vm, -2);
        }
        return 1;
    });
}

template <Squirk Q>
void KetchupScripts<Q>::Shutdown(SQSharedState<Q> * sharedState)
{
    States<Q>().erase(sharedState);
}

template class KetchupScripts<Squirk::Standard>;
template class KetchupScripts<Squirk::AlignObject>;
template class KetchupScripts<Squirk::StandardShared>;
template class KetchupScripts<Squirk::AlignObjectShared>;
