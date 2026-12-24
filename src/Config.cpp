// config.json: { "version": 2, "enabled": {id: bool}, "keys": {id: int}, "options": {"id/option": value},
//                "tabs": {name: {"collapsed": bool, "x": number, "y": number}} }  x and y only once dragged
#include "App.hpp"

#include <Geode/Geode.hpp>

using namespace geode::prelude;

namespace metro {

namespace {

constexpr int LayoutVersion = 2; ///< raise it when the tabs get a new arrangement

auto configPath() { return Mod::get()->getSaveDir() / "config.json"; }

matjson::Value toJson(Value const& value) {
    return std::visit(
        [](auto const& v) -> matjson::Value {
            if constexpr (std::is_same_v<std::decay_t<decltype(v)>, Color>) {
                return matjson::makeObject({{"r", double(v.r)}, {"g", double(v.g)}, {"b", double(v.b)}, {"a", double(v.a)}});
            } else {
                return v;
            }
        },
        value
    );
}

/// Unreadable entries are skipped, so one bad line does not lose the rest.
void readOption(Option& option, matjson::Value const& json) {
    switch (option.type) {
        case OptionType::Bool:
            if (auto v = json.asBool()) option.set(v.unwrap());
            break;
        case OptionType::Text:
            if (auto v = json.asString()) option.set(v.unwrap());
            break;
        case OptionType::Color: {
            auto channel = [&](char const* key, float fallback) {
                return static_cast<float>(json[key].asDouble().unwrapOr(fallback));
            };
            if (json.isObject()) {
                auto const old = option.asColor();
                option.set(Color{channel("r", old.r), channel("g", old.g), channel("b", old.b), channel("a", old.a)});
            }
            break;
        }
        default:
            if (auto v = json.asDouble()) option.set(v.unwrap());
            break;
    }
}

} // namespace

void loadConfig(Registry& registry, TabLayout& layout) {
    auto const path = configPath();
    auto read = file::readJson(path);
    if (!read) {
        log::info("No readable config, using defaults: {}", read.unwrapErr());
        return;
    }
    matjson::Value const json = read.unwrap();
    auto const& enabled = json["enabled"];
    auto const& keys = json["keys"];
    auto const& options = json["options"];
    for (auto& f : registry.all()) {
        if (f.kind == Kind::Toggle && enabled.contains(f.id)) f.enabled = enabled[f.id].asBool().unwrapOr(f.enabled);
        if (keys.contains(f.id)) f.key = static_cast<int>(keys[f.id].asInt().unwrapOr(f.key));
        for (auto& o : f.options) {
            auto const key = f.id + "/" + o.id;
            if (options.contains(key)) readOption(o, options[key]);
        }
    }
    // Places from an older arrangement of the tabs mean nothing in this one.
    static matjson::Value const none = matjson::Value::object();
    auto const& tabs = json["version"].asInt().unwrapOr(0) == LayoutVersion ? json["tabs"] : none;
    for (auto& tab : layout.tabs) {
        if (!tabs.contains(tab.id)) continue;
        auto const& saved = tabs[tab.id];
        tab.collapsed = saved["collapsed"].asBool().unwrapOr(false);
        auto const x = saved["x"].asDouble(), y = saved["y"].asDouble();
        if (x && y) {
            tab.x = static_cast<float>(x.unwrap());
            tab.y = static_cast<float>(y.unwrap());
            tab.moved = true;
        }
    }
    auto& menu = registry.get("general.menu");
    if (menu.key == 0) menu.key = menu.defaultKey;
}

bool saveConfig(Registry& registry, TabLayout const& layout) {
    auto enabled = matjson::Value::object();
    auto keys = matjson::Value::object();
    auto options = matjson::Value::object();
    for (auto& f : registry.all()) {
        if (f.kind == Kind::Toggle) enabled[f.id] = f.enabled;
        if (f.kind != Kind::Panel) keys[f.id] = f.key;
        for (auto& o : f.options) options[f.id + "/" + o.id] = toJson(o.value);
    }
    auto tabs = matjson::Value::object();
    for (auto& tab : layout.tabs) {
        auto saved = matjson::makeObject({{"collapsed", tab.collapsed}});
        if (tab.moved) {
            saved["x"] = double(tab.x);
            saved["y"] = double(tab.y);
        }
        tabs[tab.id] = saved;
    }
    auto const json = matjson::makeObject({
        {"version", LayoutVersion},
        {"enabled", enabled},
        {"keys", keys},
        {"options", options},
        {"tabs", tabs},
    });
    if (auto written = file::writeStringSafe(configPath(), json.dump()); !written) {
        log::error("Could not save config: {}", written.unwrapErr());
        return false;
    }
    return true;
}

} // namespace metro
