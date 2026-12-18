#pragma once

#include "Rules.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

namespace sexmods {

// Skyrim retains lastHitData after use and may reuse its allocation for a
// later hit. These changing fields distinguish the recorded physical hit.
struct HitSignature {
    std::uintptr_t pointer = 0;
    float totalDamage = 0;
    Vec3 position;
    std::uint32_t aggressor = 0;

    bool operator==(const HitSignature& other) const {
        return pointer == other.pointer && totalDamage == other.totalDamage &&
               position.x == other.position.x && position.y == other.position.y &&
               position.z == other.position.z && aggressor == other.aggressor;
    }
};

class HitDataMatch {
public:
    bool take(float amount, const HitSignature& hit) {
        if (!hit.pointer || !std::isfinite(hit.totalDamage) ||
            !std::isfinite(hit.position.x) || !std::isfinite(hit.position.y) || !std::isfinite(hit.position.z) ||
            (used_ && *used_ == hit)) return false;
        used_ = hit;
        return std::isfinite(amount) && amount > 0 &&
               std::abs(hit.totalDamage - amount) <= 0.01f * (std::max)(1.0f, amount);
    }

    void reset() { used_.reset(); }

private:
    std::optional<HitSignature> used_;
};

}  // namespace sexmods
