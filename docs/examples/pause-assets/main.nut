// Pause Assets: an example game mod with its own assets, for MGS 1.
// assets\json replaces the game's pause menu config, changing the label text of its first item.
// The MGS pause menu draws its items as images, so the change only shows in this script's dialog.
// assets\raw adds a new file, pause-assets/message.psb, that only this script uses.
// The first time the pause menu opens in each play session, a dialog shows both.

::PauseAssets <- {
    shown = false
};

M2Fix.on("start", function(game) {
    ::PauseAssets.shown = false;
});

// open() takes an optional argument, so the handler forwards whatever it gets.
M2Fix.wrap("MenuPauseMain.open", function(original, ...) {
    local result = vargc > 0 ? original(vargv[0]) : original();
    if (!::PauseAssets.shown && "MenuDialogMgsButton1" in ::getroottable()) {
        ::PauseAssets.shown = true;
        // The same file the pause menu loads, so this is the replaced copy while the mod is active.
        local pause = ::util_load_config(::conv_path("config/pause_main_mgs.psb"));
        local label = pause.param.Resume.text;
        local text;
        if (label == "MenuItemText__PAUSE_MENU_RETURN_TO_GAME") {
            // Without the assets, the added file doesn't exist either, so don't load it.
            text = "Pause Assets: the game's own pause menu is in use.\nSet AssetOverlays = true in MGSM2Fix.ini.";
            M2Fix.warn("Assets are not active");
        } else {
            local message = ::util_load_config("pause-assets/message.psb").param.motion_mode;
            text = "From a JSON asset: " + label + "\nFrom a raw asset: " + message;
            M2Fix.log("Showing the asset dialog");
        }
        ::MenuDialogMgsButton1(text, "MenuItemText__COMMON_OK", null, this.m_layer).exec();
    }
    return result;
});