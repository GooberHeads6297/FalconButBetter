#pragma once

#include <algorithm>
#include <array>
#include <vector>

namespace falcon {

// A stand-in for the light of cells that were just edited, so that the mesh made in the same frame does not show an opened cell with
// the 0 of the block that stood there. Only the edited cells are written, from what is around them; the workers' full relight, which
// also spreads the change further, replaces it when it arrives.
//
// `cell(x, y, z)` gives {dampening, emission}, `get(x, y, z, sky)` a stored level and `set(x, y, z, sky, level)` writes one.
template <class Cell, class Get, class Set>
void estimateEditedLight(std::vector<std::array<int, 3>> cells, Cell&& cell, Get&& get, Set&& set) {
    static constexpr int kDir[6][3] = {{0, 1, 0}, {0, -1, 0}, {-1, 0, 0}, {1, 0, 0}, {0, 0, -1}, {0, 0, 1}};
    // From the top down: a shaft open to the sky fills in one pass.
    std::sort(cells.begin(), cells.end(), [](const std::array<int, 3>& a, const std::array<int, 3>& b) { return a[1] > b[1]; });
    // (they start from nothing, so that a crater's cells cannot hold one another up with stale values)
    for (const auto& [x, y, z] : cells) {
        set(x, y, z, true, 0);
        set(x, y, z, false, 0);
    }
    bool changed = true;
    for (int pass = 0; changed && pass < 16; ++pass) {  // (light reaches 15 cells, so a crater settles within this)
        changed = false;
        for (const auto& [x, y, z] : cells) {
            const std::array<int, 2> of = cell(x, y, z);
            const int dampening = of[0], emission = of[1];
            for (const bool sky : {true, false}) {
                int level = sky ? 0 : emission;
                if (dampening < 15) {
                    for (const auto& d : kDir) level = std::max(level, get(x + d[0], y + d[1], z + d[2], sky) - std::max(1, dampening));
                    // Full sky light falls straight through clear blocks without losing any.
                    if (sky && dampening == 0 && get(x, y + 1, z, true) == 15) level = 15;
                }
                if (level != get(x, y, z, sky)) {
                    set(x, y, z, sky, level);
                    changed = true;
                }
            }
        }
    }
}

}  // namespace falcon
