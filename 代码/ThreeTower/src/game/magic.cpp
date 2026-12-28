#include "magic.h"

#include "json.h"

#include <cmath>
#include <filesystem>
#include <unordered_set>
#include <utility>

namespace game {

namespace {

constexpr const char* kElements[] = {"wind", "water", "fire"};
constexpr const char* kCastTiers[] = {"basic", "charged"};

std::filesystem::path childPath(const std::filesystem::path& dir, const char* file)
{
    return dir / file;
}

bool readJson(const std::filesystem::path& path, const char* label, json::Value& out,
              std::string& error)
{
    if (!json::parseFile(path, out, error)) {
        error = std::string(label) + ": " + error;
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

bool readNullableNumber(const json::Value& obj, const char* key, bool& present, float& out,
                        bool required, std::string& error, const std::string& ctx)
{
    const json::Value* value = obj.find(key);
    if (!value) {
        if (required) error = ctx + ": missing '" + key + "'";
        present = false;
        return !required;
    }
    if (value->isNull()) {
        present = false;
        out = 0.0f;
        return true;
    }
    if (!value->isNumber()) {
        error = ctx + ": '" + key + "' must be a number or null";
        return false;
    }
    present = true;
    out = static_cast<float>(value->number);
    if (!std::isfinite(out)) {
        error = ctx + ": '" + key + "' must be a finite float or null";
        return false;
    }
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

bool readStringArray(const json::Value& obj, const char* key, std::vector<std::string>& out,
                     bool required, std::string& error, const std::string& ctx)
{
    const json::Value* value = obj.find(key);
    if (!value) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!value->isArray()) {
        error = ctx + ": '" + key + "' must be an array";
        return false;
    }
    out.clear();
    for (const json::Value& item : value->array) {
        if (!item.isString() || item.string.empty()) {
            error = ctx + ": '" + key + "' items must be non-empty strings";
            return false;
        }
        out.push_back(item.string);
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
    return true;
}

bool parseCast(const json::Value& value, bool charged, const std::string& ctx,
               SpellCastDef& out, std::string& error)
{
    if (!value.isObject()) {
        error = ctx + " must be an object";
        return false;
    }
    if (!readString(value, "trigger", out.trigger, true, error, ctx) ||
        !readNumber(value, "cooldown", out.cooldown, true, error, ctx) ||
        !readNumber(value, "range", out.range, true, error, ctx)) {
        return false;
    }
    if (charged) {
        if (!readNullableNumber(value, "damage", out.hasDamage, out.damage, true, error, ctx)) return false;
    } else {
        if (!readNumber(value, "damage", out.damage, true, error, ctx)) return false;
        out.hasDamage = true;
    }
    if (!readString(value, "form", out.form, true, error, ctx) ||
        !readStringArray(value, "effects", out.effects, true, error, ctx) ||
        !readString(value, "appliesStatus", out.appliesStatus, true, error, ctx)) {
        return false;
    }
    const char* expectedTrigger = charged ? "RMB_charge_release_field" : "LMB_press";
    if (out.trigger != expectedTrigger) {
        error = ctx + ": trigger must be '" + expectedTrigger + "'";
        return false;
    }
    if (out.cooldown <= 0.0f || out.range <= 0.0f || (out.hasDamage && out.damage < 0.0f)) {
        error = ctx + ": cooldown/range must be positive and damage must be non-negative";
        return false;
    }

    if (charged) {
        if (!readString(value, "requiresOrb", out.requiresOrb, true, error, ctx) ||
            !readNumber(value, "chargeTime", out.chargeTime, true, error, ctx) ||
            !readNumber(value, "maxOverhold", out.maxOverhold, true, error, ctx) ||
            !readNumber(value, "fieldDuration", out.fieldDuration, true, error, ctx) ||
            !readNumber(value, "fieldRadius", out.fieldRadius, true, error, ctx) ||
            !readNumber(value, "fieldHeight", out.fieldHeight, true, error, ctx) ||
            !readNumber(value, "tickInterval", out.tickInterval, true, error, ctx) ||
            !readNumber(value, "damagePerSecond", out.damagePerSecond, true, error, ctx) ||
            !readNumber(value, "discreteDirectAimConeDeg", out.discreteAimConeDeg, true, error, ctx)) {
            return false;
        }
        if (out.chargeTime <= 0.0f || out.maxOverhold <= 0.0f || out.fieldDuration <= 0.0f ||
            out.fieldRadius <= 0.2f || out.fieldHeight <= 0.5f || out.tickInterval <= 0.0f ||
            out.tickInterval > out.fieldDuration || out.damagePerSecond <= 0.0f ||
            out.discreteAimConeDeg <= 0.0f || out.discreteAimConeDeg > 15.0f) {
            error = ctx + ": field charged parameters out of valid range";
            return false;
        }
        out.activeDuration = out.fieldDuration;
        out.damagePerTick = out.damagePerSecond * out.tickInterval;
        out.hasDamagePerTick = true;
        out.continuous = true;
        out.coneAngleDeg = 35.0f;
    } else {
        if (!readString(value, "trajectory", out.trajectory, true, error, ctx) ||
            !readBool(value, "areaEffect", out.areaEffect, true, error, ctx)) {
            return false;
        }
        if (!readNumber(value, "projectileSpeed", out.projectileSpeed, true, error, ctx) ||
            !readNumber(value, "projectileRadius", out.projectileRadius, true, error, ctx) ||
            !readNumber(value, "impactRadius", out.impactRadius, true, error, ctx)) {
            return false;
        }
        if (out.projectileSpeed <= 0.0f || out.projectileRadius <= 0.0f || out.impactRadius <= 0.0f) {
            error = ctx + ": projectileSpeed/projectileRadius/impactRadius must be positive";
            return false;
        }
        // P4：基础弹体自动追踪配置（必填；turn > 0；cone ∈ (0,180]）。
        if (!readBool(value, "homing", out.homing, true, error, ctx) ||
            !readNumber(value, "homingTurnRadPerSec", out.homingTurnRadPerSec, true, error, ctx) ||
            !readNumber(value, "homingConeDeg", out.homingConeDeg, true, error, ctx)) {
            return false;
        }
        if (out.homingTurnRadPerSec <= 0.0f || out.homingTurnRadPerSec > 60.0f) {
            error = ctx + ": homingTurnRadPerSec must be in (0, 60]";
            return false;
        }
        if (out.homingConeDeg <= 0.0f || out.homingConeDeg > 180.0f) {
            error = ctx + ": homingConeDeg must be in (0, 180]";
            return false;
        }
    }
    return true;
}

bool parseOptionalNonNegative(const json::Value& obj, const char* key, bool& present, float& out,
                              std::string& error, const std::string& ctx)
{
    if (!readNullableNumber(obj, key, present, out, false, error, ctx)) return false;
    if (present && out < 0.0f) {
        error = ctx + ": '" + key + "' must be non-negative";
        return false;
    }
    return true;
}

} // namespace

const char* elementName(Element element)
{
    const unsigned index = static_cast<unsigned>(element);
    return index < 3 ? kElements[index] : "unknown";
}

bool parseElement(const std::string& name, Element& out)
{
    for (unsigned i = 0; i < 3; ++i) {
        if (name == kElements[i]) {
            out = static_cast<Element>(i);
            return true;
        }
    }
    return false;
}

const std::string& ReactionDef::action(Element element, CastTier tier) const
{
    return actions[static_cast<unsigned>(element)][static_cast<unsigned>(tier)];
}

const SpellDef* MagicData::findSpell(const std::string& id) const
{
    for (const SpellDef& spell : spells_)
        if (spell.id == id) return &spell;
    return nullptr;
}

const ElementStatusDef* MagicData::findStatus(const std::string& id) const
{
    for (const ElementStatusDef& status : statuses_)
        if (status.id == id) return &status;
    return nullptr;
}

const ReactionDef* MagicData::findReaction(const std::string& id) const
{
    for (const ReactionDef& reaction : reactions_)
        if (reaction.id == id) return &reaction;
    return nullptr;
}

bool MagicData::load(const std::filesystem::path& dataDir, std::string& error)
{
    MagicData candidate;
    if (!candidate.loadInternal(dataDir, error)) {
        *this = MagicData{};
        return false;
    }
    *this = std::move(candidate);
    return true;
}

bool MagicData::loadInternal(const std::filesystem::path& dataDir, std::string& error)
{
    error.clear();
    spells_.clear();
    statuses_.clear();
    reactions_.clear();
    combos_.clear();
    actionVocabulary_.clear();

    json::Value spellRoot;
    if (!readJson(childPath(dataDir, "spells.json"), "spells.json", spellRoot, error) ||
        !validateHeader(spellRoot, "spells", "spells.json", error)) {
        return false;
    }
    std::string statusSource;
    if (!readString(spellRoot, "statusSource", statusSource, true, error, "spells.json") ||
        statusSource != "reactions.json") {
        if (error.empty()) error = "spells.json: statusSource must be 'reactions.json'";
        return false;
    }
    const json::Value* spellValues = spellRoot.find("spells");
    if (!spellValues || !spellValues->isArray() || spellValues->array.size() != 3) {
        error = "spells.json: spells must contain exactly wind, water, and fire";
        return false;
    }

    std::unordered_set<std::string> spellIds;
    for (const json::Value& value : spellValues->array) {
        if (!value.isObject()) {
            error = "spells.json: spell entry must be an object";
            return false;
        }
        SpellDef spell;
        if (!readString(value, "id", spell.id, true, error, "spells.json") ||
            !readString(value, "name", spell.name, true, error, "spells.json") ||
            !readString(value, "orb", spell.orb, true, error, "spells.json")) {
            return false;
        }
        Element element;
        if (!parseElement(spell.id, element) || spell.orb != spell.id || !spellIds.insert(spell.id).second) {
            error = "spells.json: spell ids/orbs must be unique matching elements wind/water/fire";
            return false;
        }
        const json::Value* basic = value.find("basic");
        const json::Value* charged = value.find("charged");
        if (!basic || !parseCast(*basic, false, "spells.json[" + spell.id + "].basic", spell.basic, error) ||
            !charged || !parseCast(*charged, true, "spells.json[" + spell.id + "].charged", spell.charged, error)) {
            if (error.empty()) error = "spells.json[" + spell.id + "]: missing basic or charged definition";
            return false;
        }
        if (spell.charged.requiresOrb != spell.orb) {
            error = "spells.json[" + spell.id + "].charged: requiresOrb must match orb";
            return false;
        }
        spells_.push_back(std::move(spell));
    }
    if (spellIds.size() != 3) {
        error = "spells.json: missing one or more elemental spell definitions";
        return false;
    }

    json::Value reactionRoot;
    if (!readJson(childPath(dataDir, "reactions.json"), "reactions.json", reactionRoot, error) ||
        !validateHeader(reactionRoot, "reactions", "reactions.json", error)) {
        return false;
    }

    const json::Value* elements = reactionRoot.find("elements");
    if (!elements || !elements->isArray() || elements->array.size() != 3) {
        error = "reactions.json: elements must list wind, water, and fire";
        return false;
    }
    std::unordered_set<std::string> elementNames;
    for (const json::Value& value : elements->array) {
        Element parsedElement;
        if (!value.isString() || !parseElement(value.string, parsedElement)) {
            error = "reactions.json: elements must contain only wind, water, and fire";
            return false;
        }
        elementNames.insert(value.string);
    }
    if (elementNames.size() != 3) {
        error = "reactions.json: elements must not contain duplicates";
        return false;
    }

    const json::Value* tiers = reactionRoot.find("castTiers");
    if (!tiers || !tiers->isArray() || tiers->array.size() != 2 || !tiers->array[0].isString() ||
        !tiers->array[1].isString()) {
        error = "reactions.json: castTiers must list basic and charged";
        return false;
    }
    std::unordered_set<std::string> tierNames{tiers->array[0].string, tiers->array[1].string};
    if (tierNames.size() != 2 || tierNames.find("basic") == tierNames.end() ||
        tierNames.find("charged") == tierNames.end()) {
        error = "reactions.json: castTiers must contain basic and charged exactly once";
        return false;
    }

    const json::Value* statusValues = reactionRoot.find("statuses");
    if (!statusValues || !statusValues->isArray() || statusValues->array.empty()) {
        error = "reactions.json: missing non-empty statuses array";
        return false;
    }
    std::unordered_set<std::string> statusIds;
    for (const json::Value& value : statusValues->array) {
        if (!value.isObject()) {
            error = "reactions.json: status entry must be an object";
            return false;
        }
        ElementStatusDef status;
        std::string element;
        const std::string ctx = "reactions.json.statuses";
        if (!readString(value, "id", status.id, true, error, ctx) ||
            !readString(value, "element", element, true, error, ctx) ||
            !readString(value, "name", status.name, true, error, ctx) ||
            !readNumber(value, "duration", status.duration, true, error, ctx) ||
            !readNumber(value, "slowPercent", status.slowPercent, false, error, ctx) ||
            !readNumber(value, "damagePerSecond", status.damagePerSecond, false, error, ctx) ||
            !readString(value, "blockedByStatus", status.blockedByStatus, false, error, ctx) ||
            !readBool(value, "stagger", status.stagger, false, error, ctx) ||
            !readBool(value, "breaksShield", status.breaksShield, false, error, ctx) ||
            !readBool(value, "knockbackLight", status.knockbackLight, false, error, ctx) ||
            !readBool(value, "blocksIgnite", status.blocksIgnite, false, error, ctx) ||
            !readBool(value, "extinguishesBurning", status.extinguishesBurning, false, error, ctx)) {
            return false;
        }
        if (!parseElement(element, status.element) || status.id.empty() || !statusIds.insert(status.id).second ||
            status.duration <= 0.0f || status.slowPercent < 0.0f || status.slowPercent > 100.0f ||
            status.damagePerSecond < 0.0f) {
            error = "reactions.json: invalid or duplicate status definition '" + status.id + "'";
            return false;
        }
        statuses_.push_back(std::move(status));
    }

    const json::Value* vocabulary = reactionRoot.find("actionVocabulary");
    if (!vocabulary || !(vocabulary->isObject() || vocabulary->isArray())) {
        error = "reactions.json: actionVocabulary must be a non-empty object or array";
        return false;
    }
    std::unordered_set<std::string> actions;
    if (vocabulary->isObject()) {
        if (vocabulary->object.empty()) {
            error = "reactions.json: actionVocabulary must be non-empty";
            return false;
        }
        for (const auto& entry : vocabulary->object) {
            if (entry.first.empty() || !entry.second.isString()) {
                error = "reactions.json: actionVocabulary values must be strings";
                return false;
            }
            if (!actions.insert(entry.first).second) {
                error = "reactions.json: duplicate actionVocabulary word '" + entry.first + "'";
                return false;
            }
            actionVocabulary_.push_back(entry.first);
        }
    } else {
        if (vocabulary->array.empty()) {
            error = "reactions.json: actionVocabulary must be non-empty";
            return false;
        }
        for (const json::Value& item : vocabulary->array) {
            if (!item.isString() || item.string.empty()) {
                error = "reactions.json: actionVocabulary items must be non-empty strings";
                return false;
            }
            if (!actions.insert(item.string).second) {
                error = "reactions.json: duplicate actionVocabulary word '" + item.string + "'";
                return false;
            }
            actionVocabulary_.push_back(item.string);
        }
    }

    const json::Value* reactionValues = reactionRoot.find("reactions");
    if (!reactionValues || !reactionValues->isArray() || reactionValues->array.empty()) {
        error = "reactions.json: missing non-empty reactions array";
        return false;
    }
    std::unordered_set<std::string> reactionIds;
    for (const json::Value& value : reactionValues->array) {
        if (!value.isObject()) {
            error = "reactions.json: reaction entry must be an object";
            return false;
        }
        ReactionDef reaction;
        const std::string ctx = "reactions.json.reactions";
        if (!readString(value, "id", reaction.id, true, error, ctx) ||
            !readString(value, "name", reaction.name, true, error, ctx)) {
            return false;
        }
        if (!reactionIds.insert(reaction.id).second) {
            error = "reactions.json: duplicate reaction id '" + reaction.id + "'";
            return false;
        }
        const json::Value* actionMap = value.find("actions");
        if (!actionMap || !actionMap->isObject()) {
            error = ctx + "[" + reaction.id + "]: actions must be an object";
            return false;
        }
        for (unsigned e = 0; e < 3; ++e) {
            const json::Value* elementActions = actionMap->find(kElements[e]);
            if (!elementActions || !elementActions->isObject()) {
                error = ctx + "[" + reaction.id + "]: missing actions for " + kElements[e];
                return false;
            }
            for (unsigned t = 0; t < 2; ++t) {
                std::string action;
                if (!readString(*elementActions, kCastTiers[t], action, true, error,
                                ctx + "[" + reaction.id + "].actions." + kElements[e])) {
                    return false;
                }
                if (action != "none" && actions.find(action) == actions.end()) {
                    error = ctx + "[" + reaction.id + "]: unknown action '" + action + "'";
                    return false;
                }
                reaction.actions[e][t] = std::move(action);
            }
        }
        const json::Value* constraintsValue = value.find("constraints");
        if (constraintsValue) {
            if (!constraintsValue->isObject()) {
                error = ctx + "[" + reaction.id + "]: constraints must be an object";
                return false;
            }
            const std::string cctx = ctx + "[" + reaction.id + "].constraints";
            reaction.hasConstraints = true;
            if (!readBool(*constraintsValue, "wetBlocksIgnite", reaction.constraints.wetBlocksIgnite,
                          false, error, cctx) ||
                !readBool(*constraintsValue, "thickVariantRequiresChargedFire",
                          reaction.constraints.thickVariantRequiresChargedFire, false, error, cctx)) {
                return false;
            }
        }
        reactions_.push_back(std::move(reaction));
    }

    const json::Value* comboValues = reactionRoot.find("combos");
    if (!comboValues || !comboValues->isArray() || comboValues->array.empty()) {
        error = "reactions.json: missing non-empty combos array";
        return false;
    }
    std::unordered_set<std::string> comboIds;
    for (const json::Value& value : comboValues->array) {
        if (!value.isObject()) {
            error = "reactions.json: combo entry must be an object";
            return false;
        }
        ComboDef combo;
        const std::string ctx = "reactions.json.combos";
        if (!readString(value, "id", combo.id, true, error, ctx) ||
            !readString(value, "rule", combo.rule, true, error, ctx)) {
            return false;
        }
        if (!comboIds.insert(combo.id).second) {
            error = "reactions.json: duplicate combo id '" + combo.id + "'";
            return false;
        }
        const json::Value* pair = value.find("elements");
        if (!pair || !pair->isArray() || pair->array.size() != 2 ||
            !pair->array[0].isString() || !pair->array[1].isString() ||
            !parseElement(pair->array[0].string, combo.elements[0]) ||
            !parseElement(pair->array[1].string, combo.elements[1]) ||
            combo.elements[0] == combo.elements[1]) {
            error = ctx + "[" + combo.id + "]: elements must contain two distinct known elements";
            return false;
        }
        if (!parseOptionalNonNegative(value, "burnDuration", combo.hasBurnDuration, combo.burnDuration,
                                      error, ctx + "[" + combo.id + "]") ||
            !parseOptionalNonNegative(value, "spreadInterval", combo.hasSpreadInterval, combo.spreadInterval,
                                      error, ctx + "[" + combo.id + "]") ||
            !parseOptionalNonNegative(value, "bonusDamage", combo.hasBonusDamage, combo.bonusDamage, error,
                                      ctx + "[" + combo.id + "]") ||
            !parseOptionalNonNegative(value, "spreadRadius", combo.hasSpreadRadius, combo.spreadRadius, error,
                                      ctx + "[" + combo.id + "]")) {
            return false;
        }
        if (!readString(value, "direction", combo.direction, false, error, ctx + "[" + combo.id + "]") ||
            !readStringArray(value, "effects", combo.effects, true, error, ctx + "[" + combo.id + "]")) {
            return false;
        }
        combos_.push_back(std::move(combo));
    }

    // 词表校验：spells[].effects 与 combos[].effects 必须使用 actionVocabulary 规范词；"none" 视为无动作。
    auto inVocabulary = [&](const std::string& word) {
        return word == "none" || actions.find(word) != actions.end();
    };
    for (const ComboDef& combo : combos_) {
        for (const std::string& effect : combo.effects) {
            if (!inVocabulary(effect)) {
                error = "reactions.json.combos[" + combo.id + "]: unknown effect '" + effect + "'";
                return false;
            }
        }
    }

    for (const SpellDef& spell : spells_) {
        for (const std::string& effect : spell.basic.effects) {
            if (!inVocabulary(effect)) {
                error = "spells.json[" + spell.id + "].basic: unknown effect '" + effect + "'";
                return false;
            }
        }
        for (const std::string& effect : spell.charged.effects) {
            if (!inVocabulary(effect)) {
                error = "spells.json[" + spell.id + "].charged: unknown effect '" + effect + "'";
                return false;
            }
        }
    }

    for (const SpellDef& spell : spells_) {
        const ElementStatusDef* basicStatus = findStatus(spell.basic.appliesStatus);
        const ElementStatusDef* chargedStatus = findStatus(spell.charged.appliesStatus);
        if (!basicStatus || !chargedStatus) {
            error = "spells.json[" + spell.id + "]: appliesStatus must reference a reactions.json status";
            return false;
        }
        Element spellElement;
        if (!parseElement(spell.id, spellElement) || basicStatus->element != spellElement ||
            chargedStatus->element != spellElement) {
            error = "spells.json[" + spell.id + "]: appliesStatus element must match the spell element";
            return false;
        }
    }
    for (const ElementStatusDef& status : statuses_) {
        if (!status.blockedByStatus.empty() && !findStatus(status.blockedByStatus)) {
            error = "reactions.json status '" + status.id + "': blockedByStatus references unknown status '" +
                    status.blockedByStatus + "'";
            return false;
        }
    }
    return true;
}

} // namespace game
