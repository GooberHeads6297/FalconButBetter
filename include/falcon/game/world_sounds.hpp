#pragma once

#include <string>
#include <string_view>

namespace falcon {

// When the player's feet make a step sound: the distance walked, times 0.6, adds up in `moveDist`; a sound is
// due once it is past `nextStep`, and after a sound the next one is due at the next whole number. (A jump that lands counts: the distance walked
// in the air was added while no sound could play, so it is due the moment the feet touch down.)
class StepClock {
public:
    // One tick's move: the blocks walked along the ground (on a ladder the whole move counts instead).
    void add(double distance) { moveDist_ += static_cast<float>(distance * 0.6000000238418579); }
    [[nodiscard]] bool due() const { return moveDist_ > nextStep_; }
    // A step sound was played: the next one is due at the next whole number of the clock.
    void played() { nextStep_ = static_cast<float>(static_cast<int>(moveDist_) + 1); }
    [[nodiscard]] float moveDist() const { return moveDist_; }
    [[nodiscard]] float nextStep() const { return nextStep_; }

private:
    float moveDist_ = 0.0f;
    float nextStep_ = 1.0f;
};

// The name of a block's sound: "block.<sound set>.<kind>" with kind break, place, step, hit or fall (sounds.json).
[[nodiscard]] inline std::string blockSoundEvent(const std::string& soundSet, const char* kind) { return "block." + soundSet + "." + kind; }

// A block's event for one kind where its SoundType names another event than "block.<set>.<kind>". Checked against the game's own block
// sounds (gameplay-facts.json, per state); an empty event is silence. Rows are added for each block the game does differently.
struct BlockKindEvent {
    std::string_view block;
    std::string_view kind;
    std::string_view event;
};
inline constexpr BlockKindEvent kBlockKindEvents[] = {
    // Crops: a crop breaks with the crop sound and is planted with the item's.
    {"wheat", "break", "block.crop.break"},
    {"wheat", "place", "item.crop.plant"},
    {"carrots", "break", "block.crop.break"},
    {"carrots", "place", "item.crop.plant"},
    {"potatoes", "break", "block.crop.break"},
    {"potatoes", "place", "item.crop.plant"},
    {"beetroots", "break", "block.crop.break"},
    {"beetroots", "place", "item.crop.plant"},
    {"torchflower_crop", "break", "block.crop.break"},
    {"torchflower_crop", "place", "item.crop.plant"},
    {"pitcher_crop", "break", "block.crop.break"},
    {"pitcher_crop", "place", "item.crop.plant"},
    {"pitcher_plant", "break", "block.crop.break"},
    {"pitcher_plant", "place", "item.crop.plant"},
    // Stems are planted with the item's sound, not the wood one.
    {"pumpkin_stem", "place", "item.crop.plant"},
    {"melon_stem", "place", "item.crop.plant"},
    // The amethyst buds: the large bud breaks and is placed with the medium one's sounds, the medium with the large one's.
    {"small_amethyst_bud", "break", "block.small_amethyst_bud.break"},
    {"small_amethyst_bud", "place", "block.small_amethyst_bud.place"},
    {"medium_amethyst_bud", "break", "block.large_amethyst_bud.break"},
    {"medium_amethyst_bud", "place", "block.large_amethyst_bud.place"},
    {"large_amethyst_bud", "break", "block.medium_amethyst_bud.break"},
    {"large_amethyst_bud", "place", "block.medium_amethyst_bud.place"},
    // A nether wart has its own break event and is planted with the nether wart item's sound.
    {"nether_wart", "break", "block.nether_wart.break"},
    {"nether_wart", "place", "item.nether_wart.plant"},
    // Sweet berry bushes, and the firefly bush that shares their sounds.
    {"sweet_berry_bush", "break", "block.sweet_berry_bush.break"},
    {"sweet_berry_bush", "place", "block.sweet_berry_bush.place"},
    {"firefly_bush", "break", "block.sweet_berry_bush.break"},
    {"firefly_bush", "place", "block.sweet_berry_bush.place"},
    // A bamboo sapling has its own sounds; a grown bamboo stalk keeps the bamboo set.
    {"bamboo_sapling", "break", "block.bamboo_sapling.break"},
    {"bamboo_sapling", "place", "block.bamboo_sapling.place"},
    {"bamboo_sapling", "hit", "block.bamboo_sapling.hit"},
    // Glow lichen has the grass set's sounds in the game, not the vine set's.
    {"glow_lichen", "break", "block.grass.break"},
    {"glow_lichen", "place", "block.grass.place"},
    {"glow_lichen", "hit", "block.grass.hit"},
    {"glow_lichen", "fall", "block.grass.fall"},
    // A lily pad is placed with its own sound (not the big dripleaf's, which its set names).
    {"lily_pad", "place", "block.lily_pad.place"},
    // Flowers with their own break and place sounds; their set is empty, so Falcon was silent.
    {"cactus_flower", "break", "block.cactus_flower.break"},
    {"cactus_flower", "place", "block.cactus_flower.place"},
    {"red_shrub", "break", "block.red_shrub.break"},
    {"red_shrub", "place", "block.red_shrub.place"},
    // A dried ghast is placed in silence in the game (an empty event); Falcon played its place sound.
    {"dried_ghast", "place", ""},
};

// The event a block's kind plays: its own row, else "block.<set>.<kind>" from its sound set. An empty result plays nothing.
[[nodiscard]] inline std::string blockKindEvent(std::string_view block, std::string_view soundSet, std::string_view kind) {
    for (const BlockKindEvent& row : kBlockKindEvents) {
        if (row.block == block && row.kind == kind) return std::string(row.event);
    }
    return "block." + std::string(soundSet) + "." + std::string(kind);
}

// The volume and pitch a sound is played with, from the block's SoundType (its own volume and pitch) and what the sound is for.
struct SoundMix {
    float volume = 1.0f;
    float pitch = 1.0f;
};
// A block broken or placed (the sound is made by the block, heard near it): half way up to full volume, and lower.
[[nodiscard]] inline SoundMix breakOrPlaceMix(float typeVolume, float typePitch) { return {(typeVolume + 1.0f) / 2.0f, typePitch * 0.8f}; }
// A footstep, and the muffled one under water.
[[nodiscard]] inline SoundMix stepMix(float typeVolume, float typePitch) { return {typeVolume * 0.15f, typePitch}; }
[[nodiscard]] inline SoundMix mutedStepMix(float typeVolume, float typePitch) { return {typeVolume * 0.05f, typePitch * 0.8f}; }
// Landing hard.
[[nodiscard]] inline SoundMix fallMix(float typeVolume, float typePitch) { return {typeVolume * 0.5f, typePitch * 0.75f}; }

// The player's cry when a fall hurts: a small one up to 4 points of damage, a big one above.
[[nodiscard]] inline const char* fallDamageEvent(int damage) { return damage > 4 ? "entity.player.big_fall" : "entity.player.small_fall"; }

// The sound of a mob going into a bucket: the bucket item's own empty event (MobBucketItem: axolotl_bucket, tadpole_bucket, and the fish).
[[nodiscard]] inline std::string mobBucketEmptyEvent(std::string_view species) {
    if (species == "axolotl") return "item.bucket.empty_axolotl";
    if (species == "tadpole") return "item.bucket.empty_tadpole";
    return "item.bucket.empty_fish";
}

// The sound of a mob going into a bucket from a water bucket: the mob's own getPickupSound (Axolotl, Tadpole, AbstractFish).
[[nodiscard]] inline std::string mobBucketFillEvent(std::string_view species) {
    if (species == "axolotl") return "item.bucket.fill_axolotl";
    if (species == "tadpole") return "item.bucket.fill_tadpole";
    return "item.bucket.fill_fish";
}

}  // namespace falcon
