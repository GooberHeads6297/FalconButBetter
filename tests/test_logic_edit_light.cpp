#include "test_logic.hpp"

#include "falcon/world/edit_light.hpp"

#include <map>
#include <tuple>

// The stand-in light of edited cells (world/edit_light.hpp): what a just-opened cell shows before the workers' relight arrives.
void testEditLight() {
    using namespace falcon;

    // Solid everywhere below y = 10 (stored light 0), open sky from there up.
    std::map<std::tuple<int, int, int, bool>, int> light;
    const auto get = [&light](int x, int y, int z, bool sky) {
        if (const auto it = light.find({x, y, z, sky}); it != light.end()) return it->second;
        return sky && y >= 10 ? 15 : 0;
    };
    const auto set = [&light](int x, int y, int z, bool sky, int level) { light[{x, y, z, sky}] = level; };
    const auto air = [](int, int, int) { return std::array<int, 2>{0, 0}; };

    // A shaft of three dug at once, given bottom first: full sky light all the way down, and a side pocket one less.
    estimateEditedLight({{0, 7, 0}, {0, 8, 0}, {0, 9, 0}, {1, 7, 0}}, air, get, set);
    LCHECK(get(0, 9, 0, true) == 15);
    LCHECK(get(0, 7, 0, true) == 15);
    LCHECK(get(1, 7, 0, true) == 14);
    LCHECK(get(0, 7, 0, false) == 0);

    // A torch shows at once; a solid block put back takes no light.
    estimateEditedLight({{0, 7, 0}}, [](int, int, int) { return std::array<int, 2>{0, 14}; }, get, set);
    LCHECK(get(0, 7, 0, false) == 14);
    estimateEditedLight({{0, 7, 0}}, [](int, int, int) { return std::array<int, 2>{15, 0}; }, get, set);
    LCHECK(get(0, 7, 0, true) == 0);
    LCHECK(get(0, 7, 0, false) == 0);

    // A sealed pocket stays dark: its cells cannot hold one another up.
    light[{5, 2, 5, true}] = 9;
    estimateEditedLight({{5, 2, 5}, {6, 2, 5}}, air, get, set);
    LCHECK(get(5, 2, 5, true) == 0);
    LCHECK(get(6, 2, 5, true) == 0);
}
