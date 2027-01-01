#include "replay.h"

#include <cctype>
#include <sstream>

namespace ur {

ReplayOutcome replay_match(const MatchRecord &record, const Ruleset &rules)
{
    ReplayOutcome out;
    if (record.format_version != 1) {
        out.error = "Unsupported save format version";
        return out;
    }
    if (record.ruleset != rules.id) {
        out.error = "Unsupported ruleset: " + record.ruleset;
        return out;
    }

    Position pos = record.skip_opening_roll_off
        ? starting_position(record.first_roller, rules)
        : initial_position(record.first_roller, rules);

    for (std::size_t i = 0; i < record.actions.size(); ++i) {
        const auto &act = record.actions[i];
        StepResult step;
        if (act.kind == ActionKind::Roll) {
            const unsigned maxPattern = (1u << rules.dice_count) - 1u;
            if (act.roll_pattern > maxPattern) {
                out.failed_action_index = i;
                out.error = "Invalid dice pattern";
                return out;
            }
            step = apply_roll(pos, DiceRoll::from_pattern(act.roll_pattern), rules);
        } else {
            Move m;
            m.side = pos.active_side;
            m.from = act.from;
            m.to = act.to;
            step = apply_move(pos, m, rules);
        }
        if (!step.ok) {
            out.failed_action_index = i;
            out.error = act.kind == ActionKind::Roll ? "Illegal roll in replay"
                                                     : "Illegal move in replay";
            return out;
        }
        pos = step.next;
    }

    out.ok = true;
    out.final_position = pos;
    return out;
}

namespace {

std::string escape_json(std::string_view text)
{
    std::string out;
    out.reserve(text.size() + 2);
    out.push_back('"');
    for (char c : text) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default: out.push_back(c); break;
        }
    }
    out.push_back('"');
    return out;
}

std::string_view side_to_string(Side s)
{
    return s == Side::upper ? "upper" : "lower";
}

std::optional<Side> string_to_side(std::string_view s)
{
    if (s == "upper")
        return Side::upper;
    if (s == "lower")
        return Side::lower;
    return std::nullopt;
}

// Minimal, strict JSON reader for our save schema (zero external dependencies).
class JsonReader {
public:
    explicit JsonReader(std::string_view src) : m_src(src) {}

    void skip_ws()
    {
        while (m_pos < m_src.size() && std::isspace(static_cast<unsigned char>(m_src[m_pos])))
            ++m_pos;
    }

    bool consume(char expected)
    {
        skip_ws();
        if (m_pos < m_src.size() && m_src[m_pos] == expected) {
            ++m_pos;
            return true;
        }
        return false;
    }

    bool peek(char expected)
    {
        skip_ws();
        return m_pos < m_src.size() && m_src[m_pos] == expected;
    }

    std::optional<std::string> read_string()
    {
        if (!consume('"'))
            return std::nullopt;
        std::string out;
        while (m_pos < m_src.size()) {
            char c = m_src[m_pos++];
            if (c == '"')
                return out;
            if (c == '\\') {
                if (m_pos >= m_src.size())
                    return std::nullopt;
                char esc = m_src[m_pos++];
                switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                default: return std::nullopt;
                }
            } else {
                out.push_back(c);
            }
        }
        return std::nullopt;
    }

    std::optional<int> read_int()
    {
        skip_ws();
        if (m_pos >= m_src.size())
            return std::nullopt;
        bool neg = false;
        if (m_src[m_pos] == '-') {
            neg = true;
            ++m_pos;
        }
        if (m_pos >= m_src.size() || !std::isdigit(static_cast<unsigned char>(m_src[m_pos])))
            return std::nullopt;
        long long value = 0;
        while (m_pos < m_src.size() && std::isdigit(static_cast<unsigned char>(m_src[m_pos]))) {
            value = value * 10 + (m_src[m_pos] - '0');
            if (value > 1000000)
                return std::nullopt;
            ++m_pos;
        }
        return static_cast<int>(neg ? -value : value);
    }

    std::optional<bool> read_bool()
    {
        skip_ws();
        if (m_src.substr(m_pos, 4) == "true") {
            m_pos += 4;
            return true;
        }
        if (m_src.substr(m_pos, 5) == "false") {
            m_pos += 5;
            return false;
        }
        return std::nullopt;
    }

    bool skip_value()
    {
        skip_ws();
        if (m_pos >= m_src.size())
            return false;
        char c = m_src[m_pos];
        if (c == '"')
            return read_string().has_value();
        if (c == 't' || c == 'f')
            return read_bool().has_value();
        if (c == 'n' && m_src.substr(m_pos, 4) == "null") {
            m_pos += 4;
            return true;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c)))
            return read_int().has_value();
        if (c == '[') {
            ++m_pos;
            if (consume(']'))
                return true;
            while (true) {
                if (!skip_value())
                    return false;
                if (consume(']'))
                    return true;
                if (!consume(','))
                    return false;
            }
        }
        if (c == '{') {
            ++m_pos;
            if (consume('}'))
                return true;
            while (true) {
                if (!read_string() || !consume(':') || !skip_value())
                    return false;
                if (consume('}'))
                    return true;
                if (!consume(','))
                    return false;
            }
        }
        return false;
    }

    bool at_end()
    {
        skip_ws();
        return m_pos == m_src.size();
    }

private:
    std::string_view m_src;
    std::size_t m_pos{0};
};

} // namespace

std::string serialize_match_json(const MatchRecord &record)
{
    std::ostringstream os;
    os << "{\n"
       << "  \"version\": " << record.format_version << ",\n"
       << "  \"ruleset\": " << escape_json(record.ruleset) << ",\n"
       << "  \"mode\": " << escape_json(record.mode) << ",\n"
       << "  \"ai_difficulty\": " << escape_json(record.ai_difficulty) << ",\n"
       << "  \"human_side\": " << escape_json(side_to_string(record.human_side)) << ",\n"
       << "  \"first_roller\": " << escape_json(side_to_string(record.first_roller)) << ",\n"
       << "  \"skip_opening_roll_off\": " << (record.skip_opening_roll_off ? "true" : "false")
       << ",\n"
       << "  \"actions\": [\n";
    for (std::size_t i = 0; i < record.actions.size(); ++i) {
        const auto &a = record.actions[i];
        os << "    ";
        if (a.kind == ActionKind::Roll) {
            const auto d = DiceRoll::from_pattern(a.roll_pattern);
            os << "{\"type\": \"roll\", \"pattern\": " << static_cast<int>(a.roll_pattern)
               << ", \"dice\": [" << (d.dice[0] ? 1 : 0) << "," << (d.dice[1] ? 1 : 0) << ","
               << (d.dice[2] ? 1 : 0) << "," << (d.dice[3] ? 1 : 0) << "]}";
        } else {
            os << "{\"type\": \"move\", \"from\": " << a.from << ", \"to\": " << a.to << "}";
        }
        if (i + 1 < record.actions.size())
            os << ",";
        os << "\n";
    }
    os << "  ]\n"
       << "}\n";
    return os.str();
}

std::optional<MatchRecord> deserialize_match_json(std::string_view json, std::string *error)
{
    auto fail = [&](std::string_view msg) -> std::optional<MatchRecord> {
        if (error)
            *error = std::string(msg);
        return std::nullopt;
    };

    JsonReader r(json);
    if (!r.consume('{'))
        return fail("Expected JSON object");

    MatchRecord rec;
    bool has_version = false;
    bool has_actions = false;

    if (!r.peek('}')) {
        while (true) {
            auto key = r.read_string();
            if (!key || !r.consume(':'))
                return fail("Expected object key");

            if (*key == "version") {
                auto v = r.read_int();
                if (!v)
                    return fail("Invalid version");
                rec.format_version = *v;
                has_version = true;
            } else if (*key == "ruleset") {
                auto s = r.read_string();
                if (!s)
                    return fail("Invalid ruleset");
                rec.ruleset = *s;
            } else if (*key == "mode") {
                auto s = r.read_string();
                if (!s)
                    return fail("Invalid mode");
                rec.mode = *s;
            } else if (*key == "ai_difficulty") {
                auto s = r.read_string();
                if (!s)
                    return fail("Invalid ai_difficulty");
                rec.ai_difficulty = *s;
            } else if (*key == "human_side") {
                auto s = r.read_string();
                auto side = s ? string_to_side(*s) : std::nullopt;
                if (!side)
                    return fail("Invalid human_side");
                rec.human_side = *side;
            } else if (*key == "first_roller") {
                auto s = r.read_string();
                auto side = s ? string_to_side(*s) : std::nullopt;
                if (!side)
                    return fail("Invalid first_roller");
                rec.first_roller = *side;
            } else if (*key == "skip_opening_roll_off") {
                auto b = r.read_bool();
                if (!b)
                    return fail("Invalid skip_opening_roll_off");
                rec.skip_opening_roll_off = *b;
            } else if (*key == "actions") {
                if (!r.consume('['))
                    return fail("Expected actions array");
                has_actions = true;
                if (!r.peek(']')) {
                    while (true) {
                        if (!r.consume('{'))
                            return fail("Expected action object");
                        std::string type;
                        int pattern = -1;
                        int from = -1;
                        int to = -1;
                        if (!r.peek('}')) {
                            while (true) {
                                auto akey = r.read_string();
                                if (!akey || !r.consume(':'))
                                    return fail("Expected action key");
                                if (*akey == "type") {
                                    auto v = r.read_string();
                                    if (!v)
                                        return fail("Invalid action type");
                                    type = *v;
                                } else if (*akey == "pattern") {
                                    auto v = r.read_int();
                                    if (!v)
                                        return fail("Invalid pattern");
                                    pattern = *v;
                                } else if (*akey == "from") {
                                    auto v = r.read_int();
                                    if (!v)
                                        return fail("Invalid from");
                                    from = *v;
                                } else if (*akey == "to") {
                                    auto v = r.read_int();
                                    if (!v)
                                        return fail("Invalid to");
                                    to = *v;
                                } else {
                                    if (!r.skip_value())
                                        return fail("Invalid action field");
                                }
                                if (r.consume('}'))
                                    break;
                                if (!r.consume(','))
                                    return fail("Expected comma in action");
                            }
                        } else {
                            r.consume('}');
                        }
                        if (type == "roll") {
                            if (pattern < 0 || pattern > 15)
                                return fail("Roll pattern out of range");
                            rec.actions.push_back(RecordedAction{
                                ActionKind::Roll, static_cast<std::uint8_t>(pattern), 0, 0});
                        } else if (type == "move") {
                            if (from < 0 || to < 1)
                                return fail("Invalid move coordinates");
                            rec.actions.push_back(RecordedAction::make_move(from, to));
                        } else {
                            return fail("Unknown action type");
                        }
                        if (r.consume(']'))
                            break;
                        if (!r.consume(','))
                            return fail("Expected comma in actions array");
                    }
                } else {
                    r.consume(']');
                }
            } else {
                if (!r.skip_value())
                    return fail("Invalid field value");
            }

            if (r.consume('}'))
                break;
            if (!r.consume(','))
                return fail("Expected comma in root object");
        }
    } else {
        r.consume('}');
    }

    if (!r.at_end())
        return fail("Trailing characters after JSON object");
    if (!has_version || !has_actions)
        return fail("Missing required fields (version or actions)");

    return rec;
}

} // namespace ur
