#pragma once

#include "Track/CircuitLayout.h"

#include <array>
#include <cmath>

namespace latebrake
{
// Original collision-bearing circuit construction plan in Unreal centimetres.
// The nine real collision pieces (ground, four asphalt slabs, four barriers)
// are authored once here and consumed by Unreal, tests and startup audit.
// Decorative instanced meshes remain in DecorationBatchPlan.h.
enum class CollisionBlockStyle
{
    Ground,
    Asphalt,
    Barrier
};

struct CircuitCollisionBlock final
{
    CircuitPoint Center{};
    double Height = 0.0;
    double ScaleX = 0.0;
    double ScaleY = 0.0;
    double ScaleZ = 0.0;
    CollisionBlockStyle Style = CollisionBlockStyle::Ground;
};

// Starter asphalt uses the engine's 100 cm cube. A full width of
// 2 * half extent gives the exact scale observed by SpawnBlock.
inline constexpr CircuitCollisionBlock AsphaltBlockForSlab(
    const StarterRoadSlab& slab) noexcept
{
    return {slab.Center, -22.0, slab.HalfX / 50.0, slab.HalfY / 50.0,
            0.42, CollisionBlockStyle::Asphalt};
}

inline constexpr std::array<CircuitCollisionBlock, 9> CircuitCollisionBlocks{{
    {{0.0, 0.0}, -100.0, 110.0, 85.0, 1.25, CollisionBlockStyle::Ground},
    AsphaltBlockForSlab(StarterRoadSlabs[0]),
    AsphaltBlockForSlab(StarterRoadSlabs[1]),
    AsphaltBlockForSlab(StarterRoadSlabs[2]),
    AsphaltBlockForSlab(StarterRoadSlabs[3]),
    {{0.0, 2750.0}, 65.0, 85.0, 1.0, 2.0, CollisionBlockStyle::Barrier},
    {{0.0, -2750.0}, 65.0, 85.0, 1.0, 2.0, CollisionBlockStyle::Barrier},
    {{3750.0, 0.0}, 65.0, 1.0, 60.0, 2.0, CollisionBlockStyle::Barrier},
    {{-3750.0, 0.0}, 65.0, 1.0, 60.0, 2.0, CollisionBlockStyle::Barrier}
}};
inline constexpr int CircuitCollisionBlockCount =
    static_cast<int>(CircuitCollisionBlocks.size());

inline constexpr CircuitCollisionBlock PlannedCollisionBlock(int index) noexcept
{
    return index >= 0 && index < CircuitCollisionBlockCount
        ? CircuitCollisionBlocks[static_cast<unsigned>(index)]
        : CircuitCollisionBlock{};
}

inline bool IsValidCollisionBlock(CircuitCollisionBlock block) noexcept
{
    return std::isfinite(block.Center.X) &&
           std::isfinite(block.Center.Y) && std::isfinite(block.Height) &&
           std::isfinite(block.ScaleX) && std::isfinite(block.ScaleY) &&
           std::isfinite(block.ScaleZ) &&
           block.ScaleX > 0.0 && block.ScaleY > 0.0 && block.ScaleZ > 0.0;
}
} // namespace latebrake
