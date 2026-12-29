#pragma once

#include "falcon/game/key_mappings.hpp"
#include "falcon/ui/screen.hpp"

#include <array>
#include <filesystem>
#include <map>

namespace falcon {

class GameOptions;
class Window;

// The controls drawn on the screen of a phone (Android, and FALCON_TOUCH on a desktop to try them with the mouse). A finger on a control holds the key or
// mouse button that control is bound to, so the game hears the same input as from a keyboard; a finger anywhere else turns the view. Positions are fractions
// of the screen, so one layout fits every size, and HUD Settings (TouchLayoutScreen) moves them.
class TouchControls {
public:
    enum Id { kMove, kJump, kSneak, kAttack, kUse, kInventory, kChat, kPause, kCount };
    struct Control {
        float x = 0.0f, y = 0.0f;  // the centre, as fractions of the GUI's width and height
        int size = 32;             // GUI units across
    };

    TouchControls(Window& window, const GameOptions& options, std::filesystem::path file);

    // A finger, in GUI units. `id` tells the fingers apart.
    void down(int id, double x, double y, int guiWidth, int guiHeight);
    void move(int id, double x, double y);
    void up(int id);
    // Lets everything go: a menu opened over the world, or the app lost the screen.
    void releaseAll();

    void render(GuiGraphics& graphics) const;
    // The button that leaves a menu opened over the world (a phone has no Escape key). True when the finger was on it.
    void renderClose(GuiGraphics& graphics) const;
    [[nodiscard]] static bool onClose(double x, double y, int guiWidth);

    [[nodiscard]] const Control& control(int id) const { return controls_[static_cast<std::size_t>(id)]; }
    [[nodiscard]] int controlAt(double x, double y, int guiWidth, int guiHeight) const;  // -1: none
    void place(int id, float x, float y);
    void reset();
    void save() const;

private:
    struct Finger {
        int control = -1;  // -1: turning the view
        double x = 0.0, y = 0.0;
        bool forward = false, back = false, left = false, right = false, sprint = false;
    };

    void hold(const char* action, bool down);
    void tap(const char* action);
    void steer(Finger& finger, double x, double y);

    Window& window_;
    const GameOptions& options_;
    std::filesystem::path file_;
    std::array<Control, kCount> controls_{};
    std::map<int, Finger> fingers_;
    int guiWidth_ = 0;
    int guiHeight_ = 0;
    bool sneaking_ = false;
};

// Options > HUD Settings: drag each control to where the thumb wants it.
class TouchLayoutScreen final : public Screen {
public:
    TouchLayoutScreen(ScreenNavigator& navigator, TouchControls& controls, const Font& font);
    void render(GuiGraphics& graphics, int mouseX, int mouseY, const FrameTime& time) override;
    bool mouseClicked(double x, double y, int button) override;
    void mouseReleased(double x, double y, int button) override;
    void mouseDragged(double x, double y) override;
    void onClose() override;

protected:
    void init() override;

private:
    TouchControls& controls_;
    const Font& font_;
    int dragged_ = -1;
};

}  // namespace falcon
