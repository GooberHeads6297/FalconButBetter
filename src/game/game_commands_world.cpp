// The commands that change the world itself: /fillbiome.

#include "command_runner.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace falcon {

namespace {
// A biome cell of a chunk, in the order BiomeGrid keeps them.
int cellIndex(int quartX, int quartY, int quartZ) { return ((quartZ & 3) * 4 + (quartX & 3)) * BiomeGrid::kQuartsY + (quartY - BiomeGrid::kMinQuartY); }
}  // namespace

// FillBiomeCommand: both corners are rounded down to their biome cell (four blocks), and every cell between them takes the biome.
void CommandRunner::fillBiomeCommand() {
    const Pos a = position(arg("from"), true), b = position(arg("to"), true);
    if (!a.ok || !b.ok) return;
    const auto quart = [](double v) { return static_cast<int>(std::floor(v)) >> 2; };
    const int x0 = std::min(quart(a.x), quart(b.x)), x1 = std::max(quart(a.x), quart(b.x));
    const int y0 = std::min(quart(a.y), quart(b.y)), y1 = std::max(quart(a.y), quart(b.y));
    const int z0 = std::min(quart(a.z), quart(b.z)), z1 = std::max(quart(a.z), quart(b.z));
    const long long volume = static_cast<long long>((x1 - x0) * 4 + 1) * ((y1 - y0) * 4 + 1) * ((z1 - z0) * 4 + 1);
    const std::string maxText = s.gameRules_.count("max_block_modifications") != 0 ? s.gameRules_.at("max_block_modifications") : "32768";
    if (volume > std::atoll(maxText.c_str())) return fail(tr("commands.fillbiome.toobig", {maxText, std::to_string(volume)}));
    const Level& level = s.renderer_.level();
    for (int cx = x0 >> 2; cx <= x1 >> 2; ++cx) {
        for (int cz = z0 >> 2; cz <= z1 >> 2; ++cz) {
            if (level.chunk({cx, cz}) == nullptr) return fail(tr("argument.pos.unloaded"));
        }
    }
    const worldgen::OverworldGenerator* generator = s.activeGenerator();
    const worldgen::BiomeRegistry* biomes = generator != nullptr ? &generator->biomes() : nullptr;
    const std::string name = "minecraft:" + stripNamespace(arg("biome"));
    if (biomes == nullptr || biomes->find(name) == worldgen::kNoBiome) return fail(tr("argument.resource.not_found", {name, "minecraft:worldgen/biome"}));
    std::set<std::string> only;
    if (has("replace")) only = biomesNamed(arg("filter"));

    int count = 0;
    for (int qx = x0; qx <= x1; ++qx) {
        for (int qz = z0; qz <= z1; ++qz) {
            const ChunkPos pos{qx >> 2, qz >> 2};
            const Chunk* chunk = level.chunk(pos);
            for (int qy = std::max(y0, BiomeGrid::kMinQuartY); qy <= std::min(y1, BiomeGrid::kMinQuartY + BiomeGrid::kQuartsY - 1); ++qy) {
                if (!only.empty()) {
                    const int now = chunk->biomes ? chunk->biomes->ids[static_cast<std::size_t>(cellIndex(qx, qy, qz))] : biomes->find("minecraft:plains");
                    if (only.count(biomes->name(static_cast<worldgen::BiomeId>(now))) == 0) continue;
                }
                s.biomeEdits_[{s.dimension_, pos.x, pos.z}][cellIndex(qx, qy, qz)] = name;
                s.biomeApplied_.erase({pos.x, pos.z});
                ++count;
            }
        }
    }
    if (count == 0) return fail(tr("commands.fillbiome.no_changes"));
    s.applyBiomeEdits();
    result = count;
    say(tr("commands.fillbiome.success.count", {std::to_string(count), std::to_string(x0 * 4), std::to_string(y0 * 4), std::to_string(z0 * 4), std::to_string(x1 * 4),
                                                std::to_string(y1 * 4), std::to_string(z1 * 4)}));
}

// The biomes /fillbiome set, laid over each chunk they belong to whenever it is loaded (the generator makes it from the seed again).
void GameSession::applyBiomeEdits() {
    if (biomeEdits_.empty()) return;
    const worldgen::OverworldGenerator* generator = activeGenerator();
    if (generator == nullptr) return;
    Level& level = renderer_.level();
    bool changed = false;
    for (const auto& [where, cells] : biomeEdits_) {
        const auto [dimension, cx, cz] = where;
        if (dimension != dimension_) continue;
        Chunk* chunk = level.chunk({cx, cz});
        if (chunk == nullptr) continue;
        std::weak_ptr<const BiomeGrid>& applied = biomeApplied_[{cx, cz}];
        if (chunk->biomes && applied.lock() == chunk->biomes) continue;
        auto grid = std::make_shared<BiomeGrid>();
        if (chunk->biomes) *grid = *chunk->biomes;
        else grid->ids.fill(static_cast<std::uint8_t>(generator->biomes().find("minecraft:plains")));
        for (const auto& [index, name] : cells) {
            const worldgen::BiomeId id = generator->biomes().find(name);
            if (id != worldgen::kNoBiome && index >= 0 && index < static_cast<int>(grid->ids.size())) grid->ids[static_cast<std::size_t>(index)] = static_cast<std::uint8_t>(id);
        }
        chunk->biomes = grid;
        applied = chunk->biomes;
        changed = true;
    }
    if (changed) renderer_.reloadChunks();  // (grass, leaf and water colours are baked into the meshes)
}

}  // namespace falcon
