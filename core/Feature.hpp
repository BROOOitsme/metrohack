#pragma once

#include <deque>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

namespace metro {

struct Color {
    float r = 1, g = 1, b = 1, a = 1;
    bool operator==(Color const&) const = default;
};

using Value = std::variant<bool, int, double, std::string, Color>;

enum class OptionType { Bool, Int, Float, Text, Color, Choice };

/// One setting inside a feature. `set` clamps, so a hand-edited config file can
/// never push an out-of-range value into a game hook.
struct Option {
    std::string id;
    std::string label;
    OptionType type = OptionType::Bool;
    Value value;
    Value fallback;
    double min = 0, max = 0;
    std::vector<std::string> choices;

    bool set(Value const& next);
    void reset() { value = fallback; }

    /// How much one notch of the mouse wheel changes a number: a round amount, about a hundredth of its range.
    double step() const;
    /// Moves a number by that many notches, along round values. False if nothing changed.
    bool scroll(int notches);

    bool asBool() const { return std::get<bool>(value); }
    int asInt() const { return std::get<int>(value); }
    float asFloat() const { return static_cast<float>(std::get<double>(value)); }
    std::string const& asText() const { return std::get<std::string>(value); }
    Color const& asColor() const { return std::get<Color>(value); }
};

enum class Kind {
    Toggle, ///< on/off
    Action, ///< runs once when clicked
    Panel,  ///< only holds options
};

enum class Impact {
    Safe,  ///< does not help beat a level
    Cheat, ///< taints the attempt; blocked by rulesets
};

struct Feature {
    std::string id;
    std::string name;
    std::string description;
    Kind kind = Kind::Toggle;
    Impact impact = Impact::Safe;
    std::vector<Option> options;
    int defaultKey = 0;

    bool enabled = false;
    bool blocked = false; ///< forced off by a ruleset; `enabled` keeps the user's choice
    int key = 0;
    std::string missing;  ///< why it cannot work right now, for example a mod it needs

    bool active() const { return enabled && !blocked && missing.empty(); }
    Option& option(std::string_view optionId);
};

class Registry {
public:
    Feature& add(Feature feature);

    /// Throws std::out_of_range on an unknown id. The tests check every id used in src/.
    Feature& get(std::string_view id);
    Feature* find(std::string_view id);

    std::deque<Feature>& all() { return m_features; }

    /// Case-insensitive. An exact name comes first, then name matches, then description and option matches.
    std::vector<Feature*> search(std::string_view query);

    bool anyCheatActive() const;

private:
    std::deque<Feature> m_features; // deque: references stay valid as we add
    std::unordered_map<std::string, Feature*> m_byId;
};

/// Fills a registry with every feature MetroHack ships.
void registerCatalog(Registry& registry);

/// The process-wide registry, filled on first use.
Registry& registry();

inline Feature& feature(std::string_view id) { return registry().get(id); }
inline Option& option(std::string_view id, std::string_view optionId) {
    return registry().get(id).option(optionId);
}

} // namespace metro
