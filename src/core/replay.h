#pragma once

#include "rules.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ur {

enum class ActionKind : std::uint8_t {
    Roll,
    Move,
};

struct RecordedAction {
    ActionKind kind{ActionKind::Roll};
    std::uint8_t roll_pattern{0}; // 0..15 for Roll
    int from{0};                  // 0..14 for Move
    int to{0};                    // 1..15 for Move

    static constexpr RecordedAction make_roll(DiceRoll roll) noexcept
    {
        return RecordedAction{ActionKind::Roll, roll.pattern(), 0, 0};
    }

    static constexpr RecordedAction make_move(int from_step, int to_step) noexcept
    {
        return RecordedAction{ActionKind::Move, 0, from_step, to_step};
    }

    bool operator==(const RecordedAction &) const = default;
};

struct MatchRecord {
    int format_version{1};
    std::string ruleset{"finkel"};
    std::string mode{"two_players"}; // "two_players" or "vs_computer"
    std::string ai_difficulty{"apprentice"};
    Side human_side{Side::lower};
    Side first_roller{Side::lower};
    bool skip_opening_roll_off{false};
    std::vector<RecordedAction> actions{};

    bool operator==(const MatchRecord &) const = default;
};

struct ReplayOutcome {
    bool ok{false};
    Position final_position{};
    std::size_t failed_action_index{0};
    std::string error{};
};

ReplayOutcome replay_match(const MatchRecord &record,
                           const Ruleset &rules = finkel_rules());

std::string serialize_match_json(const MatchRecord &record);
std::optional<MatchRecord> deserialize_match_json(std::string_view json,
                                                  std::string *error = nullptr);

} // namespace ur
