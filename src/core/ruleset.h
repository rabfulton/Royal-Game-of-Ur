#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace ur {

struct Ruleset {
    std::string_view id{"finkel"};
    int pieces_per_player{7};
    int dice_count{4};
    int route_length{14};
    int shared_first_step{5};   // 1-based step index where shared track starts
    int shared_last_step{12};   // 1-based step index where shared track ends
    std::array<int, 3> rosette_steps{4, 8, 14};
    int safe_rosette_step{8};
    bool rosette_grants_extra_roll{true};
    bool exact_exit{true};

    constexpr bool is_rosette(int step) const noexcept
    {
        for (int r : rosette_steps) {
            if (r == step)
                return true;
        }
        return false;
    }

    constexpr bool is_shared(int step) const noexcept
    {
        return step >= shared_first_step && step <= shared_last_step;
    }

    constexpr bool is_safe_rosette(int step) const noexcept
    {
        return step == safe_rosette_step;
    }

    constexpr int exit_step() const noexcept { return route_length + 1; }

    bool operator==(const Ruleset &) const = default;
};

constexpr Ruleset finkel_rules() noexcept { return Ruleset{}; }

} // namespace ur
