// Data-driven spell and elemental reaction definitions (M2 foundation).
#pragma once

#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace game {

enum class Element : unsigned char { Wind = 0, Water = 1, Fire = 2 };
enum class CastTier : unsigned char { Basic = 0, Charged = 1 };

const char* elementName(Element element);
bool parseElement(const std::string& name, Element& out);

struct SpellCastDef {
    std::string trigger;
    std::string requiresOrb;
    float cooldown = 0.0f;
    float range = 0.0f;
    bool hasDamage = false;
    float damage = 0.0f;
    float chargeTime = 0.0f;
    float activeDuration = 0.0f;
    float tickInterval = 0.0f;
    std::string form;
    std::string trajectory;
    bool areaEffect = false;
    bool continuous = false;
    std::string appliesStatus;
    std::vector<std::string> effects;
    // M2 扩展：基础投射物参数（basic）与强化通道参数（charged）。
    float projectileSpeed = 0.0f;   // basic 弹速 m/s
    float projectileRadius = 0.0f;  // basic 弹体半径 m
    float impactRadius = 0.0f;      // basic 命中溅射半径 m
    float coneAngleDeg = 0.0f;      // charged 通道锥角（度）
    bool hasDamagePerTick = false;
    float damagePerTick = 0.0f;     // charged 每 tick 伤害（派生 = damagePerSecond * tickInterval）
    // §5.1 脱手法术场参数（charged）
    float maxOverhold = 1.5f;
    float fieldDuration = 5.0f;
    float fieldRadius = 3.0f;
    float fieldHeight = 5.0f;
    float damagePerSecond = 1.4f;
    float discreteAimConeDeg = 3.0f;
    // P4：仅基础弹体自动追踪参数（spells.json basic 必填）。
    bool homing = false;
    float homingTurnRadPerSec = 0.0f;
    float homingConeDeg = 0.0f;
};

struct SpellDef {
    std::string id;
    std::string name;
    std::string orb;
    SpellCastDef basic;
    SpellCastDef charged;
};

struct ElementStatusDef {
    std::string id;
    Element element = Element::Wind;
    std::string name;
    float duration = 0.0f;
    float slowPercent = 0.0f;
    float damagePerSecond = 0.0f;
    std::string blockedByStatus;
    bool stagger = false;
    bool breaksShield = false;
    bool knockbackLight = false;
    bool blocksIgnite = false;
    bool extinguishesBurning = false;
};

struct ReactionDef {
    std::string id;
    std::string name;
    // Indexed by Element (Wind, Water, Fire), then CastTier (Basic, Charged).
    std::array<std::array<std::string, 2>, 3> actions;
    bool hasConstraints = false;
    struct ReactionConstraints {
        bool wetBlocksIgnite = false;
        bool thickVariantRequiresChargedFire = false;
    };
    ReactionConstraints constraints;

    const std::string& action(Element element, CastTier tier) const;
};

struct ComboDef {
    std::string id;
    std::array<Element, 2> elements{Element::Wind, Element::Fire};
    std::string rule;
    std::string direction;
    std::vector<std::string> effects;
    bool hasBurnDuration = false;
    float burnDuration = 0.0f;
    bool hasSpreadInterval = false;
    float spreadInterval = 0.0f;
    // 敌人身上的元素连携（M6 手感增强）：水火蒸发额外伤害 / 风助火势灼烧扩散半径。
    bool hasBonusDamage = false;
    float bonusDamage = 0.0f;
    bool hasSpreadRadius = false;
    float spreadRadius = 0.0f;
};

// Parses and validates spells.json + reactions.json. Runtime casting is added in a later M2 step.
class MagicData {
public:
    bool load(const std::filesystem::path& dataDir, std::string& error);

    const std::vector<SpellDef>& spells() const { return spells_; }
    const std::vector<ElementStatusDef>& statuses() const { return statuses_; }
    const std::vector<ReactionDef>& reactions() const { return reactions_; }
    const std::vector<ComboDef>& combos() const { return combos_; }
    const std::vector<std::string>& actionVocabulary() const { return actionVocabulary_; }

    const SpellDef* findSpell(const std::string& id) const;
    const ElementStatusDef* findStatus(const std::string& id) const;
    const ReactionDef* findReaction(const std::string& id) const;

private:
    bool loadInternal(const std::filesystem::path& dataDir, std::string& error);

    std::vector<SpellDef> spells_;
    std::vector<ElementStatusDef> statuses_;
    std::vector<ReactionDef> reactions_;
    std::vector<ComboDef> combos_;
    std::vector<std::string> actionVocabulary_;
};

} // namespace game
