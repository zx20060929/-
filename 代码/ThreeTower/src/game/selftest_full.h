// 全量玩法新增纯逻辑自检集合入口（由 game::runSelfTest 尾部统一调用）。
// 各模块自检彼此独立计数，返回失败数，详细失败信息由调用方输出或回调收集。
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace game {

// 当前已覆盖：environment（污染补间/风场/昼夜/天气/表面区）、fire_grid（四态/蔓延/湿阻/雨灭）、
// corrupt_fog（强化风吹散/渐隐/场景过滤/读档恢复）、prop_anim 枢轴矩阵。
// 后续里程碑继续往 runFullDesignSelftests 内追加 G4/G5/G7 等纯逻辑测试。
int runFullDesignSelftests(const std::filesystem::path& dataDir, std::vector<std::string>& failures,
                           int& totalChecksOut);

} // namespace game
