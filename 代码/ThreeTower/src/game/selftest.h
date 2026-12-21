#pragma once

#include <filesystem>

namespace game {

// Headless gameplay self-test (no window / GL). assetRoot is the repository root containing 资源/.
int runSelfTest(const std::filesystem::path& terrainMetaPath, const std::filesystem::path& assetRoot);

} // namespace game
