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
    if (!(squares.size() == 20 && upper.front().column == 3 && upper.back().column == 6))
        return 1;

    // Masters 16-square route: rosettes at 4, 8, 12, 16; shared opposing loop on steps 12..16.
    const auto masters = ur::masters_rules();
    const auto mUpper = ur::route_for(ur::Side::upper, masters);
    const auto mLower = ur::route_for(ur::Side::lower, masters);
    if (mUpper.size() != 16 || mLower.size() != 16) {
        std::cerr << "Masters route must have 16 squares\n";
        return 1;
    }
    std::set<std::pair<int, int>> mSquares;
    for (std::size_t i = 0; i < 16; ++i) {
        const auto a = mUpper[i];
        const auto b = mLower[i];
        const int step = static_cast<int>(i + 1);
        const bool flower = (step % 4 == 0);
        if (a.rosette != flower || b.rosette != flower) {
            std::cerr << "Masters rosette mismatch at step " << step << '\n';
            return 1;
        }
        if (b != ur::Square{a.column, 2 - a.row, flower}) {
            std::cerr << "Masters mirror symmetry mismatch at step " << step << '\n';
            return 1;
        }
        if (i > 0) {
            const auto prev = mUpper[i - 1];
            if (std::abs(a.column - prev.column) + std::abs(a.row - prev.row) != 1) {
                std::cerr << "Masters route jumps at step " << step << '\n';
                return 1;
            }
        }
        const int oppStep = masters.opponent_step(step);
        if (oppStep > 0) {
            const auto oppSq = mLower[static_cast<std::size_t>(oppStep - 1)];
            if (oppSq.column != a.column || oppSq.row != a.row) {
                std::cerr << "Masters opponent_step mismatch at step " << step << '\n';
                return 1;
            }
        }
        mSquares.emplace(a.column, a.row);
        mSquares.emplace(b.column, b.row);
    }
    if (mSquares.size() != 20 || mUpper[15] != ur::Square{6, 0, true}
        || mLower[15] != ur::Square{6, 2, true}) {
        std::cerr << "Masters board coverage or exit square invalid\n";
        return 1;
    }
    return 0;
}
