#pragma once

#include "falcon/game/dialog.hpp"
#include "falcon/game/screen_services.hpp"
#include "falcon/ui/screen.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace falcon {

// DialogScreen: the title, then the body, the inputs and the buttons in one scrolling column, and the exit buttons below it.
class DialogScreen : public Screen {
public:
    DialogScreen(ScreenNavigator& navigator, ScreenServices& services, std::shared_ptr<const Dialog> dialog, std::uint32_t generation);

    void render(GuiGraphics& graphics, int mouseX, int mouseY, const FrameTime& time) override;
    bool mouseScrolled(double x, double y, double dy) override;
    bool mouseClicked(double x, double y, int button) override;
    [[nodiscard]] bool shouldCloseOnEsc() const override { return dialog_->canCloseWithEscape; }
    [[nodiscard]] bool keepsWorldTicking() const override { return !dialog_->pause; }
    void onClose() override;

protected:
    void init() override;

private:
    void press(const DialogButton& button);
    void readInputs();
    void place();  // moves everything in the column to where the scroll has it
    [[nodiscard]] std::string filled(const std::string& command) const;

    ScreenServices& services_;
    std::shared_ptr<const Dialog> dialog_;
    std::vector<DialogInput> inputs_;  // as the player has them now
    std::uint32_t generation_;

    struct Line {
        std::string text;
        int x = 0, y = 0;  // y from the top of the column
    };
    struct Icon {
        std::string item;
        int count = 1, x = 0, y = 0;
    };
    std::vector<Line> lines_;
    std::vector<Icon> icons_;
    std::vector<std::pair<Widget*, int>> column_;  // a widget and its y from the top of the column
    int top_ = 33, bottom_ = 0, contentHeight_ = 0;
    double scroll_ = 0;
};

}  // namespace falcon
