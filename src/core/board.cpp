#include "board.h"

namespace ur {
namespace {

constexpr std::array<Square, 14> kFinkelUpper{{
    {3, 0, false}, {2, 0, false}, {1, 0, false}, {0, 0, true},
    {0, 1, false}, {1, 1, false}, {2, 1, false}, {3, 1, true},
    {4, 1, false}, {5, 1, false}, {6, 1, false}, {7, 1, false},
    {7, 0, false}, {6, 0, true}
}};

constexpr std::array<Square, 14> kFinkelLower{{
    {3, 2, false}, {2, 2, false}, {1, 2, false}, {0, 2, true},
    {0, 1, false}, {1, 1, false}, {2, 1, false}, {3, 1, true},
    {4, 1, false}, {5, 1, false}, {6, 1, false}, {7, 1, false},
    {7, 2, false}, {6, 2, true}
}};

// James Masters' 16-square path: rosettes fall on every 4th square (4, 8, 12, 16).
// Steps 12..16 loop around the 2x3 end block in opposite directions, ending on each
// player's own side rosette (6, home) right beside their home stack.
constexpr std::array<Square, 16> kMastersUpper{{
    {3, 0, false}, {2, 0, false}, {1, 0, false}, {0, 0, true},
    {0, 1, false}, {1, 1, false}, {2, 1, false}, {3, 1, true},
    {4, 1, false}, {5, 1, false}, {6, 1, false}, {6, 2, true},
    {7, 2, false}, {7, 1, false}, {7, 0, false}, {6, 0, true}
}};

constexpr std::array<Square, 16> kMastersLower{{
    {3, 2, false}, {2, 2, false}, {1, 2, false}, {0, 2, true},
    {0, 1, false}, {1, 1, false}, {2, 1, false}, {3, 1, true},
    {4, 1, false}, {5, 1, false}, {6, 1, false}, {6, 0, true},
    {7, 0, false}, {7, 1, false}, {7, 2, false}, {6, 2, true}
}};

} // namespace

Route route(Side side)
{
    return side == Side::upper ? kFinkelUpper : kFinkelLower;
}

std::span<const Square> route_for(Side side, const Ruleset &rules) noexcept
{
    if (rules.route_length == 16)
        return side == Side::upper ? std::span<const Square>(kMastersUpper)
                                   : std::span<const Square>(kMastersLower);
    return side == Side::upper ? std::span<const Square>(kFinkelUpper)
                               : std::span<const Square>(kFinkelLower);
}
} // namespace ur
