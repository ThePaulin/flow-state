#pragma once
#include "Core/Session.h"
#include <cstddef>
#include <span>
namespace voice_midi {
inline constexpr std::size_t maxStateBytes = 8 * 1024 * 1024;
std::vector<std::byte> encodeSession(const Session&);
std::optional<Session> decodeSession(std::span<const std::byte>);
}
