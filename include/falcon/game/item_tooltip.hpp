#pragma once

#include "falcon/text/language.hpp"
#include "falcon/ui/gui_graphics.hpp"
#include "falcon/world/item_stack.hpp"

#include <string>
#include <vector>

namespace falcon {

// The tooltip lines an item's components add (ItemStack.addDetailsToTooltip), between its name and its enchantments: what a potion does,
// what a music disc plays, and the rest of the components Falcon knows.
void appendComponentTooltip(std::vector<TooltipLine>& lines, const ItemStack& stack, const Language& language, bool advanced);

// StringUtil.formatTickDuration at twenty ticks a second: "03:00", or "1:00:00" from an hour on.
[[nodiscard]] std::string formatTickDuration(int ticks);

}  // namespace falcon
