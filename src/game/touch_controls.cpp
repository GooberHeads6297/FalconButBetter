#include "falcon/game/touch_controls.hpp"

#include "falcon/game/game_options.hpp"
#include "falcon/platform/window.hpp"
#include "falcon/ui/gui_graphics.hpp"

#include <algorithm>
#include <cmath>
#include <cmath>
#include <fstream>
#include <string>

namespace falcon {

namespace {

constexpr int kGlfwEscape = 256;
constexpr int kHotbarWidth = 182, kHotbarHeight = 22;

struct Look {
    const char* name;    // in falcon_touch.txt
    const char* label;   // on the button
    const char* action;  // the key binding it holds ("" for the ones handled by hand)
    TouchControls::Control place;
};

constexpr std::array<Look, TouchControls::kCount> kLooks{{
    {"move", "", "", {0.13f, 0.70f, 76}},
    {"jump", "Jump", "key.jump", {0.91f, 0.70f, 36}},
    {"sneak", "Sneak", "key.sneak", {0.91f, 0.48f, 32}},
    {"attack", "Hit", "key.attack", {0.80f, 0.82f, 36}},
    {"use", "Use", "key.use", {0.80f, 0.58f, 36}},
    {"inventory", "Inv", "key.inventory", {0.94f, 0.09f, 26}},
    {"chat", "Chat", "key.chat", {0.43f, 0.08f, 26}},
    {"pause", "Menu", "", {0.53f, 0.08f, 26}},
    {"debug", "F3", "key.debug.overlay", {0.06f, 0.08f, 26}},
    {"view", "F5", "key.togglePerspective", {0.14f, 0.08f, 26}},
    {"drop", "Drop", "key.drop", {0.86f, 0.09f, 26}},
}};

void drawButton(GuiGraphics& g, int cx, int cy, int size, const char* label, bool held) {
    const int x = cx - size / 2, y = cy - size / 2;
    g.fill(x, y, x + size, y + size, held ? 0x90FFFFFFu : 0x60000000u);
    g.fill(x, y, x + size, y + 1, 0x80FFFFFFu);
    g.fill(x, y + size - 1, x + size, y + size, 0x80FFFFFFu);
    g.fill(x, y + 1, x + 1, y + size - 1, 0x80FFFFFFu);
    g.fill(x + size - 1, y + 1, x + size, y + size - 1, 0x80FFFFFFu);
    if (*label != '\0') g.text(label, static_cast<float>(cx - g.textWidth(label) / 2), static_cast<float>(cy - 4), 0xFFFFFFFFu);
}

}  // namespace

TouchControls::TouchControls(Window& window, const GameOptions& options, std::filesystem::path file) : window_(window), options_(options), file_(std::move(file)) {
    reset();
    std::ifstream in(file_);
    std::string name;
    float x = 0.0f, y = 0.0f;
    while (in >> name >> x >> y) {
        for (std::size_t i = 0; i < kLooks.size(); ++i) {
            if (name == kLooks[i].name) place(static_cast<int>(i), x, y);
        }
    }
}

void TouchControls::reset() {
    for (std::size_t i = 0; i < kLooks.size(); ++i) controls_[i] = kLooks[i].place;
}

void TouchControls::place(int id, float x, float y) {
    Control& c = controls_[static_cast<std::size_t>(id)];
    c.x = std::clamp(x, 0.02f, 0.98f);
    c.y = std::clamp(y, 0.04f, 0.96f);
}

void TouchControls::save() const {
    std::ofstream out(file_, std::ios::trunc);
    for (std::size_t i = 0; i < kLooks.size(); ++i) out << kLooks[i].name << ' ' << controls_[i].x << ' ' << controls_[i].y << '\n';
}

int TouchControls::controlAt(double x, double y, int guiWidth, int guiHeight) const {
    for (std::size_t i = 0; i < controls_.size(); ++i) {
        const Control& c = controls_[i];
        const double half = c.size / 2.0;
        if (std::abs(x - c.x * guiWidth) <= half && std::abs(y - c.y * guiHeight) <= half) return static_cast<int>(i);
    }
    return -1;
}

// Holds or lets go whatever the action is bound to, the way the window would have reported the real key or button.
void TouchControls::hold(const char* action, bool down) {
    const std::size_t index = keyMappingIndex(action);
    if (index >= kKeyMappingCount) return;
    const KeyId key = options_.keyBindings.key(index);
    if (key.isUnbound()) return;
    if (key.type == KeyId::Type::Keyboard) {
        window_.setSimulatedKey(key.code, down);
        if (window_.onKey) window_.onKey(key.code, down ? 1 : 0, 0);
    } else {
        window_.setSimulatedButton(key.code, down);
        if (window_.onWorldButton) window_.onWorldButton(key.code, down ? 1 : 0);
    }
}

void TouchControls::tap(const char* action) {
    hold(action, true);
    hold(action, false);
}

void TouchControls::steer(Finger& finger, double x, double y) {
    const Control& c = controls_[kMove];
    const double radius = c.size / 2.0;
    const double dx = (x - c.x * guiWidth_) / radius, dy = (y - c.y * guiHeight_) / radius;
    const auto set = [&](bool& now, bool want, const char* action) {
        if (now == want) return;
        now = want;
        hold(action, want);
    };
    set(finger.forward, dy < -0.35, "key.forward");
    set(finger.back, dy > 0.35, "key.back");
    set(finger.left, dx < -0.35, "key.left");
    set(finger.right, dx > 0.35, "key.right");
    set(finger.sprint, dy < -1.35, "key.sprint");  // pushed well past the top of the stick
}

void TouchControls::down(int id, double x, double y, int guiWidth, int guiHeight) {
    guiWidth_ = guiWidth;
    guiHeight_ = guiHeight;
    up(id);
    Finger finger;
    finger.x = x;
    finger.y = y;
    finger.control = controlAt(x, y, guiWidth, guiHeight);
    const int hotbarLeft = (guiWidth - kHotbarWidth) / 2;
    if (finger.control < 0 && y >= guiHeight - kHotbarHeight && x >= hotbarLeft && x < hotbarLeft + kHotbarWidth) {
        const int slot = std::clamp(static_cast<int>((x - hotbarLeft - 1) / 20), 0, 8);
        const std::string action = "key.hotbar." + std::to_string(slot + 1);
        tap(action.c_str());
        return;
    }
    if (finger.control == kMove) {
        steer(fingers_[id] = finger, x, y);
        return;
    }
    if (finger.control == kPause) {
        if (window_.onKey) window_.onKey(kGlfwEscape, 1, 0);
        return;
    }
    if (finger.control == kSneak) {  // stays down until touched again: two thumbs are busy enough
        sneaking_ = !sneaking_;
        hold("key.sneak", sneaking_);
    } else if (finger.control == kInventory || finger.control == kChat || finger.control >= kDebug) {  // one press each
        tap(kLooks[static_cast<std::size_t>(finger.control)].action);
        return;
    } else if (finger.control >= 0) {
        hold(kLooks[static_cast<std::size_t>(finger.control)].action, true);
    }
    fingers_[id] = finger;
}

void TouchControls::move(int id, double x, double y) {
    const auto it = fingers_.find(id);
    if (it == fingers_.end()) return;
    Finger& finger = it->second;
    if (finger.control == kMove) {
        steer(finger, x, y);
    } else if (finger.control < 0 || finger.control == kAttack) {  // (the thumb that hits can aim at the same time)
        constexpr double kPixelsPerGuiUnit = 3.0;  // a turn of the same size on every screen
        window_.addCursorDelta((x - finger.x) * kPixelsPerGuiUnit, (y - finger.y) * kPixelsPerGuiUnit);
    }
    finger.x = x;
    finger.y = y;
}

void TouchControls::up(int id) {
    const auto it = fingers_.find(id);
    if (it == fingers_.end()) return;
    const Finger finger = it->second;
    fingers_.erase(it);
    if (finger.control == kMove) {
        if (finger.forward) hold("key.forward", false);
        if (finger.back) hold("key.back", false);
        if (finger.left) hold("key.left", false);
        if (finger.right) hold("key.right", false);
        if (finger.sprint) hold("key.sprint", false);
    } else if (finger.control == kJump || finger.control == kAttack || finger.control == kUse) {
        hold(kLooks[static_cast<std::size_t>(finger.control)].action, false);
    }
}

void TouchControls::releaseAll() {
    while (!fingers_.empty()) up(fingers_.begin()->first);
}

void TouchControls::render(GuiGraphics& graphics) const {
    const int width = graphics.guiWidth(), height = graphics.guiHeight();
    for (std::size_t i = 0; i < controls_.size(); ++i) {
        const Control& c = controls_[i];
        const int cx = static_cast<int>(c.x * width), cy = static_cast<int>(c.y * height);
        bool held = i == kSneak && sneaking_;
        const Finger* stick = nullptr;
        for (const auto& [id, finger] : fingers_) {
            if (finger.control != static_cast<int>(i)) continue;
            if (i == kMove) stick = &finger;
            else if (i != kSneak) held = true;
        }
        drawButton(graphics, cx, cy, c.size, kLooks[i].label, held);
        if (i == kMove) {
            int kx = cx, ky = cy;
            if (stick != nullptr) {
                const int reach = c.size / 2;
                kx = std::clamp(static_cast<int>(stick->x), cx - reach, cx + reach);
                ky = std::clamp(static_cast<int>(stick->y), cy - reach, cy + reach);
            }
            drawButton(graphics, kx, ky, c.size / 3, "", stick != nullptr);
        }
    }
}

void TouchControls::renderClose(GuiGraphics& graphics) { drawButton(graphics, graphics.guiWidth() - 14, 14, 24, "X", false); }
void TouchControls::renderKeyboardButton(GuiGraphics& graphics) { drawButton(graphics, graphics.guiWidth() - 14, 42, 24, "Aa", false); }
bool TouchControls::onKeyboardButton(double x, double y, int guiWidth) { return x >= guiWidth - 26 && y > 28 && y <= 54; }

namespace {
constexpr double kSlop = 6.0;           // GUI units a finger may wander and still be a tap
constexpr double kLongPressMillis = 450.0;
constexpr double kUnitsPerNotch = 12.0;
}  // namespace

void MenuTouch::down(double x, double y, double millis, bool dragAtOnce) {
    cancel();
    startX_ = x;
    startY_ = lastY_ = y;
    since_ = millis;
    actions_.point(x, y);
    if (dragAtOnce) {
        state_ = State::Dragging;
        actions_.button(0, true);
    } else {
        state_ = State::Undecided;
    }
}

void MenuTouch::move(double x, double y) {
    if (state_ == State::Undecided) {
        const double dx = std::abs(x - startX_), dy = std::abs(y - startY_);
        if (dx <= kSlop && dy <= kSlop) return;
        if (dx >= dy) {  // (pressed where the finger started: that is the slider it took hold of)
            state_ = State::Dragging;
            actions_.point(startX_, startY_);
            actions_.button(0, true);
        } else {
            state_ = State::Scrolling;
        }
    }
    if (state_ == State::Dragging) {
        actions_.point(x, y);
    } else if (state_ == State::Scrolling) {
        actions_.point(x, y);
        const double notches = std::trunc((y - lastY_) / kUnitsPerNotch);
        if (notches != 0.0) {  // (the list follows the finger)
            lastY_ += notches * kUnitsPerNotch;
            actions_.scroll(notches);
        }
    }
}

void MenuTouch::up(double x, double y) {
    if (state_ == State::Undecided) {
        actions_.point(startX_, startY_);
        actions_.button(0, true);
        actions_.button(0, false);
    } else if (state_ == State::Dragging) {
        actions_.point(x, y);
        actions_.button(0, false);
    }
    state_ = State::Idle;
}

void MenuTouch::tick(double millis) {
    if (state_ != State::Undecided || millis - since_ < kLongPressMillis) return;
    state_ = State::Done;
    actions_.point(startX_, startY_);
    actions_.button(1, true);
    actions_.button(1, false);
}

void MenuTouch::cancel() {
    if (state_ == State::Dragging) actions_.button(0, false);
    state_ = State::Idle;
}

bool TouchControls::onClose(double x, double y, int guiWidth) { return x >= guiWidth - 26 && y <= 26; }

TouchLayoutScreen::TouchLayoutScreen(ScreenNavigator& navigator, TouchControls& controls, const Font& font) : Screen(navigator), controls_(controls), font_(font) {}

void TouchLayoutScreen::init() {
    addButton("Reset", Rect{width_ / 2 - 104, height_ / 2, 100, 20}, [this] { controls_.reset(); });
    addButton("Done", Rect{width_ / 2 + 4, height_ / 2, 100, 20}, [this] { onClose(); });
}

void TouchLayoutScreen::render(GuiGraphics& graphics, int mouseX, int mouseY, const FrameTime& time) {
    ui().drawBackdrop(graphics, width_, height_, time.deltaTicks);
    controls_.render(graphics);
    Screen::render(graphics, mouseX, mouseY, time);
    const char* hint = "Drag the controls where you want them";
    graphics.text(hint, static_cast<float>((width_ - graphics.textWidth(hint)) / 2), static_cast<float>(height_ / 2 - 16), 0xFFFFFFFFu);
}

bool TouchLayoutScreen::mouseClicked(double x, double y, int button) {
    if (Screen::mouseClicked(x, y, button)) return true;
    dragged_ = controls_.controlAt(x, y, width_, height_);
    return dragged_ >= 0;
}

void TouchLayoutScreen::mouseReleased(double x, double y, int button) {
    dragged_ = -1;
    Screen::mouseReleased(x, y, button);
}

void TouchLayoutScreen::mouseDragged(double x, double y) {
    if (dragged_ >= 0) controls_.place(dragged_, static_cast<float>(x / width_), static_cast<float>(y / height_));
    else Screen::mouseDragged(x, y);
}

void TouchLayoutScreen::onClose() {
    controls_.save();
    Screen::onClose();
}

}  // namespace falcon
