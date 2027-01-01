#pragma once

#include <cstdint>

namespace ur::ai::model {

constexpr int endgame_limit = 5;

// Both return the next roller's chance of winning, before the dice are thrown.
// Boards use Position's one-based step bits. Remaining includes reserves.
struct Player {
    std::uint32_t board;
    int reserve;
    int remaining;
};

double endgame(Player us, Player them, bool masters) noexcept;
double predict(Player us, Player them, bool masters) noexcept;

} // namespace ur::ai::model
