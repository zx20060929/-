#include "combat_data.h"

#include "json.h"

#include <cmath>
#include <limits>
#include <unordered_set>
#include <utility>

namespace game {

namespace {

bool readJson(const std::filesystem::path& path, const char* label, json::Value& out,
              std::string& error)
{
    if (!json::parseFile(path, out, error)) {
        error = std::string(label) + ": " + error;
        return false;
    }
    return true;
}

bool validateHeader(const json::Value& root, const char* expectedId, const char* file,
                    std::string& error)
{
    if (!root.isObject()) {
        error = std::string(file) + ": root must be an object";
        return false;
    }
    const json::Value* version = root.find("schema_version");
    if (!version || !version->isNumber() || std::fabs(version->number - 1.0) > 1.0e-6) {
        error = std::string(file) + ": schema_version must be 1";
        return false;
    }
    const json::Value* id = root.find("id");
    if (!id || !id->isString() || id->string != expectedId) {
        error = std::string(file) + ": id must be '" + expectedId + "'";
        return false;
    }
    const json::Value* units = root.find("units");
    if (units && !units->isObject()) {
        error = std::string(file) + ": 'units' must be an object";
        return false;
    }
    return true;
}

bool readString(const json::Value& obj, const char* key, std::string& out, bool required,
                std::string& error, const std::string& ctx)
{
    const json::Value* value = obj.find(key);
    if (!value) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!value->isString()) {
        error = ctx + ": '" + key + "' must be a string";
        return false;
    }
    out = value->string;
    if (required && out.empty()) {
        error = ctx + ": '" + key + "' must not be empty";
        return false;
    }
    return true;
}

bool readNumber(const json::Value& obj, const char* key, float& out, bool required,
                std::string& error, const std::string& ctx)
{
    const json::Value* value = obj.find(key);
    if (!value) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!value->isNumber()) {
        error = ctx + ": '" + key + "' must be a number";
        return false;
    }
    out = static_cast<float>(value->number);
    if (!std::isfinite(out)) {
        error = ctx + ": '" + key + "' must be a finite float";
        return false;
    }
    return true;
}

bool readPositive(const json::Value& obj, const char* key, float& out, bool required,
                  std::string& error, const std::string& ctx)
{
    if (!readNumber(obj, key, out, required, error, ctx)) return false;
    if (out <= 0.0f) {
        error = ctx + ": '" + key + "' must be positive";
        return false;
    }
    return true;
}

bool readInt(const json::Value& obj, const char* key, int& out, bool required,
             std::string& error, const std::string& ctx)
{
    const json::Value* value = obj.find(key);
    if (!value) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!value->isNumber()) {
        error = ctx + ": '" + key + "' must be an integer";
        return false;
    }
    const double number = value->number;
    if (!std::isfinite(number) || std::floor(number) != number ||
        number < static_cast<double>(std::numeric_limits<int>::min()) ||
        number > static_cast<double>(std::numeric_limits<int>::max())) {
        error = ctx + ": '" + key + "' must be an integer";
        return false;
    }
    out = static_cast<int>(number);
    return true;
}

bool readBool(const json::Value& obj, const char* key, bool& out, bool required,
              std::string& error, const std::string& ctx)
{
    const json::Value* value = obj.find(key);
    if (!value) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!value->isBool()) {
        error = ctx + ": '" + key + "' must be a boolean";
        return false;
    }
    out = value->boolean;
    return true;
}

} // namespace

bool CombatData::load(const std::filesystem::path& dataDir, const MagicData& magic, std::string& error)
{
    error.clear();
    CombatData candidate;
    if (!candidate.loadInternal(dataDir, magic, error)) {
        // 事务式：失败时保留调用方原有数据不变。
        return false;
    }
    *this = std::move(candidate);
    return true;
}

bool CombatData::loadInternal(const std::filesystem::path& dataDir, const MagicData& magic,
                              std::string& error)
{
    error.clear();
    enemies_.clear();
    player_ = PlayerDef{};
    targets_.clear();

    // ---- enemies.json ----
    json::Value enemyRoot;
    if (!readJson(dataDir / "enemies.json", "enemies.json", enemyRoot, error) ||
        !validateHeader(enemyRoot, "enemies", "enemies.json", error)) {
        return false;
    }
    const json::Value* enemyValues = enemyRoot.find("enemies");
    if (!enemyValues || !enemyValues->isArray() || enemyValues->array.empty()) {
        error = "enemies.json: missing non-empty 'enemies' array";
        return false;
    }
    std::unordered_set<std::string> kinds;
    for (const json::Value& value : enemyValues->array) {
        if (!value.isObject()) {
            error = "enemies.json: enemy entry must be an object";
            return false;
        }
        EnemyDef enemy;
        const std::string ctx = "enemies.json.enemies";
        if (!readString(value, "kind", enemy.kind, true, error, ctx)) return false;
        const std::string ectx = ctx + "[" + enemy.kind + "]";
        if (!kinds.insert(enemy.kind).second) {
            error = "enemies.json: duplicate enemy kind '" + enemy.kind + "'";
            return false;
        }
        if (!readBool(value, "hitsMode", enemy.hitsMode, false, error, ectx)) return false;

        float hp = 1.0f;
        if (!enemy.hitsMode) {
            if (!readNumber(value, "hp", hp, true, error, ectx)) return false;
            if (hp <= 0.0f) {
                error = ectx + ": 'hp' must be positive";
                return false;
            }
            enemy.hp = hp;
        }

        if (!readInt(value, "sameElementHits", enemy.sameElementHits, enemy.hitsMode, error, ectx) ||
            !readInt(value, "otherElementHits", enemy.otherElementHits, enemy.hitsMode, error, ectx)) {
            return false;
        }
        if (enemy.sameElementHits < 1 || enemy.otherElementHits < 1) {
            error = ectx + ": sameElementHits/otherElementHits must be >= 1";
            return false;
        }

        if (!readNumber(value, "radius", enemy.radius, false, error, ectx) ||
            !readNumber(value, "contactDamageHalf", enemy.contactDamageHalf, false, error, ectx) ||
            !readNumber(value, "contactCooldown", enemy.contactCooldown, false, error, ectx) ||
            !readNumber(value, "knockback", enemy.knockback, false, error, ectx)) {
            return false;
        }
        if (enemy.radius <= 0.0f || enemy.contactDamageHalf < 0.0f || enemy.contactCooldown <= 0.0f ||
            enemy.knockback < 0.0f) {
            error = ectx + ": radius/contactCooldown must be positive and contactDamageHalf/knockback non-negative";
            return false;
        }

        if (enemy.hitsMode) {
            const json::Value* variants = value.find("variants");
            if (!variants || !variants->isObject()) {
                error = ectx + ": hitsMode enemy requires 'variants' object";
                return false;
            }
            const std::string vctx = ectx + ".variants";
            if (!readString(*variants, "wind", enemy.variantWind, true, error, vctx) ||
                !readString(*variants, "water", enemy.variantWater, true, error, vctx) ||
                !readString(*variants, "fire", enemy.variantFire, true, error, vctx)) {
                return false;
            }
        }

        // 可选 ai 块：缺省用 EnemyAiDef 默认值。
        if (const json::Value* aiValue = value.find("ai")) {
            if (!aiValue->isObject()) {
                error = ectx + ": 'ai' must be an object";
                return false;
            }
            const std::string actx = ectx + ".ai";
            EnemyAiDef& ai = enemy.ai;
            if (!readPositive(*aiValue, "moveSpeed", ai.moveSpeed, false, error, actx) ||
                !readPositive(*aiValue, "patrolSpeed", ai.patrolSpeed, false, error, actx) ||
                !readPositive(*aiValue, "detectRadius", ai.detectRadius, false, error, actx) ||
                !readPositive(*aiValue, "attackRange", ai.attackRange, false, error, actx) ||
                !readPositive(*aiValue, "attackWindup", ai.attackWindup, false, error, actx) ||
                !readNumber(*aiValue, "attackRecover", ai.attackRecover, false, error, actx) ||
                !readPositive(*aiValue, "attackCooldown", ai.attackCooldown, false, error, actx) ||
                !readNumber(*aiValue, "attackDamageHalf", ai.attackDamageHalf, false, error, actx) ||
                !readPositive(*aiValue, "leashRadius", ai.leashRadius, false, error, actx)) {
                return false;
            }
            if (ai.attackRecover < 0.0f || ai.attackDamageHalf < 0.0f) {
                error = actx + ": attackRecover / attackDamageHalf must be non-negative";
                return false;
            }
        }

        // 可选 shield 块：正面盾（Knight 挡水火，风破盾）。
        if (const json::Value* shValue = value.find("shield")) {
            if (!shValue->isObject()) {
                error = ectx + ": 'shield' must be an object";
                return false;
            }
            const std::string sctx = ectx + ".shield";
            enemy.shield.enabled = true;
            if (!readPositive(*shValue, "frontAngleDeg", enemy.shield.frontAngleDeg, false, error,
                              sctx)) {
                return false;
            }
            const json::Value* blocks = shValue->find("blocks");
            if (!blocks || !blocks->isArray() || blocks->array.empty()) {
                error = sctx + ": missing non-empty 'blocks' array";
                return false;
            }
            for (const json::Value& b : blocks->array) {
                if (!b.isString()) {
                    error = sctx + ".blocks: entry must be a string";
                    return false;
                }
                Element el;
                if (!parseElement(b.string, el)) {
                    error = sctx + ".blocks: unknown element '" + b.string + "'";
                    return false;
                }
                enemy.shield.blocksMask |= (1u << static_cast<unsigned>(el));
            }
        }
        enemies_.push_back(std::move(enemy));
    }
    const char* requiredKinds[] = {"Knight", "Shade", "CaptainMessenger"};
    for (const char* kind : requiredKinds) {
        if (kinds.find(kind) == kinds.end()) {
            error = std::string("enemies.json: missing required enemy kind '") + kind + "'";
            return false;
        }
    }

    // ---- player.json ----
    json::Value playerRoot;
    if (!readJson(dataDir / "player.json", "player.json", playerRoot, error) ||
        !validateHeader(playerRoot, "player", "player.json", error)) {
        return false;
    }
    const std::string pctx = "player.json";
    if (!readInt(playerRoot, "maxHpHalf", player_.maxHpHalf, true, error, pctx)) return false;
    if (player_.maxHpHalf <= 0 || player_.maxHpHalf % 2 != 0) {
        error = "player.json: 'maxHpHalf' must be a positive even integer";
        return false;
    }
    const json::Value* roll = playerRoot.find("roll");
    if (!roll || !roll->isObject()) {
        error = "player.json: missing 'roll' object";
        return false;
    }
    const std::string rctx = "player.json.roll";
    if (!readPositive(*roll, "distance", player_.rollDistance, true, error, rctx) ||
        !readPositive(*roll, "duration", player_.rollDuration, true, error, rctx) ||
        !readPositive(*roll, "invulnerable", player_.rollInvulnerable, true, error, rctx) ||
        !readPositive(*roll, "cooldown", player_.rollCooldown, true, error, rctx)) {
        return false;
    }
    if (!readPositive(playerRoot, "hurtInvulnerable", player_.hurtInvulnerable, true, error, pctx)) {
        return false;
    }
    const json::Value* knockback = playerRoot.find("knockback");
    if (!knockback || !knockback->isObject()) {
        error = "player.json: missing 'knockback' object";
        return false;
    }
    const std::string kctx = "player.json.knockback";
    if (!readPositive(*knockback, "speed", player_.knockbackSpeed, true, error, kctx) ||
        !readPositive(*knockback, "duration", player_.knockbackDuration, true, error, kctx)) {
        return false;
    }

    // ---- targets.json ----
    json::Value targetRoot;
    if (!readJson(dataDir / "targets.json", "targets.json", targetRoot, error) ||
        !validateHeader(targetRoot, "targets", "targets.json", error)) {
        return false;
    }
    const json::Value* targetValues = targetRoot.find("targets");
    if (!targetValues || !targetValues->isArray()) {
        error = "targets.json: missing 'targets' array";
        return false;
    }
    std::unordered_set<std::string> targetIds;
    for (const json::Value& value : targetValues->array) {
        if (!value.isObject()) {
            error = "targets.json: target entry must be an object";
            return false;
        }
        TargetDef target;
        const std::string ctx = "targets.json.targets";
        if (!readString(value, "id", target.id, true, error, ctx)) return false;
        const std::string tctx = ctx + "[" + target.id + "]";
        if (!targetIds.insert(target.id).second) {
            error = "targets.json: duplicate target id '" + target.id + "'";
            return false;
        }
        if (!readString(value, "scene", target.scene, true, error, tctx) ||
            !readString(value, "anchor", target.anchor, true, error, tctx) ||
            !readString(value, "reaction", target.reaction, true, error, tctx) ||
            !readString(value, "part", target.part, false, error, tctx)) {
            return false;
        }
        if (!magic.findReaction(target.reaction)) {
            error = tctx + ": unknown reaction '" + target.reaction + "' (not in reactions.json)";
            return false;
        }
        targets_.push_back(std::move(target));
    }

    return true;
}

const EnemyDef* CombatData::findEnemy(const std::string& kind) const
{
    for (const EnemyDef& enemy : enemies_)
        if (enemy.kind == kind) return &enemy;
    return nullptr;
}

std::vector<std::string> CombatData::variantsOf(const std::string& kind) const
{
    std::vector<std::string> out;
    const EnemyDef* e = findEnemy(kind);
    if (!e) return out;
    for (const std::string* v : {&e->variantWind, &e->variantWater, &e->variantFire}) {
        if (!v->empty()) out.push_back(*v);
    }
    return out;
}

} // namespace game
