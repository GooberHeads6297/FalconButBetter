#include "falcon/game/game_session.hpp"

#include "falcon/world/loot.hpp"
#include "falcon/render/hand_renderer.hpp"
#include "falcon/render/sprite_renderer.hpp"

#include <cmath>
#include <memory>
#include <string>
#include <string_view>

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
        brushed.brushFace = target_->face;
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

// BrushableBlockRenderer: the item a brushed block holds comes out of the face the first stroke hit, moved along that face as the block is dusted and turned a
// little, at half size. It is a flat picture here (the game's item model in 3D); the light is that of the cell it comes out into.
void GameSession::renderBrushedItems(const std::array<double, 3>& camPos) {
    if (remote_ || storages_.size() == 0) return;
    const Matrix4f viewProj = renderer_.viewProjection();
    const std::array<float, 3> fogColor = renderer_.fogColor();
    const std::array<float, 2> fogRange = renderer_.fogRange(static_cast<float>(renderDistance()) * 16.0f);
    SpriteRenderer& sprites = renderer_.sprites();
    // BlockHit::face: +X, -X, +Y, -Y, +Z, -Z (the game's EAST, WEST, UP, DOWN, SOUTH, NORTH).
    constexpr int kNormals[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    constexpr double kPiD = 3.14159265358979323846;
    for (const auto& [pos, storage] : storages_.all()) {
        if (storage->kind != StorageKind::Brushable || storage->brushFace < 0 || storage->items.item(0).isEmpty()) continue;
        if (!renderer_.isChunkVisible(chunkOf(pos[0]), chunkOf(pos[2]))) continue;
        const Block block = renderer_.level().block(pos[0], pos[1], pos[2]);
        const std::string_view dustedText = registry_->get(block, "dusted");
        const int dusted = dustedText.empty() ? 0 : dustedText[0] - '0';
        if (dusted <= 0) continue;  // (BrushableBlockRenderer.submit: nothing until the block has been brushed)
        const int face = storage->brushFace;
        // BrushableBlockRenderer.translations: base (0.5, 0, 0.5), moved along the hit face by the dusting, 0.75 of a block over ten dustings.
        const double t = static_cast<double>(dusted) / 10.0 * 0.75;
        double offset[3] = {0.5, 0.0, 0.5};
        switch (face) {
            case 0: offset[0] = 0.73 + t; break;   // EAST
            case 1: offset[0] = 0.25 - t; break;   // WEST
            case 2: offset[1] = 0.25 + t; break;   // UP
            case 3: offset[1] = -0.23 - t; break;  // DOWN
            case 4: offset[2] = 0.73 + t; break;   // SOUTH
            case 5: offset[2] = 0.25 - t; break;   // NORTH
            default: break;
        }
        // The pose: translate (0, 0.5, 0), then the offset, rotate 75 degrees about Y, then 11 degrees (90 more on an east or west face), then half size.
        const double turnInner = (face == 0 || face == 1 ? 90.0 : 0.0) + 11.0;
        const double a1 = turnInner * kPiD / 180.0, a2 = 75.0 * kPiD / 180.0;
        const auto place = [&](double px, double py) {
            double x = px * 0.5, z = 0.0, y = py * 0.5;
            double nx = x * std::cos(a1) + z * std::sin(a1), nz = -x * std::sin(a1) + z * std::cos(a1);
            x = nx;
            z = nz;
            nx = x * std::cos(a2) + z * std::sin(a2);
            nz = -x * std::sin(a2) + z * std::cos(a2);
            return std::array<float, 3>{static_cast<float>(pos[0] + nx + offset[0] - camPos[0]), static_cast<float>(pos[1] + y + 0.5 + offset[1] - camPos[1]),
                                        static_cast<float>(pos[2] + nz + offset[2] - camPos[2])};
        };
        const std::array<float, 3> p0 = place(-0.5, 0.5), p1 = place(0.5, 0.5), p2 = place(0.5, -0.5), p3 = place(-0.5, -0.5);
        // The light of the cell the item comes out into.
        int skyLight = 15, blockLight = 0;
        renderer_.lightAtWithCarried(pos[0] + kNormals[face][0], pos[1] + kNormals[face][1], pos[2] + kNormals[face][2], skyLight, blockLight);
        const std::array<float, 3> tint = entityLightColor(skyLight, blockLight, static_cast<float>(services_.options.gamma));
        const ItemStack& item = storage->items.item(0);
        const int key = static_cast<int>(item.item);
        auto found = frameIcons_.find(key);
        if (found == frameIcons_.end()) {
            const Image picture = itemIcons_.renderInWorld(item, 32);
            found = frameIcons_.emplace(key, picture.empty() ? nullptr : std::make_unique<Texture2D>(picture, FilterMode::Nearest)).first;
        }
        if (found->second == nullptr) continue;
        sprites.begin(viewProj, fogColor, fogRange, *found->second, nullptr, renderer_.lightmapTexture(), /*fullbright=*/true);
        sprites.quad(p0, p1, p2, p3, 0.0f, 0.0f, 1.0f, 1.0f, tint, 1.0f);
        sprites.end(false, SpriteBlend::Alpha);
    }
}

}  // namespace falcon
