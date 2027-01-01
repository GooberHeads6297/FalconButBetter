// Bone meal on what is not a crop or a sapling: the grass it spreads over a lawn, the moss it spreads over stone, and the plants that answer it in
// their own way. Each is the game's own performBonemeal (26.3), named where it stands.
#include "falcon/world/block_physics.hpp"

#include <algorithm>
#include <cstdlib>
#include <string>

namespace falcon {
namespace {

// #moss_replaceable: the stones and soils of the overworld, and the cave vines.
bool mossReplaces(const std::string& name) {
    static constexpr const char* kNames[] = {"stone", "granite", "diorite", "andesite", "tuff", "deepslate", "dirt", "grass_block", "podzol", "coarse_dirt", "mycelium",
                                             "rooted_dirt", "moss_block", "pale_moss_block", "mud", "muddy_mangrove_roots", "cave_vines", "cave_vines_plant"};
    return std::any_of(std::begin(kNames), std::end(kNames), [&](const char* n) { return name == n; });
}

}  // namespace

// A plant of two halves where there is room for it (DoublePlantBlock.placeAt).
bool BlockPhysics::placeDouble(int x, int y, int z, const char* name) {
    const auto plant = registry_.find(name);
    if (!plant || !host_.setBlock || !registry_.isAir(block(x, y + 1, z))) return false;
    // The upper half goes first, so that the neighbour update of the lower one finds its partner.
    host_.setBlock(x, y + 1, z, registry_.with(*plant, "half", "upper"));
    host_.setBlock(x, y, z, registry_.with(*plant, "half", "lower"));
    return true;
}

// GrassBlock.performBonemeal: 128 short walks from the grass, each planting a tuft or a flower on the grass it ends on.
void BlockPhysics::boneMealGrass(int x, int y, int z) {
    const auto grass = registry_.find("short_grass"), dandelion = registry_.find("dandelion"), poppy = registry_.find("poppy");
    if (!host_.setBlock || !grass || !dandelion || !poppy) return;
    const int self = registry_.state(block(x, y, z)).block;
    for (int i = 0; i < 128; ++i) {
        int px = x, py = y + 1, pz = z;
        bool on = true;
        for (int j = 0; on && j < i / 16; ++j) {
            px += nextInt(3) - 1;
            py += (nextInt(3) - 1) * nextInt(3) / 2;
            pz += nextInt(3) - 1;
            on = registry_.state(block(px, py - 1, pz)).block == self && !registry_.state(block(px, py, pz)).has(kStateFullCollision);
        }
        if (!on) continue;
        const Block there = block(px, py, pz);
        if (registry_.type(there).name == "short_grass") {
            if (nextInt(10) == 0) placeDouble(px, py, pz, "tall_grass");
        } else if (registry_.isAir(there) && registry_.state(block(px, py - 1, pz)).block == self) {
            host_.setBlock(px, py, pz, nextInt(8) == 0 ? (nextInt(3) == 0 ? *poppy : *dandelion) : *grass);
        }
    }
}

// MossBlock.performBonemeal (the moss_patch_bonemeal feature, a VegetationPatchFeature): a patch of moss two or three blocks out over the stone and
// soil round it, with carpet, grass and azaleas on top.
void BlockPhysics::boneMealMoss(int x, int y, int z) {
    if (!host_.setBlock) return;
    const int self = registry_.state(block(x, y, z)).block;
    const bool pale = registry_.type(self).name == "pale_moss_block";
    const int rx = 2 + nextInt(2), rz = 2 + nextInt(2);
    for (int dx = -rx; dx <= rx; ++dx) {
        for (int dz = -rz; dz <= rz; ++dz) {
            const bool edgeX = std::abs(dx) == rx, edgeZ = std::abs(dz) == rz;
            if (edgeX && edgeZ) continue;
            if ((edgeX || edgeZ) && nextFloat() > 0.75f) continue;
            int py = y + 1;
            for (int k = 0; k < 5 && registry_.isAir(block(x + dx, py, z + dz)); ++k) --py;
            for (int k = 0; k < 5 && !registry_.isAir(block(x + dx, py, z + dz)); ++k) ++py;
            const Block ground = block(x + dx, py - 1, z + dz);
            if (!registry_.isAir(block(x + dx, py, z + dz)) || !mossReplaces(registry_.type(ground).name)) continue;
            host_.setBlock(x + dx, py - 1, z + dz, registry_.defaultState(self));
            if (nextFloat() >= 0.6f) continue;
            const char* plant = nullptr;
            if (pale) {
                plant = nextInt(3) == 0 ? "short_grass" : "pale_moss_carpet";
            } else {
                const int roll = nextInt(96);  // moss_vegetation: azaleas 4 and 7, carpet 25, grass 50, tall grass 10
                plant = roll < 4 ? "flowering_azalea" : roll < 11 ? "azalea" : roll < 36 ? "moss_carpet" : roll < 86 ? "short_grass" : "tall_grass";
            }
            if (std::string_view(plant) == "tall_grass") placeDouble(x + dx, py, z + dz, plant);
            else if (const auto put = registry_.find(plant)) host_.setBlock(x + dx, py, z + dz, *put);
        }
    }
}

// MushroomBlock.growMushroom (AbstractHugeMushroomFeature): a stem four to six high, twice that one time in twelve, under a red dome or a flat brown cap.
void BlockPhysics::growHugeMushroom(int x, int y, int z) {
    const Block small = block(x, y, z);
    const bool red = registry_.type(small).name == "red_mushroom";
    const auto cap = registry_.find(red ? "red_mushroom_block" : "brown_mushroom_block"), stem = registry_.find("mushroom_stem");
    if (!cap || !stem || !host_.setBlock) return;
    static constexpr const char* kSoil[] = {"dirt", "grass_block", "coarse_dirt", "podzol", "mycelium", "rooted_dirt", "moss_block", "mud", "crimson_nylium", "warped_nylium"};
    const std::string& floor = registry_.type(block(x, y - 1, z)).name;
    if (std::none_of(std::begin(kSoil), std::end(kSoil), [&](const char* n) { return floor == n; })) return;
    int height = 4 + nextInt(3);
    if (nextInt(12) == 0) height *= 2;
    const auto room = [&](Block at) { return registry_.isAir(at) || registry_.type(at).name.find("_leaves") != std::string::npos; };
    for (int dy = 1; dy <= height; ++dy) {
        const int r = dy < height - 3 ? 0 : red ? 2 : 3;
        for (int dx = -r; dx <= r; ++dx) {
            for (int dz = -r; dz <= r; ++dz) {
                if (!room(block(x + dx, y + dy, z + dz))) return;
            }
        }
    }
    const auto faces = [this](Block at, bool up, bool north, bool south, bool west, bool east) {
        at = registry_.with(at, "up", up ? "true" : "false");
        at = registry_.with(at, "down", "false");
        at = registry_.with(at, "north", north ? "true" : "false");
        at = registry_.with(at, "south", south ? "true" : "false");
        at = registry_.with(at, "west", west ? "true" : "false");
        return registry_.with(at, "east", east ? "true" : "false");
    };
    for (int dy = red ? height - 3 : height; dy <= height; ++dy) {
        const int r = !red ? 3 : dy < height ? 2 : 1;
        for (int dx = -r; dx <= r; ++dx) {
            for (int dz = -r; dz <= r; ++dz) {
                const bool edgeX = std::abs(dx) == r, edgeZ = std::abs(dz) == r;
                if (red ? (dy < height && edgeX == edgeZ) : (edgeX && edgeZ)) continue;
                const bool west = red ? dx < 0 : dx == -r || (edgeZ && dx == 1 - r);
                const bool east = red ? dx > 0 : dx == r || (edgeZ && dx == r - 1);
                const bool north = red ? dz < 0 : dz == -r || (edgeX && dz == 1 - r);
                const bool south = red ? dz > 0 : dz == r || (edgeX && dz == r - 1);
                if (room(block(x + dx, y + dy, z + dz))) host_.setBlock(x + dx, y + dy, z + dz, faces(*cap, !red || dy >= height - 1, north, south, west, east));
            }
        }
    }
    const Block trunk = faces(*stem, false, true, true, true, true);
    for (int dy = 0; dy < height; ++dy) host_.setBlock(x, y + dy, z, trunk);
}

int BlockPhysics::brightness(int x, int y, int z) const {
    int sky = 15, lamp = 0;
    if (host_.light) host_.light(x, y, z, sky, lamp);
    return std::max(sky, lamp);
}

// AzaleaBlock.performBonemeal (the azalea_tree feature): an oak trunk on rooted dirt, crowned with azalea leaves, some of them in flower.
void BlockPhysics::growAzaleaTree(int x, int y, int z) {
    const auto log = registry_.find("oak_log"), leaves = registry_.find("azalea_leaves"), flowers = registry_.find("flowering_azalea_leaves"), dirt = registry_.find("rooted_dirt");
    if (!log || !leaves || !flowers || !dirt || !host_.setBlock) return;
    const int height = 4 + nextInt(3);
    for (int k = 1; k <= height + 1; ++k) {
        if (!registry_.isAir(block(x, y + k, z))) return;
    }
    for (int dy = height - 2; dy <= height + 1; ++dy) {
        const int r = dy > height - 1 ? 1 : 2;
        for (int dx = -r; dx <= r; ++dx) {
            for (int dz = -r; dz <= r; ++dz) {
                if (std::abs(dx) == r && std::abs(dz) == r && (dy > height - 1 || nextInt(2) == 0)) continue;
                if (!registry_.isAir(block(x + dx, y + dy, z + dz))) continue;
                host_.setBlock(x + dx, y + dy, z + dz, registry_.with(nextInt(4) == 0 ? *flowers : *leaves, "persistent", "false"));
            }
        }
    }
    host_.setBlock(x, y - 1, z, *dirt);
    for (int k = 0; k < height; ++k) host_.setBlock(x, y + k, z, *log);
}

// A planted propagule is a sapling: its first stage, then the mangrove.
void BlockPhysics::advancePropagule(int x, int y, int z) {
    const Block b = block(x, y, z);
    if (registry_.get(b, "stage") == "0") {
        if (host_.setBlock) host_.setBlock(x, y, z, registry_.with(b, "stage", "1"));
    } else {
        growTree(x, y, z, "mangrove");
    }
}

bool BlockPhysics::otherRandomTick(int x, int y, int z, Block b) {
    const std::string& name = registry_.type(b).name;
    if (name == "torchflower_crop") {  // (CropBlock.randomTick reads the light in the crop's own cell)
        if (nextInt(3) != 0 && brightness(x, y, z) >= 9 && nextInt(static_cast<int>(25.0f / cropGrowthSpeed(x, y, z, registry_.state(b).block)) + 1) == 0)
            growTorchflower(x, y, z);
        return true;
    }
    if (name == "pitcher_crop") {
        // PitcherCropBlock.randomTick: no light test at all, only the growth roll (the grow itself is the lower half's).
        if (registry_.get(b, "half") == "lower" && nextInt(static_cast<int>(25.0f / cropGrowthSpeed(x, y, z, registry_.state(b).block)) + 1) == 0)
            growPitcher(x, y, z, std::atoi(std::string(registry_.get(b, "age")).c_str()) + 1);
        return true;
    }
    if (name == "cocoa") {  // CocoaBlock.randomTick: one time in five a stage riper, three in all
        const int age = std::atoi(std::string(registry_.get(b, "age")).c_str());
        if (age < 2 && nextInt(5) == 0 && host_.setBlock) host_.setBlock(x, y, z, registry_.with(b, "age", std::to_string(age + 1)));
        return true;
    }
    if (name == "sweet_berry_bush") {  // SweetBerryBushBlock.randomTick: in the light, one time in five
        const int age = std::atoi(std::string(registry_.get(b, "age")).c_str());
        if (age < 3 && nextInt(5) == 0 && brightness(x, y + 1, z) >= 9 && host_.setBlock) host_.setBlock(x, y, z, registry_.with(b, "age", std::to_string(age + 1)));
        return true;
    }
    if (name == "mangrove_propagule") {  // MangrovePropaguleBlock.randomTick: one hanging ripens, one in the ground grows as a sapling does
        if (registry_.get(b, "hanging") == "true") {
            const std::string_view age = registry_.get(b, "age");
            const int ripe = std::atoi(std::string(age).c_str());
            if (ripe < 4 && host_.setBlock) host_.setBlock(x, y, z, registry_.with(b, "age", std::to_string(ripe + 1)));
        } else if (brightness(x, y + 1, z) >= 9 && nextInt(7) == 0) {
            advancePropagule(x, y, z);
        }
        return true;
    }
    return false;
}

// BigDripleafBlock: the leaf goes a block higher on a stalk. It grows from the bottom up, so that each length always has what holds it.
bool BlockPhysics::growDripleaf(int x, int y, int z) {
    const Block leaf = block(x, y, z);
    const auto stem = registry_.find("big_dripleaf_stem");
    if (!stem || !host_.setBlock) return false;
    const Block above = block(x, y + 1, z);
    const bool water = registry_.type(above).name == "water";
    if (!registry_.isAir(above) && !water) return false;
    const std::string_view facing = registry_.get(leaf, "facing");
    host_.setBlock(x, y + 1, z, registry_.with(registry_.with(leaf, "tilt", "none"), "waterlogged", water ? "true" : "false"));
    host_.setBlock(x, y, z, registry_.with(registry_.with(*stem, "facing", facing), "waterlogged", registry_.get(leaf, "waterlogged")));
    return true;
}

// TorchflowerCropBlock: two stages of crop, then the flower itself.
void BlockPhysics::growTorchflower(int x, int y, int z) {
    const Block b = block(x, y, z);
    if (!host_.setBlock) return;
    if (registry_.get(b, "age") == "0") host_.setBlock(x, y, z, registry_.with(b, "age", "1"));
    else if (const auto flower = registry_.find("torchflower")) host_.setBlock(x, y, z, *flower);
}

// PitcherCropBlock.grow: five stages, two blocks high from the fourth. `y` is the lower half.
void BlockPhysics::growPitcher(int x, int y, int z, int age) {
    const Block lower = block(x, y, z);
    if (!host_.setBlock || age > 4) return;
    const Block next = registry_.with(lower, "age", std::to_string(age));
    if (age >= 3) {
        const Block above = block(x, y + 1, z);
        if (!registry_.isAir(above) && registry_.state(above).block != registry_.state(lower).block) return;
        // The upper half first: the neighbour update of the lower one looks for it.
        host_.setBlock(x, y + 1, z, registry_.with(next, "half", "upper"));
    }
    host_.setBlock(x, y, z, registry_.with(next, "half", "lower"));
}

// The nylium in the three by three by three about a block of netherrack ("" when there is none).
std::string BlockPhysics::nyliumBeside(int x, int y, int z) const {
    for (int dx = -1; dx <= 1; ++dx) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dz = -1; dz <= 1; ++dz) {
                const std::string& name = registry_.type(block(x + dx, y + dy, z + dz)).name;
                if (name == "crimson_nylium" || name == "warped_nylium") return name;
            }
        }
    }
    return {};
}

// Block.popResource of the block's own item.
void BlockPhysics::dropSelf(int x, int y, int z, const std::string& name) {
    if (const auto item = itemRegistry().find(name)) items_.spawn(ItemStack(*item, 1), x + 0.5, y + 0.5, z + 0.5, 0.0, 0.2, 0.0, 10, nextFloat() * 6.2831855f);
}

namespace {
constexpr int kSpreadSides[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
}  // namespace

// GrowingPlantBodyBlock: the body's bone meal goes to the head, found along the way the plant grows (getHeadPos), and the head grows as its own does.
struct PlantBody {
    const char* body;
    const char* head;
    int dy;          // the way it grows: +1 up, -1 down
    bool underWater; // kelp grows only into water
};
constexpr PlantBody kPlantBodies[] = {{"kelp_plant", "kelp", 1, true}, {"weeping_vines_plant", "weeping_vines", -1, false}, {"twisting_vines_plant", "twisting_vines", 1, false}};

const PlantBody* plantBodyOf(std::string_view name) {
    for (const PlantBody& plant : kPlantBodies) {
        if (name == plant.body) return &plant;
    }
    return nullptr;
}

bool BlockPhysics::hasSpreadBeside(int x, int y, int z) const {
    for (const auto& side : kSpreadSides) {
        const int bx = x + side[0], bz = z + side[1];
        if (registry_.isAir(block(bx, y, bz)) && registry_.state(block(bx, y - 1, bz)).has(kStateOpaqueCube)) return true;
    }
    return false;
}

// BonemealableBlock.findSpreadableNeighbourPos, then the block's performBonemeal places its own kind there (setBlockAndUpdate).
bool BlockPhysics::spreadBeside(int x, int y, int z, const char* name) {
    const auto plant = registry_.find(name);
    if (!plant || !host_.setBlock) return false;
    const int from = nextInt(4);
    for (int i = 0; i < 4; ++i) {
        const int bx = x + kSpreadSides[(from + i) % 4][0], bz = z + kSpreadSides[(from + i) % 4][1];
        if (!registry_.isAir(block(bx, y, bz)) || !registry_.state(block(bx, y - 1, bz)).has(kStateOpaqueCube)) continue;
        return host_.setBlock(bx, y, bz, *plant);
    }
    return true;
}

namespace {
// MossyCarpetBlock's four wall sides, in the game's order, with the cell each one looks at.
struct CarpetSide {
    const char* name;
    int dx, dz;
};
constexpr CarpetSide kCarpetSides[4] = {{"north", 0, -1}, {"east", 1, 0}, {"south", 0, 1}, {"west", -1, 0}};
}  // namespace

// MossyCarpetBlock.getUpdatedState: a side is low where the wall behind it is full (every side is, when the flag is set or the carpet
// is a base), tall where the carpet above has that side too, and gone where the carpet below has none of that side.
Block BlockPhysics::carpetSides(Block state, int x, int y, int z, bool flag) const {
    const bool base = registry_.get(state, "base") == "true";
    flag = flag || base;
    Block out = state;
    for (const CarpetSide& side : kCarpetSides) {
        const Block wall = block(x + side.dx, y, z + side.dz);
        std::string_view value = registry_.state(wall).has(kStateFullCollision) ? (flag ? std::string_view("low") : registry_.get(state, side.name)) : std::string_view("none");
        if (value == "low") {
            const Block above = block(x, y + 1, z);
            if (registry_.type(above).name == "pale_moss_carpet" && registry_.get(above, side.name) != "none" && registry_.get(above, "base") != "true") value = "tall";
            const Block below = block(x, y - 1, z);
            if (!base && registry_.type(below).name == "pale_moss_carpet" && registry_.get(below, side.name) == "none") value = "none";
        }
        out = registry_.with(out, side.name, value);
    }
    return out;
}

// MossyCarpetBlock.createTopperWithSideChance (the bone meal keeps every side): the carpet above a base carpet, if the cell can take one
// and the carpet has a side to show.
bool BlockPhysics::carpetTopper(int x, int y, int z, Block& out) const {
    const Block above = block(x, y + 1, z);
    if (registry_.type(above).name == "pale_moss_carpet") {
        if (registry_.get(above, "base") == "true") return false;
    } else if (!registry_.state(above).has(kStateReplaceable)) {
        return false;
    }
    const auto carpet = registry_.find("pale_moss_carpet");
    if (!carpet) return false;
    const Block topper = carpetSides(registry_.with(*carpet, "base", "false"), x, y + 1, z, true);
    bool faces = false;
    for (const CarpetSide& side : kCarpetSides) faces = faces || registry_.get(topper, side.name) != "none";
    if (!faces) return false;
    out = topper;
    return true;
}

namespace {
// Falcon's faces in the order of the world's six directions (east, west, up, down, south, north), with the offset and the
// opposite of each.
constexpr const char* kLichenFace[6] = {"east", "west", "up", "down", "south", "north"};
constexpr int kLichenDx[6] = {1, -1, 0, 0, 0, 0};
constexpr int kLichenDy[6] = {0, 0, 1, -1, 0, 0};
constexpr int kLichenDz[6] = {0, 0, 0, 0, 1, -1};
constexpr int kLichenOpposite[6] = {1, 0, 3, 2, 5, 4};
}  // namespace

bool BlockPhysics::lichenTarget(int x, int y, int z, int face, int dir, std::array<int, 4>& out) const {
    if (face / 2 == dir / 2) return false;  // getSpreadFromFaceTowardDirection: a direction along the face's own axis is no spread
    const Block here = block(x, y, z);
    const auto hasFace = [&](Block b, int f) { return registry_.type(b).name == "glow_lichen" && registry_.get(b, kLichenFace[f]) == "true"; };
    if (!hasFace(here, face) || hasFace(here, dir)) return false;
    // MultifaceSpreader.canSpreadInto with MultifaceBlock.isValidStateForPlacement: a cell that is air, lichen or a water source, that
    // has no face of the lichen yet, and that a full block stands against on that face.
    const auto canSpreadInto = [&](int cx, int cy, int cz, int cf) {
        const Block target = block(cx, cy, cz);
        const bool lichen = registry_.type(target).name == "glow_lichen";
        const bool water = registry_.type(target).name == "water" && registry_.state(target).fluidLevel == 0;
        if (!registry_.isAir(target) && !lichen && !water) return false;
        if (hasFace(target, cf)) return false;
        return registry_.state(block(cx + kLichenDx[cf], cy + kLichenDy[cf], cz + kLichenDz[cf])).has(kStateFullCollision);
    };
    // SpreadType.getSpreadPos: the same position on the face; the same plane (the cell the face looks at, toward the direction);
    // and round the corner (two cells on, the opposite face).
    const std::array<std::array<int, 4>, 3> candidates = {{
        {x, y, z, face},
        {x + kLichenDx[face], y + kLichenDy[face], z + kLichenDz[face], dir},
        {x + kLichenDx[face] + kLichenDx[dir], y + kLichenDy[face] + kLichenDy[dir], z + kLichenDz[face] + kLichenDz[dir], kLichenOpposite[face]},
    }};
    for (const std::array<int, 4>& c : candidates) {
        if (canSpreadInto(c[0], c[1], c[2], c[3])) {
            out = c;
            return true;
        }
    }
    return false;
}

bool BlockPhysics::lichenCanSpread(int x, int y, int z) const {
    for (int face = 0; face < 6; ++face) {
        for (int dir = 0; dir < 6; ++dir) {
            std::array<int, 4> target{};
            if (lichenTarget(x, y, z, face, dir, target)) return true;
        }
    }
    return false;
}

bool BlockPhysics::lichenSpread(int x, int y, int z) {
    // spreadFromRandomFaceTowardRandomDirection: the faces and then the directions, each in a random order; the first that can spread
    // places its lichen (placeBlock: the lichen there, or a new one in water, with the face set).
    int faces[6] = {0, 1, 2, 3, 4, 5};
    const auto shuffle = [this](int* order) {
        for (int i = 5; i > 0; --i) std::swap(order[i], order[nextInt(i + 1)]);
    };
    shuffle(faces);
    for (const int face : faces) {
        int dirs[6] = {0, 1, 2, 3, 4, 5};
        shuffle(dirs);
        for (const int dir : dirs) {
            std::array<int, 4> t{};
            if (!lichenTarget(x, y, z, face, dir, t)) continue;
            const Block target = block(t[0], t[1], t[2]);
            const auto lichen = registry_.find("glow_lichen");
            if (!lichen || !host_.setBlock) return false;
            Block placed = registry_.type(target).name == "glow_lichen" ? target : *lichen;
            if (registry_.type(target).name == "water") placed = registry_.with(placed, "waterlogged", "true");
            host_.setBlock(t[0], t[1], t[2], registry_.with(placed, kLichenFace[t[3]], "true"));
            return true;
        }
    }
    return false;
}

bool BlockPhysics::canBoneMealOther(int x, int y, int z) const {
    const Block b = block(x, y, z);
    const std::string& name = registry_.type(b).name;
    const bool clear = registry_.isAir(block(x, y + 1, z));
    if (name == "grass_block" || name == "moss_block" || name == "pale_moss_block") return clear;
    if (name == "brown_mushroom" || name == "red_mushroom") return true;
    if (name == "azalea" || name == "flowering_azalea") return !registry_.state(block(x, y + 1, z)).has(kStateWater);
    if (name == "mangrove_propagule") return registry_.get(b, "hanging") != "true" || registry_.get(b, "age") != "4";
    if (name == "mangrove_leaves") return registry_.isAir(block(x, y - 1, z));
    if (name == "small_dripleaf" || name == "big_dripleaf") return true;
    if (name == "big_dripleaf_stem") {
        int top = y;
        while (registry_.type(block(x, top, z)).name == name) ++top;
        const Block over = block(x, top + 1, z);
        return registry_.type(block(x, top, z)).name == "big_dripleaf" && (registry_.isAir(over) || registry_.type(over).name == "water");
    }
    if (name == "cocoa") return registry_.get(b, "age") != "2";
    if (name == "sweet_berry_bush") return registry_.get(b, "age") != "3";
    if (name == "cave_vines" || name == "cave_vines_plant") return registry_.get(b, "berries") == "false";
    if (name == "torchflower_crop") return true;
    if (name == "pitcher_crop") return registry_.get(block(x, registry_.get(b, "half") == "upper" ? y - 1 : y, z), "age") != "4";
    if (name == "short_grass" || name == "fern" || name == "short_dry_grass") return clear;
    if (name == "sunflower" || name == "lilac" || name == "rose_bush" || name == "peony" || name == "pink_petals" || name == "wildflowers") return true;
    if (name == "bush" || name == "firefly_bush") return hasSpreadBeside(x, y, z);  // BonemealableBlock.hasSpreadableNeighbourPos (BushBlock, FireflyBushBlock)
    if (const PlantBody* plant = plantBodyOf(name)) {  // GrowingPlantHeadBlock.canGrowInto one block beyond the head, inside the build height
        int hy = y;
        while (registry_.type(block(x, hy, z)).name == name) hy += plant->dy;
        if (registry_.type(block(x, hy, z)).name != plant->head) return false;
        const Block ahead = block(x, hy + plant->dy, z);
        return plant->underWater ? registry_.type(ahead).name == "water" : registry_.isAir(ahead);
    }
    if (name == "red_shrub") return hasSpreadBeside(x, y, z);  // BushBlock.isValidBonemealTarget
    if (name == "sea_pickle") {  // SeaPickleBlock.isValidBonemealTarget: alive (in water) on a coral_blocks block
        static constexpr const char* kCoral[] = {"tube_coral_block", "brain_coral_block", "bubble_coral_block", "fire_coral_block", "horn_coral_block"};
        const std::string& under = registry_.type(block(x, y - 1, z)).name;
        return registry_.get(b, "waterlogged") == "true" && std::find(std::begin(kCoral), std::end(kCoral), under) != std::end(kCoral);
    }
    if (name == "glow_lichen") return lichenCanSpread(x, y, z);  // GlowLichenBlock.isValidBonemealTarget: some face can spread
    if (name == "crimson_fungus" || name == "warped_fungus") {  // NetherFungusBlock.isValidBonemealTarget: its nylium below, and the build height above
        return registry_.type(block(x, y - 1, z)).name == (name == "crimson_fungus" ? "crimson_nylium" : "warped_nylium") && y + 1 < kMaxY;
    }
    if (name == "pale_moss_carpet") {  // MossyCarpetBlock.isValidBonemealTarget: a base carpet with a topper that can stand
        Block topper = Block::Air;
        return registry_.get(b, "base") == "true" && carpetTopper(x, y, z, topper);
    }
    if (name == "pale_hanging_moss") {  // HangingMossBlock.isValidBonemealTarget: the lowest moss of the column has air below it, in the build height
        int tip = y;
        while (registry_.type(block(x, tip - 1, z)).name == name) --tip;
        return tip - 1 >= kMinY && tip - 1 < kMaxY && registry_.isAir(block(x, tip - 1, z));
    }
    if (name == "shelf_mushroom") return registry_.get(b, "age") == "0";  // ShelfMushroomBlock.isValidBonemealTarget: not yet grown
    if (name == "seagrass") return registry_.type(block(x, y + 1, z)).name == "water";  // SeagrassBlock.isValidBonemealTarget: water above it
    if (name == "tall_dry_grass") return hasSpreadBeside(x, y, z);  // TallDryGrassBlock: the spot beside that short dry grass can stand on
    if (name == "rooted_dirt") return registry_.isAir(block(x, y - 1, z));
    if (name == "crimson_nylium" || name == "warped_nylium") return clear;
    if (name == "netherrack") return clear && !nyliumBeside(x, y, z).empty();
    return false;
}

bool BlockPhysics::boneMealOther(int x, int y, int z) {
    const Block b = block(x, y, z);
    const std::string& name = registry_.type(b).name;
    if (name == "grass_block") {
        boneMealGrass(x, y, z);
        return true;
    }
    if (name == "moss_block" || name == "pale_moss_block") {
        boneMealMoss(x, y, z);
        return true;
    }
    if (name == "brown_mushroom" || name == "red_mushroom") {  // isBonemealSuccess: two times in five
        if (nextInt(5) < 2) growHugeMushroom(x, y, z);
        return true;
    }
    if (name == "azalea" || name == "flowering_azalea") {  // isBonemealSuccess: nine times in twenty
        if (nextInt(20) < 9) growAzaleaTree(x, y, z);
        return true;
    }
    if (name == "mangrove_propagule") {
        if (registry_.get(b, "hanging") == "true") return otherRandomTick(x, y, z, b);
        advancePropagule(x, y, z);
        return true;
    }
    if (name == "mangrove_leaves") {  // MangroveLeavesBlock.performBonemeal: a young propagule hangs below
        const auto young = registry_.find("mangrove_propagule");
        if (!young || !host_.setBlock) return false;
        host_.setBlock(x, y - 1, z, registry_.with(registry_.with(*young, "hanging", "true"), "age", "0"));
        return true;
    }
    if (name == "big_dripleaf") return growDripleaf(x, y, z);
    if (name == "big_dripleaf_stem") {
        int top = y;
        while (registry_.type(block(x, top, z)).name == name) ++top;
        return growDripleaf(x, top, z);
    }
    if (name == "small_dripleaf") {  // SmallDripleafBlock.performBonemeal: it becomes a big dripleaf two to five blocks high
        const int foot = registry_.get(b, "half") == "upper" ? y - 1 : y;
        const auto big = registry_.find("big_dripleaf");
        if (!big || !host_.setBlock) return false;
        const Block small = block(x, foot, z);
        const Block leaf = registry_.with(registry_.with(*big, "facing", registry_.get(small, "facing")), "waterlogged", registry_.get(small, "waterlogged"));
        host_.setBlock(x, foot, z, leaf);  // (the upper half, left without its foot, goes with it)
        for (int top = foot, more = 1 + nextInt(4); more > 0 && growDripleaf(x, top, z); --more) ++top;
        return true;
    }
    if (name == "cocoa" || name == "sweet_berry_bush") {  // one stage
        const int age = std::atoi(std::string(registry_.get(b, "age")).c_str());
        if (host_.setBlock) host_.setBlock(x, y, z, registry_.with(b, "age", std::to_string(age + 1)));
        return true;
    }
    if (name == "cave_vines" || name == "cave_vines_plant") {  // CaveVines.performBonemeal: berries
        if (host_.setBlock) host_.setBlock(x, y, z, registry_.with(b, "berries", "true"));
        return true;
    }
    if (name == "torchflower_crop") {
        growTorchflower(x, y, z);
        return true;
    }
    if (name == "pitcher_crop") {
        const int foot = registry_.get(b, "half") == "upper" ? y - 1 : y;
        growPitcher(x, foot, z, std::atoi(std::string(registry_.get(block(x, foot, z), "age")).c_str()) + 1);
        return true;
    }
    if (name == "short_grass") return placeDouble(x, y, z, "tall_grass");  // (TallGrassBlock.performBonemeal)
    if (name == "fern") return placeDouble(x, y, z, "large_fern");
    if (name == "short_dry_grass") {
        const auto tall = registry_.find("tall_dry_grass");
        return tall && host_.setBlock && host_.setBlock(x, y, z, *tall);
    }
    if (name == "sunflower" || name == "lilac" || name == "rose_bush" || name == "peony") {  // TallFlowerBlock: another one falls out of it
        dropSelf(x, y, z, name);
        return true;
    }
    if (name == "pink_petals" || name == "wildflowers") {  // FlowerBedBlock: one more flower, and past four one is shed
        const int amount = std::atoi(std::string(registry_.get(b, "flower_amount")).c_str());
        if (amount < 4) return host_.setBlock && host_.setBlock(x, y, z, registry_.with(b, "flower_amount", std::to_string(amount + 1)));
        dropSelf(x, y, z, name);
        return true;
    }
    if (name == "red_shrub") return spreadBeside(x, y, z, "red_shrub");  // BushBlock.performBonemeal: one more beside it
    if (const PlantBody* plant = plantBodyOf(name)) {  // GrowingPlantHeadBlock.performBonemeal on the head: one block, or more for the vines
        int hy = y;
        while (registry_.type(block(x, hy, z)).name == name) hy += plant->dy;
        // KelpBlock gives one block; NetherVines.getBlocksToGrowWhenBonemealed is a roll that starts at 1 and gets 0.826 times less
        // likely each time it wins, so the count is 1 and then ever rarer.
        int more = 1;
        if (!plant->underWater) {
            double chance = 1.0;
            more = 0;
            while (static_cast<double>(nextInt(1000000)) < chance * 1000000.0) {
                chance *= 0.826;
                ++more;
            }
        }
        int at = hy;
        for (int i = 0; i < more && growClimber(x, at, z, block(x, at, z)); ++i) at += plant->dy;
        return true;
    }
    if (name == "sea_pickle") {  // SeaPickleBlock.performBonemeal: the pickles spread over the coral round about in a five-column spiral, one cell in six
        static constexpr const char* kCoral[] = {"tube_coral_block", "brain_coral_block", "bubble_coral_block", "fire_coral_block", "horn_coral_block"};
        const auto pickle = registry_.find("sea_pickle");
        if (!pickle || !host_.setBlock) return false;
        int width = 1, shift = 0, phase = 0;
        for (int column = 0; column < 5; ++column) {
            for (int dz = 0; dz < width; ++dz) {
                for (int py = y - 1; py < y + 1; ++py) {
                    const int px = x - 2 + column, pz = z - shift + dz;
                    if (px == x && py == y && pz == z) continue;
                    if (nextInt(6) != 0) continue;
                    const std::string& under = registry_.type(block(px, py - 1, pz)).name;
                    if (registry_.type(block(px, py, pz)).name != "water" || std::find(std::begin(kCoral), std::end(kCoral), under) == std::end(kCoral)) continue;
                    host_.setBlock(px, py, pz, registry_.with(*pickle, "pickles", std::to_string(nextInt(4) + 1)));
                }
            }
            if (phase < 2) {
                width += 2;
                shift += 1;
            } else {
                width -= 2;
                shift -= 1;
            }
            ++phase;
        }
        host_.setBlock(x, y, z, registry_.with(b, "pickles", "4"));
        return true;
    }
    if (name == "crimson_fungus" || name == "warped_fungus") {  // NetherFungusBlock.performBonemeal: the planted huge fungus grows from the cell
        if (host_.placeFeature) host_.placeFeature(name + "_planted", x, y, z);
        return true;
    }
    if (name == "glow_lichen") {  // GlowLichenBlock.performBonemeal: one spread, placed at once
        lichenSpread(x, y, z);
        return true;
    }
    if (name == "pale_moss_carpet") {  // MossyCarpetBlock.performBonemeal: the topper goes on the carpet above
        Block topper = Block::Air;
        if (carpetTopper(x, y, z, topper) && host_.setBlock) host_.setBlock(x, y + 1, z, topper);
        return true;
    }
    if (name == "pale_hanging_moss") {  // HangingMossBlock.performBonemeal: the moss that grows is this one, made a tip, and set under the lowest
        int tip = y;
        while (registry_.type(block(x, tip - 1, z)).name == name) --tip;
        if (tip - 1 >= kMinY && tip - 1 < kMaxY && registry_.isAir(block(x, tip - 1, z)) && host_.setBlock) host_.setBlock(x, tip - 1, z, registry_.with(b, "tip", "true"));
        return true;
    }
    if (name == "shelf_mushroom") {  // ShelfMushroomBlock.performBonemeal: one more year on it
        if (host_.setBlock) host_.setBlock(x, y, z, registry_.with(b, "age", "1"));
        return true;
    }
    if (name == "seagrass") {  // SeagrassBlock.performBonemeal: a tall seagrass, its top in the water above (both halves set at once)
        const auto tall = registry_.find("tall_seagrass");
        if (!tall || !host_.setBlock) return false;
        host_.setBlock(x, y + 1, z, registry_.with(*tall, "half", "upper"));
        host_.setBlock(x, y, z, registry_.with(*tall, "half", "lower"));
        return true;
    }
    if (name == "tall_dry_grass") return spreadBeside(x, y, z, "short_dry_grass");  // TallDryGrassBlock.performBonemeal: short dry grass beside it
    if (name == "bush" || name == "firefly_bush") {  // BonemealableBlock.getSpreadableNeighborPos: a second one beside it
        static constexpr int kSides[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        const int from = nextInt(4);
        for (int i = 0; i < 4; ++i) {
            const int bx = x + kSides[(from + i) % 4][0], bz = z + kSides[(from + i) % 4][1];
            if (!registry_.isAir(block(bx, y, bz)) || !registry_.state(block(bx, y - 1, bz)).has(kStateOpaqueCube)) continue;
            return host_.setBlock && host_.setBlock(bx, y, bz, registry_.defaultState(registry_.state(b).block));
        }
        return true;
    }
    if (name == "rooted_dirt") {
        const auto roots = registry_.find("hanging_roots");
        return roots && host_.setBlock && host_.setBlock(x, y - 1, z, *roots);
    }
    if (name == "netherrack") {  // NetherrackBlock.performBonemeal: it takes the nylium beside it
        const auto nylium = registry_.find(nyliumBeside(x, y, z));
        return nylium && host_.setBlock && host_.setBlock(x, y, z, *nylium);
    }
    if (name == "crimson_nylium" || name == "warped_nylium") {  // NyliumBlock.performBonemeal: the forest's plants come up round about
        const bool crimson = name == "crimson_nylium";
        const auto roots = registry_.find(crimson ? "crimson_roots" : "warped_roots"), fungus = registry_.find(crimson ? "crimson_fungus" : "warped_fungus"),
                   other = registry_.find(crimson ? "warped_fungus" : "nether_sprouts");
        if (!roots || !fungus || !other || !host_.setBlock) return false;
        for (int i = 0; i < 27; ++i) {
            const int bx = x + nextInt(3) - nextInt(3), bz = z + nextInt(3) - nextInt(3), by = y + 1 + nextInt(2) - nextInt(2);
            const std::string& floor = registry_.type(block(bx, by - 1, bz)).name;
            if (!registry_.isAir(block(bx, by, bz)) || (floor != "crimson_nylium" && floor != "warped_nylium")) continue;
            const int roll = nextInt(100);
            host_.setBlock(bx, by, bz, roll < 87 ? *roots : roll < 98 ? *fungus : *other);
        }
        return true;
    }
    return false;
}

}  // namespace falcon
