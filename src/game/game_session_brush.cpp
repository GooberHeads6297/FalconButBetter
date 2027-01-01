#include "falcon/game/game_session.hpp"

#include "falcon/world/loot.hpp"

#include <cmath>
#include <string>

// BrushItem and BrushableBlockEntity: holding use with a brush on suspicious sand or gravel wears it away a stroke every ten ticks.
// The tenth stroke turns it into the plain block and drops what was buried there.

namespace falcon {

bool GameSession::brushable() const {
    if (!target_) return false;
    const std::string& name = registry_->type(registry_->state(renderer_.level().block(target_->x, target_->y, target_->z)).block).name;
    return name == "suspicious_sand" || name == "suspicious_gravel";
}

void GameSession::tickBrush(ItemStack& brush) {
    if (!brushable() || useTicksLeft_ <= 1) {
        stopUsingItem();
        return;
    }
    --useTicksLeft_;
    if ((useDuration_ - useTicksLeft_) % 10 != 5 || remote_) return;
    const std::array<int, 3> at = {target_->x, target_->y, target_->z};
    const Block block = renderer_.level().block(at[0], at[1], at[2]);
    const bool sand = registry_->type(registry_->state(block).block).name == "suspicious_sand";
    const std::array<double, 3> where = {at[0] + 0.5, at[1] + 0.5, at[2] + 0.5};
    if (brushAt_ != at) brushStrokes_ = 0;  // (strokes on another block start the count again)
    // BrushableBlockEntity.brush -> unpackLootTable: the first stroke rolls the block's loot once, and keeps its one item on the block (a table with more
    // than one item gives the first, as the game does).
    BlockStorage& brushed = storages_.ensure(at, StorageKind::Brushable, 1);
    if (!brushed.brushRolled) {
        brushed.brushRolled = true;
        if (loot_) {
            const std::vector<ItemStack> rolled = loot_->roll(sand ? "archaeology/ocean_ruin_warm" : "archaeology/ocean_ruin_cold", rng_);
            if (!rolled.empty()) brushed.items.item(0) = rolled.front();
        }
    }
    brushAt_ = at;
    ++brushStrokes_;
    playWorldSound(sand ? "item.brush.brushing.sand" : "item.brush.brushing.gravel", SoundSource::Blocks, 1.0f, 1.0f, &where);
    if (brushStrokes_ < 10) {
        const int dusted = brushStrokes_ < 3 ? 1 : brushStrokes_ < 6 ? 2 : 3;
        setBlock(at[0], at[1], at[2], registry_->with(block, "dusted", std::to_string(dusted)));
        return;
    }
    brushStrokes_ = 0;
    playWorldSound(sand ? "item.brush.brushing.sand.complete" : "item.brush.brushing.gravel.complete", SoundSource::Blocks, 1.0f, 1.0f, &where);
    setBlock(at[0], at[1], at[2], registry_->parse(sand ? "sand" : "gravel").value_or(Block::Air));
    // BrushableBlockEntity.brushingCompleted -> dropContent: the item the strokes turned up drops, and nothing else is rolled now.
    if (std::unique_ptr<BlockStorage> brushed = storages_.take(at); brushed && !brushed->items.item(0).isEmpty()) {
        itemEntities_.spawn(brushed->items.item(0), where[0], at[1] + 1.0, where[2], 0.0, 0.1, 0.0, 10, randomFloat() * 6.2831855f);
    }
    if (!creative() && !wearSkipped(brush) && brush.isDamageable() && ++brush.damage >= brush.maxDamage()) {
        breakItem(brush.type());
        brush = ItemStack();
        stopUsingItem();
    }
}

}  // namespace falcon
