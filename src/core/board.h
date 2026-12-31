#pragma once

#include <array>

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
} // namespace ur
