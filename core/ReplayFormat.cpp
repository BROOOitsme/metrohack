#include "core/ReplayFormat.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <utility>
#include <vector>

namespace metro {

namespace {

// --- a value, as both JSON and MessagePack know it ---------------------------

struct Value {
    enum class Kind { Null, Bool, Integer, Real, String, Array, Object };
    Kind kind = Kind::Null;
    double number = 0;              // also holds Bool and Integer; exact up to 2^53
    std::string text;
    std::vector<Value> items;       // of an Array or Object
    std::vector<std::string> names; // of an Object, one per item

    static Value boolean(bool v) { return {Kind::Bool, double(v), {}, {}, {}}; }
    static Value integer(double v) { return {Kind::Integer, v, {}, {}, {}}; }
    static Value real(double v) { return {Kind::Real, v, {}, {}, {}}; }
    static Value string(std::string v) { return {Kind::String, 0, std::move(v), {}, {}}; }
    static Value list(Kind kind) { return {kind, 0, {}, {}, {}}; }

    void set(std::string name, Value value) {
        names.push_back(std::move(name));
        items.push_back(std::move(value));
    }
    Value const* find(std::string_view name) const {
        if (kind != Kind::Object) return nullptr;
        auto const at = std::ranges::find(names, name);
        return at == names.end() ? nullptr : &items[size_t(at - names.begin())];
    }
    bool isNumber() const { return kind == Kind::Bool || kind == Kind::Integer || kind == Kind::Real; }
};
using Kind = Value::Kind;

constexpr int MaxDepth = 32; // files come from strangers

// --- JSON --------------------------------------------------------------------

void appendUtf8(std::string& out, std::uint32_t c) {
    if (c < 0x80) {
        out += char(c);
    } else if (c < 0x800) {
        out += char(0xC0 | (c >> 6));
        out += char(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out += char(0xE0 | (c >> 12));
        out += char(0x80 | ((c >> 6) & 0x3F));
        out += char(0x80 | (c & 0x3F));
    } else {
        out += char(0xF0 | (c >> 18));
        out += char(0x80 | ((c >> 12) & 0x3F));
        out += char(0x80 | ((c >> 6) & 0x3F));
        out += char(0x80 | (c & 0x3F));
    }
}

class JsonReader {
public:
    explicit JsonReader(std::string_view text) : m_text(text) {}

    std::optional<Value> document() {
        Value value;
        if (!read(value, 0)) return std::nullopt;
        skipSpace();
        if (m_at != m_text.size()) return std::nullopt;
        return value;
    }

private:
    void skipSpace() {
        while (m_at < m_text.size() && std::string_view(" \t\r\n").contains(m_text[m_at])) ++m_at;
    }
    bool take(char c) {
        skipSpace();
        if (m_at >= m_text.size() || m_text[m_at] != c) return false;
        ++m_at;
        return true;
    }
    bool word(std::string_view w) {
        if (!m_text.substr(m_at).starts_with(w)) return false;
        m_at += w.size();
        return true;
    }

    bool read(Value& out, int depth) {
        skipSpace();
        if (m_at >= m_text.size() || depth > MaxDepth) return false;
        switch (m_text[m_at]) {
            case '{': return object(out, depth);
            case '[': return array(out, depth);
            case '"': out.kind = Kind::String; return string(out.text);
            case 't': out = Value::boolean(true); return word("true");
            case 'f': out = Value::boolean(false); return word("false");
            case 'n': out = {}; return word("null");
            default: return number(out);
        }
    }
    bool object(Value& out, int depth) {
        out.kind = Kind::Object;
        ++m_at;
        if (take('}')) return true;
        do {
            std::string name;
            skipSpace();
            if (m_at >= m_text.size() || m_text[m_at] != '"' || !string(name) || !take(':')) return false;
            Value value;
            if (!read(value, depth + 1)) return false;
            out.set(std::move(name), std::move(value));
        } while (take(','));
        return take('}');
    }
    bool array(Value& out, int depth) {
        out.kind = Kind::Array;
        ++m_at;
        if (take(']')) return true;
        do {
            if (!read(out.items.emplace_back(), depth + 1)) return false;
        } while (take(','));
        return take(']');
    }
    bool number(Value& out) {
        auto const* begin = m_text.data() + m_at;
        auto const [end, error] = std::from_chars(begin, m_text.data() + m_text.size(), out.number);
        if (error != std::errc{} || end == begin) return false;
        bool const whole = std::string_view(begin, size_t(end - begin)).find_first_of(".eE") == std::string_view::npos;
        out.kind = whole ? Kind::Integer : Kind::Real;
        m_at += size_t(end - begin);
        return true;
    }
    bool hex4(std::uint32_t& out) {
        if (m_text.size() - m_at < 4) return false;
        auto const* begin = m_text.data() + m_at;
        auto const [end, error] = std::from_chars(begin, begin + 4, out, 16);
        m_at += 4;
        return error == std::errc{} && end == begin + 4;
    }
    bool string(std::string& out) {
        ++m_at;
        while (m_at < m_text.size()) {
            char const c = m_text[m_at++];
            if (c == '"') return true;
            if (c != '\\') {
                out += c;
                continue;
            }
            if (m_at >= m_text.size()) return false;
            switch (char const escaped = m_text[m_at++]) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    std::uint32_t code = 0, low = 0;
                    if (!hex4(code)) return false;
                    if (code >= 0xD800 && code < 0xDC00) { // half of a pair
                        if (!word("\\u") || !hex4(low) || low < 0xDC00 || low > 0xDFFF) return false;
                        code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                    }
                    appendUtf8(out, code);
                    break;
                }
                default: out += escaped; // the quote, the slashes
            }
        }
        return false;
    }

    std::string_view m_text;
    size_t m_at = 0;
};

void writeJsonString(std::string& out, std::string_view text) {
    out += '"';
    for (char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 32) {
            char escaped[8];
            std::snprintf(escaped, sizeof escaped, "\\u%04x", unsigned(c));
            out += escaped;
        } else {
            out += c;
        }
    }
    out += '"';
}

void writeJson(std::string& out, Value const& value) {
    char digits[32];
    switch (value.kind) {
        case Kind::Null: out += "null"; break;
        case Kind::Bool: out += value.number != 0 ? "true" : "false"; break;
        case Kind::Integer:
            out.append(digits, std::to_chars(digits, digits + sizeof digits, std::int64_t(value.number)).ptr);
            break;
        case Kind::Real: {
            std::string_view const text(digits, std::to_chars(digits, digits + sizeof digits, value.number).ptr);
            out += text;
            if (text.find_first_of(".eE") == text.npos) out += ".0";
            break;
        }
        case Kind::String: writeJsonString(out, value.text); break;
        case Kind::Array:
        case Kind::Object: {
            bool const object = value.kind == Kind::Object;
            out += object ? '{' : '[';
            for (size_t i = 0; i < value.items.size(); ++i) {
                if (i) out += ',';
                if (object) {
                    writeJsonString(out, value.names[i]);
                    out += ':';
                }
                writeJson(out, value.items[i]);
            }
            out += object ? '}' : ']';
        }
    }
}

// --- bytes -------------------------------------------------------------------

class ByteReader {
public:
    explicit ByteReader(std::string_view bytes) : m_bytes(bytes) {}

    bool atEnd() const { return m_at == m_bytes.size(); }
    size_t left() const { return m_bytes.size() - m_at; }

    bool byte(std::uint8_t& out) {
        if (atEnd()) return false;
        out = std::uint8_t(m_bytes[m_at++]);
        return true;
    }
    bool bigEndian(int size, std::uint64_t& out) {
        if (left() < size_t(size)) return false;
        out = 0;
        for (int i = 0; i < size; ++i) out = (out << 8) | std::uint8_t(m_bytes[m_at++]);
        return true;
    }
    bool text(std::uint64_t size, std::string& out) {
        if (left() < size) return false;
        out = m_bytes.substr(m_at, size_t(size));
        m_at += size_t(size);
        return true;
    }
    /// Seven bits per byte, the lowest first.
    bool varint(std::uint64_t& out) {
        out = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            std::uint8_t b = 0;
            if (!byte(b)) return false;
            out |= std::uint64_t(b & 0x7F) << shift;
            if (!(b & 0x80)) return true;
        }
        return false;
    }

private:
    std::string_view m_bytes;
    size_t m_at = 0;
};

// --- MessagePack -------------------------------------------------------------

bool readPack(ByteReader& in, Value& out, int depth) {
    std::uint8_t tag = 0;
    std::uint64_t n = 0;
    if (depth > MaxDepth || !in.byte(tag)) return false;

    auto text = [&](std::uint64_t size) { out.kind = Kind::String; return in.text(size, out.text); };
    auto list = [&](Kind kind, std::uint64_t count) {
        if (count > in.left()) return false; // each item takes at least a byte
        out.kind = kind;
        for (std::uint64_t i = 0; i < count; ++i) {
            if (kind == Kind::Object) {
                Value name;
                if (!readPack(in, name, depth + 1) || name.kind != Kind::String) return false;
                out.names.push_back(std::move(name.text));
            }
            if (!readPack(in, out.items.emplace_back(), depth + 1)) return false;
        }
        return true;
    };
    auto number = [&](Kind kind, double v) { out.kind = kind; out.number = v; return true; };

    if (tag < 0x80) return number(Kind::Integer, tag);
    if (tag < 0x90) return list(Kind::Object, tag & 0x0F);
    if (tag < 0xA0) return list(Kind::Array, tag & 0x0F);
    if (tag < 0xC0) return text(tag & 0x1F);
    if (tag >= 0xE0) return number(Kind::Integer, std::int8_t(tag));
    switch (tag) {
        case 0xC0: return true;
        case 0xC2: return number(Kind::Bool, 0);
        case 0xC3: return number(Kind::Bool, 1);
        case 0xC4: case 0xC5: case 0xC6: return in.bigEndian(1 << (tag - 0xC4), n) && text(n); // raw bytes
        case 0xCA: return in.bigEndian(4, n) && number(Kind::Real, std::bit_cast<float>(std::uint32_t(n)));
        case 0xCB: return in.bigEndian(8, n) && number(Kind::Real, std::bit_cast<double>(n));
        case 0xCC: case 0xCD: case 0xCE: case 0xCF:
            return in.bigEndian(1 << (tag - 0xCC), n) && number(Kind::Integer, double(n));
        case 0xD0: return in.bigEndian(1, n) && number(Kind::Integer, std::int8_t(n));
        case 0xD1: return in.bigEndian(2, n) && number(Kind::Integer, std::int16_t(n));
        case 0xD2: return in.bigEndian(4, n) && number(Kind::Integer, std::int32_t(n));
        case 0xD3: return in.bigEndian(8, n) && number(Kind::Integer, double(std::int64_t(n)));
        case 0xD9: case 0xDA: case 0xDB: return in.bigEndian(1 << (tag - 0xD9), n) && text(n);
        case 0xDC: case 0xDD: return in.bigEndian(2 << (tag - 0xDC), n) && list(Kind::Array, n);
        case 0xDE: case 0xDF: return in.bigEndian(2 << (tag - 0xDE), n) && list(Kind::Object, n);
        default: return false; // extension types: no replay uses them
    }
}

void appendBigEndian(std::string& out, int size, std::uint64_t v) {
    for (int i = size - 1; i >= 0; --i) out += char(v >> (i * 8));
}

/// The tag and size of a text or list: short sizes fit into the tag itself.
void writePackSize(std::string& out, size_t size, int shortTag, size_t shortLimit, int tag16) {
    if (size < shortLimit) {
        out += char(shortTag | int(size));
    } else if (size <= 0xFFFF) {
        out += char(tag16);
        appendBigEndian(out, 2, size);
    } else {
        out += char(tag16 + 1);
        appendBigEndian(out, 4, size);
    }
}

void writePack(std::string& out, Value const& value) {
    auto text = [&](std::string const& s) {
        writePackSize(out, s.size(), 0xA0, 32, 0xDA);
        out += s;
    };
    switch (value.kind) {
        case Kind::Null: out += char(0xC0); break;
        case Kind::Bool: out += char(value.number != 0 ? 0xC3 : 0xC2); break;
        case Kind::Integer:
            if (value.number < 0) {
                out += char(0xD3);
                appendBigEndian(out, 8, std::uint64_t(std::int64_t(value.number)));
            } else if (value.number < 0x80) {
                out += char(value.number);
            } else if (value.number <= 0xFFFFFFFF) {
                out += char(0xCE);
                appendBigEndian(out, 4, std::uint64_t(value.number));
            } else {
                out += char(0xCF);
                appendBigEndian(out, 8, std::uint64_t(value.number));
            }
            break;
        case Kind::Real:
            out += char(0xCB);
            appendBigEndian(out, 8, std::bit_cast<std::uint64_t>(value.number));
            break;
        case Kind::String: text(value.text); break;
        case Kind::Array:
            writePackSize(out, value.items.size(), 0x90, 16, 0xDC);
            for (auto const& item : value.items) writePack(out, item);
            break;
        case Kind::Object:
            writePackSize(out, value.items.size(), 0x80, 16, 0xDE);
            for (size_t i = 0; i < value.items.size(); ++i) {
                text(value.names[i]);
                writePack(out, value.items[i]);
            }
            break;
    }
}

// --- GDR ---------------------------------------------------------------------

constexpr std::uint64_t PerFrame = Replay::PerFrame;
constexpr std::uint64_t MaxFrame = std::uint64_t(1) << 40;

// Our own additions. Other bots skip names they do not know.
constexpr char const* FirstFrameName = "metrohack_first_frame";
constexpr char const* SeedName = "metrohack_seed";
constexpr char const* PartName = "metrohack_part"; ///< where inside the frame, if not at its start

Value describe(Replay const& replay, int firstFrame) {
    // Some readers want the seed to fit a signed 32-bit number.
    std::uint64_t const seed = replay.seed & 0x7FFFFFFF;
    std::uint64_t const last = replay.empty() ? 0 : replay.inputs().back().step / PerFrame;

    auto bot = Value::list(Kind::Object);
    bot.set("name", Value::string("MetroHack"));
    bot.set("version", Value::string("1"));
    auto level = Value::list(Kind::Object);
    level.set("id", Value::integer(replay.levelID));
    level.set("name", Value::string(replay.level));

    auto root = Value::list(Kind::Object);
    root.set("gameVersion", Value::real(2.2091));
    root.set("description", Value::string(""));
    root.set("version", Value::real(1));
    root.set("duration", Value::real(double(last) / replay.rate));
    root.set("bot", std::move(bot));
    root.set("level", std::move(level));
    root.set("author", Value::string(""));
    root.set("seed", Value::integer(double(seed)));
    root.set("coins", Value::integer(0));
    root.set("ldm", Value::boolean(false));
    root.set("framerate", Value::real(replay.rate));
    root.set(FirstFrameName, Value::integer(firstFrame));
    if (seed != replay.seed) root.set(SeedName, Value::string(std::to_string(replay.seed)));

    auto inputs = Value::list(Kind::Array);
    for (auto const& i : replay.inputs()) {
        auto input = Value::list(Kind::Object);
        input.set("frame", Value::integer(double(i.step / PerFrame) + firstFrame));
        input.set("btn", Value::integer(i.button));
        input.set("2p", Value::boolean(i.player2));
        input.set("down", Value::boolean(i.down));
        if (i.step % PerFrame) input.set(PartName, Value::integer(double(i.step % PerFrame)));
        inputs.items.push_back(std::move(input));
    }
    root.set("inputs", std::move(inputs));
    return root;
}

/// Collects inputs numbered in another bot's frames.
class Importer {
public:
    Importer(double framerate, int firstFrame) : m_first(firstFrame) {
        // Physics TPS starts at 240. Anything else is from an older game, so only the timing can be kept.
        bool const known = framerate >= 240 && framerate <= 1920 && framerate == std::floor(framerate);
        replay.rate = known ? int(framerate) : 240;
        m_scale = known || !(framerate > 0) || !std::isfinite(framerate) ? 1 : 240 / framerate;
    }

    bool add(double frame, double button, bool down, bool player2, double part = 0) {
        if (!(frame >= 0) || frame > double(MaxFrame) || !(button >= 1 && button <= 3)) return false;
        double const own = std::max(0.0, std::round((frame - m_first) * m_scale));
        if (!(part >= 0 && part < double(PerFrame))) part = 0;
        m_inputs.push_back({std::uint64_t(own) * PerFrame + std::uint64_t(part), int(button), down, player2});
        return true;
    }

    Replay finish() {
        std::ranges::stable_sort(m_inputs, {}, &ReplayInput::step);
        for (auto const& input : m_inputs) replay.add(input);
        return std::move(replay);
    }

    Replay replay;

private:
    std::vector<ReplayInput> m_inputs;
    double m_scale = 1;
    int m_first = 0;
};

std::optional<Replay> fromGdr(Value const& root, int firstFrame) {
    auto const* inputs = root.find("inputs");
    if (!inputs || inputs->kind != Kind::Array) return std::nullopt;

    auto number = [](Value const& from, char const* name, double fallback) {
        auto const* v = from.find(name);
        return v && v->isNumber() ? v->number : fallback;
    };
    Importer importer(number(root, "framerate", 240), int(std::clamp(number(root, FirstFrameName, firstFrame), 0.0, 100.0)));
    if (auto const* level = root.find("level")) {
        importer.replay.levelID = int(std::clamp(number(*level, "id", 0), 0.0, 2147483647.0));
        if (auto const* name = level->find("name")) importer.replay.level = name->text;
    }
    importer.replay.seed = std::uint64_t(std::clamp(number(root, "seed", 0), 0.0, 4294967295.0));
    if (auto const* seed = root.find(SeedName)) {
        std::from_chars(seed->text.data(), seed->text.data() + seed->text.size(), importer.replay.seed);
    }
    for (auto const& i : inputs->items) {
        if (!importer.add(number(i, "frame", -1), number(i, "btn", 1), number(i, "down", 0) != 0,
                          number(i, "2p", 0) != 0, number(i, PartName, 0))) return std::nullopt;
    }
    return importer.finish();
}

std::optional<Replay> fromGdr2(std::string_view bytes, int firstFrame) {
    ByteReader in(bytes.substr(3));
    std::uint64_t n = 0, seed = 0, platformer = 0, levelID = 0, player1Inputs = 0, raw = 0;
    std::string tag, skipped, level;
    auto number = [&](std::uint64_t& out) { return in.varint(out); };
    auto text = [&](std::string& out) { return in.varint(n) && in.text(n, out); };

    if (!number(n) || !text(tag) || !text(skipped) || !text(skipped)) return std::nullopt; // version, author, description
    if (!in.bigEndian(4, n) || !number(n) || !in.bigEndian(8, raw)) return std::nullopt;   // duration, game version, rate
    if (!number(seed) || !number(n) || !number(n) || !number(platformer)) return std::nullopt; // coins, low detail
    if (!text(skipped) || !number(n) || !number(levelID) || !text(level)) return std::nullopt; // bot name, bot version
    if (!text(skipped) || !number(n) || n > in.left()) return std::nullopt;                // additions, deaths
    for (std::uint64_t i = 0, death = 0; i < n; ++i) {
        if (!number(death)) return std::nullopt;
    }
    if (!number(n) || !number(player1Inputs)) return std::nullopt;

    Importer importer(std::bit_cast<double>(raw), firstFrame);
    importer.replay.level = std::move(level);
    importer.replay.levelID = int(std::min<std::uint64_t>(levelID, 2147483647));
    importer.replay.seed = seed;
    std::uint64_t frame = 0;
    for (std::uint64_t i = 0; !in.atEnd(); ++i) {
        std::uint64_t packed = 0;
        if (!number(packed) || (!tag.empty() && !text(skipped))) return std::nullopt;
        if (i == player1Inputs) frame = 0; // player 2 counts from the start again
        frame += packed >> (platformer ? 3 : 1);
        if (!importer.add(double(frame), platformer ? double((packed >> 1) & 3) : 1, packed & 1, i >= player1Inputs)) {
            return std::nullopt;
        }
    }
    return importer.finish();
}

} // namespace

std::string writeReplay(Replay const& replay, ReplayFormat format, int firstFrame) {
    if (format == ReplayFormat::MetroHack) return replay.serialize();
    std::string out;
    if (format == ReplayFormat::GdrJson) writeJson(out, describe(replay, firstFrame));
    else writePack(out, describe(replay, firstFrame));
    return out;
}

std::optional<Replay> readReplay(std::string_view bytes, int firstFrame) {
    if (bytes.starts_with("metrohack-replay")) return Replay::parse(bytes);
    if (bytes.starts_with("GDR")) return fromGdr2(bytes, firstFrame);
    if (auto const start = bytes.find_first_not_of(" \t\r\n"); start != bytes.npos && bytes[start] == '{') {
        auto const root = JsonReader(bytes).document();
        return root ? fromGdr(*root, firstFrame) : std::nullopt;
    }
    ByteReader in(bytes);
    Value root;
    return readPack(in, root, 0) ? fromGdr(root, firstFrame) : std::nullopt;
}

} // namespace metro
