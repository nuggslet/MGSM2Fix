#include "m2fix.h"
#include "sqhook.h"

#include "sqbinary.h"
#include "sq_lifetime_trace.h"
#include "sqemutask.h"
#include "sqglobals.h"
#include "sqhelper.h"
#include "sqsystemprof.h"
#include "sqtitleprof.h"
#include "sqsystemdata.h"

#include "m2/epi.h"
#include "ketchup.h"
#include "ketchup_native.h"
#include "ketchup_scripts.h"
#include "sqjson.h"

namespace
{
    std::mutex coreMutex;
    std::string activeCore;
    std::string loadedCore;
    // Counts current number of play_standalone/play_rankingattack calls that haven't returned yet
    unsigned gameplayDepth = 0;
    bool coreReported = false;

    void PublishCore(const std::string& arch, M2System system)
    {
        if (coreReported && activeCore == arch && SQEmuState::activeSystem.load(std::memory_order_relaxed) == system) return;
        activeCore = arch;
        SQEmuState::activeSystem.store(system, std::memory_order_relaxed);
        coreReported = true;
        const char* name = activeCore.empty() ? M2Fix::SystemName(system) : activeCore.c_str();
        spdlog::info("[Emulator] Active core: {} ({}).", name, M2Fix::SystemName(system));
        ColorCorrection::OnCoreChanged();
    }
}

void SQEmuState::SetCore(std::string arch)
{
    std::transform(arch.begin(), arch.end(), arch.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::lock_guard lock(coreMutex);
    loadedCore = std::move(arch);
    // M2 can preload a core at start-up/in the main menu; only mark it active during actual gameplay.
    PublishCore(gameplayDepth ? loadedCore : std::string{}, gameplayDepth ? M2Fix::SystemForCore(loadedCore) : M2System::None);
}

void SQEmuState::SetSystem(M2System system)
{
    std::lock_guard lock(coreMutex);
    loadedCore.clear();
    PublishCore({}, system);
}

void SQEmuState::BeginGameplay()
{
    std::lock_guard lock(coreMutex);
    ++gameplayDepth;
    PublishCore(loadedCore, M2Fix::SystemForCore(loadedCore));
}

void SQEmuState::EndGameplay()
{
    std::lock_guard lock(coreMutex);
    if (gameplayDepth) --gameplayDepth;
    // Keep the core flagged as active until the outermost gameplay call returns to the main menu.
    if (!gameplayDepth) PublishCore({}, M2System::None);
}

std::string SQEmuState::GetCore()
{
    std::lock_guard lock(coreMutex);
    return activeCore;
}

template <Squirk Q>
std::vector<std::pair<std::string, SQFUNCTION<Q>>> SQHook<Q>::CallTable = {
    {"play_standalone",                         SQCall_begin_gameplay},
    {"play_rankingattack",                      SQCall_begin_gameplay},
    {"mode_logo",                               SQCall_mode_logo},
    {"util_load_script",                        SQCall_util_load_script},
    {"setDefaultPatch_MGS",                     SQCall_setDefaultPatch_MGS},
};

template <Squirk Q>
std::vector<std::pair<std::string, SQFUNCTION<Q>>> SQHook<Q>::ReturnTable = {
    {"play_standalone",                         SQReturn_end_gameplay},
    {"play_rankingattack",                      SQReturn_end_gameplay},
    {"init_reset_emulator_count",               SQReturn_init_reset_emulator_count},
    {"init_system_1st",                         SQReturn_init_system_1st},
    {"init_system_last",                        SQReturn_init_system_last},
    {"_update_gadgets",                         _SQReturn_update_gadgets},
    {"_set_disk_patch",                         _SQReturn_set_disk_patch},
    {"setDefaultPatch_MGS",                     SQReturn_setDefaultPatch_MGS},
    {"_get_disk_path",                          _SQReturn_get_disk_path},
    {"set_current_title_dev_id",                SQReturn_set_current_title_dev_id},
    {"set_game_regionTag",                      SQReturn_set_game_regionTag},
    {"onInitializeFinish",                      SQReturn_onInitializeFinish},
    {"setPause",                               SQReturn_setPause},
    {"setSmoothing",                            SQReturn_setSmoothing},
    {"_setting_screen_set_parameter_auto_size", _SQReturn_setting_screen_set_parameter_auto_size},
    {"util_get_multimonitor_screen_bounds",     SQReturn_util_get_multimonitor_screen_bounds},
    {"util_get_memory_define_table",            SQReturn_util_get_memory_define_table},
    {"util_load_script",                        SQReturn_util_load_script},
    {"constructor",                             SQReturn_constructor},
};

template <Squirk Q>
std::vector<std::pair<std::string, SQInteger(*)(HSQUIRRELVM<Q>, HSQOBJECT<Q>)>> SQHook<Q>::ConstructorTable = {
};

template <Squirk Q>
std::vector<std::pair<std::string, SQFUNCTION<Q>>> SQHook<Q>::LoadScriptTable = {
    {"pause_main_mgs",                          SQLoadScript_pause_main_mgs},
    {"mode_title_select_mgs",                   SQLoadScript_mode_title_select_mgs},
    {"mode_title_select_logo",                  SQLoadScript_mode_title_select_logo},
};

template <Squirk Q>
std::vector<std::pair<const SQChar *, SQFUNCTION<Q>>> SQHook<Q>::NativeTable = {
    {"init",                                    SQNative_init},
    {"setRamValue",                             SQNative_setRamValue},
    {"getRamValue",                             SQNative_getRamValue},
    {"entryCdRomPatch",                         SQNative_entryCdRomPatch},
    {"releaseCdRomPatch",                       SQNative_releaseCdRomPatch},
    {"setCdRomShellOpen",                       SQNative_setCdRomShellOpen},
    {"setupCdRom",                              SQNative_setupCdRom},
    {"setLogFilename",                          SQNative_setLogFilename},
    {"setPause",                                SQNative_setPause},
    {"setDotmatrix",                            SQNative_setDotmatrix},
    {"entryTexturePatch",                       SQNative_entryTexturePatch},
    {"releaseTexturePatch",                     SQNative_releaseTexturePatch},
};

template <Squirk Q>
void SQHook<Q>::SetHook(HSQUIRRELVM<Q> v)
{
    if (M2Config::bDebuggerEnabled && !DBG) {
        DBG = sq_rdbg_init(v, M2Config::iDebuggerPort, M2Config::bDebuggerAutoUpdate, M2Config::bDebuggerExclusive);
        sq_rdbg_waitforconnections(DBG);
    }

    if (sq_isnull(v->_debughook)) {
        sq_pushregistrytable(v);
        sq_pushstring(v, _SC("_m2_debug_hook_"), -1);
        sq_pushuserpointer(v, v);
        sq_newclosure(v, Hook, 1);
        sq_newslot(v, -3, false);
        sq_pop(v, 1);

        sq_pushregistrytable(v);
        sq_pushstring(v, _SC("_m2_debug_hook_"), -1);
        sq_rawget(v, -2);
        sq_setdebughook(v);
        sq_pop(v, 1);
    }
}

template <Squirk Q>
#ifdef _WIN64
HSQUIRRELVM<Q> SQHook<Q>::CreateVM(HSQUIRRELVM<Q> v, SQSharedState<Q> *ss)
#else
HSQUIRRELVM<Q> __fastcall SQHook<Q>::CreateVM(HSQUIRRELVM<Q> v, uintptr_t _EDX, SQSharedState<Q> *ss)
#endif
{
#ifdef _WIN64
    v = M2Hook::GetInstance().Invoke<decltype(v)>(CreateVM, v, ss);
#else
    v = M2Hook::GetInstance().Invoke<decltype(v)>(CreateVM, v, _EDX, ss);
#endif

    SQInteger scratchpadsize = _ss(v)->_scratchpadsize;
    SQChar *scratchpad = _ss(v)->_scratchpad;

    Sqrat::DefaultVM<Q>::Set(v);
    spdlog::info("[SQ] SQVM is {}, SQSharedState is {} & scratchpad is {} ({} bytes).",
        fmt::ptr(v), fmt::ptr(_ss(v)), fmt::ptr(scratchpad), scratchpadsize);
    _ss(v)->_debuginfo = true;

    return v;
}

template <Squirk Q>
void SQHook<Q>::Shutdown(SQSharedState<Q> *sharedState)
{
    DispatchGate.BeginShutdown(sharedState, [sharedState] {
        KetchupScripts<Q>::Shutdown(sharedState);
        auto resource = Resources.extract(sharedState);
        if (resource.empty()) return;

        const void *object = resource.mapped()->GetInstance()._unVal.pInstance;
        SQLifetimeTrace::Event("resource.shutdown.begin", static_cast<int>(Q), object, sharedState);
        resource.mapped().reset();
        SQLifetimeTrace::Event("resource.shutdown.end", static_cast<int>(Q), object, sharedState);
    });
}

template <Squirk Q>
#ifdef _WIN64
bool SQHook<Q>::CallNative(HSQUIRRELVM<Q> v, SQNativeClosure<Q> *nclosure, SQInteger nargs, SQInteger stackbase, SQObjectPtr<Q> &retval, bool &suspend)
#else
bool __fastcall SQHook<Q>::CallNative(HSQUIRRELVM<Q> v, uintptr_t _EDX, SQNativeClosure<Q> *nclosure, SQInteger nargs, SQInteger stackbase, SQObjectPtr<Q> &retval, bool &suspend)
#endif
{
    M2FixData<Q> *data = EnsureFixData(v);
    SQFUNCTION<Q> function = nclosure->_function;

    data->native = function;
    nclosure->_function = HookNative;

    bool ret = v->CallNative(nclosure, nargs, stackbase, retval, suspend);
    nclosure->_function = function;

    return ret;
}

template <Squirk Q>
#ifdef _WIN64
void SQHook<Q>::BindFunc(Sqrat::Table<Q> *ctx, const SQChar *name, void *method, size_t methodSize, SQFUNCTION<Q> func, bool staticVar)
#else
void __fastcall SQHook<Q>::BindFunc(Sqrat::Table<Q> *ctx, uintptr_t _EDX, const SQChar *name, void *method, size_t methodSize, SQFUNCTION<Q> func, bool staticVar)
#endif
{
#ifdef _WIN64
    M2Hook::GetInstance().Invoke<void>(BindFunc, ctx, name, method, methodSize, func, staticVar);
#else
    M2Hook::GetInstance().Invoke<void>(BindFunc, ctx, _EDX, name, method, methodSize, func, staticVar);
#endif

    auto vm = ctx->GetVM();
    auto obj = ctx->GetFunction(name).GetFunc();
    if (!sq_isnull(obj)) {
        sq_pushobject(vm, obj);
        sq_setnativeclosurename(vm, -1, name);
        sq_pop(vm, 1);
    }

    if (M2Config::iNativeLevel >= 1) {
        spdlog::info("[SQ] BindFunc(0x{:x}, 0x{:x}, \"{}\").", fmt::underlying(obj_type(obj)), _rawval(obj), name);
    }
}

template <Squirk Q>
#ifdef _WIN64
void SQHook<Q>::NewClosure(HSQUIRRELVM<Q> v, SQFUNCTION<Q> func, SQUnsignedInteger nfreevars)
#else
void __fastcall SQHook<Q>::NewClosure(HSQUIRRELVM<Q> v, uintptr_t _EDX, SQFUNCTION<Q> func, SQUnsignedInteger nfreevars)
#endif
{
#ifdef _WIN64
    M2Hook::GetInstance().Invoke<void>(NewClosure, v, func, nfreevars);
#else
    M2Hook::GetInstance().Invoke<void>(NewClosure, v, _EDX, func, nfreevars);
#endif

    if (sq_gettop(v) < 2) return;
    SQObjectPtr<Q> &key = v->GetUp(-2);
    const SQChar* name = sq_objtostring(&key);
    if (!name) return;

    SQObjectPtr<Q> &obj = v->GetUp(-1);
    if (!sq_isnull(obj)) {
        sq_pushobject(v, obj);
        sq_setnativeclosurename(v, -1, name);
        sq_pop(v, 1);
    }

    if (M2Config::iNativeLevel >= 1) {
        spdlog::info("[SQ] sq_newclosure(0x{:x}, 0x{:x}, \"{}\").", fmt::underlying(obj_type(obj)), _rawval(obj), name);
    }
}

template <Squirk Q>
void SQHook<Q>::HookFunction(HSQUIRRELVM<Q> v, const SQChar *func, SQFUNCTION<Q> hook, HSQOBJECT<Q> *obj)
{
    sq_pushroottable(v);
    {
        if (obj) {
            sq_pushstring(v, func, -1);
            if (SQ_SUCCEEDED(sq_get(v, -2))) {
                sq_getstackobj(v, -1, obj);
                sq_addref(v, obj);
                sq_pop(v, 1);
            }
        }

        sq_pushstring(v, func, -1);
        sq_newclosure(v, hook, 0);
        sq_newslot(v, -3, false);

        sq_pop(v, 1);
    }
}

template <Squirk Q>
void SQHook<Q>::HookMethod(HSQUIRRELVM<Q> v, const SQChar *name, const SQChar *func, SQFUNCTION<Q> hook, HSQOBJECT<Q> *obj)
{
    sq_pushroottable(v);
    {
        sq_pushstring(v, name, -1);
        sq_get(v, -2);
        {
            if (obj) {
                sq_pushstring(v, func, -1);
                if (SQ_SUCCEEDED(sq_get(v, -2))) {
                    sq_getstackobj(v, -1, obj);
                    sq_addref(v, obj);
                    sq_pop(v, 1);
                }
            }

            sq_pushstring(v, func, -1);
            sq_newclosure(v, hook, 0);
            sq_newslot(v, -3, false);

            sq_pop(v, 1);
        }

        sq_pop(v, 1);
    }
}

template <Squirk Q>
void SQHook<Q>::HookMethod(HSQUIRRELVM<Q> v, HSQOBJECT<Q> name, const SQChar *func, SQFUNCTION<Q> hook, HSQOBJECT<Q> *obj)
{
    sq_pushobject(v, name);
    {
        if (obj) {
            sq_pushstring(v, func, -1);
            if (SQ_SUCCEEDED(sq_get(v, -2))) {
                sq_getstackobj(v, -1, obj);
                sq_addref(v, obj);
                sq_pop(v, 1);
            }
        }

        sq_pushstring(v, func, -1);
        sq_newclosure(v, hook, 0);
        sq_newslot(v, -3, false);

        sq_pop(v, 1);
    }

    sq_pop(v, 1);
}

template <Squirk Q>
void SQHook<Q>::SetCallHook(const char *name, SQFUNCTION<Q> func)
{
    CallTable.push_back({ name, func });
}

template <Squirk Q>
void SQHook<Q>::SetReturnHook(const char *name, SQFUNCTION<Q> func)
{
    ReturnTable.push_back({ name, func });
}

template <Squirk Q>
void SQHook<Q>::SetLoadScriptHook(const char *name, SQFUNCTION<Q> func)
{
    LoadScriptTable.push_back({ name, func });
}

template <Squirk Q>
void SQHook<Q>::SetNativeCallHook(const char *name, SQFUNCTION<Q> func)
{
    NativeTable.push_back({ name, func });
}

template <Squirk Q>
void SQHook<Q>::SetPatchRangeBlacklist(unsigned title, unsigned disk, uint64_t start, uint64_t end)
{
    RangeBlacklist.push_back({ title, disk, start, end });
}

template <Squirk Q>
void SQHook<Q>::SetPatchWatch(unsigned title, std::string version, unsigned disk,
    uint64_t start, uint64_t end, std::string label)
{
    PatchWatches.push_back({ { title, disk, start, end }, version, label });
}

template <Squirk Q>
void SQHook<Q>::SetPatchFileBlacklist(std::string file)
{
    FileBlacklist.push_back(file);
}

template <Squirk Q>
void SQHook<Q>::SetPatchDataBlacklist(std::vector<unsigned char> data)
{
    DataBlacklist.push_back(data);
}

template <Squirk Q>
SQInteger SQHook<Q>::SQ_util_is_notice_skipable(HSQUIRRELVM<Q> v)
{
    sq_pushbool(v, true);
    return 1;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQCall_begin_gameplay(HSQUIRRELVM<Q> v)
{
    SQEmuState::BeginGameplay();
    const auto folders = KetchupScripts<Q>::GameFolders(v);
    Ketchup::Assets::BeginGame(folders);
    M2Fix::GameInstance().SQOnBeginGameplay(folders);
    KetchupScripts<Q>::BeginGameplay(v, EnsureFixData(v)->func == "play_rankingattack");
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQReturn_end_gameplay(HSQUIRRELVM<Q> v)
{
    KetchupScripts<Q>::EndGameplay(v);
    M2Fix::GameInstance().SQOnEndGameplay();
    Ketchup::Assets::EndGame();
    SQEmuState::EndGameplay();
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQCall_mode_logo(HSQUIRRELVM<Q> v)
{
    if (!M2Config::bLauncherSkipNotice) return 0;
    if (SQHelper<Q>::GetParameter(2, v).GetType() != OT_NULL) return 0;
    auto list = SQHelper<Q>::GetParameter(1, v);
    if (list.GetType() != OT_ARRAY) return 0;
    sq_pushobject(v, list.GetObject());
    sq_arrayresize(v, -1, 0);
    sq_pop(v, 1);
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQ_util_get_launch_intent_id(HSQUIRRELVM<Q> v)
{
    if (LaunchIntent)
        sq_pushstring(v, _SC("MAIN_STORY"), -1);
    else
        sq_pushstring(v, _SC(""), -1);

    return 1;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQ_util_clear_launch_intent_id(HSQUIRRELVM<Q> v)
{
    LaunchIntent = false;
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQ_SystemEtc_setStartPadId(HSQUIRRELVM<Q> v)
{
    sq_getinteger(v, 1, &StartPadId);
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQ_SystemEtc_getStartPadId(HSQUIRRELVM<Q> v)
{
    sq_pushinteger(v, StartPadId);
    return 1;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQReturn_util_get_memory_define_table(HSQUIRRELVM<Q> v)
{
    M2Fix::GameInstance().SQOnMemoryDefine();
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQCall_util_load_script(HSQUIRRELVM<Q> v)
{
	static std::set<std::string> scripts;
    Sqrat::Object<Q> object = SQHelper<Q>::GetParameter(1);
    if (object.GetType() == OT_ARRAY) {
        LoadScript = SQHelper<Q>::template MakeVector<std::string>(object);
    } else {
        LoadScript.push_back(object.Cast<std::string>());
    }
    for (std::string & script : LoadScript) {
        if (scripts.contains(script)) continue;
        scripts.insert(script);
        spdlog::info("[SQ] Loading script {}.", script);
    }
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQReturn_util_load_script(HSQUIRRELVM<Q> v)
{
    for (auto & func : LoadScriptTable) {
        for (std::string & script : LoadScript) {
            if (!script.contains(func.first)) continue;
            func.second(v);
            break;
        }
    }
    KetchupScripts<Q>::ScriptsLoaded(v, LoadScript);
    LoadScript = {};
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQLoadScript_pause_main_mgs(HSQUIRRELVM<Q> v)
{
    Sqrat::RootTable root = Sqrat::RootTable<Q>();
    Sqrat::Object<Q> object = root.GetSlot("MenuModePauseMgsOptionScreen");
    HookMethod(v, object.GetObject(), "_is_highp", _SQ_MenuModePauseMgsOptionScreen_is_highp);
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQLoadScript_mode_title_select_logo(HSQUIRRELVM<Q> v)
{
    if (!M2Config::bLauncherSkipNotice) return 0;
    Sqrat::RootTable<Q> root(v);
    for (const char* name : { "mode_title_select_logo_main", "mode_title_select_logo_bb_main", "mode_title_select_logo_m2_main" }) { // Namco arcade splashscreens
        if (root.GetFunction(name).IsNull()) continue;
        HookFunction(v, name, [](HSQUIRRELVM<Q>) -> SQInteger { return 0; });
    }
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQLoadScript_mode_title_select_mgs(HSQUIRRELVM<Q> v)
{
    Sqrat::RootTable root = Sqrat::RootTable<Q>();
    Sqrat::Object<Q> object = root.GetSlot("MenuModeTitleMgsOptionScreen");
    HookMethod(v, object.GetObject(), "_is_highp", _SQ_MenuModeTitleMgsOptionScreen_is_highp);
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::_SQ_MenuModeTitleMgsOptionScreen_is_highp(HSQUIRRELVM<Q> v)
{
    sq_pushinteger(v, 0);
    return 1;
}

template <Squirk Q>
SQInteger SQHook<Q>::_SQ_MenuModePauseMgsOptionScreen_is_highp(HSQUIRRELVM<Q> v)
{
    sq_pushinteger(v, 0);
    return 1;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQReturn_constructor(HSQUIRRELVM<Q> v)
{
    auto &my = v->_callsstack[v->_callsstacksize - 1];
    auto &ci = v->_callsstack[v->_callsstacksize - 2];
    SQInteger i = ci._target;
    if (ci._ip[-1].op == _OP_RETURN) i = ci._ip[-1]._arg1;
    if (ci._ip[-1].op == _OP_YIELD)  i = ci._ip[-1]._arg1;

    HSQOBJECT<Q> obj = v->_stack._vals[v->_stackbase - my._prevstkbase + i];
    Sqrat::RootTable root = Sqrat::RootTable<Q>();

    for (auto &name : ClassNames) {
        Sqrat::Object<Q> object = root.GetSlot(name.c_str());
        if (object.GetType() != OT_CLASS) continue;
        if (!_instance(obj)->InstanceOf(_class(object.GetObject()))) continue;
        InstanceTable[name] = obj;
        break;
    }

    for (auto &func : ConstructorTable) {
        Sqrat::Object<Q> object = root.GetSlot(func.first.c_str());
        if (object.GetType() != OT_CLASS) continue;
        if (!_instance(obj)->InstanceOf(_class(object.GetObject()))) continue;
        func.second(v, obj);
        break;
    }

    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQNative_init(HSQUIRRELVM<Q> v)
{
    HSQOBJECT<Q> receiver;
    if (SQ_FAILED(sq_getstackobj(v, 1, &receiver))) return 0;
    auto task = Sqrat::RootTable<Q>(v).GetSlot("g_emu_task");
    if (task.IsNull() || obj_type(receiver) != obj_type(task.GetObject()) || _rawval(receiver) != _rawval(task.GetObject())) return 0;

    SQEmuState::SetCore({});
    SQEmuState::paused.store(true, std::memory_order_relaxed);
    const SQChar* arch = nullptr;
    if (SQ_SUCCEEDED(sq_getstring(v, 4, &arch)) && arch) SQEmuState::SetCore(arch);
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQReturn_init_reset_emulator_count(HSQUIRRELVM<Q> v)
{
    SQReturn_setPause(v);
    Sqrat::Table<Q> task(Sqrat::RootTable<Q>(v).GetSlot("g_emu_task").GetObject(), v);
    if (task.IsNull()) return 0;
    auto getter = task.GetFunction("getArch");
    if (getter.IsNull()) return 0;
    auto result = getter.template Evaluate<std::string>();
    if (!result || result->empty()) return 0;
    SQEmuState::SetCore(*result);
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQReturn_init_system_1st(HSQUIRRELVM<Q> v)
{
    if (M2Config::bLauncherSkipNotice) {
        HookFunction(v, _SC("util_is_notice_skipable"), SQ_util_is_notice_skipable);
    }

    if (M2Config::bLauncherStartGame) {
        HookFunction(v, _SC("util_get_launch_intent_id"), SQ_util_get_launch_intent_id);
        HookFunction(v, _SC("util_clear_launch_intent_id"), SQ_util_clear_launch_intent_id);
    }

    HookMethod(v, _SC("SystemEtc"), _SC("setStartPadId"), SQ_SystemEtc_setStartPadId);
    HookMethod(v, _SC("SystemEtc"), _SC("getStartPadId"), SQ_SystemEtc_getStartPadId);

    M2Fix::GameInstance().SQOnInitSystemFirst();

    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::_SQ_init_emulator_get_arch_sub_info(HSQUIRRELVM<Q> v)
{
    sq_pushinteger(v, USE_ANALOG);
    return 1;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQReturn_init_system_last(HSQUIRRELVM<Q> v)
{
    if (M2Config::bAnalog.has_value() && M2Config::bAnalog.value()) {
        HookFunction(v, _SC("_init_emulator_get_arch_sub_info"), _SQ_init_emulator_get_arch_sub_info);
    }

    M2Fix::GameInstance().SQOnInitSystemLast();

    std::vector<std::string> hooked;
    for (const auto & table : { CallTable, ReturnTable }) {
        for (const auto & entry : table) hooked.push_back(entry.first);
    }
    KetchupScripts<Q>::SetReservedNames(std::move(hooked));
    KetchupScripts<Q>::Boot(v);

    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::_SQReturn_update_gadgets(HSQUIRRELVM<Q> v)
{
    SQKetchup<Q>::Update();
    M2Fix::GameInstance().SQOnUpdateGadgets();
    KetchupScripts<Q>::Update(v);
    Command();
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQReturn_setPause(HSQUIRRELVM<Q> v)
{
    Sqrat::Table<Q> task(Sqrat::RootTable<Q>(v).GetSlot("g_emu_task").GetObject(), v);
    bool paused = true;
    if (!task.IsNull()) {
        auto getter = task.GetFunction("getPause");
        if (!getter.IsNull()) {
            auto result = getter.template Evaluate<bool>();
            if (!(!result)) paused = *result;
        }
    }
    SQEmuState::paused.store(paused, std::memory_order_relaxed);
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQNative_setPause(HSQUIRRELVM<Q> v)
{
    SQBool paused;
    HSQOBJECT<Q> receiver;
    if (SQ_FAILED(sq_getbool(v, 2, &paused)) || SQ_FAILED(sq_getstackobj(v, 1, &receiver))) return 0;

    auto task = Sqrat::RootTable<Q>(v).GetSlot("g_emu_task");
    if (!task.IsNull() && obj_type(receiver) == obj_type(task.GetObject()) && _rawval(receiver) == _rawval(task.GetObject())) {
        SQEmuState::paused.store(paused != 0, std::memory_order_relaxed);
    }
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQNative_setDotmatrix(HSQUIRRELVM<Q> v)
{
    if (M2Config::bDotMatrix) {
        // Do this here as the native call is surprisingly expensive (?!)
        SQObjectPtr<Q>* obj = &v->_stack._vals[v->_stackbase + 1];
        _integer(*obj) = M2Config::bDotMatrix.value();
    }
    return 0;
}

template <Squirk Q>
std::string SQHook<Q>::CallStack(HSQUIRRELVM<Q> v)
{
    std::stringstream stack;
    SQStackInfos si;
    for (SQInteger level = 0; level < 16 && SQ_SUCCEEDED(sq_stackinfos(v, level, &si)); level++) {
        stack << (level ? " < " : "")
              << (si.funcname ? si.funcname : "?")
              << " (" << (si.source ? si.source : "?") << ":" << si.line << ")";
    }
    return stack.str();
}

template <Squirk Q>
SQInteger SQHook<Q>::SQNative_getRamValue(HSQUIRRELVM<Q> v)
{
    unsigned width = SQHelper<Q>::GetObject(2).Cast<unsigned>();
    unsigned offset = SQHelper<Q>::GetObject(3).Cast<unsigned>();

    if (M2Fix::GameInstance().SQOnRamRead(width, offset)) {
        spdlog::debug("[SQ] getRamValue({}, 0x{:x}) called from {}", width, offset, CallStack(v));
    }
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQNative_setRamValue(HSQUIRRELVM<Q> v)
{
    SQInteger ret = 0;

    unsigned width = SQHelper<Q>::GetObject(2).Cast<unsigned>();
    unsigned offset = SQHelper<Q>::GetObject(3).Cast<unsigned>();
    unsigned value = SQHelper<Q>::GetObject(4).Cast<unsigned>();

    // Let the game single out writes it cares about, and name the Squirrel
    // code that made them: function, source and line for every frame. The game
    // may also redirect the address or rewrite the value before the native runs.
    unsigned originalOffset = offset;
    unsigned original = value;
    if (M2Fix::GameInstance().SQOnRamWrite(width, offset, value)) {
        spdlog::debug("[SQ] setRamValue({}, 0x{:x}, 0x{:x}) called from {}", width, originalOffset, original, CallStack(v));
    }
    auto rewrite = [&](unsigned slot, unsigned current, unsigned previous) {
        if (current == previous) return true;
        SQObjectPtr<Q> *obj = &v->_stack._vals[v->_stackbase + slot];
        if (sq_type(*obj) == OT_INTEGER) {
            _integer(*obj) = current;
            return true;
        }
        spdlog::error("[SQ] Could not adjust a game RAM write (argument {}); the write was skipped.", slot);
        return false;
    };
    if (!rewrite(2, offset, originalOffset) || !rewrite(3, value, original)) return 1;

    try {
        if (OfficialRam.Observe(width, offset, value)) ret = 1;
    } catch (const std::logic_error &error) {
        spdlog::critical("[Ketchup] Could not record the official RAM patches ({}); the game cannot continue. Please report this with your log.", error.what());
        std::terminate();
    }

    return ret;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQCall_setDefaultPatch_MGS(HSQUIRRELVM<Q> v)
{
    Sqrat::RootTable root = Sqrat::RootTable<Q>();
    Sqrat::Array<Q> patches = root.GetSlot("s_ram_patch_binary");
    std::vector<Ketchup::OfficialRamSpan> spans;
    for (int i = 0; i < patches.Length(); ++i) {
        Sqrat::Table<Q> patch = *patches.GetValue<Sqrat::Table<Q>>(i);
        const auto address = patch["offset"].Cast<unsigned>() & 0xFFFFFF;
        SQInteger size;
        if (patch.HasKey("data")) size = patch["data"].Cast<Sqrat::Array<Q>>().Length();
        else {
            SQBinary<Q> binary(patch["binary"].GetObject());
            size = binary.Size();
        }
        if (size < 0) {
            spdlog::critical("[Ketchup] An official RAM patch has an invalid size; the game cannot continue. Please report this with your log.");
            std::terminate();
        }
        const bool enabled = (!M2Config::bPatchesDisableRAM || address == 0x200000)
            && !M2Fix::GameInstance().SQFilterRamPatch(SQTitleProf<Q>::GetDisk(), address, static_cast<size_t>(size));
        spans.push_back({address, static_cast<size_t>(size), enabled});
        if (!enabled && M2Config::bPatchesDisableRAM)
            spdlog::info("[SQ] [Patch] filtering RAM patch offset 0x{:x} with size 0x{:x}.", address, size);
    }
    try {
        OfficialRam.Begin(std::to_string(SQGlobals<Q>::GetTitle())
            + "/" + SQSystemData<Q>::SettingETC::GetVersion(), spans);
    } catch (const std::logic_error &error) {
        spdlog::critical("[Ketchup] Could not select the official RAM patches ({}); the game cannot continue. Please report this with your log.", error.what());
        std::terminate();
    }
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQReturn_setDefaultPatch_MGS(HSQUIRRELVM<Q> v)
{
    try {
        if (KetchupNative::RecordOfficialRam(OfficialRam.Finish()))
            SQKetchup<Q>::ResetRam();
        // Changing high precision resets the game after its disc patches were
        // registered, so compose again for the boot that is now starting.
        if (KetchupNative::HighpChanged())
            RecomposeDiscPatches(v);
        SQKetchup<Q>::ApplyComposedRam();
    }
    catch (const std::logic_error &error) {
        spdlog::critical("[Ketchup] Could not apply the official RAM patches ({}); the game cannot continue. Please report this with your log.", error.what());
        std::terminate();
    }
    catch (const std::runtime_error &error) {
        spdlog::critical("[Ketchup] Could not apply the official RAM patches ({}); the game cannot continue. Please report this with your log.", error.what());
        std::terminate();
    }
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQNative_entryCdRomPatch(HSQUIRRELVM<Q> v)
{
    //&v->_stack._vals[v->_stackbase + 1];
    unsigned offset = SQHelper<Q>::GetObject(2).Cast<unsigned>();

    //&v->_stack._vals[v->_stackbase + 2];
    auto data = SQHelper<Q>::GetObject(3);
    if (data.GetType() != OT_INSTANCE) data = SQHelper<Q>::GetObject(4);

    //&v->_stack._vals[v->_stackbase - 3];
    //&v->_stack._vals[v->_stackbase - 4];
    auto patch = SQHelper<Q>::GetObject(data.GetType() != OT_INSTANCE ? -7 : -8);
    if (patch.GetType() != OT_TABLE) patch = SQHelper<Q>::GetObject(-10);

    auto file = patch["file"].Cast<std::string>();
    auto buffer = SQHelper<Q>::template MakeVector<unsigned char>(data);

    if (M2Config::bPatchesDisableCDROM && !file.empty()) {
        spdlog::info("[SQ] [Patch] filtering CD-ROM patch file {}.", file);
        return 1;
    }
    if (M2Config::bPatchesDisableCDROM && !buffer.empty()) {
        spdlog::info("[SQ] [Patch] filtering CD-ROM patch offset 0x{:x}.", offset);
        return 1;
    }

    // Watches first: a watch is a report, and must see the patch whether or
    // not a filter below then drops it. Scoped to the running release the way
    // the range blacklist below is - the offset window alone means nothing
    // until you know which image it is an offset into. Title and disk decide
    // it cheaply; the version is only asked for once a window has matched.
    for (auto &watch : PatchWatches)
    {
        if (!watch.range.matches(SQGlobals<Q>::GetTitle(), SQGlobals<Q>::GetDisk(), offset)) continue;
        if (watch.version != SQSystemData<Q>::SettingETC::GetVersion()) continue;
        std::string hex;
        for (size_t i = 0; i < buffer.size() && i < 256; i++) {
            hex += fmt::format("{:02x}", buffer[i]);
        }
        spdlog::debug("[SQ] [Patch] WATCH {}: CD-ROM patch {} at offset 0x{:x},"
            " {} bytes{}: {}", watch.label, file.empty() ? "<data>" : file, offset,
            buffer.size(), buffer.size() > 256 ? " (first 256)" : "", hex);
    }

    if (M2Fix::GameInstance().SQFilterCdRomPatch(SQTitleProf<Q>::GetDisk(), offset, buffer, file))
        return 1;

    for (auto &filter : FileBlacklist)
    {
        if (file.empty()) break;
        if (file.starts_with(filter)) {
            spdlog::info("[SQ] [Patch] filtering CD-ROM patch file {}.", file);
            return 1;
        }
    }
    for (auto &filter : DataBlacklist)
    {
        if (buffer.empty()) break;
        if (filter == buffer) {
            spdlog::info("[SQ] [Patch] filtering CD-ROM patch offset 0x{:x}.", offset);
            return 1;
        }
    }
    for (auto &range : RangeBlacklist)
    {
        if (!range.matches(SQGlobals<Q>::GetTitle(), SQGlobals<Q>::GetDisk(), offset)) continue;
        spdlog::info("[SQ] [Patch] filtering CD-ROM patch {} at offset 0x{:x},"
            " inside blacklisted range 0x{:x}..0x{:x}.",
            file.empty() ? "<data>" : file, offset, range.start, range.end);
        return 1;
    }

    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQNative_releaseCdRomPatch(HSQUIRRELVM<Q> v)
{
    spdlog::info("[SQ] [Patch] CD-ROM patch released.");
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQNative_releaseTexturePatch(HSQUIRRELVM<Q> v)
{
    spdlog::info("[SQ] [Patch] Texture patch released.");
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQNative_entryTexturePatch(HSQUIRRELVM<Q> v)
{
    unsigned id = SQHelper<Q>::GetObject(2).Cast<unsigned>();

    return M2Fix::GameInstance().SQFilterTexturePatch(id) ? 1 : 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQNative_setupCdRom(HSQUIRRELVM<Q> v)
{
    spdlog::info("[SQ] CD-ROM image is {}.", SQTitleProf<Q>::GetDisk());
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQNative_setCdRomShellOpen(HSQUIRRELVM<Q> v)
{
    CdRomShellOpen = SQHelper<Q>::GetObject(2).Cast<bool>();
    spdlog::info("[SQ] CD-ROM tray is {}.", CdRomShellOpen ? "open" : "closed");
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQNative_setLogFilename(HSQUIRRELVM<Q> v)
{
    spdlog::info("[SQ] ROM image is {}.", SQTitleProf<Q>::GetExecutable());
    // init_emulator has just emptied s_ram_patch_binary; its onInitializeFinish
    // would otherwise look like an official RAM change on the outgoing disc.
    KetchupNative::RetireForReinit();
    return 0;
}

template <Squirk Q>
bool SQHook<Q>::FixNative(HSQUIRRELVM<Q> v, SQFUNCTION<Q> func, SQNativeClosure<Q> *closure, const SQChar *name)
{
    if (!name) return true;

    for (auto &func : NativeTable) {
        if (strcmp(name, func.first) == 0) {
            if (func.second(v)) return false;
            break;
        }
    }

    return true;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQReturn_setSmoothing(HSQUIRRELVM<Q> v)
{
    Smoothing = SQSystemData<Q>::SettingScreen::GetSmoothing();
    if (M2Config::bSmoothing) Smoothing = M2Config::bSmoothing.value();
    SQEmuTask<Q>::SetSmoothing(Smoothing);

    for (auto & Machine : M2Fix::GameInstance().MachineInstances()) {
        Machine.get().UpdateGraphicsSettings(
            Smoothing
        );
    }

    if (M2Config::bScanline) SQEmuTask<Q>::SetScanline(M2Config::bScanline.value());

    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::_SQReturn_set_disk_patch(HSQUIRRELVM<Q> v)
{
    Sqrat::RootTable root = Sqrat::RootTable<Q>();
    Sqrat::Array<Q> patches = root.GetSlot("s_ram_patch_binary");
    if (patches.Length() == 0)
        KetchupNative::RecordOfficialRam({std::to_string(SQGlobals<Q>::GetTitle())
            + "/" + SQSystemData<Q>::SettingETC::GetVersion(), {}});
    SQKetchup<Q>::Process(v);
    return 0;
}

template <Squirk Q>
void SQHook<Q>::RecomposeDiscPatches(HSQUIRRELVM<Q> v)
{
    // The native reader applies high precision as it reads, so the disc patches
    // registered for this reset remain valid; only the composition is stale.
    spdlog::info("[Ketchup] Reapplying mods for the new high-precision setting.");
    _SQReturn_set_disk_patch(v);
}

template <Squirk Q>
SQInteger SQHook<Q>::SQReturn_set_current_title_dev_id(HSQUIRRELVM<Q> v)
{
    spdlog::info("[SQ] Title ID is {}.", SQGlobals<Q>::GetTitle());
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQReturn_set_game_regionTag(HSQUIRRELVM<Q> v)
{
    spdlog::info("[SQ] Title version is {}.", SQSystemData<Q>::SettingETC::GetVersion());
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::_SQReturn_get_disk_path(HSQUIRRELVM<Q> v)
{
    spdlog::info("[SQ] Disk ID is {}.", SQGlobals<Q>::GetDisk());
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQReturn_onInitializeFinish(HSQUIRRELVM<Q> v)
{
    SQReturn_init_reset_emulator_count(v);

    if (InitializeFinishCount == 0) {
        for (auto & Machine : M2Fix::GameInstance().MachineInstances()) {
            Machine.get().BindModules();
        }
    }

    InitializeFinishCount++;
    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::SQReturn_util_get_multimonitor_screen_bounds(HSQUIRRELVM<Q> v)
{
    auto bounds = SQHelper<Q>::GetObject(-10);
    if (bounds.GetType() != OT_TABLE) bounds = SQHelper<Q>::GetObject(-11);

    if (bounds["width"].Cast<unsigned>()  != ScreenWidth ||
        bounds["height"].Cast<unsigned>() != ScreenHeight) {
        ScreenWidth  = bounds["width"].Cast<unsigned>();
        ScreenHeight = bounds["height"].Cast<unsigned>();

        spdlog::info("[SQ] Screen bounds are {}x{}.", ScreenWidth, ScreenHeight);
    }

    unsigned x = 4 * ScreenHeight;
    unsigned y = 3 * ScreenWidth;
    unsigned gcd = std::gcd(x, y);
    if (!gcd) return 0;

    ScreenScaleX = y / gcd;
    ScreenScaleY = x / gcd;

    for (auto & Machine : M2Fix::GameInstance().MachineInstances()) {
        Machine.get().UpdateScreenGeometry(
            ScreenWidth,
            ScreenHeight,
            ScreenScaleX,
            ScreenScaleY,
            ScreenMode
        );
    }

    return 0;
}

template <Squirk Q>
SQInteger SQHook<Q>::_SQReturn_setting_screen_set_parameter_auto_size(HSQUIRRELVM<Q> v)
{
    auto mode = static_cast<unsigned>(SQSystemData<Q>::SettingScreen::GetSizeAuto());
    if (mode != ScreenMode) {
        ScreenMode = mode;
        spdlog::info("[SQ] Screen mode is {}.", ScreenMode);
    }

    for (auto & Machine : M2Fix::GameInstance().MachineInstances()) {
        Machine.get().UpdateScreenGeometry(
            ScreenWidth,
            ScreenHeight,
            ScreenScaleX,
            ScreenScaleY,
            ScreenMode
        );
    }

    return 0;
}

template <Squirk Q>
void SQHook<Q>::FixScript(HSQUIRRELVM<Q> v)
{
    if (!v || !DispatchGate.CanDispatch(_ss(v))) return;
    SQSharedState<Q> *sharedState = _ss(v);
    M2FixData<Q> *data = EnsureFixData(v);
    if (data->func.empty()) return;

    auto resource = Resources.find(sharedState);
    if (resource == Resources.end()) {
        resource = Resources.emplace(sharedState, std::make_unique<SQResource<Q>>()).first;
    }
    resource->second->Poll();
    if (!DispatchGate.CanDispatch(sharedState)) return;
    
    switch (data->event_type) {
        case 'c':
            for (auto &func : CallTable) {
                if (func.first != data->func) continue;
                func.second(v);
                break;
            }
            break;
        case 'r':
            for (auto &func : ReturnTable) {
                if (func.first != data->func) continue;
                func.second(v);
                break;
            }
            break;
        default: break;
    }
}

template <Squirk Q>
SQInteger SQHook<Q>::SQNative_find(HSQUIRRELVM<Q> v, SQFUNCTION<Q> original)
{
    if (sq_gettop(v) < 2) return original(v);
    auto self = SQHelper<Q>::GetObject(1, v);
    auto resource = Sqrat::RootTable<Q>(v).GetSlot("Resource");
    if (self.GetType() != OT_INSTANCE || resource.GetType() != OT_CLASS)
        return original(v);
    bool matches = false;
    for (auto *type = _instance(self.GetObject())->_class; type; type = type->_base)
        if (type == _class(resource.GetObject())) matches = true;
    if (!matches || sq_gettype(v, 2) != OT_STRING) return original(v);
    const SQChar *name = nullptr;
    if (SQ_FAILED(sq_getstring(v, 2, &name))) return original(v);
    const std::string resourceName(name, static_cast<size_t>(sq_getsize(v, 2)));
    const auto replacement = Ketchup::Assets::Find(resourceName);
    if (!replacement || replacement->raw) return original(v);
    return SQFindJson(v, original, replacement->root, resourceName,
        [](const std::string &message) { spdlog::error("[Ketchup] [Assets] {}", message); });
}

template <Squirk Q>
SQInteger SQHook<Q>::HookNative(HSQUIRRELVM<Q> v)
{
    M2FixData<Q> *data = EnsureFixData(v);
    SQFUNCTION<Q> func = data->native;

    Sqrat::DefaultVM<Q>::Set(v);
    SetHook(v);

    const SQChar *name = nullptr;
    SQNativeClosure<Q> *closure = nullptr;
    if (v && v->ci && sq_isnativeclosure(v->ci->_closure)) {
        closure = _nativeclosure(v->ci->_closure);
        if (sq_isstring(closure->_name)) {
            name = _stringval(closure->_name);
        }
        closure->_function = func;
    }

    // Ignore the calls to the debug hook
    if (func == Hook) return func(v);

    if (M2Config::iNativeLevel >= 1) {
        TraceNative(v, func, closure, name);
    }

    bool logPrint = name && strcmp(name, "print") == 0;
#ifdef _WIN64
    if (logPrint && M2Fix::Game() == M2FixGame::Gradius && sq_gettype(v, 1) == OT_INSTANCE) logPrint = false; // Gradius origin's menu strings pass through print() every frame.
#endif
    if (logPrint || (name && strcmp(name, "printf") == 0)) {
        SQChar *cstr = nullptr;
        SQInteger length = 0;
        const SQChar *format = SQHelper<Q>::GetObject(2).Cast<const SQChar *>();
        if (format && *format != 0 && SQ_SUCCEEDED(sqstd_format(v, 2, &length, &cstr))) {
            cstr[scstrcspn(cstr, "\r\n")] = 0;
        }
        std::string str;
        if (cstr) str = cstr;

		static const std::vector<std::string> mask = {
			"conv_checked_path"
        };
		static const std::vector<std::string> match = {
			"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"
		};

        bool print = true;
        if (!str.empty()) {
			for (auto &x : mask) {
				if (str.contains(x)) {
                    print = false;
				}
			}
            for (auto &x : match) {
				if (str == x) {
					print = false;
				}
            }
            if (print) {
                spdlog::info("[SQ] [printf] {}", str);
            }
        }
    }

    if (name && strcmp(name, "find") == 0 && M2Config::bKetchupAssets)
        return SQNative_find(v, func);

    if (FixNative(v, func, closure, name)) {
        return func(v);
    }

    return 0;
}

template <Squirk Q>
M2FixData<Q> *SQHook<Q>::EnsureFixData(HSQUIRRELVM<Q> v)
{
    // Use Squirrel foreignptr to attach our own data to each SQVM instance.
    return SQHelper<Q>::template AcquireForeignObject<M2FixData<Q>>(v);
}

template <Squirk Q>
bool SQHook<Q>::Main(HSQUIRRELVM<Q> v)
{
    spdlog::info("[SQ] SQVM {} hooked: debug info is {}, exceptions are {}.", fmt::ptr(v),
        (_ss(v)->_debuginfo ? "enabled" : "disabled"),
        (_ss(v)->_notifyallexceptions ? "enabled" : "disabled")
    );

    if (M2Config::bDebuggerEnabled && M2Config::bDebuggerExclusive && DBG) {
        DBG->Init(v);
        return true;
    }

    return false;
}

template <Squirk Q>
void SQHook<Q>::Command()
{
    HSQUIRRELVM<Q> _v = Sqrat::DefaultVM<Q>::Get();

    extern const SQChar *PtrToString(void *p);
    extern const SQChar *IntToString(SQInteger n);
    extern const SQChar *FloatToString(SQFloat n);

    std::string command = M2Fix::Command();
    if (command.empty()) return;
    std::string response;
    if (SQ_FAILED(sq_compilebuffer(_v, command.c_str(), scstrlen(command.c_str()), _SC("CONSOLE"), SQFalse)))
        response = "error compiling the console function";
    else
    {
        HSQOBJECT<Q> func;
        sq_getstackobj(_v, -1, &func);
        sq_addref(_v, &func);
        sq_pop(_v, 1);

        sq_pushobject(_v, func);
        sq_pushroottable(_v);

        if (SQ_FAILED(sq_call(_v, 1, SQTrue, SQFalse)))
            response = "error calling the console function";
        else
        {
            switch (sq_gettype(_v, -1)) {
                case OT_NULL:
                    response = "OT_NULL";
                    break;
                case OT_STRING:
                {
                    const SQChar *value;
                    sq_getstring(_v, -1, &value);
                    response = fmt::format("OT_STRING: {}", value);
                }
                break;
                case OT_FLOAT:
                {
                    SQFloat value;
                    sq_getfloat(_v, -1, &value);
                    response = fmt::format("OT_FLOAT: {}", FloatToString(value));
                }
                break;
                case OT_INTEGER:
                {
                    SQInteger value;
                    sq_getinteger(_v, -1, &value);
                    response = fmt::format("OT_INTEGER: {}", IntToString(value));
                }
                break;
                case OT_BOOL:
                {
                    SQBool value;
                    sq_getbool(_v, -1, &value);
                    response = fmt::format("OT_BOOL: {}", value ? "true" : "false");
                }
                break;
                case OT_CLOSURE:
                {
                    HSQOBJECT<Q> obj;
                    sq_getstackobj(_v, -1, &obj);
                    SQClosure<Q> *closure = _closure(obj);
                    if (closure) {
                        SQFunctionProto<Q> *proto = _funcproto(closure->_function);
                        if (proto && sq_isstring(proto->_name)) {
                            response = fmt::format("OT_CLOSURE: {}", _stringval(proto->_name));
                        }
                    }
                    response = "OT_CLOSURE";
                }
                break;
                case OT_NATIVECLOSURE:
                {
                    HSQOBJECT<Q> obj;
                    sq_getstackobj(_v, -1, &obj);
                    SQNativeClosure<Q> *closure = _nativeclosure(obj);
                    if (sq_isstring(closure->_name)) {
                        response = fmt::format("OT_NATIVECLOSURE: {} [{}]", _stringval(closure->_name), PtrToString(closure->_function));
                    }
                    response = fmt::format("OT_NATIVECLOSURE: {}", PtrToString(closure->_function));
                }
                break;
                default:
                {
                    std::string type;
                    switch (sq_gettype(_v, -1)) {
                    case OT_INSTANCE:
                        type = "OT_INSTANCE";
                        break;
                    case OT_CLASS:
                        type = "OT_CLASS";
                        break;
                    case OT_TABLE:
                        type = "OT_TABLE";
                        break;
                    case OT_ARRAY:
                        type = "OT_ARRAY";
                        break;
                    case OT_USERDATA:
                        type = "OT_USERDATA";
                        break;
                    case OT_USERPOINTER:
                        type = "OT_USERPOINTER";
                        break;
                    case OT_GENERATOR:
                        type = "OT_GENERATOR";
                        break;
                    case OT_THREAD:
                        type = "OT_THREAD";
                        break;
                    case OT_FUNCPROTO:
                        type = "OT_FUNCPROTO";
                        break;
                    case OT_WEAKREF:
                        type = "OT_WEAKREF";
                        break;
                    }
                    HSQOBJECT<Q> obj;
                    sq_getstackobj(_v, -1, &obj);
                    response = fmt::format("{}: {}", type, PtrToString((void*)obj._unVal.raw));
                }
                break;
            }
        }

        sq_pop(_v, 2);
        sq_release(_v, &func);
    }

    spdlog::info("[SQ] [Command] {}", response);
}

template <Squirk Q> SQInteger debug_hook(HSQUIRRELVM<Q> v, HSQUIRRELVM<Q> _v, HSQREMOTEDBG<Q> rdbg);
template <Squirk Q>
SQInteger SQHook<Q>::Hook(HSQUIRRELVM<Q> v)
{
    Sqrat::DefaultVM<Q>::Set(v);
    SQObjectPtr debughook = v->_debughook;
    v->_debughook = _null_<Q>;

    Sqrat::RootTable<Q> root = Sqrat::RootTable<Q>();

    std::string message = Sqrat::Error<Q>::Message(v);
    if (M2Config::bError) {
        if (sq_isstring(v->_lasterror) && !message.empty()) {
            spdlog::error("[SQ] [Error] [#1] {} [#2] {}", _stringval(v->_lasterror), message);
            sq_reseterror(v);
            message = {};
        }
        if (sq_isstring(v->_lasterror)) {
            spdlog::error("[SQ] [Error] [#1] {}", _stringval(v->_lasterror));
        }
        if (!message.empty()) {
            spdlog::error("[SQ] [Error] [#2] {}", message);
        }
    }
    sq_reseterror(v);

    if (M2Config::bDebuggerEnabled && !M2Config::bDebuggerExclusive && DBG) {
        debug_hook(static_cast<HSQUIRRELVM<Q>>(nullptr), v, DBG);
    }

    M2FixData<Q> *data = SQHook<Q>::EnsureFixData(v);

    if (!data->hooked) {
        data->hooked = true;
        if (Main(v)) return 0;
    }

    data->event_type = SQHelper<Q>::GetObject(2).Cast<int>();
    data->src        = SQHelper<Q>::GetObject(3).Cast<std::string>();
    data->line       = SQHelper<Q>::GetObject(4).Cast<unsigned>();
    data->func       = SQHelper<Q>::GetObject(5).Cast<std::string>();

    if (M2Config::iLevel >= 1) {
        Trace(v);
    }

    bool dispatch = true;
    if (data->event_type == 'r') {
        // Tail calls emit _ncalls returns with the same innermost closure.
        const auto frame = v->_callsstacksize - 2;
        try {
            if (frame < 0) throw std::invalid_argument("Missing Squirrel return frame");
            dispatch = data->returns.ShouldDispatch(static_cast<size_t>(frame), v->_callsstack[frame]._ncalls);
        } catch (const std::logic_error &error) {
            spdlog::critical("[SQ] Script tracking failed ({}); the game cannot continue. Please report this with your log.", error.what());
            std::terminate();
        }
    }
    if (dispatch) FixScript(v);

    v->_debughook = debughook;
    return 0;
}

void SQUtils::Print(const char *fmt, ...)
{
    static std::string str = {};

    va_list va;
    va_start(va, fmt);
    std::vector<char> buf(_vscprintf(fmt, va) + 1, 0);
    char *data = buf.data();
    vsprintf(data, fmt, va);
    va_end(va);

    size_t substr = strcspn(data, "\r\n");
    data[substr] = 0;
    while (data[0] == ' ') {
        ++data;
    }
    str += data;
    if (substr == 0) {
        return;
    }

    if (str.length() == 0) {
        return;
    }

    const std::regex sqdebug(R"(\[\d+\]:)");
    std::smatch sqmatch = {};
    if (std::regex_search(str, sqmatch, sqdebug) && sqmatch.suffix().length() <= 0) {
        str += ' ';
        return;
    }

    const std::set<char> chars{ ' ', '\t', '\r', '\n' };
    int count = std::ranges::count_if(str, [chars](char c) {
        return chars.contains(c);
    });
    if (count == str.length()) {
        return;
    }

    spdlog::info("[SQ] [scprintf] {}", str);
    str = {};
}

template <Squirk Q>
void SQHook<Q>::Load()
{
    extern void * (__fastcall * _sq_vm_realloc)(void *, SQUnsignedInteger, SQUnsignedInteger);

    switch (M2Fix::Game())
    {
#ifndef _WIN64
        case M2FixGame::MGS1:
#endif
        case M2FixGame::Contra:
        case M2FixGame::Dracula:
        case M2FixGame::DraculaAdvance:
        case M2FixGame::Darius:
        case M2FixGame::Darius101:
        case M2FixGame::NightStrikers:
        case M2FixGame::NMA1:
        case M2FixGame::NMA2:
        {
            _sq_vm_realloc = reinterpret_cast<decltype(_sq_vm_realloc)>(
                M2Hook::GetInstance().Scan(
                    "53 55 56 8B F1 8B EA 57 85 F6 75 25 8B 74 24 14",
                    0, "[SQ-32] sq_vm_realloc"
                ));

            break;
        }

#ifdef _WIN64
        case M2FixGame::MGS1:
#endif
        case M2FixGame::MGSR:
        case M2FixGame::MGSGB:
        case M2FixGame::DraculaDominus:
        case M2FixGame::Ray:
        case M2FixGame::Gradius:
        {
            _sq_vm_realloc = reinterpret_cast<decltype(_sq_vm_realloc)>(
                M2Hook::GetInstance().Scan(
                    "48 89 5C 24 18 48 89 7C 24 20 41 56 48 83 EC 20 "
                    "41 8B F8 44 8B F2 48 8B D9 48 85 C9 75 ?? 39 0D",
                    0, "[SQ-64] sq_vm_realloc"
                ));

            break;
        }

        default: break;
    }

    switch (M2Fix::Game())
    {
#ifndef _WIN64
        case M2FixGame::MGS1:
        {
            M2Hook::GetInstance().Hook(
                "C7 86 A4 00 00 00 FF FF FF FF 89 86 A0 00 00 00",
                -0x111, SQHook<Squirk::Standard>::CreateVM, "[SQ-32<Standard>] SQVM::SQVM"
            );

            M2Hook::GetInstance().Hook(
                "FF D0 8B 4D 18 83 C4 04 FF 8E 98 00 00 00 C6 01",
                -0x286, SQHook<Squirk::Standard>::CallNative, "[SQ-32<Standard>] SQVM::CallNative"
            );

            M2Hook::GetInstance().Hook(
                "0F B6 44 24 20 83 C4 04 8B 4F 04 BA FD FF FF FF",
                -0x52, SQHook<Squirk::Standard>::BindFunc, "[SQ-32<Standard>] Sqrat::BindFunc"
            );

            break;
        }
#endif

        case M2FixGame::Contra:
        case M2FixGame::Dracula:
        case M2FixGame::DraculaAdvance:
        case M2FixGame::Darius:
        case M2FixGame::Darius101:
        case M2FixGame::NMA1:
        case M2FixGame::NMA2:
        {
            bool ret = false;

            ret = M2Hook::GetInstance().Hook(
                "C7 86 D4 00 00 00 FF FF FF FF 89 86 D0 00 00 00",
                -0x185, SQHook<Squirk::AlignObject>::CreateVM, "[SQ-32<AlignObject>] SQVM::SQVM"
            );
            if (!ret) {
                M2Hook::GetInstance().Hook(
                    "C7 86 C4 00 00 00 FF FF FF FF 89 86 C0 00 00 00",
                    -0x138, SQHook<Squirk::AlignObjectShared>::CreateVM, "[SQ-32<AlignObjectShared>] SQVM::SQVM"
                );
            }

            ret = M2Hook::GetInstance().Hook(
                "FF D0 8B 4D 18 83 C4 04 FF 8E C8 00 00 00 C6 01",
                -0x2C3, SQHook<Squirk::AlignObject>::CallNative, "[SQ-32<AlignObject>] SQVM::CallNative"
            );
            if (!ret) {
                M2Hook::GetInstance().Hook(
                    "FF D0 8B 4D 18 83 C4 04 FF 8E B8 00 00 00 C6 01",
                    -0x2DB, SQHook<Squirk::AlignObjectShared>::CallNative, "[SQ-32<AlignObjectShared>] SQVM::CallNative"
                );
            }

            ret = M2Hook::GetInstance().Hook(
                "0F B6 44 24 20 83 C4 04 8B 4F 08 BA FD FF FF FF",
                -0x58, SQHook<Squirk::AlignObject>::BindFunc, "[SQ-32<AlignObject>] Sqrat::BindFunc"
            );
            if (!ret) {
                M2Hook::GetInstance().Hook(
                    "0F B6 43 18 83 C4 04 8B 4E 08 BA FD FF FF FF 50",
                    -0x17E, SQHook<Squirk::AlignObjectShared>::BindFunc, "[SQ-32<AlignObjectShared>] Sqrat::BindFunc"
                );
            }

            break;
        }

        case M2FixGame::NightStrikers:
        {
            M2Hook::GetInstance().Hook(
                "C7 86 9C 00 00 00 FF FF FF FF 89 86 98 00 00 00",
                -0xFD, SQHook<Squirk::StandardShared>::CreateVM, "[SQ-32<StandardShared>] SQVM::SQVM"
            );

            M2Hook::GetInstance().Hook(
                "FF D0 8B 4D 18 83 C4 04 FF 8B 90 00 00 00 C6 01",
                -0x2E7, SQHook<Squirk::StandardShared>::CallNative, "[SQ-32<StandardShared>] SQVM::CallNative"
            );

            M2Hook::GetInstance().Hook(
                "0F B6 45 18 83 C4 04 8B 4F 04 BA FD FF FF FF 50",
                -0x14B, SQHook<Squirk::StandardShared>::BindFunc, "[SQ-32<StandardShared>] Sqrat::BindFunc"
            );

            break;
        }

#ifdef _WIN64
        case M2FixGame::MGS1:
        {
            // At +7, RDI holds SQSharedState<Standard>, before root-VM Finalize.
            // Observed at game RVA 0x5DA431; use the surrounding instructions,
            // not an ASLR-dependent address. Cleanup must precede both the
            // virtual call through [rootVm->vtable+0x18] and shared-state teardown.
            if (!M2Hook::GetInstance().MidHook(
                "48 8B B8 F8 00 00 00 48 8B 8F 90 00 00 00 "
                "48 8B 01 FF 50 18 48 8B CF E8 ?? ?? ?? ?? "
                "8B 05 ?? ?? ?? ?? 85 C0",
                7, [](safetyhook::Context &ctx) {
                    SQHook<Squirk::Standard>::Shutdown(
                        reinterpret_cast<SQSharedState<Squirk::Standard> *>(ctx.rdi));
                }, "[SQ-64<Standard>] SQResource pre-shutdown")) {
                spdlog::warn("[SQ] Could not hook script shutdown; the game may crash on exit.");
            }

            M2Hook::GetInstance().Hook(
                "48 C7 81 0C 01 00 00 FF FF FF FF 48 89 B1 F0 00",
                -0xC4, SQHook<Squirk::Standard>::CreateVM, "[SQ-64<Standard>] SQVM::SQVM"
            );

            M2Hook::GetInstance().Hook(
                "FF 53 68 FF 8F 00 01 00 00 48 8B 8C 24 F8 00 00",
                -0x2D0, SQHook<Squirk::Standard>::CallNative, "[SQ-64<Standard>] SQVM::CallNative"
            );

            M2Hook::GetInstance().Hook(
                "44 0F B6 44 24 78 BA FD FF FF FF 49 8B 4E 08 E8",
                -0x25A, SQHook<Squirk::Standard>::BindFunc, "[SQ-64<Standard>] Sqrat::BindFunc"
            );

            break;
        }
#endif
        case M2FixGame::MGSR:
        case M2FixGame::MGSGB:
        case M2FixGame::DraculaDominus:
        case M2FixGame::Ray:
        case M2FixGame::Gradius:
        {
            bool ret = false;

            M2Hook::GetInstance().Hook(
                "48 C7 81 FC 00 00 00 FF FF FF FF 48 89 B1 E0 00",
                -0xB3, SQHook<Squirk::StandardShared>::CreateVM, "[SQ-64<StandardShared>] SQVM::SQVM"
            );

            M2Hook::GetInstance().Hook(
                "FF 53 68 FF 8F F0 00 00 00 48 8B 8C 24 F8 00 00",
                -0x2D0, SQHook<Squirk::StandardShared>::CallNative, "[SQ-64<StandardShared>] SQVM::CallNative"
            );

            ret = M2Hook::GetInstance().Hook(
                "44 0F B6 44 24 78 BA FD FF FF FF 49 8B 4E 08 E8",
                -0x25A, SQHook<Squirk::StandardShared>::BindFunc, "[SQ-64<StandardShared>] Sqrat::BindFunc"
            );
            if (!ret) {
                M2Hook::GetInstance().Hook(
                    "48 8B D8 45 33 FF 44 89 78 30 85 FF 74 7B 8B EF",
                    -0x2A, SQHook<Squirk::StandardShared>::NewClosure, "[SQ-64<StandardShared>] sq_newclosure"
                );
            }

            break;
        }

        default: break;
    }
}

template void SQHook<Squirk::Standard>::Load();

#ifndef _WIN64
static_assert(sizeof(SQVM<Squirk::Standard>) == 0xB0);                      // MGS 1
static_assert(sizeof(SQSharedState<Squirk::Standard>) == 0xB8);             // MGS 1
static_assert(sizeof(SQVM<Squirk::AlignObject>) == 0xE0);                   // CO | CA
static_assert(sizeof(SQSharedState<Squirk::AlignObject>) == 0x138);         // CO | CA
static_assert(sizeof(SQVM<Squirk::AlignObjectShared>) == 0xD0);             // CA (EPIC)
static_assert(sizeof(SQSharedState<Squirk::AlignObjectShared>) == 0x148);   // CA (EPIC)
static_assert(sizeof(M2VMExt<Squirk::Standard>) == 0x0C);                   // MGS 1
static_assert(sizeof(M2VMExt<Squirk::AlignObject>) == 0x14);                // CO | CA
static_assert(sizeof(M2SharedStateExt<Squirk::AlignObjectShared>) == 0x14); // CA (EPIC)
#else
static_assert(sizeof(SQVM<Squirk::StandardShared>) == 0x108);               // MG | SR
static_assert(sizeof(SQSharedState<Squirk::StandardShared>) == 0x178);      // MG | SR
static_assert(sizeof(M2SharedStateExt<Squirk::StandardShared>) == 0x18);    // MG | SR
#endif
