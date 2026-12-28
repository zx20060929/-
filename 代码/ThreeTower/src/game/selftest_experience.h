// 72h 体验优化自检入口：汇总各新模块纯逻辑测试与 P0/集成回归断言（命名前缀 EXP/*）。
#pragma once

#include <filesystem>
#include <functional>
#include <string>

namespace game {

// check(ok, group, name)：由 runSelfTest 的 Checker 适配。
void runExperienceSelfTests(const std::function<void(bool, const std::string&, const std::string&)>& check,
                            const std::filesystem::path& assetRoot);

} // namespace game
