#pragma once

#include "falcon/game/screen_services.hpp"
#include "falcon/ui/screen.hpp"
#include "falcon/ui/text_edit.hpp"

#include <string>

namespace falcon {

// MinecartCommandBlock's editor (the command block screen, AbstractCommandBlockEditScreen): one line of command typed over the running world for a
// command block cart. Done writes the command into the cart; Cancel, or Escape, leaves it as it was.
class CommandEditScreen : public Screen {
public:
    CommandEditScreen(ScreenNavigator& navigator, ScreenServices& services);

    void render(GuiGraphics& graphics, int mouseX, int mouseY, const FrameTime& time) override;
    bool keyPressed(int key, int mods) override;
    void charTyped(unsigned int codePoint) override;
    void onClose() override;
    [[nodiscard]] bool keepsWorldTicking() const override { return true; }
    [[nodiscard]] bool wantsAllKeys() const override { return true; }
    [[nodiscard]] bool wantsKeyboard() const override { return true; }

protected:
    void init() override;

private:
    void done();

    ScreenServices& services_;
    std::u32string command_;
    TextSelection selection_;
    bool save_ = false;
    double seconds_ = 0.0;
};

}  // namespace falcon
