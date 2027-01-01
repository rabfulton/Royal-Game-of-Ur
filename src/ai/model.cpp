#include "model.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iterator>

namespace ur::ai::model {
namespace {

#include "ur_ai_data.inc"

// For each pair of remaining counts store a rectangle of board masks. Each
// axis is sorted by population, then mask, so that the smaller counts use a
// prefix of the same ranking. Reserve counts are implicit in this ordering.
struct Endgames {
    std::array<std::uint16_t, 65536> rank{};
    int width[endgame_limit]{};
    int offset[endgame_limit][endgame_limit]{};

    explicit Endgames(int length)
    {
        int index = 0;
        for (int count = 0; count < endgame_limit; ++count) {
            for (unsigned mask = 0; mask < (1u << length); ++mask) {
                if (std::popcount(mask) == count)
                    rank[mask] = index++;
            }
            width[count] = index;
        }
        int start = 0;
        for (int a = 1; a < endgame_limit; ++a) {
            for (int b = 1; a + b <= endgame_limit; ++b) {
                offset[a][b] = start;
                start += width[a] * width[b];
            }
        }
    }

    int index(Player us, Player them) const noexcept
    {
        return offset[us.remaining][them.remaining]
            + rank[us.board >> 1] * width[them.remaining] + rank[them.board >> 1];
    }
};

static_assert(std::size(finkel_table) == 172511);
static_assert(std::size(masters_table) == 323970);
constexpr int weight_count = 41 * 64 + 65 * 32 + 33;
static_assert(std::size(finkel_weights) == weight_count && std::size(masters_weights) == weight_count);

template<std::size_t N>
void add_row(std::array<float, N> &out, const float *row, float scale) noexcept
{
    for (std::size_t i = 0; i < N; ++i)
        out[i] += scale * row[i];
}

// Skip the zeros in the first layer. Each player has 16 occupancy flags,
// normalized reserves and remaining counters, and two end-of-race flags.
void add_player(std::array<float, 64> &hidden, const float *weights, Player player) noexcept
{
    for (auto bits = player.board >> 1; bits; bits &= bits - 1)
        add_row(hidden, weights + 64 * std::countr_zero(bits), 1.f);
    add_row(hidden, weights + 64 * 16, player.reserve / 7.f);
    add_row(hidden, weights + 64 * 17, player.remaining / 7.f);
    if (!player.reserve)
        add_row(hidden, weights + 64 * 18, 1.f);
    if (player.remaining == 1)
        add_row(hidden, weights + 64 * 19, 1.f);
}

} // namespace

double endgame(Player us, Player them, bool masters) noexcept
{
    static const Endgames finkel_index(14), masters_index(16);
    const auto &index = masters ? masters_index : finkel_index;
    const auto *values = masters ? masters_table : finkel_table;
    return values[index.index(us, them)] / 65535.0;
}

double predict(Player us, Player them, bool masters) noexcept
{
    const float *weights = masters ? masters_weights : finkel_weights;
    std::array<float, 64> first;
    std::copy_n(weights, first.size(), first.begin());
    add_player(first, weights + 64, us);
    add_player(first, weights + 21 * 64, them);
    weights += 41 * 64;

    std::array<float, 32> second;
    std::copy_n(weights, second.size(), second.begin());
    weights += second.size();
    for (float v : first) {
        if (v > 0.f)
            add_row(second, weights, v);
        weights += second.size();
    }
    float logit = *weights++;
    for (float v : second)
        logit += std::max(0.f, v) * *weights++;
    return 1.0 / (1.0 + std::exp(-static_cast<double>(logit)));
}

} // namespace ur::ai::model
