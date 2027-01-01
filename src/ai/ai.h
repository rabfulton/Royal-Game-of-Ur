#pragma once

#include "rules.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ur::ai {

enum class Difficulty : std::uint8_t {
    Novice,
    Apprentice,
    Scribe,
    Master,
};

struct SearchConfig {
    Difficulty difficulty{Difficulty::Apprentice};
    std::chrono::milliseconds time_budget{220};
    std::uint64_t seed{0}; // 0 randomizes Novice and Scribe play
};

struct ScoredMove {
    Move move{};
    double score{0.0};
};

struct MoveDecision {
    std::optional<Move> best_move{}; // Selected move, including difficulty variation
    std::vector<ScoredMove> ranked_moves{}; // Strongest first, before variation
    int depth_reached{0};
    std::uint64_t nodes_visited{0};
};

struct MoveExplanation {
    std::optional<Move> recommended{};
    std::optional<Move> alternative{};
    std::string summary{};
    std::vector<ScoredMove> ranked_moves{};
};

// Static heuristic evaluation from `perspective`'s point of view.
double evaluate(const Position &pos, Side perspective,
                const Ruleset &rules = finkel_rules()) noexcept;

// Choose a legal move using expectiminimax calibrated to `config.difficulty`.
MoveDecision choose_move(const Position &pos, const SearchConfig &config = {},
                         const Ruleset &rules = finkel_rules());

// Produce a player-facing explanation comparing the top legal moves.
MoveExplanation explain_move(const Position &pos,
                             Difficulty analysis_level = Difficulty::Scribe,
                             const Ruleset &rules = finkel_rules());

std::string_view difficulty_to_string(Difficulty d) noexcept;
std::optional<Difficulty> difficulty_from_string(std::string_view s) noexcept;

} // namespace ur::ai
