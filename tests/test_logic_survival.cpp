#include "test_logic.hpp"

#include "falcon/game/survival_rules.hpp"

// The death-screen score (game/survival_rules.hpp): the experience the bar held, from the level and the progress toward the next one.
void testSurvivalRules() {
    using namespace falcon;

    LCHECK(xpNeededForNextLevel(0) == 7);
    LCHECK(xpNeededForNextLevel(1) == 9);
    LCHECK(xpNeededForNextLevel(15) == 37);
    LCHECK(xpNeededForNextLevel(16) == 42);
    LCHECK(xpNeededForNextLevel(30) == 112);
    LCHECK(xpNeededForNextLevel(31) == 121);
    LCHECK(experienceScore(0, 0.0f) == 0);
    LCHECK(experienceScore(1, 0.0f) == 7);
    LCHECK(experienceScore(2, 0.0f) == 16);  // 7 + 9
    LCHECK(experienceScore(0, 0.5f) == 3);   // half of 7, cut toward zero
    LCHECK(experienceScore(16, 0.0f) == 352);
    LCHECK(experienceScore(-4, 0.0f) == 0);
    LCHECK(experienceScore(-4, 0.8f) == 5);  // a negative level is treated as 0, then 0.8 of 7
}
