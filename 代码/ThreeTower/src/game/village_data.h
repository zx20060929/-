// 独立玩法道具包清单（资源/模型/Gameplay/manifest.json）的 village / s1 两段数据层（M6 村庄恢复）。
// 只负责「解析 + 结构校验 + 节点/锚点引用校验」，无 GL、无 scene 加载依赖，供 GameSession
// 驱动村庄恢复终态、宝箱收集与 NPC 动画。
// 坐标约定：清单内所有坐标已是引擎 Z-up 世界坐标（米），本模块原样透传，不做任何轴变换。
#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace game {

struct VillageHouseDef { std::string id, node; glm::vec2 center{0.0f}; float yaw = 0.0f; };
struct VillageNpcDef {
    std::string id, nameKey, partPrefix, smileNode;
    // 蒙皮村民（VRoid，P3）：model 为 glb 文件名（相对 资源/模型/Gameplay/villagers/），idleClip 为待机 clip。
    // model 为空时走旧刚体五部件路径（partPrefix + 颈 / 肩锚点）。
    std::string model, idleClip;
    std::string footAnchor, neckAnchor, shoulderLAnchor, shoulderRAnchor;
    glm::vec3 foot{0.0f}, neck{0.0f}, shoulderL{0.0f}, shoulderR{0.0f};
    float yaw = 0.0f;
};
struct VillageChestDef {
    std::string id, baseNode, lidNode, shardNode, anchor, hingeAnchor;
    glm::vec3 base{0.0f}, hinge{0.0f}, axis{0.0f, 1.0f, 0.0f}, shardBase{0.0f}, interactPos{0.0f};
    float openAngleRad = 1.92f;
};
struct VillageTerraceDef {
    std::string waterNode, dryNode, greenNode, baseNode;
    std::string anchor;            // 可选：台地锚点名（引擎侧据此取世界坐标并按地形抬升）
    float waterLowOffset = -0.28f;
};
struct VillageIgnitableDef { std::string id, type, node; glm::vec3 position{0.0f}; float radius = 1.0f; };
// P4：烽火塔解放后出现的蒙皮羊（majo ani_sheep，动画由引擎 SkinnedInstance 播放）。
struct VillageSheepDef { std::string model; glm::vec3 position{0.0f}; float yaw = 0.0f; };
struct VillagePracticeDef {
    std::string fireAnchor, windAnchor, waterAnchor, fireNode, bladesNode, bladesHubAnchor, waterSurfaceNode;
    glm::vec3 bladesAxis{0.0f, 1.0f, 0.0f};
    float waterRiseMeters = 0.0f;
};
struct VillageS1Def {
    std::string thickVineNode, thickVineAnchor, thickVineColPart;
    glm::vec3 chestAlcovePos{0.0f};
    bool hasChestAlcove = false;
};

class VillageAssetData {
public:
    // 解析 manifest.json 的 village / s1 段；任何缺字段/类型不符/数组长度不符/数值非有限都返回 false 并写 error。
    bool load(const std::filesystem::path& manifestPath, std::string& error);
    // 校验清单引用的节点名/锚点名在真实 GLB 扫描结果中存在；nodeExists / anchorExists 返回是否存在。
    // 第一条失败写形如 "village_data: chest chest_1 lidNode 'PART_...' missing" 的 error 并返回 false。
    bool validate(const std::function<bool(const std::string&)>& nodeExists,
                  const std::function<bool(const std::string&)>& anchorExists, std::string& error) const;
    const VillageChestDef* findChest(const std::string& id) const;
    const VillageNpcDef* findNpc(const std::string& id) const;
    bool loaded() const { return loaded_; }
    float interactRadius = 2.2f;      // manifest village.interactRadius（缺省 2.2）
    std::vector<VillageHouseDef> houses;
    std::vector<VillageNpcDef> npcs;
    std::vector<VillageChestDef> chests;
    std::vector<VillageTerraceDef> terraces;
    std::vector<VillageIgnitableDef> ignitables;
    std::vector<std::string> flourBreadNodes, beaconReliefNodes, beaconReliefNpcIds, signpostNodes, flagNodes;
    std::vector<VillageSheepDef> sheep;
    VillagePracticeDef practice;
    VillageS1Def s1;

private:
    bool loaded_ = false;
};

} // namespace game
