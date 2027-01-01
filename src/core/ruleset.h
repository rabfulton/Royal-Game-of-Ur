#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace ur {

struct Ruleset {
    std::string_view id{"finkel"};
    int pieces_per_player{7};
    int dice_count{4};
    int route_length{14};
    int shared_first_step{5};   // 1-based step index where shared track starts
    int shared_last_step{12};   // 1-based step index where shared track ends
    // First 1-based step of an opposing-direction shared loop (0 = none).
    // For step in [shared_reverse_first_step, shared_last_step], the opponent
    // occupies the same physical square at step (shared_reverse_first_step + shared_last_step - step).
    int shared_reverse_first_step{0};
    std::array<int, 4> rosette_steps{4, 8, 14, 0};
    int safe_rosette_step{8};   // 0 = no rosette is safe from capture
    bool rosette_grants_extra_roll{true};
    bool exact_exit{true};
    bool zero_rolls_four{false};

    constexpr bool is_rosette(int step) const noexcept
    {
        if (step <= 0)
            return false;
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

    constexpr int opponent_step(int step) const noexcept
    {
        if (!is_shared(step))
            return 0;
        if (shared_reverse_first_step > 0 && step >= shared_reverse_first_step)
            return shared_reverse_first_step + shared_last_step - step;
        return step;
    }

    constexpr bool is_safe_rosette(int step) const noexcept
    {
        return safe_rosette_step > 0 && step == safe_rosette_step;
    }

    constexpr int roll_value(int marked_tips) const noexcept
    {
        return (zero_rolls_four && marked_tips == 0) ? 4 : marked_tips;
    }

    constexpr int exit_step() const noexcept { return route_length + 1; }

    bool operator==(const Ruleset &) const = default;
};

constexpr Ruleset finkel_rules() noexcept { return Ruleset{}; }

constexpr Ruleset masters_rules() noexcept
{
    Ruleset r;
    r.id = "masters";
    r.pieces_per_player = 7;
    r.dice_count = 3;
    r.route_length = 16;
    r.shared_first_step = 5;
    r.shared_last_step = 16;
    r.shared_reverse_first_step = 12;
    r.rosette_steps = {4, 8, 12, 16};
    r.safe_rosette_step = 0;
    r.rosette_grants_extra_roll = true;
    r.exact_exit = true;
    r.zero_rolls_four = true;
    return r;
}

constexpr std::optional<Ruleset> ruleset_from_id(std::string_view id) noexcept
{
    if (id == "finkel")
        return finkel_rules();
    if (id == "masters")
        return masters_rules();
    return std::nullopt;
}

} // namespace ur
