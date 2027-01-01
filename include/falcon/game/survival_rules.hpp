#pragma once

#include <algorithm>
#include <cmath>

namespace falcon {

// Player.getXpNeededForNextLevel: 7 + 2 a level until 15, then 37 + 5 a level until 30, then 112 + 9 a level.
inline int xpNeededForNextLevel(int level) {
    if (level >= 30) return 112 + (level - 30) * 9;
    if (level >= 15) return 37 + (level - 15) * 5;
    return 7 + std::max(level, 0) * 2;
}

// The score the death screen shows (Player.getScore is the total experience). Falcon keeps the bar as a level and a progress, so the score is
// the points those two add up to. Enchanting spends levels without a separate total, so this is the experience still in the bar.
inline int experienceScore(int level, float progress) {
    level = std::max(level, 0);
    int total = 0;
    for (int i = 0; i < level; ++i) total += xpNeededForNextLevel(i);
    const float clamped = std::clamp(progress, 0.0f, 0.999f);
    total += static_cast<int>(clamped * static_cast<float>(xpNeededForNextLevel(level)));
    return total;
}

}  // namespace falcon
