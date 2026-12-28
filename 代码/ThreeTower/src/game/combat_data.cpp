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
                !readPositive(*aiValue, "leashRadius", ai.leashRadius, false, error, actx) ||
                !readPositive(*aiValue, "attackArcDeg", ai.attackArcDeg, false, error, actx)) {
                return false;
            }
            if (ai.attackRecover < 0.0f || ai.attackDamageHalf < 0.0f) {
                error = actx + ": attackRecover / attackDamageHalf must be non-negative";
                return false;
            }
            if (ai.attackArcDeg <= 0.0f || ai.attackArcDeg > 360.0f) {
                error = actx + ": attackArcDeg must be in (0, 360]";
                return false;
            }
            if (const json::Value* fly = aiValue->find("flying")) {
                if (!fly->isBool()) {
                    error = actx + ": flying must be a bool";
                    return false;
                }
                ai.flying = fly->boolean;
            }
            // §7.2 四原型招式扩展参数（可选，默认用 EnemyAiDef 初值）
            const char* numKeysAi[] = {
                "bashRangeMin","bashRangeMax","bashWindup","bashSpeed","bashDuration","bashCooldown",
                "bashWidth","wallStunSeconds","bashInterruptStun",
                "pounceRangeMin","pounceRangeMax","pounceWindup","pounceFlight","pounceDistance",
                "pounceArcHeight","pounceRadius","pounceCooldown","pounceRecover",
                "spitIdealRange","spitRetreatRange","spitWindup","spitInterval","spitCooldown",
                "spitSpeed","spitRadius","spitLife","spitSlowMul","spitSlowDuration",
                "bomberTriggerRange","bomberFuse","bomberRadius","bomberEnemyDamage",
                "bomberDouseStun","bomberRetryCooldown"
            };
            float* dstAi[] = {
                &ai.bashRangeMin,&ai.bashRangeMax,&ai.bashWindup,&ai.bashSpeed,&ai.bashDuration,&ai.bashCooldown,
                &ai.bashWidth,&ai.wallStunSeconds,&ai.bashInterruptStun,
                &ai.pounceRangeMin,&ai.pounceRangeMax,&ai.pounceWindup,&ai.pounceFlight,&ai.pounceDistance,
                &ai.pounceArcHeight,&ai.pounceRadius,&ai.pounceCooldown,&ai.pounceRecover,
                &ai.spitIdealRange,&ai.spitRetreatRange,&ai.spitWindup,&ai.spitInterval,&ai.spitCooldown,
                &ai.spitSpeed,&ai.spitRadius,&ai.spitLife,&ai.spitSlowMul,&ai.spitSlowDuration,
                &ai.bomberTriggerRange,&ai.bomberFuse,&ai.bomberRadius,&ai.bomberEnemyDamage,
                &ai.bomberDouseStun,&ai.bomberRetryCooldown
            };
            for (size_t ki = 0; ki < sizeof(numKeysAi)/sizeof(numKeysAi[0]); ++ki) {
                if (!readNumber(*aiValue, numKeysAi[ki], *dstAi[ki], false, error, actx)) return false;
                if (*dstAi[ki] < 0.0f) { error = actx + ": negative ai param " + numKeysAi[ki]; return false; }
            }
            if (!readInt(*aiValue, "pounceDamageHalf", ai.pounceDamageHalf, false, error, actx) ||
                !readInt(*aiValue, "spitCount", ai.spitCount, false, error, actx) ||
                !readInt(*aiValue, "spitDamageHalf", ai.spitDamageHalf, false, error, actx) ||
                !readInt(*aiValue, "bomberDamageHalf", ai.bomberDamageHalf, false, error, actx)) return false;
            if (ai.pounceDamageHalf < 0 || ai.spitCount < 1 || ai.spitDamageHalf < 0 || ai.bomberDamageHalf < 0) {
                error = actx + ": invalid archetype int params";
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
        // 可选 boss 块：队长 / 守护者参数。
        if (const json::Value* bossValue = value.find("boss")) {
            if (!bossValue->isObject()) {
                error = ectx + ": 'boss' must be an object";
                return false;
            }
            const std::string bctx = ectx + ".boss";
            BossDef& bd = enemy.boss;
            bd.defined = true;
            if (!readString(*bossValue, "template", bd.templateType, false, error, bctx) ||
                !readString(*bossValue, "triggerAnchor", bd.triggerAnchor, false, error, bctx) ||
                !readNumber(*bossValue, "triggerRadius", bd.triggerRadius, false, error, bctx) ||
                !readString(*bossValue, "introCinematic", bd.introCinematic, false, error, bctx) ||
                !readString(*bossValue, "endCinematic", bd.endCinematic, false, error, bctx) ||
                !readNumber(*bossValue, "phaseThreshold", bd.phaseThreshold, false, error, bctx) ||
                !readString(*bossValue, "defeatCaptain", bd.defeatCaptain, false, error, bctx) ||
                !readString(*bossValue, "defeatFlag", bd.defeatFlag, false, error, bctx) ||
                !readNumber(*bossValue, "moveSpeed", bd.moveSpeed, false, error, bctx) ||
                !readString(*bossValue, "meleeClip", bd.meleeClip, false, error, bctx) ||
                !readString(*bossValue, "chargeStyle", bd.chargeStyle, false, error, bctx) ||
                !readString(*bossValue, "chargeClip", bd.chargeClip, false, error, bctx) ||
                !readNumber(*bossValue, "ringRadius", bd.ringRadius, false, error, bctx) ||
                !readString(*bossValue, "rollClip", bd.rollClip, false, error, bctx) ||
                !readBool(*bossValue, "rollAoE", bd.rollAoE, false, error, bctx) ||
                !readString(*bossValue, "shieldOverlayPrefix", bd.shieldOverlayPrefix, false, error, bctx) ||
                !readString(*bossValue, "shieldTargetPrefix", bd.shieldTargetPrefix, false, error, bctx) ||
                !readString(*bossValue, "shieldAction", bd.shieldAction, false, error, bctx) ||
                !readString(*bossValue, "shellOverlay", bd.shellOverlay, false, error, bctx) ||
                !readInt(*bossValue, "cleanBuilding", bd.cleanBuilding, false, error, bctx) ||
                !readInt(*bossValue, "fortressIndex", bd.fortressIndex, false, error, bctx) ||
                !readNumber(*bossValue, "liberateDuration", bd.liberateDuration, false, error, bctx)) {
                return false;
            }
            if (bd.fortressIndex < -1 || bd.fortressIndex >= 3) {
                error = bctx + ": fortressIndex must be -1 or 0..2";
                return false;
            }
            if (bd.templateType != "captain" && bd.templateType != "millstone" &&
                bd.templateType != "sludge" && bd.templateType != "ashguard") {
                error = bctx + ": unknown template '" + bd.templateType + "'";
                return false;
            }
            const bool guardianTemplate = bd.templateType == "millstone" || bd.templateType == "sludge" ||
                                          bd.templateType == "ashguard";
            // 守护者护盾点必须声明反应动作门控与目标前缀，否则任意命中（含基础 action=none）
            // 都会累积 exposure，或漏配前缀时静默指向其他场景目标。
            if (guardianTemplate && bd.shieldAction.empty()) {
                error = bctx + ": guardian template requires non-empty 'shieldAction'";
                return false;
            }
            if (guardianTemplate && bd.shieldTargetPrefix.empty()) {
                error = bctx + ": guardian template requires non-empty 'shieldTargetPrefix'";
                return false;
            }
            if (guardianTemplate && bossValue->find("phaseThreshold") != nullptr) {
                error = bctx + ": guardian template does not use 'phaseThreshold' (captain only)";
                return false;
            }
            if (bd.cleanBuilding < -1 || bd.cleanBuilding >= 3) {
                error = bctx + ": cleanBuilding must be -1 or 0..2";
                return false;
            }
            if (bd.chargeStyle != "dash" && bd.chargeStyle != "ring" && bd.chargeStyle != "leap" &&
                bd.chargeStyle != "ring_wave" && bd.chargeStyle != "fire_ring") {
                error = bctx + ": chargeStyle must be dash / ring / leap / ring_wave / fire_ring";
                return false;
            }
            if (bd.ringRadius <= 0.0f || bd.liberateDuration <= 0.0f) {
                error = bctx + ": ringRadius / liberateDuration must be positive";
                return false;
            }
            if (bd.phaseThreshold <= 0.0f || bd.phaseThreshold >= 1.0f || bd.triggerRadius <= 0.0f ||
                bd.moveSpeed <= 0.0f) {
                error = bctx + ": phaseThreshold in (0,1); triggerRadius/moveSpeed positive";
                return false;
            }
            if (const json::Value* atk = bossValue->find("attack")) {
                if (!atk->isObject()) {
                    error = bctx + ": 'attack' must be an object";
                    return false;
                }
                const std::string actx2 = bctx + ".attack";
                if (!readNumber(*atk, "range", bd.attackRange, false, error, actx2) ||
                    !readNumber(*atk, "arcDeg", bd.attackArcDeg, false, error, actx2) ||
                    !readNumber(*atk, "windup", bd.attackWindup, false, error, actx2) ||
                    !readNumber(*atk, "recover", bd.attackRecover, false, error, actx2) ||
                    !readNumber(*atk, "cooldown", bd.attackCooldown, false, error, actx2) ||
                    !readNumber(*atk, "damageHalf", bd.attackDamageHalf, false, error, actx2)) {
                    return false;
                }
                if (bd.attackRange <= 0.0f || bd.attackWindup <= 0.0f || bd.attackRecover < 0.0f ||
                    bd.attackCooldown <= 0.0f || bd.attackDamageHalf < 0.0f || bd.attackArcDeg <= 0.0f) {
                    error = actx2 + ": invalid attack parameters";
                    return false;
                }
            }
            if (const json::Value* ch = bossValue->find("charge")) {
                if (!ch->isObject()) {
                    error = bctx + ": 'charge' must be an object";
                    return false;
                }
                const std::string cctx = bctx + ".charge";
                if (!readBool(*ch, "enabled", bd.chargeEnabled, false, error, cctx) ||
                    !readNumber(*ch, "windup", bd.chargeWindup, false, error, cctx) ||
                    !readNumber(*ch, "speed", bd.chargeSpeed, false, error, cctx) ||
                    !readNumber(*ch, "duration", bd.chargeDuration, false, error, cctx) ||
                    !readNumber(*ch, "damageHalf", bd.chargeDamageHalf, false, error, cctx) ||
                    !readNumber(*ch, "triggerDist", bd.chargeTriggerDist, false, error, cctx) ||
                    !readNumber(*ch, "cooldown", bd.chargeCooldown, false, error, cctx) ||
                    !readNumber(*ch, "hitRadius", bd.chargeHitRadius, false, error, cctx)) {
                    return false;
                }
                if (bd.chargeWindup <= 0.0f || bd.chargeSpeed <= 0.0f || bd.chargeDuration <= 0.0f ||
                    bd.chargeCooldown <= 0.0f || bd.chargeHitRadius <= 0.0f) {
                    error = cctx + ": invalid charge parameters";
                    return false;
                }
            }
            if (const json::Value* sm = bossValue->find("summon")) {
                if (!sm->isObject()) {
                    error = bctx + ": 'summon' must be an object";
                    return false;
                }
                const std::string mctx = bctx + ".summon";
                if (!readBool(*sm, "enabled", bd.summonEnabled, false, error, mctx) ||
                    !readInt(*sm, "count", bd.summonCount, false, error, mctx) ||
                    !readNumber(*sm, "cooldown", bd.summonCooldown, false, error, mctx) ||
                    !readNumber(*sm, "windup", bd.summonWindup, false, error, mctx)) {
                    return false;
                }
                if (bd.summonCount < 0 || bd.summonCooldown <= 0.0f || bd.summonWindup < 0.0f) {
                    error = mctx + ": invalid summon parameters";
                    return false;
                }
            }
            // G6：环波 / 场地表面区 / 灰烬点 1 灭 1 / 二轮冲刺冷却参数
            if (const json::Value* chg = bossValue->find("charge")) {
                if (!readNumber(*chg, "cooldownPhase2", bd.chargeCooldownPhase2, false, error, bctx + ".charge"))
                    return false;
            }
            if (const json::Value* rw = bossValue->find("ringWave")) {
                if (!readNumber(*rw, "speed", bd.ringWaveSpeed, false, error, bctx + ".ringWave") ||
                    !readNumber(*rw, "maxRadius", bd.ringWaveMaxRadius, false, error, bctx + ".ringWave") ||
                    !readNumber(*rw, "interval", bd.ringIntervalSeconds, false, error, bctx + ".ringWave") ||
                    !readInt(*rw, "countPhase2", bd.ringCountPhase2, false, error, bctx + ".ringWave")) {
                    return false;
                }
            }
            if (const json::Value* zn = bossValue->find("surfaceZone")) {
                if (!readNumber(*zn, "radius", bd.zoneRadius, false, error, bctx + ".surfaceZone") ||
                    !readNumber(*zn, "radiusPhase2", bd.zoneRadiusPhase2, false, error, bctx + ".surfaceZone") ||
                    !readNumber(*zn, "duration", bd.zoneDuration, false, error, bctx + ".surfaceZone") ||
                    !readNumber(*zn, "slowMul", bd.zoneSlowMul, false, error, bctx + ".surfaceZone") ||
                    !readNumber(*zn, "fireDamagePerSecond", bd.zoneFireDamagePerSecond, false, error, bctx + ".surfaceZone") ||
                    !readNumber(*zn, "mudSlingCooldown", bd.mudSlingCooldown, false, error, bctx + ".surfaceZone")) {
                    return false;
                }
            }
            if (const json::Value* ash = bossValue->find("ashPhase2")) {
                if (!readNumber(*ash, "counterDelay", bd.ashCounterDelay, false, error, bctx + ".ashPhase2"))
                    return false;
            } else {
                bd.ashCounterDelay = 1.0f;   // 新 lampRules 规则下旧 counterDelay 不再参与（保持 >0.1 校验通过）
            }
            if (!readNumber(*bossValue, "shieldStallTimeout", bd.shieldStallTimeout, false, error, bctx) ||
                !readNumber(*bossValue, "exposureGraceSeconds", bd.exposureGraceSeconds, false, error, bctx) ||
                !readNumber(*bossValue, "chargeDeflectDeg", bd.chargeDeflectDeg, false, error, bctx) ||
                !readNumber(*bossValue, "wallStunSeconds", bd.wallStunSeconds, false, error, bctx) ||
                !readNumber(*bossValue, "mudSlingCooldownPhase2", bd.mudSlingCooldownPhase2, false, error, bctx) ||
                !readNumber(*bossValue, "zoneArmDelay", bd.zoneArmDelay, false, error, bctx) ||
                !readNumber(*bossValue, "fireBreathRange", bd.fireBreathRange, false, error, bctx) ||
                !readNumber(*bossValue, "fireBreathArcDeg", bd.fireBreathArcDeg, false, error, bctx) ||
                !readNumber(*bossValue, "fireBreathWindup", bd.fireBreathWindup, false, error, bctx) ||
                !readNumber(*bossValue, "fireBreathDuration", bd.fireBreathDuration, false, error, bctx) ||
                !readNumber(*bossValue, "fireBreathCooldown", bd.fireBreathCooldown, false, error, bctx) ||
                !readNumber(*bossValue, "meteorInterval", bd.meteorInterval, false, error, bctx) ||
                !readNumber(*bossValue, "meteorArmDelay", bd.meteorArmDelay, false, error, bctx) ||
                !readNumber(*bossValue, "meteorRadius", bd.meteorRadius, false, error, bctx) ||
                !readNumber(*bossValue, "tripleBoltCooldown", bd.tripleBoltCooldown, false, error, bctx) ||
                !readNumber(*bossValue, "tripleBoltSpeed", bd.tripleBoltSpeed, false, error, bctx))
                return false;
            if (const json::Value* lr = bossValue->find("lampRules")) {
                bd.hasLampRules = true;
                LampRulesDef& L = bd.lampRules;
                const std::string lctx = bctx + ".lampRules";
                if (!readNumber(*lr, "progressNeededSeconds", L.progressNeededSeconds, true, error, lctx) ||
                    !readNumber(*lr, "basicFireProgressSeconds", L.basicFireProgressSeconds, true, error, lctx) ||
                    !readNumber(*lr, "progressDecayPerSecond", L.progressDecayPerSecond, true, error, lctx) ||
                    !readNumber(*lr, "progressGraceSeconds", L.progressGraceSeconds, true, error, lctx) ||
                    !readInt(*lr, "phase1LitGoal", L.phase1LitGoal, true, error, lctx) ||
                    !readNumber(*lr, "phase1ExtinguishCooldown", L.phase1ExtinguishCooldown, true, error, lctx) ||
                    !readInt(*lr, "phase2RequiredLit", L.phase2RequiredLit, true, error, lctx) ||
                    !readNumber(*lr, "phase2HoldSeconds", L.phase2HoldSeconds, true, error, lctx) ||
                    !readNumber(*lr, "phase2HoldDecayPerSecond", L.phase2HoldDecayPerSecond, true, error, lctx) ||
                    !readNumber(*lr, "phase2ExtinguishInterval", L.phase2ExtinguishInterval, true, error, lctx) ||
                    !readNumber(*lr, "extinguishWindupSeconds", L.extinguishWindupSeconds, true, error, lctx) ||
                    !readNumber(*lr, "newLitGraceSeconds", L.newLitGraceSeconds, true, error, lctx) ||
                    !readNumber(*lr, "windInterruptMinFieldSeconds", L.windInterruptMinFieldSeconds, true, error, lctx))
                    return false;
                if (L.progressNeededSeconds <= 0.0f || L.basicFireProgressSeconds <= 0.0f ||
                    L.phase1LitGoal < 1 || L.phase1LitGoal > 4 || L.phase2RequiredLit < 1 ||
                    L.phase2RequiredLit > 4 || L.phase2HoldSeconds <= 0.0f || L.extinguishWindupSeconds <= 0.05f) {
                    error = lctx + ": lampRules numeric range invalid";
                    return false;
                }
            }
            if (const json::Value* rl2 = bossValue->find("roll")) {
                if (!readNumber(*rl2, "speedPhase2", bd.rollSpeedPhase2, false, error, bctx + ".roll"))
                    return false;
            }
            if (bd.ringWaveSpeed <= 0.0f || bd.ringWaveMaxRadius <= 0.5f || bd.ringCountPhase2 < 1 ||
                bd.ringIntervalSeconds <= 0.05f || bd.zoneRadius <= 0.2f ||
                bd.zoneRadiusPhase2 < bd.zoneRadius || bd.zoneDuration <= 1.0f ||
                bd.zoneSlowMul <= 0.1f || bd.zoneSlowMul > 1.0f || bd.ashCounterDelay <= 0.1f ||
                bd.mudSlingCooldown <= 0.2f || bd.chargeCooldownPhase2 < 0.0f || bd.rollSpeedPhase2 < 0.0f) {
                error = bctx + ": G6 ringWave/surfaceZone/ashPhase2 numeric range invalid";
                return false;
            }
            if (const json::Value* roots = bossValue->find("roots")) {
                if (!roots->isObject()) {
                    error = bctx + ": 'roots' must be an object";
                    return false;
                }
                const std::string rctx = bctx + ".roots";
                if (!readInt(*roots, "count", bd.rootsCount, false, error, rctx) ||
                    !readNumber(*roots, "exposureNeeded", bd.rootExposureNeeded, false, error, rctx) ||
                    !readNumber(*roots, "decayPerSecond", bd.rootExposureDecay, false, error, rctx) ||
                    !readNumber(*roots, "windowDuration", bd.windowDuration, false, error, rctx) ||
                    !readNumber(*roots, "damageCap", bd.windowDamageCap, false, error, rctx)) {
                    return false;
                }
                if (bd.rootsCount < 1 || bd.rootsCount > 4 || bd.rootExposureNeeded <= 0.0f ||
                    bd.rootExposureDecay < 0.0f || bd.windowDuration <= 0.0f || bd.windowDamageCap < 0.0f) {
                    error = rctx + ": invalid roots parameters (count 1..4, positive timings)";
                    return false;
                }
            }
            if (const json::Value* slam = bossValue->find("slam")) {
                if (!slam->isObject()) {
                    error = bctx + ": 'slam' must be an object";
                    return false;
                }
                bd.slamEnabled = true;
                const std::string sctx2 = bctx + ".slam";
                if (!readNumber(*slam, "radius", bd.slamRadius, false, error, sctx2) ||
                    !readNumber(*slam, "windup", bd.slamWindup, false, error, sctx2) ||
                    !readNumber(*slam, "damageHalf", bd.slamDamageHalf, false, error, sctx2) ||
                    !readNumber(*slam, "cooldown", bd.slamCooldown, false, error, sctx2)) {
                    return false;
                }
                if (bd.slamRadius <= 0.0f || bd.slamWindup <= 0.0f || bd.slamDamageHalf < 0.0f ||
                    bd.slamCooldown <= 0.0f) {
                    error = sctx2 + ": invalid slam parameters";
                    return false;
                }
            }
            if (const json::Value* ext = bossValue->find("extinguish")) {
                if (!ext->isObject()) {
                    error = bctx + ": 'extinguish' must be an object";
                    return false;
                }
                const std::string ectx = bctx + ".extinguish";
                if (!readBool(*ext, "enabled", bd.extinguishEnabled, false, error, ectx) ||
                    !readNumber(*ext, "cooldown", bd.extinguishCooldown, false, error, ectx) ||
                    !readNumber(*ext, "windup", bd.extinguishWindup, false, error, ectx) ||
                    !readNumber(*ext, "recover", bd.extinguishRecover, false, error, ectx) ||
                    !readString(*ext, "clip", bd.extinguishClip, false, error, ectx)) {
                    return false;
                }
                if (bd.extinguishCooldown <= 0.0f || bd.extinguishWindup <= 0.0f ||
                    bd.extinguishRecover < 0.0f || bd.extinguishClip.empty()) {
                    error = ectx + ": invalid extinguish parameters";
                    return false;
                }
            }
            if (const json::Value* roll = bossValue->find("roll")) {
                if (!roll->isObject()) {
                    error = bctx + ": 'roll' must be an object";
                    return false;
                }
                const std::string rlctx = bctx + ".roll";
                if (!readNumber(*roll, "windup", bd.rollWindup, false, error, rlctx) ||
                    !readNumber(*roll, "speed", bd.rollSpeed, false, error, rlctx) ||
                    !readNumber(*roll, "duration", bd.rollDuration, false, error, rlctx)) {
                    return false;
                }
                if (bd.rollWindup <= 0.0f || bd.rollSpeed <= 0.0f || bd.rollDuration <= 0.0f) {
                    error = rlctx + ": invalid roll parameters";
                    return false;
                }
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
    if (!readPositive(playerRoot, "moveSpeed", player_.moveSpeed, true, error, pctx) ||
        !readPositive(playerRoot, "hurtInvulnerable", player_.hurtInvulnerable, true, error, pctx)) {
        return false;
    }
    const json::Value* sprint = playerRoot.find("sprint");
    if (!sprint || !sprint->isObject()) {
        error = "player.json: missing 'sprint' object";
        return false;
    }
    const std::string sctx = "player.json.sprint";
    if (!readPositive(*sprint, "speed", player_.sprintSpeed, true, error, sctx)) return false;
    if (const json::Value* dg = playerRoot.find("dodge")) {
        if (!dg->isObject() ||
            !readPositive(*dg, "distance", player_.dodgeDistance, true, error, "player.json.dodge") ||
            !readPositive(*dg, "duration", player_.dodgeDuration, true, error, "player.json.dodge") ||
            !readPositive(*dg, "invulnerable", player_.dodgeInvuln, true, error, "player.json.dodge") ||
            !readPositive(*dg, "cooldown", player_.dodgeCooldown, true, error, "player.json.dodge") ||
            !readPositive(*dg, "speedMultiplierMove", player_.dodgeSpeedMulMove, true, error, "player.json.dodge") ||
            player_.dodgeInvuln > player_.dodgeDuration + 0.01f || player_.dodgeCooldown < player_.dodgeDuration) {
            error = "player.json.dodge: invalid or inconsistent dodge timings";
            return false;
        }
    }
    if (!(player_.sprintSpeed > player_.moveSpeed)) {
        error = "player.json: 'sprint.speed' must be greater than 'moveSpeed'";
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
            !readString(value, "part", target.part, false, error, tctx) ||
            !readString(value, "auxPart", target.auxPart, false, error, tctx) ||
            !readString(value, "flameAnchor", target.flameAnchor, false, error, tctx) ||
            !readBool(value, "continuous", target.continuous, false, error, tctx) ||
            !readBool(value, "thick", target.thick, false, error, tctx)) {
            return false;
        }
        if (const json::Value* off = value.find("offset")) {
            if (!off->isArray() || off->array.size() != 3) {
                error = tctx + ": 'offset' must be an array of 3 numbers";
                return false;
            }
            for (int k = 0; k < 3; ++k) {
                if (!off->array[static_cast<size_t>(k)].isNumber()) {
                    error = tctx + ": 'offset' entries must be numbers";
                    return false;
                }
                target.offset[k] = static_cast<float>(off->array[static_cast<size_t>(k)].number);
                if (!std::isfinite(target.offset[k])) {
                    error = tctx + ": 'offset' entries must be finite float values";
                    return false;
                }
            }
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
