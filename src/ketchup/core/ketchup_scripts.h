#pragma once

#include <filesystem>
#include <string>
#include <vector>

// Runs the Squirrel scripts of Ketchup mods inside the game's own VM, and gives them the M2Fix
// table: logging, events, function wrapping/replacement, emulated RAM and their own data files.
// Collection-wide mods live in mods\SCRIPTS and load at boot; a game's mods load each time it
// starts and unload when it returns to the menu. See docs\Ketchup-packages.md.
template <Squirk Q>
class KetchupScripts
{
public:
    // Names M2Fix hooks by function name; replacing one of these bypasses that fix.
    static void SetReservedNames(std::vector<std::string> names);

    static void Boot(HSQUIRRELVM<Q> v);
    // The current game's mod folders (title, version and disc), most general first; empty in the menus.
    static std::vector<std::filesystem::path> GameFolders(HSQUIRRELVM<Q> v);
    static void BeginGameplay(HSQUIRRELVM<Q> v, bool rankingAttack);
    static void EndGameplay(HSQUIRRELVM<Q> v);
    static void Update(HSQUIRRELVM<Q> v);
    static void ScriptsLoaded(HSQUIRRELVM<Q> v, const std::vector<std::string> & names);
    static void Shutdown(SQSharedState<Q> * sharedState);
};
