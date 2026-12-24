#include "core/Replay.hpp"

#include <algorithm>
#include <sstream>

namespace metro {

namespace {
constexpr char const* Header = "metrohack-replay 1";
}

void Replay::clear() {
    m_inputs.clear();
    m_next = 0;
}

void Replay::cut(std::uint64_t step, HeldButtons const& held) {
    std::erase_if(m_inputs, [&](ReplayInput const& i) { return i.step >= step; });
    HeldButtons recorded{};
    for (auto const& i : m_inputs) recorded[i.player2][size_t(i.button)] = i.down;
    for (int player = 0; player < 2; ++player) {
        for (int button = 1; button <= 3; ++button) {
            bool const now = held[size_t(player)][size_t(button)];
            if (recorded[size_t(player)][size_t(button)] != now) add({step, button, now, player == 1});
        }
    }
}

ReplayInput const* Replay::next(std::uint64_t step) {
    if (finished() || m_inputs[m_next].step > step) return nullptr;
    return &m_inputs[m_next++];
}

HeldButtons Replay::seek(std::uint64_t step) {
    HeldButtons held{};
    m_next = 0;
    while (!finished() && m_inputs[m_next].step < step) {
        auto const& i = m_inputs[m_next++];
        held[i.player2][size_t(i.button)] = i.down;
    }
    return held;
}

// A header, "level" (id, then name), "seed", sometimes "rate", then one line per input: step, button, down, player2.
std::string Replay::serialize() const {
    std::string name = level;
    std::ranges::replace_if(name, [](char c) { return c == '\n' || c == '\r'; }, ' ');
    std::ostringstream out;
    out << Header << "\nlevel " << levelID << ' ' << name << "\nseed " << seed << "\n";
    if (rate != 240) out << "rate " << rate << "\n"; // versions before Physics TPS do not know this line
    for (auto const& i : m_inputs) out << i.step << ' ' << i.button << ' ' << i.down << ' ' << i.player2 << '\n';
    return out.str();
}

std::optional<Replay> Replay::parse(std::string_view text) {
    std::istringstream in{std::string(text)};
    std::string line, word;
    auto nextLine = [&] {
        if (!std::getline(in, line)) return false;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        return true;
    };
    Replay replay;
    if (!nextLine() || line != Header) return std::nullopt;
    if (!nextLine()) return std::nullopt;
    {
        std::istringstream fields(line);
        if (!(fields >> word >> replay.levelID) || word != "level") return std::nullopt;
        fields.get();
        std::getline(fields, replay.level);
    }
    if (!nextLine()) return std::nullopt;
    {
        std::istringstream fields(line);
        if (!(fields >> word >> replay.seed) || word != "seed") return std::nullopt;
    }
    while (nextLine()) {
        if (line.empty()) continue;
        std::istringstream fields(line);
        if (line.starts_with("rate ") && replay.m_inputs.empty()) {
            if (!(fields >> word >> replay.rate) || replay.rate < 1) return std::nullopt;
            continue;
        }
        ReplayInput i;
        if (!(fields >> i.step >> i.button >> i.down >> i.player2) || i.button < 1 || i.button > 3) return std::nullopt;
        if (!replay.m_inputs.empty() && i.step < replay.m_inputs.back().step) return std::nullopt;
        replay.m_inputs.push_back(i);
    }
    return replay;
}

std::string safeFileName(std::string_view name) {
    std::string out;
    for (char c : name) {
        bool const bad = static_cast<unsigned char>(c) < 32 || std::string_view("<>:\"/\\|?*").contains(c);
        out += bad ? '_' : c;
    }
    // Windows drops trailing dots and spaces, and a leading dot would hide the file.
    while (!out.empty() && (out.back() == '.' || out.back() == ' ')) out.pop_back();
    while (!out.empty() && (out.front() == '.' || out.front() == ' ')) out.erase(out.begin());
    if (out.size() > 80) {
        size_t end = 80;
        while ((static_cast<unsigned char>(out[end]) & 0xC0) == 0x80) --end; // not inside a UTF-8 character
        out.resize(end);
    }
    return out.empty() ? "replay" : out;
}

} // namespace metro
