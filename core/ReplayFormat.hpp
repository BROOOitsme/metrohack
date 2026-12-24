#pragma once

#include "core/Replay.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace metro {

/// GDR is the format most bots share. It comes as JSON text or as the same data in binary (MessagePack).
enum class ReplayFormat { MetroHack, GdrJson, Gdr };

/// `firstFrame` is the number the other bot gives the first frame: some count from 0, some from 1.
std::string writeReplay(Replay const& replay, ReplayFormat format, int firstFrame);

/// Recognises every format above, and also reads GDR version 2. Null if the file is damaged or something else.
std::optional<Replay> readReplay(std::string_view bytes, int firstFrame);

} // namespace metro
