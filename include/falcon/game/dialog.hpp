#pragma once

// A dialog (net.minecraft.server.dialog), read from the data files or written out in a command, its texts already in the player's
// language. game_commands_dialog.cpp reads it; DialogScreen shows it.

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace falcon {

struct DialogAction {
    enum class Kind { None, RunCommand, SuggestCommand, Copy, OpenUrl, ShowDialog };
    Kind kind = Kind::None;
    std::string value;  // the command, the text, the address, or the dialog (an id, or its JSON)
    bool isTemplate = false;  // "dynamic/run_command": $(key) takes the input's value
};

struct DialogButton {
    std::string label, tooltip;
    int width = 150;
    DialogAction action;
};

struct DialogBodyElement {
    std::string text;  // plain_message, or an item's description
    std::string item;  // an item body: its id
    int count = 1;
    int width = 200;
};

struct DialogInput {
    enum class Kind { Text, Boolean, Option, Number };
    Kind kind = Kind::Text;
    std::string key, label;
    bool labelVisible = true;
    int width = 200;
    // Text
    std::string initial;
    int maxLength = 32;
    // Boolean
    bool on = false;
    std::string onTrue = "true", onFalse = "false";
    // Option: (id, shown)
    std::vector<std::pair<std::string, std::string>> options;
    int chosen = 0;
    // Number
    float start = 0, end = 1, step = 0, value = 0;
    std::string format = "%s: %s";
};

struct Dialog {
    enum class After { Close, None, WaitForResponse };
    std::string title;
    std::vector<DialogBodyElement> body;
    std::vector<DialogInput> inputs;
    std::vector<DialogButton> buttons;  // in the scrolling part, `columns` to a row
    std::vector<DialogButton> footer;   // under it
    DialogButton escape;                // what Escape does (the game's onCancel)
    int columns = 2;
    bool canCloseWithEscape = true;
    bool pause = true;
    After after = After::Close;
};

}  // namespace falcon
