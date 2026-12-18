// Headless gameplay self-test (no window / GL): terrain loading + player controller behaviour.
#pragma once

#include <filesystem>

namespace game {

// Returns the number of failed checks (0 = pass).
int runSelfTest(const std::filesystem::path& terrainMetaPath);

} // namespace game
