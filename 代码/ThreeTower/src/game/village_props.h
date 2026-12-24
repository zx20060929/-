// 村庄收集（宝箱与心之碎片）、序章练习场三件套反应、村庄 NPC 状态与刚体部位位姿纯逻辑。
// 无 GL 依赖；矩阵 delta 均为引擎 Z-up 世界空间左乘矩阵（与 scene.cpp partPoses 约定一致）。
#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace game {

struct ChestRuntime {
    std::string id;
    float openAngleDeg = -105.0f; // 绕铰链轴正方向开合角度（由资产清单给出方向与正负）
    bool opened = false;
    float openProgress = 0.0f;    // 0..1
};

class ChestCollection {
public:
    static constexpr float kOpenAnimSeconds = 0.6f;
    void addChest(const std::string& id, float openAngleDeg = -105.0f);
    bool open(const std::string& id);             // 首次开启返回 true（调用方发放 1 枚心之碎片）
    bool isOpened(const std::string& id) const;
    void restoreOpened(const std::string& id);    // 读档恢复：已开且盖已完全打开
    void tick(float dt);
    float lidAngleDeg(const std::string& id) const; // 当前铰链角（度）
    const std::vector<ChestRuntime>& all() const { return chests_; }

private:
    ChestRuntime* find(const std::string& id);
    const ChestRuntime* find(const std::string& id) const;
    std::vector<ChestRuntime> chests_;
};

class HeartShardWallet {
public:
    int shards = 0;       // 当前未兑换碎片数 0..3（攒满 4 枚即兑换）
    int bonusHearts = 0;  // 已通过碎片额外增加的心数

    // 加 1 枚碎片；若凑满 4 枚自动兑换 +1 颗心并返回 true（用于提示“生命上限提升！”）。
    bool addShard();
    // G7 读档：按「累计获得总数」重建未兑换碎片与额外心数（存档只持久化累计值，避免两处记账不一致）。
    void restoreTotal(int total)
    {
        const int t = total < 0 ? 0 : total;
        bonusHearts = t / 4;
        shards = t % 4;
    }
    int total() const { return bonusHearts * 4 + shards; }
    int maxHpHalf(int baseMaxHalf) const { return baseMaxHalf + bonusHearts * 2; }

private:
};

struct PracticeEvents {
    bool fireStarted = false;      // 木靶刚被点燃（播音效/火星/教程完成 toast）
    bool fireRespawned = false;    // 木靶烧后复原（可再次练习）
    bool windDoneJustNow = false;  // 风车模型进度首次满
    bool waterDoneJustNow = false; // 水桶首次灌满（水花溢出动效）
};

class PracticeYard {
public:
    std::string fireTargetId = "Practice_FireTarget";
    std::string windTargetId = "Practice_WindModel";
    std::string waterTargetId = "Practice_WaterBucket";

    // action 为反应表动作名（火 burn/ignite、风 turn/push、水 adjust_water_level）；charged 区分基础/强化；
    // dtChannel 为持续强化流累计驱动的时间增量（用于按住强化流平滑推进水位/转速）。
    PracticeEvents react(const std::string& targetId, const std::string& action,
                         bool charged, float dtChannel = 0.1f);
    void tick(float dt);

    bool learnedFire() const { return learnedFire_; }
    bool learnedWind() const { return learnedWind_; }
    bool learnedWater() const { return learnedWater_; }
    bool allLearned() const { return learnedFire_ && learnedWind_ && learnedWater_; }
    void restoreLearned(bool fire, bool wind, bool water) { learnedFire_ = fire; learnedWind_ = wind; learnedWater_ = water; }

    bool fireBurning() const { return fireBurnTimer_ > 0.0f; }
    bool fireCharredVisible() const { return fireCharred_ > 0.01f; } // 烧黑/焦痕显隐
    float fireCharIntensity() const { return fireCharred_; }
    float windSpinAngleRad() const { return windSpinAngle_; }
    float windProgress() const { return windProgress_; }
    bool windDone() const { return windDone_; }
    float waterDisplayLevel() const { return waterDisplayLevel_; } // 0..1 平滑显示水位
    bool waterFull() const { return waterDone_; }

private:
    float fireBurnTimer_ = 0.0f;
    float fireRespawnTimer_ = 0.0f; // 从点燃起算 6s 后复原
    float fireCharred_ = 0.0f;
    float windProgress_ = 0.0f;
    float windSpinAngle_ = 0.0f;
    float windSpinSpeed_ = 0.0f;
    bool windDone_ = false;
    float waterLevel_ = 0.0f;
    float waterDisplayLevel_ = 0.0f;
    bool waterDone_ = false;
    bool learnedFire_ = false;
    bool learnedWind_ = false;
    bool learnedWater_ = false;
};

struct NpcPosePivots {
    // 初始（home 姿态）下各关节在世界坐标中的枢轴点（从资产锚点直接读取，无需猜测局部偏移）：
    glm::vec3 neckPivotWorld{0.0f};     // 颈/头铰点（Head/Hat 共用）
    glm::vec3 shoulderLWorld{0.0f};     // 左肩关节
    glm::vec3 shoulderRWorld{0.0f};     // 右肩关节
    bool hasHat = true;
    bool hasLimbs = true;
};

struct NpcPartDelta {
    std::string suffix;            // 追加在 partPrefix 后："Body"/"Head"/"Hat"/"ArmL"/"ArmR"
    glm::mat4 delta{1.0f};
};

class VillageNpcActor {
public:
    std::string id;                // chief / miller / wheelwright / keeper / shepherd / merchant1 ...
    std::string partPrefix;        // 例如 "PART_GP_NPC_Chief_"（后缀 Body/Head/...）
    std::string nameKey;           // texts.json 名字键
    std::string dialogueId;        // 对话 id
    glm::vec3 homeFoot{0.0f};      // 初始脚底世界坐标（来自资产锚点）
    float baseYaw = 0.0f;          // 初始模型朝向 yaw（0 = 朝 -Y，见引擎 forward=(sin,-cos)）
    glm::vec3 currentFoot{0.0f};
    float yaw = 0.0f;              // 当前世界朝向 yaw
    bool active = true;            // 是否显示/可互动（牧羊人与商队初始 false，烽火解放后 true）
    bool smiling = false;          // 村庄有解放时村民笑脸显示
    float walkSpeed = 2.2f;        // 自动迁移时的步速 m/s
    glm::vec3 goalFoot{0.0f};      // 目标脚底位置
    bool relocateRequested = false;
    std::string idleClip = "idle_loop"; // 蒙皮村民待机 clip 名（清单 npcs.*.idleClip，来自 villagers/*.glb）

    static constexpr float kWaveSeconds = 1.6f; // 对话开场挥手（wave，1.7s clip）占用时长

    void configureHome(const glm::vec3& home, float initialYaw);
    void requestMoveTo(const glm::vec3& target, float speed = -1.0f); // 切换目标位置后逐帧平滑走过去
    void snapToGoal();                                              // 读档直接落在目标点
    void triggerTalk(float seconds = 2.5f) {
        if (talkTimer_ <= 0.0f) talkElapsed_ = 0.0f;   // 新一次对话：从挥手 clip 开始
        talkTimer_ = seconds;
    }
    void tick(float dt, const glm::vec3& playerFoot, float facePlayerDist = 5.0f);
    bool moving() const { return moving_; }
    bool isAtGoal(float eps = 0.08f) const;
    float talkRemaining() const { return talkTimer_; }

    // 蒙皮村民（VRoid）当前应播放的 clip：对话开头先播一次 wave → talk_loop；移动 → walk_loop；否则 idleClip。
    // 纯逻辑、无 GL 依赖，供会话切 clip 与 --game-selftest 断言。
    std::string desiredClip() const;

    // 计算各可动件（Body/Head/Hat/ArmL/ArmR）的世界左乘 delta 矩阵列表（旧刚体五部件路径）。
    // 输入关节锚点取“初始 home 姿态下的世界坐标”，函数内部用 root 矩阵把它们变换到当前位置再求局部旋转。
    std::vector<NpcPartDelta> computeDeltas(const NpcPosePivots& piv, float timeSec) const;
    // 角色当前世界前向 (sin(yaw), -cos(yaw), 0) 与解剖学右侧向 (-cos(yaw), -sin(yaw), 0)。
    glm::vec3 forwardDir() const { return glm::vec3(std::sin(yaw), -std::cos(yaw), 0.0f); }
    glm::vec3 rightDir() const { return glm::vec3(-std::cos(yaw), -std::sin(yaw), 0.0f); }

private:
    float talkTimer_ = 0.0f;
    float talkElapsed_ = 0.0f;
    float animPhase_ = 0.0f;
    bool moving_ = false;
};

} // namespace game
