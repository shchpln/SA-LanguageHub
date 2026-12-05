#pragma once

#include <filesystem>
#include <iosfwd>

// Select an immutable set of audio overrides for the current game session.
void InstallVoicePack(const std::filesystem::path& gameRoot,
                      const std::filesystem::path& packageAudio, std::ostream& log);
