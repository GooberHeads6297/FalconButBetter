#include "falcon/world/item_entity.hpp"
#include "falcon/world/fluids.hpp"

#include "falcon/world/fluids.hpp"
#include "falcon/world/player.hpp"

#include <algorithm>
#include <cmath>

namespace falcon {
namespace {

int blockFloor(double v) { return static_cast<int>(std::floor(v)); }

// The cactus' shape is a sixteenth short of the block on its sides and a full block high: an item resting against or on it is inside it.
bool touchesCactus(const Level& level, const BlockRegistry& registry, const Aabb& box) {
    for (int x = blockFloor(box.minX - 0.001); x <= blockFloor(box.maxX + 0.001); ++x) {
        for (int y = blockFloor(box.minY - 0.001); y <= blockFloor(box.maxY + 0.001); ++y) {
            for (int z = blockFloor(box.minZ - 0.001); z <= blockFloor(box.maxZ + 0.001); ++z) {
                if (registry.type(level.block(x, y, z)).name != "cactus") continue;
                if (box.maxX >= x + 0.0625 - 0.001 && box.minX <= x + 0.9375 + 0.001 && box.maxZ >= z + 0.0625 - 0.001 && box.minZ <= z + 0.9375 + 0.001 &&
                    box.minY <= y + 1.001 && box.maxY >= y) {
                    return true;
                }
            }
        }
    }
    return false;
}

// Whether this tick's surroundings destroy the item (lava, or a cactus): the cases that take what it holds out of it first.
bool willBurnOrBreak(const Level& level, const BlockRegistry& registry, const ItemEntity& e) {
    const StateInfo& here = registry.state(level.block(blockFloor(e.x), blockFloor(e.y + 0.1), blockFloor(e.z)));
    return (here.has(kStateLava) && !isFireResistant(e.stack)) || touchesCactus(level, registry, e.box());
}

// Entity.updateFluidInteraction with its CurrentAccumulator: the flow of every water cell the box is in, averaged and added at 0.014 a tick.
// A shallow cell counts for less, and a resting item in a current too weak to notice is still given a nudge.
void pushByWater(const Level& level, const BlockRegistry& registry, ItemEntity& e) {
    const Aabb box = e.box();
    std::array<double, 3> sum{};
    int cells = 0;
    double deepest = 0.0;
    for (int x = blockFloor(box.minX + 0.001); x <= blockFloor(box.maxX - 0.001); ++x) {
        for (int y = blockFloor(box.minY + 0.001); y <= blockFloor(box.maxY - 0.001); ++y) {
            for (int z = blockFloor(box.minZ + 0.001); z <= blockFloor(box.maxZ - 0.001); ++z) {
                if (!registry.state(level.block(x, y, z)).has(kStateWater)) continue;
                const double surface = y + static_cast<double>(FluidSimulator::waterAt(level.block(x, y, z)).amount) / 9.0;
                if (surface < box.minY) continue;
                deepest = std::max(deepest, surface - box.minY);
                std::array<double, 3> flow = FluidSimulator::flowAt(level, x, y, z);
                if (deepest < 0.4) {
                    for (double& c : flow) c *= deepest;
                }
                for (std::size_t i = 0; i < 3; ++i) sum[i] += flow[i];
                ++cells;
            }
        }
    }
    if (cells == 0 || sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2] < 1.0E-5) return;
    std::array<double, 3> push{};
    for (std::size_t i = 0; i < 3; ++i) push[i] = sum[i] / cells * 0.014;
    const double length = std::sqrt(push[0] * push[0] + push[1] * push[1] + push[2] * push[2]);
    if (std::abs(e.vx) < 0.003 && std::abs(e.vz) < 0.003 && length > 0.0 && length < 0.0045) {
        for (double& c : push) c *= 0.0045 / length;
    }
    e.vx += push[0];
    e.vy += push[1];
    e.vz += push[2];
}

// Entity.moveTowardsClosestSpace: of the four sides and the top, the open one whose face of this cell is nearest; up when all are shut.
void pushToOpenSpace(const Level& level, ItemEntity& e) {
    const int bx = blockFloor(e.x), by = blockFloor(e.y + ItemEntity::kSize / 2.0), bz = blockFloor(e.z);
    const double fx = e.x - bx, fy = e.y + ItemEntity::kSize / 2.0 - by, fz = e.z - bz;
    struct Way {
        int dx, dy, dz;
        double distance;
    };
    const Way ways[] = {{0, 0, -1, fz}, {0, 0, 1, 1.0 - fz}, {-1, 0, 0, fx}, {1, 0, 0, 1.0 - fx}, {0, 1, 0, 1.0 - fy}};
    Way best{0, 1, 0, 1.0E9};
    for (const Way& way : ways) {
        const double x = bx + way.dx + 0.5, y = by + way.dy, z = bz + way.dz + 0.5;
        if (way.distance < best.distance && !aabbCollides(level, Aabb{x - 0.49, y + 0.01, z - 0.49, x + 0.49, y + 0.99, z + 0.49})) best = way;
    }
    constexpr double kSpeed = 0.2;
    e.vx *= 0.75;
    e.vy *= 0.75;
    e.vz *= 0.75;
    if (best.dx != 0) e.vx = best.dx * kSpeed;
    if (best.dy != 0) e.vy = best.dy * kSpeed;
    if (best.dz != 0) e.vz = best.dz * kSpeed;
    e.x += e.vx;  // (noPhysics while inside: it moves through the block it is stuck in)
    e.y += e.vy;
    e.z += e.vz;
    e.onGround = false;
}

}  // namespace

ItemEntity& ItemEntities::spawn(ItemStack stack, double x, double y, double z, double vx, double vy, double vz, int pickupDelay, float bobOffset) {
    ItemEntity e;
    e.stack = std::move(stack);
    e.x = e.xo = x;
    e.y = e.yo = y;
    e.z = e.zo = z;
    e.vx = vx;
    e.vy = vy;
    e.vz = vz;
    e.pickupDelay = pickupDelay;
    e.bobOffset = bobOffset;
    e.id = nextId_++;
    items_.push_back(std::move(e));
    return items_.back();
}

// The items registered with Item.Properties.fireResistant() (Items): all of netherite but its template, and ancient debris.
bool isFireResistant(const ItemStack& stack) {
    if (stack.isEmpty()) return false;
    const std::string& name = stack.type().name;
    return name == "ancient_debris" || (name.starts_with("netherite_") && name != "netherite_upgrade_smithing_template");
}

// ItemEntity.tick.
namespace {
constexpr double kMergeCell = 4.0;
constexpr std::size_t kMergeGridMin = 48;  // (below this the plain scan is as fast)
std::int64_t mergeCellKey(int cx, int cz) { return (static_cast<std::int64_t>(cx) << 32) ^ static_cast<std::int64_t>(static_cast<std::uint32_t>(cz)); }
int mergeCellOf(double v) { return static_cast<int>(std::floor(v / kMergeCell)); }
}  // namespace

void ItemEntities::tick(const Level& level, const std::function<bool(int chunkX, int chunkZ)>& isChunkRendered) {
    ++tickCount_;
    const BlockRegistry& registry = blockRegistry();
    mergeGridOn_ = items_.size() >= kMergeGridMin;
    if (mergeGridOn_) {
        mergeGrid_.clear();
        for (std::size_t i = 0; i < items_.size(); ++i) {
            if (!items_[i].stack.isEmpty()) mergeGrid_[mergeCellKey(mergeCellOf(items_[i].x), mergeCellOf(items_[i].z))].push_back(static_cast<int>(i));
        }
    }
    std::vector<ItemEntity> spilled;  // what fell out of destroyed containers, put in after the walk
    for (ItemEntity& e : items_) {
        if (e.stack.isEmpty()) continue;
        if (isChunkRendered && !isChunkRendered(chunkOf(blockFloor(e.x)), chunkOf(blockFloor(e.z)))) {
            e.stack = ItemStack();
            continue;
        }
        if (e.pickupDelay > 0 && e.pickupDelay != ItemEntity::kNeverPickUp) --e.pickupDelay;
        e.xo = e.x;
        e.yo = e.y;
        e.zo = e.z;
        const Block cell = level.block(blockFloor(e.x), blockFloor(e.y + 0.1), blockFloor(e.z));
        const StateInfo& here = registry.state(cell);
        if (!e.stack.contents.empty() && e.stack.type().name != "crossbow" && willBurnOrBreak(level, registry, e)) {
            // ItemEntity.onDestroyed (ShulkerBoxBlockItem, BundleItem): what was inside a destroyed box or bundle falls out.
            for (ItemStack& held : e.stack.contents) {
                if (held.isEmpty()) continue;
                ItemEntity out = e;
                out.stack = std::move(held);
                out.id = nextId_++;
                out.age = 0;
                out.fireTicks = 0;
                spilled.push_back(std::move(out));
            }
            e.stack = ItemStack();
            continue;
        }
        const bool fireproof = isFireResistant(e.stack);
        if (here.has(kStateLava) && !fireproof) {  // the lava burns it up
            e.stack = ItemStack();
            continue;
        }
        // A flame burns a dropped item up too (ItemEntity is not fire immune: Entity.baseTick sets a body alight and an item does not
        // last). It takes a second in the fire, so an item thrown through one on its way past survives; a fire that goes out lets it be.
        // CactusBlock.entityInside: a point of damage, which an item (five points) does not survive for long.
        if (touchesCactus(level, registry, e.box())) {
            e.stack = ItemStack();
            continue;
        }
        const std::string& cellName = registry.type(cell).name;
        if (!fireproof && (cellName == "fire" || cellName == "soul_fire")) {
            if (++e.fireTicks >= ItemEntity::kFireTicks) {
                e.stack = ItemStack();
                continue;
            }
        } else if (e.fireTicks > 0) {
            --e.fireTicks;
        }
        if (cellName == "bubble_column") {  // Entity.onInsideBubbleColumn (and onAboveBubbleColumn at its top): a whirlpool drags, soul sand lifts
            const bool top = registry.isAir(level.block(blockFloor(e.x), blockFloor(e.y + 0.1) + 1, blockFloor(e.z)));
            if (registry.get(cell, "drag") == "true") e.vy = std::max(top ? -0.9 : -0.3, e.vy - 0.03);
            else e.vy = std::min(top ? 1.8 : 0.7, e.vy + (top ? 0.1 : 0.06));
        }
        if (here.has(kStateWater)) {  // setUnderwaterMovement: floats up slowly
            e.vx *= 0.99;
            e.vz *= 0.99;
            e.vy += e.vy < 0.06 ? 5.0E-4 : 0.0;
        } else if (here.has(kStateLava)) {  // setUnderLavaMovement: what does not burn drifts up through lava
            e.vx *= 0.95;
            e.vz *= 0.95;
            e.vy += e.vy < 0.06 ? 5.0E-4 : 0.0;
        } else {
            e.vy -= 0.04;  // gravity
        }
        pushByWater(level, registry, e);
        // Stuck inside a block (one was placed on it): the game pushes it to the nearest free space, here it is lifted out.
        if (aabbCollides(level, e.box().deflated(1.0E-7))) {
            pushToOpenSpace(level, e);
            continue;
        }
        if (!e.onGround || e.vx * e.vx + e.vz * e.vz > 1.0E-5 || (tickCount_ + e.id) % 4 == 0) {
            // Entity.makeStuckInBlock (WebBlock): in a cobweb it creeps, and keeps no speed.
            const bool webbed = registry.type(level.block(blockFloor(e.x), blockFloor(e.y + 0.1), blockFloor(e.z))).name == "cobweb";
            if (webbed) {
                e.vx *= 0.25;
                e.vy *= 0.05;
                e.vz *= 0.25;
            }
            const auto actual = collideAabb(level, e.box(), e.vx, e.vy, e.vz);
            e.x += actual[0];
            e.y += actual[1];
            e.z += actual[2];
            if (std::abs(e.vx - actual[0]) > 1.0E-5) e.vx = 0.0;  // a wall stops it
            if (std::abs(e.vz - actual[2]) > 1.0E-5) e.vz = 0.0;
            const bool verticalHit = std::abs(e.vy - actual[1]) > 1.0E-5;
            e.onGround = verticalHit && e.vy < 0.0;
            if (verticalHit) e.vy = 0.0;
            float friction = 0.98f;
            if (e.onGround) friction = registry.state(level.block(blockFloor(e.x), blockFloor(e.y - 0.500001), blockFloor(e.z))).friction * 0.98f;
            e.vx *= static_cast<double>(friction);
            e.vy *= 0.98;
            e.vz *= static_cast<double>(friction);
            if (webbed) e.vx = e.vy = e.vz = 0.0;
            // Entity.getBlockSpeedFactor, applied by Entity.move to the x and z motion whether or not the item is on the ground: the block at
            // the feet counts when it is water, a bubble column or has its own factor (soul sand and honey do not, so they are read below);
            // otherwise the block below that affects movement gives the factor.
            const auto feet = level.block(blockFloor(e.x), blockFloor(e.y), blockFloor(e.z));
            const std::string& feetName = registry.type(feet).name;
            float speed = registry.state(feet).speedFactor;
            if (feetName != "water" && feetName != "bubble_column" && speed == 1.0f) {
                speed = registry.state(level.block(blockFloor(e.x), blockFloor(e.y - 0.500001), blockFloor(e.z))).speedFactor;
            }
            e.vx *= static_cast<double>(speed);
            e.vz *= static_cast<double>(speed);
        }
        const bool moved = blockFloor(e.xo) != blockFloor(e.x) || blockFloor(e.yo) != blockFloor(e.y) || blockFloor(e.zo) != blockFloor(e.z);
        if ((tickCount_ + e.id) % (moved ? 2 : 40) == 0) mergeWithNeighbours(e);
        e.age = e.unlimited() && e.age + 1 >= ItemEntity::kUnlimitedBelow ? -32768 : e.age + 1;
        if (e.age >= ItemEntity::kLifetimeTicks || e.y < static_cast<double>(kMinY) - 64.0) e.stack = ItemStack();
    }
    mergeGridOn_ = false;
    for (ItemEntity& e : spilled) items_.push_back(std::move(e));
    items_.erase(std::remove_if(items_.begin(), items_.end(), [](const ItemEntity& e) { return e.stack.isEmpty(); }), items_.end());
}

// ItemEntity.mergeWithNeighbours: a stack of the same item within half a block either way (not above or below) joins this one while there is room;
// the bigger stack stays, the age and the pickup delay are the ones that suit both.
void ItemEntities::mergeWithNeighbours(ItemEntity& item) {
    if (item.pickupDelay == ItemEntity::kNeverPickUp || item.unlimited() || item.age >= ItemEntity::kLifetimeTicks || item.stack.count >= item.stack.maxStackSize()) return;
    const Aabb near{item.x - 0.125 - 0.5, item.y, item.z - 0.125 - 0.5, item.x + 0.125 + 0.5, item.y + 0.25, item.z + 0.125 + 0.5};
    // The candidates, in the order of the list (which neighbour is taken first is part of the result). The grid was made at the start of the tick: an item that
    // has moved since is at most a block or two from its cell, well inside the next cell over.
    std::vector<int> candidates;
    if (mergeGridOn_) {
        const int cx = mergeCellOf(item.x), cz = mergeCellOf(item.z);
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (const auto cell = mergeGrid_.find(mergeCellKey(cx + dx, cz + dz)); cell != mergeGrid_.end()) candidates.insert(candidates.end(), cell->second.begin(), cell->second.end());
            }
        }
        std::sort(candidates.begin(), candidates.end());
    }
    const std::size_t count = mergeGridOn_ ? candidates.size() : items_.size();
    for (std::size_t n = 0; n < count; ++n) {
        ItemEntity& other = items_[mergeGridOn_ ? static_cast<std::size_t>(candidates[n]) : n];
        if (&other == &item || other.stack.isEmpty() || !other.box().intersects(near)) continue;
        if (other.pickupDelay == ItemEntity::kNeverPickUp || other.unlimited() || other.age >= ItemEntity::kLifetimeTicks) continue;  // (ItemEntity.isMergable)
        if (!isSameItemSameComponents(item.stack, other.stack)) continue;
        ItemEntity& big = other.stack.count < item.stack.count ? item : other;
        ItemEntity& small = &big == &item ? other : item;
        const int room = big.stack.maxStackSize() - big.stack.count;
        const int moved = std::min(small.stack.count, room);
        if (moved <= 0) continue;
        big.stack.grow(moved);
        small.stack.shrink(moved);
        big.pickupDelay = std::max(big.pickupDelay, small.pickupDelay);
        big.age = std::min(big.age, small.age);
        if (small.stack.count <= 0) small.stack = ItemStack();
        if (&small == &item) return;  // this one has gone into the other
    }
}

}  // namespace falcon
