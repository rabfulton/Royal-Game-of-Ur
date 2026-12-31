#include "board.h"

#include <cstdlib>
#include <iostream>
#include <set>
#include <utility>

int main()
{
    const auto upper = ur::route(ur::Side::upper);
    const auto lower = ur::route(ur::Side::lower);
    std::set<std::pair<int, int>> squares;
    for (std::size_t i = 0; i < upper.size(); ++i) {
        const auto a = upper[i];
        const auto b = lower[i];
        const bool shared = i >= 4 && i < 12;
        const bool flower = i == 3 || i == 7 || i == 13;
        if (a.row != (shared ? 1 : 0) || a.rosette != flower ||
            b != ur::Square{a.column, 2 - a.row, flower}) {
            std::cerr << "Wrong row, symmetry or rosette at step " << i + 1 << '\n';
            return 1;
        }
        if (i > 0) {
            const auto prev = upper[i - 1];
            if (std::abs(a.column - prev.column) + std::abs(a.row - prev.row) != 1) {
                std::cerr << "Route jumps at step " << i + 1 << '\n';
                return 1;
            }
        }
        squares.emplace(a.column, a.row);
        squares.emplace(b.column, b.row);
    }
    return squares.size() == 20 && upper.front().column == 3 && upper.back().column == 6
        ? 0 : 1;
}
