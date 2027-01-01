#pragma once

#include "ruleset.h"

#include <array>
#include <span>

namespace ur {
enum class Side { upper, lower };

struct Square {
    int column;
    int row;
    bool rosette;
    bool operator==(const Square&) const = default;
};

using Route = std::array<Square, 14>;
Route route(Side side);
std::span<const Square> route_for(Side side, const Ruleset &rules) noexcept;
} // namespace ur
