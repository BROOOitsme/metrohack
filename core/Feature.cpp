#include "core/Feature.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <stdexcept>

namespace metro {

namespace {

std::string lower(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

bool contains(std::string_view haystack, std::string const& loweredNeedle) {
    return lower(haystack).find(loweredNeedle) != std::string::npos;
}

bool toNumber(Value const& value, double& out) {
    if (auto i = std::get_if<int>(&value)) out = *i;
    else if (auto d = std::get_if<double>(&value)) out = *d;
    else return false;
    return std::isfinite(out);
}

} // namespace

double Option::step() const {
    bool const whole = type == OptionType::Int;
    double const smallest = whole ? 1 : 0.01; // the menu shows two decimals
    if (max <= min) return whole ? 1 : 0.1;   // no range to go by
    double const wanted = (max - min) / 100;
    double const power = std::pow(10, std::floor(std::log10(wanted)));
    double const lead = wanted / power;
    double const round = lead < 1.5 ? 1 : lead < 3.5 ? 2 : lead < 7.5 ? 5 : 10;
    return std::max(smallest, round * power);
}

bool Option::scroll(int notches) {
    double now = 0;
    if ((type != OptionType::Int && type != OptionType::Float) || notches == 0 || !toNumber(value, now)) return false;
    double const by = step(), at = now / by;
    constexpr double Slack = 1e-6; // 0.3 / 0.1 is a little less than 3
    double const line = notches > 0 ? std::floor(at + Slack) + notches : std::ceil(at - Slack) + notches;
    auto const before = value;
    return set(std::round(line * by * 1e4) / 1e4) && value != before;
}

bool Option::set(Value const& next) {
    double number = 0;
    switch (type) {
        case OptionType::Bool:
            if (!std::holds_alternative<bool>(next)) return false;
            value = next;
            return true;
        case OptionType::Text:
            if (!std::holds_alternative<std::string>(next)) return false;
            value = next;
            return true;
        case OptionType::Color: {
            auto color = std::get_if<Color>(&next);
            if (!color) return false;
            auto channel = [](float c) { return std::isfinite(c) ? std::clamp(c, 0.f, 1.f) : 0.f; };
            value = Color{channel(color->r), channel(color->g), channel(color->b), channel(color->a)};
            return true;
        }
        case OptionType::Float:
            if (!toNumber(next, number)) return false;
            value = max > min ? std::clamp(number, min, max) : number;
            return true;
        case OptionType::Int:
        case OptionType::Choice:
            if (!toNumber(next, number)) return false;
            if (max > min || type == OptionType::Choice) number = std::clamp(number, min, max);
            value = static_cast<int>(std::lround(std::clamp(number, -1e9, 1e9)));
            return true;
    }
    return false;
}

Option& Feature::option(std::string_view optionId) {
    for (auto& opt : options) {
        if (opt.id == optionId) return opt;
    }
    throw std::out_of_range("no option '" + std::string(optionId) + "' in " + id);
}

Feature& Registry::add(Feature next) {
    if (m_byId.contains(next.id)) throw std::invalid_argument("duplicate feature " + next.id);
    next.key = next.defaultKey;
    auto& stored = m_features.emplace_back(std::move(next));
    m_byId.emplace(stored.id, &stored);
    return stored;
}

Feature* Registry::find(std::string_view id) {
    auto it = m_byId.find(std::string(id));
    return it == m_byId.end() ? nullptr : it->second;
}

Feature& Registry::get(std::string_view id) {
    if (auto found = find(id)) return *found;
    throw std::out_of_range("unknown feature " + std::string(id));
}

std::vector<Feature*> Registry::search(std::string_view query) {
    auto needle = lower(query);
    std::vector<Feature*> byName, byDetail;
    for (auto& f : m_features) {
        if (contains(f.name, needle)) {
            byName.push_back(&f);
        } else if (contains(f.description, needle) ||
                   std::ranges::any_of(f.options, [&](Option const& o) { return contains(o.label, needle); })) {
            byDetail.push_back(&f);
        }
    }
    std::ranges::stable_partition(byName, [&](Feature* f) { return lower(f->name) == needle; });
    byName.insert(byName.end(), byDetail.begin(), byDetail.end());
    return byName;
}

bool Registry::anyCheatActive() const {
    return std::ranges::any_of(m_features, [](Feature const& f) {
        return f.kind == Kind::Toggle && f.impact == Impact::Cheat && f.active();
    });
}

Registry& registry() {
    static Registry instance = [] {
        Registry r;
        registerCatalog(r);
        return r;
    }();
    return instance;
}

} // namespace metro
