#include "game/narrative_data.h"

#include "game/json.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <system_error>

namespace game {

namespace {

std::string escapeJson(const std::string& s)
{
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

bool readVec3(const json::Value& parent, const char* key, glm::vec3& out, std::string& error)
{
    const json::Value* v = parent.find(key);
    if (!v) return true;   // 缺省用结构体默认值
    if (!v->isArray() || v->array.size() != 3) {
        error = std::string("shot.") + key + " must be an array of 3 numbers";
        return false;
    }
    for (const json::Value& e : v->array) {
        if (!e.isNumber() || !std::isfinite(e.number)) {
            error = std::string("shot.") + key + " elements must be finite numbers";
            return false;
        }
    }
    out = glm::vec3(static_cast<float>(v->array[0].number),
                    static_cast<float>(v->array[1].number),
                    static_cast<float>(v->array[2].number));
    return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z);
}

bool readShots(const json::Value& root, const char* sectionKey, std::vector<NarrativeShot>& out,
               std::string& error)
{
    const json::Value* section = root.find(sectionKey);
    if (!section || !section->isObject()) {
        error = std::string("narrative.") + sectionKey + " must be an object";
        return false;
    }
    const json::Value* shots = section->find("shots");
    if (!shots || !shots->isArray() || shots->array.empty()) {
        error = std::string("narrative.") + sectionKey + ".shots must be a non-empty array";
        return false;
    }
    out.clear();
    out.reserve(shots->array.size());
    for (const json::Value& item : shots->array) {
        if (!item.isObject()) {
            error = std::string(sectionKey) + ".shots items must be objects";
            return false;
        }
        NarrativeShot shot;
        if (const json::Value* id = item.find("id")) {
            if (!id->isString()) { error = "shot.id must be a string"; return false; }
            shot.id = id->string;
        }
        if (const json::Value* d = item.find("duration")) {
            if (!d->isNumber() || !std::isfinite(d->number) || d->number <= 0.0 ||
                d->number > 100000.0) {
                error = "shot.duration must be a positive finite number";
                return false;
            }
            shot.duration = static_cast<float>(d->number);
            if (!(shot.duration > 0.0f) || !std::isfinite(shot.duration)) {
                error = "shot.duration must be a positive finite float";
                return false;
            }
        }
        if (const json::Value* ak = item.find("anchorKey")) {
            if (!ak->isString() || ak->string.empty()) {
                error = "shot.anchorKey must be a non-empty string";
                return false;
            }
            shot.anchorKey = ak->string;
        }
        if (!readVec3(item, "offsetPos", shot.offsetPos, error) ||
            !readVec3(item, "offsetLook", shot.offsetLook, error)) {
            return false;
        }
        if (const json::Value* mv = item.find("moveIn")) {
            if (!mv->isNumber() || !std::isfinite(mv->number)) {
                error = "shot.moveIn must be a finite number";
                return false;
            }
            shot.moveIn = static_cast<float>(mv->number);
        }
        if (const json::Value* subs = item.find("subtitles")) {
            if (!subs->isArray()) {
                error = "shot.subtitles must be an array of strings";
                return false;
            }
            for (const json::Value& s : subs->array) {
                if (!s.isString()) {
                    error = "shot.subtitles items must be strings";
                    return false;
                }
                shot.subtitles.push_back(s.string);
            }
        }
        out.push_back(std::move(shot));
    }
    return true;
}

std::string shotsToJson(const std::vector<NarrativeShot>& shots, const char* indent)
{
    std::ostringstream os;
    os << "[\n";
    for (std::size_t i = 0; i < shots.size(); ++i) {
        const NarrativeShot& s = shots[i];
        os << indent << "  {\"id\": \"" << escapeJson(s.id) << "\", "
           << "\"duration\": " << s.duration << ", "
           << "\"anchorKey\": \"" << escapeJson(s.anchorKey) << "\", "
           << "\"offsetPos\": [" << s.offsetPos.x << ", " << s.offsetPos.y << ", " << s.offsetPos.z << "], "
           << "\"offsetLook\": [" << s.offsetLook.x << ", " << s.offsetLook.y << ", " << s.offsetLook.z << "], "
           << "\"moveIn\": " << s.moveIn << ", \"subtitles\": [";
        for (std::size_t j = 0; j < s.subtitles.size(); ++j) {
            if (j) os << ", ";
            os << "\"" << escapeJson(s.subtitles[j]) << "\"";
        }
        os << "]}" << (i + 1 < shots.size() ? "," : "") << "\n";
    }
    os << indent << "]";
    return os.str();
}

std::string narrativeToJson(const NarrativeData& d)
{
    std::ostringstream os;
    os << "{\n  \"opening\": {\n    \"shots\": " << shotsToJson(d.openingShots, "    ")
       << "\n  },\n  \"ending\": {\n    \"shots\": " << shotsToJson(d.endingShots, "    ")
       << "\n  },\n  \"spellbookTitles\": [";
    for (std::size_t i = 0; i < d.spellbookTitles.size(); ++i) {
        if (i) os << ", ";
        os << "\"" << escapeJson(d.spellbookTitles[i]) << "\"";
    }
    os << "],\n  \"endingPostDialogue\": [";
    for (std::size_t i = 0; i < d.endingPostDialogue.size(); ++i) {
        if (i) os << ", ";
        os << "\"" << escapeJson(d.endingPostDialogue[i]) << "\"";
    }
    os << "]\n}\n";
    return os.str();
}

bool nearFloat(float a, float b)
{
    return std::abs(a - b) <= 1.0e-4f;
}

bool sameShots(const std::vector<NarrativeShot>& a, const std::vector<NarrativeShot>& b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].id != b[i].id || a[i].anchorKey != b[i].anchorKey ||
            !nearFloat(a[i].duration, b[i].duration) || !nearFloat(a[i].moveIn, b[i].moveIn) ||
            !nearFloat(a[i].offsetPos.x, b[i].offsetPos.x) ||
            !nearFloat(a[i].offsetPos.y, b[i].offsetPos.y) ||
            !nearFloat(a[i].offsetPos.z, b[i].offsetPos.z) ||
            !nearFloat(a[i].offsetLook.x, b[i].offsetLook.x) ||
            !nearFloat(a[i].offsetLook.y, b[i].offsetLook.y) ||
            !nearFloat(a[i].offsetLook.z, b[i].offsetLook.z) ||
            a[i].subtitles != b[i].subtitles) {
            return false;
        }
    }
    return true;
}

float totalDuration(const std::vector<NarrativeShot>& shots)
{
    float sum = 0.0f;
    for (const auto& s : shots) sum += s.duration;
    return sum;
}

bool allSubtitlesValid(const NarrativeData& d)
{
    auto checkList = [](const std::vector<NarrativeShot>& shots) {
        for (const auto& s : shots) {
            if (s.subtitles.empty()) return false;
            for (const auto& line : s.subtitles) {
                if (line.empty()) return false;
            }
        }
        return true;
    };
    return checkList(d.openingShots) && checkList(d.endingShots);
}

} // namespace

bool loadNarrativeData(const std::filesystem::path& path, NarrativeData& out, std::string& error)
{
    error.clear();
    json::Value root;
    std::string jerr;
    if (!json::parseFile(path, root, jerr)) {
        error = "narrative JSON read/parse failed: " + jerr;
        return false;
    }
    if (!root.isObject()) {
        error = "narrative root must be an object";
        return false;
    }

    NarrativeData tmp;
    if (!readShots(root, "opening", tmp.openingShots, error) ||
        !readShots(root, "ending", tmp.endingShots, error)) {
        return false;
    }

    const json::Value* titles = root.find("spellbookTitles");
    if (!titles || !titles->isArray() || titles->array.size() != 3) {
        error = "spellbookTitles must be an array of 3 strings";
        return false;
    }
    for (const json::Value& t : titles->array) {
        if (!t.isString() || t.string.empty()) {
            error = "spellbookTitles items must be non-empty strings";
            return false;
        }
        tmp.spellbookTitles.push_back(t.string);
    }

    const json::Value* post = root.find("endingPostDialogue");
    if (!post || !post->isArray() || post->array.empty()) {
        error = "endingPostDialogue must be a non-empty array of strings";
        return false;
    }
    for (const json::Value& line : post->array) {
        if (!line.isString() || line.string.empty()) {
            error = "endingPostDialogue items must be non-empty strings";
            return false;
        }
        tmp.endingPostDialogue.push_back(line.string);
    }

    tmp.loaded = true;
    out = std::move(tmp);
    return true;
}

NarrativeData makeBuiltinNarrativeData()
{
    NarrativeData d;
    d.openingShots = {
        {
            "opening_mist_towers", 6.5f, "plaza",
            glm::vec3(0.0f, -55.0f, 18.0f), glm::vec3(0.0f, 0.0f, 2.0f), 10.0f,
            {"黄昏，旅行魔法师莱娅走进麦溪村，只想借宿一晚。",
             "风车停了，水渠不响，山顶也没有火光。"},
        },
        {
            "opening_half_flatbread", 7.0f, "miya",
            glm::vec3(-2.2f, -2.6f, 1.5f), glm::vec3(0.4f, 0.3f, 0.9f), 0.0f,
            {"有个叫米娅的孩子，把最后一点面粉和成薄饼。",
             "她把饼掰成两半，把大的一半留给了我。"},
        },
        {
            "opening_orb_understanding", 7.5f, "chief",
            glm::vec3(1.8f, -2.8f, 1.6f), glm::vec3(0.0f, 0.0f, 1.2f), -1.5f,
            {"村长奥顿说：先去三座堡垒取回宝珠。老话讲——宝珠不给力量，只给理解。",
             "莱娅：我去看看。"},
        },
    };

    d.endingShots = {
        {
            "ending_valley_lights", 9.0f, "plaza",
            glm::vec3(-28.0f, -32.0f, 22.0f), glm::vec3(0.0f, 0.0f, 2.0f), 6.0f,
            {"三道封印尽解，三塔的光重新照进麦溪村的山谷。",
             "灰紫的残雾散开了，晚归的人看得见每一扇亮着的窗。"},
        },
        {
            "ending_windmill_turns", 9.0f, "windmill",
            glm::vec3(6.0f, -14.0f, 6.0f), glm::vec3(0.0f, 0.0f, 7.0f), 2.0f,
            {"第一道真相：蚀影是黯蚀造的，守护者却是山谷的朋友。",
             "风车的叶片重新转动，新磨的面粉香飘出了磨坊。"},
        },
        {
            "ending_clear_water_fields", 9.0f, "watermill",
            glm::vec3(8.0f, -12.0f, 5.0f), glm::vec3(0.0f, 0.0f, 3.0f), 2.0f,
            {"三道试炼考的从来不是魔法，而是信使、治水与守夜人的日常。",
             "清水顺着旧渠流进梯田，水车吱呀着唱起熟悉的调子。"},
        },
        {
            "ending_beacon_mountain", 9.0f, "beacon",
            glm::vec3(0.0f, -16.0f, 4.0f), glm::vec3(0.0f, 0.0f, 14.0f), 3.0f,
            {"魔法最好的用处，是让平常的日子少一点难。",
             "烽火映红了山坡，山下的灯火一盏一盏跟着亮了起来。"},
        },
        {
            "ending_fire_and_bread", 10.0f, "plaza",
            glm::vec3(2.2f, -3.2f, 1.4f), glm::vec3(0.0f, 0.0f, 1.1f), 0.0f,
            {"她把围巾系好。这一次，没人再只吃硬饼。",
             "面包的香气混着炉火声，麦溪村今晚不用早点熄灯。"},
        },
        {
            "ending_far_dark_smoke", 10.0f, "plaza_far",
            glm::vec3(0.0f, -60.0f, 45.0f), glm::vec3(0.0f, 120.0f, 30.0f), -8.0f,
            {"远山的黑烟还在。蚀王没有消失，只是睡得比从前浅了。",
             "可山谷里的灯还亮着。她把围巾系紧，知道路还在前方。"},
        },
    };

    d.spellbookTitles = {"信使的铃", "恰好的刻度", "怕黑的灯"};
    d.endingPostDialogue = {
        "米娅：这是用磨坊旧帆布缝的围巾……别在山里冻着。",
        "莱娅：我还会回来吃面包。",
        "奥顿：麦溪村的炉火给你留着，常回来坐坐。",
    };
    d.loaded = true;
    return d;
}

std::string chooseNpcDialogueStageKey(const NpcDialogueContext& ctx)
{
    if (ctx.visiting) return "visiting";
    if (ctx.clean) return "afterClean";
    if (ctx.hasOrb) return "hasOrbNotClean";
    if (ctx.finaleDone) return "epilogueFreeRoam";
    return "intro";
}

void runNarrativeDataSelfTests(const std::function<void(bool, const std::string&, const std::string&)>& check)
{
    constexpr const char* kGroup = "EXP/UIAudioSave";
    const NarrativeData builtin = makeBuiltinNarrativeData();

    check(builtin.loaded && builtin.openingShots.size() == 3 &&
          totalDuration(builtin.openingShots) >= 18.0f && totalDuration(builtin.openingShots) <= 22.0f &&
          nearFloat(totalDuration(builtin.openingShots), 21.0f), kGroup,
          "narrative: builtin opening 3 shots total 21s within 18-22s");

    check(nearFloat(builtin.openingShots[0].duration, 6.5f) && builtin.openingShots[0].anchorKey == "plaza" &&
          nearFloat(builtin.openingShots[0].moveIn, 10.0f) &&
          nearFloat(builtin.openingShots[1].duration, 7.0f) && builtin.openingShots[1].anchorKey == "miya" &&
          nearFloat(builtin.openingShots[2].duration, 7.5f) && builtin.openingShots[2].anchorKey == "chief",
          kGroup, "narrative: builtin opening durations and anchors match staging");

    check(builtin.endingShots.size() == 6 &&
          totalDuration(builtin.endingShots) >= 50.0f && totalDuration(builtin.endingShots) <= 60.0f &&
          nearFloat(totalDuration(builtin.endingShots), 56.0f), kGroup,
          "narrative: builtin ending 6 shots total 56s within 50-60s");

    const char* expectedEndingAnchors[6] = {"plaza", "windmill", "watermill", "beacon", "plaza", "plaza_far"};
    bool endingAnchorsOk = true;
    for (int i = 0; i < 6; ++i) {
        if (builtin.endingShots[i].anchorKey != expectedEndingAnchors[i]) endingAnchorsOk = false;
    }
    check(endingAnchorsOk, kGroup, "narrative: ending six landmark anchor keys in order");

    check(allSubtitlesValid(builtin), kGroup,
          "narrative: every opening/ending shot has non-empty subtitles");

    check(builtin.spellbookTitles.size() == 3 && builtin.spellbookTitles[0] == "信使的铃" &&
          builtin.spellbookTitles[1] == "恰好的刻度" && builtin.spellbookTitles[2] == "怕黑的灯" &&
          builtin.endingPostDialogue.size() == 3 && !builtin.endingPostDialogue[0].empty() &&
          !builtin.endingPostDialogue[1].empty() && !builtin.endingPostDialogue[2].empty(),
          kGroup, "narrative: builtin spellbook titles and post dialogue complete");

    // 对话优先级互斥断言。
    check(chooseNpcDialogueStageKey({true, true, true, true}) == "visiting" &&
          chooseNpcDialogueStageKey({true, false, false, false}) == "visiting",
          kGroup, "narrative: dialogue priority visiting highest");
    check(chooseNpcDialogueStageKey({false, true, true, true}) == "afterClean", kGroup,
          "narrative: dialogue clean+hasOrb+finale -> afterClean");
    check(chooseNpcDialogueStageKey({false, false, true, true}) == "hasOrbNotClean", kGroup,
          "narrative: dialogue hasOrb+finale -> hasOrbNotClean");
    check(chooseNpcDialogueStageKey({false, false, false, true}) == "epilogueFreeRoam", kGroup,
          "narrative: dialogue finale only -> epilogueFreeRoam");
    check(chooseNpcDialogueStageKey({false, false, false, false}) == "intro", kGroup,
          "narrative: dialogue all false -> intro");

    // 文件读写与容错测试。
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "threetower_exp_narrative_selftest";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    std::string err;

    const std::filesystem::path validPath = dir / "narrative.json";
    {
        std::ofstream out(validPath, std::ios::binary | std::ios::trunc);
        out << narrativeToJson(builtin);
    }
    NarrativeData loaded;
    const bool ok = loadNarrativeData(validPath, loaded, err);
    check(ok && err.empty() && loaded.loaded && sameShots(loaded.openingShots, builtin.openingShots) &&
          sameShots(loaded.endingShots, builtin.endingShots) &&
          loaded.spellbookTitles == builtin.spellbookTitles &&
          loaded.endingPostDialogue == builtin.endingPostDialogue, kGroup,
          "narrative: valid JSON file loads with fields matching builtin");

    NarrativeData sentinel = builtin;
    sentinel.spellbookTitles = {"哨兵A", "哨兵B", "哨兵C"};
    sentinel.openingShots.resize(1);
    const NarrativeData beforeBad = sentinel;

    const std::filesystem::path badPath = dir / "bad_syntax.json";
    {
        std::ofstream out(badPath, std::ios::binary | std::ios::trunc);
        out << "{\"opening\": { \"shots\": [ ";
    }
    const bool badOk = loadNarrativeData(badPath, sentinel, err);
    check(!badOk && !err.empty() && sameShots(sentinel.openingShots, beforeBad.openingShots) &&
          sentinel.spellbookTitles == beforeBad.spellbookTitles && sentinel.loaded,
          kGroup, "narrative: bad JSON returns false and leaves out untouched");

    sentinel = beforeBad;
    check(!loadNarrativeData(dir / "does_not_exist.json", sentinel, err) && !err.empty() &&
          sameShots(sentinel.openingShots, beforeBad.openingShots) &&
          sentinel.spellbookTitles == beforeBad.spellbookTitles,
          kGroup, "narrative: missing file returns false and leaves out untouched");

    // schema 校验失败（duration<=0、offsetPos 长度错误、spellbookTitles 长度不为 3、shots 为空）。
    struct BadCase { const char* name; std::string body; };
    const std::string baseJson = narrativeToJson(builtin);
    auto replaceOnce = [](std::string text, const std::string& from, const std::string& to) {
        const std::size_t pos = text.find(from);
        if (pos != std::string::npos) text.replace(pos, from.size(), to);
        return text;
    };
    const BadCase cases[] = {
        {"non-positive duration", replaceOnce(baseJson, "\"duration\": 6.5", "\"duration\": 0")},
        {"bad offsetPos length", replaceOnce(baseJson, "[0, -55, 18]", "[0, 18]")},
        {"spellbookTitles wrong count", replaceOnce(baseJson, "\"信使的铃\", \"恰好的刻度\", \"怕黑的灯\"", "\"只有一页\"")},
        {"empty ending shots", replaceOnce(baseJson, shotsToJson(builtin.endingShots, "    "), "[]")},
    };
    bool allRejected = true;
    for (int i = 0; i < 4; ++i) {
        const std::filesystem::path p = dir / ("bad_schema_" + std::to_string(i) + ".json");
        {
            std::ofstream out(p, std::ios::binary | std::ios::trunc);
            out << cases[i].body;
        }
        NarrativeData keep = beforeBad;
        std::string caseErr;
        if (loadNarrativeData(p, keep, caseErr) || caseErr.empty() ||
            keep.spellbookTitles != beforeBad.spellbookTitles ||
            keep.openingShots.size() != beforeBad.openingShots.size()) {
            allRejected = false;
        }
    }
    check(allRejected, kGroup,
          "narrative: invalid schema (duration/offsetPos/titles/empty shots) rejected atomically");

    std::filesystem::remove_all(dir, ec);
}

} // namespace game
