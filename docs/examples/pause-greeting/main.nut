// Pause Greeting: an example script mod for the MGS collections.
// The first time the pause menu opens in each play session, it shows a dialog
// with text from message.json and the name of the game being played.

::PauseGreeting <- {
    shown = false,
    text = M2Fix.readJson("message.json")
};

M2Fix.on("start", function(game) {
    ::PauseGreeting.shown = false;
    M2Fix.log("Ready for " + game.title);
});

// open() takes an optional argument, so the handler forwards whatever it gets.
M2Fix.wrap("MenuPauseMain.open", function(original, ...) {
    local result = vargc > 0 ? original(vargv[0]) : original();
    if (!::PauseGreeting.shown && "MenuDialogMgsButton1" in ::getroottable()) {
        ::PauseGreeting.shown = true;
        local title = M2Fix.game().title;
        local text = ::PauseGreeting.text.greeting + "\n"
            + ::PauseGreeting.text.playing + (title != null ? title : "?");
        M2Fix.log("Showing the greeting");
        ::MenuDialogMgsButton1(text, "MenuItemText__COMMON_OK", null, this.m_layer).exec();
    }
    return result;
});
