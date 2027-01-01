#include "falcon/game/game_session.hpp"
#include "game_session_internal.hpp"

#include "falcon/util/log.hpp"

#include <algorithm>
#include <cmath>

// GameSession: the armor stands put down in a world of this computer (ArmorStandItem.useOn). A stand goes on the block face the player
// aims at, except the bottom one, and turns to the player in steps of 45 degrees. It is drawn with the mob renderer's stand model
// (ArmorStandModel) in the pose it was given, and what it wears and holds is drawn on it.

namespace falcon {

using namespace session;

namespace {

// Mth.wrapDegrees: an angle in [-180, 180).
float wrapDegrees(float degrees) {
    float wrapped = std::fmod(degrees, 360.0f);
    if (wrapped >= 180.0f) wrapped -= 360.0f;
    if (wrapped < -180.0f) wrapped += 360.0f;
    return wrapped;
}

}  // namespace

// ArmorStandItem.useOn: a stand on the face the player looks at, at the cell it would go in. It needs room for its box (0.5 wide and 1.975
// tall: the cell it stands in and the one above it must be air, or what a block put down would replace). Another mob or entity in the
// way is not looked at yet. One stand is used up. Its yaw is the player's, turned about and rounded to 45 degrees, as the game does it.
bool GameSession::placeArmorStand(ItemStack& stack) {
    if (remote_ || stack.isEmpty() || !target_ || stack.type().name != "armor_stand") return false;
    if (target_->face == kDown) return false;
    const std::array<int, 3> at = target_->placePosition();
    if (at[1] < kMinY || at[1] + 1 >= kMaxY) return false;
    for (int dy = 0; dy < 2; ++dy) {
        const Block cell = renderer_.level().block(at[0], at[1] + dy, at[2]);
        if (!registry_->isAir(cell) && !registry_->state(cell).has(kStateReplaceable)) return false;
    }
    LocalStand stand;
    stand.id = nextStandId_++;
    stand.x = at[0] + 0.5;
    stand.y = at[1];
    stand.z = at[2] + 0.5;
    stand.yaw = std::floor((wrapDegrees(static_cast<float>(player_.yaw) - 180.0f) + 22.5f) / 45.0f) * 45.0f;
    localStands_.push_back(stand);
    stack.shrink(1);
    falcon::log::line("put an armor stand at %d %d %d\n", at[0], at[1], at[2]);
    const std::array<double, 3> soundAt = {at[0] + 0.5, at[1] + 0.5, at[2] + 0.5};
    playWorldSound("entity.armor_stand.place", SoundSource::Neutral, 1.0f, 1.0f, &soundAt);
    return true;
}

// ArmorStandRenderer: the stand is lit where its feet are, and drawn with its pose, flags, worn armour and held item.
void GameSession::renderLocalStands(const std::array<double, 3>& camPos) {
    if (remote_ || !mobs_ || localStands_.empty()) return;
    const Matrix4f viewProj = renderer_.viewProjection();
    const double maxDist = static_cast<double>(renderDistance()) * 16.0;
    const double maxDistSq = maxDist * maxDist;
    const float fogEnd = static_cast<float>(renderDistance()) * 16.0f;
    const std::array<float, 3> fogColor = renderer_.fogColor();
    const std::array<float, 2> fogRange = renderer_.fogRange(fogEnd);
    const auto envFog = renderer_.envFog();
    for (const LocalStand& stand : localStands_) {
        const double dx = stand.x - camPos[0], dz = stand.z - camPos[2];
        if (dx * dx + dz * dz > maxDistSq) continue;
        if (!renderer_.isChunkVisible(chunkOf(static_cast<int>(std::floor(stand.x))), chunkOf(static_cast<int>(std::floor(stand.z))))) continue;
        int sky = 15, block = 0;
        renderer_.lightAtWithCarried(static_cast<int>(std::floor(stand.x)), static_cast<int>(std::floor(stand.y)), static_cast<int>(std::floor(stand.z)), sky, block);
        MobPose pose;
        pose.position = {stand.x, stand.y, stand.z};
        pose.bodyYaw = stand.yaw;
        pose.standFlags = stand.flags;
        pose.standPose = stand.pose;
        pose.light = entityLightColor(sky, block, static_cast<float>(services_.options.gamma));
        pose.skyLight = sky;
        pose.blockLight = block;
        for (int slot = 0; slot < 4; ++slot) {  // head, chest, legs, feet
            if (!stand.slots[static_cast<std::size_t>(slot)].isEmpty()) pose.armor[static_cast<std::size_t>(slot)] = stand.slots[static_cast<std::size_t>(slot)].type().name;
        }
        if (!stand.slots[4].isEmpty()) pose.mainHand = stand.slots[4].type().name;
        mobs_->render(viewProj, camPos, "armor_stand", pose, fogColor, fogRange, envFog);
    }
}

}  // namespace falcon
