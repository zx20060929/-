// PlaytestAgent：内置 JSONL 协议 + 虚拟输入 + 观察快照 + 高层动作。
// 设计见 docs/Agent自动化测试说明.md 与 .trae/documents/Agent自动化全流程测试方案.md。
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#pragma comment(lib, "ws2_32.lib")

#include "game/agent.h"

#include "game/ai.h"
#include "game/combat.h"
#include "game/input.h"
#include "game/json.h"
#include "game/session.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <limits>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace game {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDefaultDt = 1.0f / 60.0f;

// ---------------------------------------------------------------------------
// 轻量 JSON 写入器（UTF-8 直通；非有限浮点输出 0）
// ---------------------------------------------------------------------------
class JsonWriter {
public:
    std::string out;

    void beginObject()
    {
        prefixValue();
        out.push_back('{');
        first_.push_back(1);
        afterKey_ = false;
    }
    void endObject()
    {
        out.push_back('}');
        if (!first_.empty()) first_.pop_back();
        afterKey_ = false;
    }
    void beginArray()
    {
        prefixValue();
        out.push_back('[');
        first_.push_back(1);
        afterKey_ = false;
    }
    void endArray()
    {
        out.push_back(']');
        if (!first_.empty()) first_.pop_back();
        afterKey_ = false;
    }
    void name(std::string_view key)
    {
        containerPrefix();
        writeString(key);
        out.push_back(':');
        afterKey_ = true;
    }
    void valueNull()
    {
        prefixValue();
        out += "null";
    }
    void valueBool(bool v)
    {
        prefixValue();
        out += v ? "true" : "false";
    }
    void valueInt(long long v)
    {
        prefixValue();
        out += std::to_string(v);
    }
    void valueNumber(double v)
    {
        prefixValue();
        if (!std::isfinite(v)) {
            out += "0";
            return;
        }
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.4f", v);
        std::string s(buf);
        if (s.find('.') != std::string::npos) {
            while (!s.empty() && s.back() == '0') s.pop_back();
            if (!s.empty() && s.back() == '.') s.pop_back();
        }
        if (s == "-0" || s.empty()) s = "0";
        out += s;
    }
    void valueString(std::string_view v)
    {
        prefixValue();
        writeString(v);
    }

    void writeKeyString(std::string_view k, std::string_view v)
    {
        name(k);
        valueString(v);
    }
    void writeKeyBool(std::string_view k, bool v)
    {
        name(k);
        valueBool(v);
    }
    void writeKeyInt(std::string_view k, long long v)
    {
        name(k);
        valueInt(v);
    }
    void writeKeyNumber(std::string_view k, double v)
    {
        name(k);
        valueNumber(v);
    }

private:
    std::vector<char> first_;
    bool afterKey_ = false;

    void containerPrefix()
    {
        if (!first_.empty()) {
            if (!first_.back()) out.push_back(',');
            first_.back() = 0;
        }
    }
    void prefixValue()
    {
        if (afterKey_) {
            afterKey_ = false;
            return;
        }
        containerPrefix();
    }
    void writeString(std::string_view s)
    {
        out.push_back('"');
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
        out.push_back('"');
    }
};

void writeVec3(JsonWriter& w, const glm::vec3& v)
{
    w.beginArray();
    w.valueNumber(v.x);
    w.valueNumber(v.y);
    w.valueNumber(v.z);
    w.endArray();
}

void writeVec2(JsonWriter& w, const glm::vec2& v)
{
    w.beginArray();
    w.valueNumber(v.x);
    w.valueNumber(v.y);
    w.endArray();
}

const json::Value* field(const json::Value& obj, const char* key)
{
    return obj.isObject() ? obj.find(key) : nullptr;
}

std::string stringField(const json::Value& obj, const char* key, const std::string& fallback = {})
{
    const json::Value* v = field(obj, key);
    return (v && v->isString()) ? v->string : fallback;
}

double numberField(const json::Value& obj, const char* key, double fallback)
{
    const json::Value* v = field(obj, key);
    return (v && v->isNumber()) ? v->number : fallback;
}

bool boolField(const json::Value& obj, const char* key, bool fallback)
{
    const json::Value* v = field(obj, key);
    return (v && v->isBool()) ? v->boolean : fallback;
}

const char* elementStr(Element e)
{
    switch (e) {
    case Element::Wind: return "wind";
    case Element::Water: return "water";
    case Element::Fire: return "fire";
    }
    return "wind";
}

int elementIndex(Element e)
{
    return static_cast<int>(e);
}

const char* aiStateStr(AiState s)
{
    switch (s) {
    case AiState::Idle: return "idle";
    case AiState::Patrol: return "patrol";
    case AiState::Chase: return "chase";
    case AiState::Attack: return "attack";
    case AiState::Hurt: return "hurt";
    case AiState::Dead: return "dead";
    }
    return "none";
}

const char* castPhaseStr(CastPhase p)
{
    switch (p) {
    case CastPhase::Idle: return "idle";
    case CastPhase::Charging: return "charging";
    case CastPhase::Channeling: return "channeling";
    }
    return "idle";
}

const char* bossPhaseStr(BossPhase p)
{
    switch (p) {
    case BossPhase::Dormant: return "dormant";
    case BossPhase::Intro: return "intro";
    case BossPhase::Combat: return "combat";
    case BossPhase::Shield: return "shield";
    case BossPhase::Window: return "window";
    case BossPhase::Phase2: return "phase2";
    case BossPhase::Window2: return "window2";
    case BossPhase::Defeated: return "defeated";
    case BossPhase::Outro: return "outro";
    case BossPhase::Done: return "done";
    }
    return "dormant";
}

const char* ignitableStateStr(IgnitableState st)
{
    switch (st) {
    case IgnitableState::Unlit: return "unlit";
    case IgnitableState::Burning: return "burning";
    case IgnitableState::Ember: return "ember";
    case IgnitableState::Scorched: return "scorched";
    }
    return "unlit";
}

float horizontalDist(const glm::vec3& a, const glm::vec3& b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

uint64_t fnv1a(uint64_t h, std::string_view s)
{
    for (unsigned char c : s) {
        h ^= static_cast<uint64_t>(c);
        h *= 1099511628211ull;
    }
    return h;
}

uint64_t fnv1aNum(uint64_t h, double v)
{
    const long long q = static_cast<long long>(std::llround(v * 1000.0));
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%lld", q);
    return fnv1a(h, buf);
}

const char* interactionKind(const InteractionDef& in)
{
    if (!in.grantOrb.empty()) return "orb";
    if (!in.diaryKey.empty()) return "diary";
    if (!in.dialogueKey.empty()) return "dialogue";
    if (!in.solvePuzzle.empty() || !in.requiresPuzzle.empty()) return "puzzle";
    if (!in.teleportAnchor.empty() || in.returnToEntry) return "teleport";
    return "read";
}

bool actionFromName(std::string name, Action& out)
{
    for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    static const std::pair<const char*, Action> kMap[] = {
        {"jump", Action::Jump},       {"sprint", Action::Sprint},     {"interact", Action::Interact},
        {"basic_magic", Action::BasicMagic}, {"charged_magic", Action::ChargedMagic},
        {"magic", Action::ChargedMagic}, {"wheel", Action::Wheel},
        {"wheel_slot_1", Action::WheelSlot1}, {"wheel_slot_2", Action::WheelSlot2},
        {"wheel_slot_3", Action::WheelSlot3}, {"wheel_slot_4", Action::WheelSlot4},
        {"pause", Action::Pause},     {"debug_hud", Action::DebugHud}, {"help", Action::Help},
        {"lock_on", Action::LockOn},  {"lockon", Action::LockOn},
    };
    for (const auto& kv : kMap) {
        if (name == kv.first) {
            out = kv.second;
            return true;
        }
    }
    return false;
}

std::string joinStrings(const std::unordered_set<std::string>& set)
{
    std::string out;
    bool first = true;
    for (const std::string& s : set) {
        if (!first) out += ",";
        first = false;
        out += s;
    }
    return out;
}

} // namespace

// ---------------------------------------------------------------------------
// Impl
// ---------------------------------------------------------------------------
struct PlaytestAgentImpl {
    enum class Error {
        None, BadRequest, NotFound, WrongMode, OutOfRange, OrbRequired, Timeout, Stuck, Dead, NotAvailable,
        Internal
    };

    struct CmdOutcome {
        bool ok = true;
        std::string data;
        std::string code;
        std::string message;
    };

    struct Resolved {
        bool ok = false;
        std::string kind;   // anchor / interactable / target / actor / ignitable / player / point
        std::string id;
        glm::vec3 pos{0.0f, 0.0f, 0.0f};
    };

    struct MoveResult {
        bool reached = false;
        bool timedOut = false;
        bool stuck = false;
        std::string errorCode;
        std::string errorMessage;
        float elapsed = 0.0f;
        float finalDistance = 0.0f;
        int waypointsDone = 0;
        int frames = 0;
    };

    GameSession& s;
    PlaytestAgent::FrameFn frameStep;
    int port = 8765;
    SOCKET listenSock = INVALID_SOCKET;
    SOCKET clientSock = INVALID_SOCKET;
    bool wsaInited = false;
    std::string rxBuf;
    long long frameCount = 0;
    bool quitRequested = false;

    PlaytestAgentImpl(GameSession& session, PlaytestAgent::FrameFn fn, int listenPort)
        : s(session), frameStep(std::move(fn)), port(listenPort)
    {
    }

    ~PlaytestAgentImpl() { closeSockets(); }

    void closeSockets()
    {
        if (clientSock != INVALID_SOCKET) {
            closesocket(clientSock);
            clientSock = INVALID_SOCKET;
        }
        if (listenSock != INVALID_SOCKET) {
            closesocket(listenSock);
            listenSock = INVALID_SOCKET;
        }
        if (wsaInited) {
            WSACleanup();
            wsaInited = false;
        }
    }

    // ---------- socket ----------
    bool listen(std::string& error)
    {
        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            error = "WSAStartup failed";
            return false;
        }
        wsaInited = true;
        listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listenSock == INVALID_SOCKET) {
            error = "socket() failed";
            return false;
        }
        BOOL yes = TRUE;
        setsockopt(listenSock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<unsigned short>(port));
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (bind(listenSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            error = "bind 127.0.0.1:" + std::to_string(port) + " failed";
            return false;
        }
        if (::listen(listenSock, 1) != 0) {
            error = "listen failed";
            return false;
        }
        std::printf("[agent] listening on 127.0.0.1:%d\n", port);
        std::fflush(stdout);
        return true;
    }

    bool sendAll(const std::string& text)
    {
        const char* p = text.data();
        int remaining = static_cast<int>(text.size());
        while (remaining > 0) {
            const int n = ::send(clientSock, p, remaining, 0);
            if (n <= 0) return false;
            p += n;
            remaining -= n;
        }
        return true;
    }

    int serve()
    {
        clientSock = accept(listenSock, nullptr, nullptr);
        if (clientSock == INVALID_SOCKET) return 1;
        BOOL nodelay = TRUE;
        setsockopt(clientSock, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&nodelay), sizeof(nodelay));
        std::printf("[agent] client connected\n");
        std::fflush(stdout);

        char buf[8192];
        while (!quitRequested) {
            const int n = recv(clientSock, buf, sizeof(buf), 0);
            if (n <= 0) break;
            rxBuf.append(buf, static_cast<size_t>(n));
            for (;;) {
                const std::size_t nl = rxBuf.find('\n');
                if (nl == std::string::npos) break;
                std::string line = rxBuf.substr(0, nl);
                rxBuf.erase(0, nl + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.empty()) continue;
                std::string resp = handleCommand(line);
                if (!sendAll(resp + "\n")) {
                    quitRequested = true;
                    break;
                }
                if (quitRequested) break;
            }
            if (rxBuf.size() > 256u * 1024u) {
                rxBuf.clear();
                sendAll(makeError(0, "BAD_REQUEST", "line too long", nullptr) + "\n");
            }
        }
        closeSockets();
        return 0;
    }

    std::string makeError(long long id, const std::string& code, const std::string& message,
                          const std::string* snapshot)
    {
        JsonWriter w;
        w.beginObject();
        w.writeKeyInt("id", id);
        w.writeKeyBool("ok", false);
        w.name("error");
        w.beginObject();
        w.writeKeyString("code", code);
        w.writeKeyString("message", message);
        w.endObject();
        if (snapshot && !snapshot->empty()) {
            w.name("data");
            w.out += *snapshot;
        }
        w.endObject();
        return w.out;
    }

    std::string makeOk(long long id, const std::string& data)
    {
        JsonWriter w;
        w.beginObject();
        w.writeKeyInt("id", id);
        w.writeKeyBool("ok", true);
        w.name("data");
        w.out += data;
        w.endObject();
        return w.out;
    }

    // ---------- 虚拟输入 / 帧推进 ----------
    void clearVirtualInput()
    {
        s.agentRaw_.fill(false);
        s.agentMove_ = glm::vec2(0.0f, 0.0f);
        s.agentLook_ = false;
    }

    bool runFrames(int frames, float dt, const std::function<void(int)>& setup, const std::string& shotPath,
                   std::string& error)
    {
        if (frames <= 0) return true;
        s.agentInputActive_ = true;
        for (int i = 0; i < frames; ++i) {
            clearVirtualInput();
            if (setup) setup(i);
            const std::string shot = (i == frames - 1) ? shotPath : std::string();
            if (!frameStep(dt, true, shot)) {
                error = "frame step failed (framebuffer or screenshot)";
                return false;
            }
            ++frameCount;
        }
        return true;
    }

    bool stepEmpty(int frames, float dt, const std::string& shotPath, std::string& error)
    {
        return runFrames(frames, dt, nullptr, shotPath, error);
    }

    bool pressEdge(Action action, float dt, std::string& error)
    {
        if (!runFrames(1, dt, [&](int) { s.agentRaw_[static_cast<std::size_t>(action)] = true; }, std::string(),
                       error))
            return false;
        return runFrames(1, dt, nullptr, std::string(), error);
    }

    // ---------- 模式 / 快照 ----------
    std::string modeString() const
    {
        if (s.titleMenu_) return "title";
        if (s.endingSummary_) return "ending_summary";
        if (s.storyActive_) return "story";
        if (s.dialogueOpen_) return "dialogue";
        if (s.diaryOpen_) return "diary";
        if (s.cinematic_.active()) return "cinematic";
        if (s.paused_) return "paused";
        if (s.deathSequenceActive_) return "death";
        if (s.fade_.active()) return "fade";
        if (s.wheel_.open()) return "wheel";
        return "playing";
    }

    bool isPlaying() const { return modeString() == "playing"; }

    std::string stateSignature() const
    {
        uint64_t h = 1469598103934665603ull;
        for (const std::string& id : s.save_.solvedPuzzles) h = fnv1a(h, id);
        for (const std::string& f : s.save_.flags) h = fnv1a(h, f);
        for (const std::string& o : s.save_.orbs) h = fnv1a(h, o);
        for (const std::string& d : s.save_.diaries) h = fnv1a(h, d);
        const ActorRuntime& actors = s.combat_.actors();
        for (int i = 0; i < actors.count(); ++i) {
            const ActorSpawn& sp = actors.spawn(i);
            h = fnv1a(h, sp.id);
            h = fnv1aNum(h, actors.alive(i) ? actors.hp(i) : -1.0f);
            h = fnv1aNum(h, actors.sameHitsTaken(i));
            h = fnv1aNum(h, actors.otherHitsTaken(i));
        }
        const IgnitableRuntime& ig = s.combat_.ignitables();
        for (int i = 0; i < ig.count(); ++i) {
            h = fnv1aNum(h, static_cast<int>(ig.state(i)));
            h = fnv1aNum(h, ig.timer(i));
        }
        for (const PuzzleDef& p : s.puzzleData_.puzzles()) {
            if (p.scene != s.activeScene_) continue;
            h = fnv1a(h, p.id);
            h = fnv1aNum(h, s.puzzles_.sequenceIndex(p.id));
            h = fnv1aNum(h, s.puzzles_.progressOf(p.id));
            h = fnv1aNum(h, s.puzzles_.counterOf(p.id));
            h = fnv1aNum(h, s.puzzles_.isSolved(p.id) ? 1.0 : 0.0);
        }
        h = fnv1aNum(h, s.hpHalf_);
        h = fnv1aNum(h, static_cast<int>(s.boss_.phase()));
        h = fnv1aNum(h, s.boss_.rootExposure());
        h = fnv1aNum(h, s.tideLevel_);
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(h));
        return buf;
    }

    std::string buildSnapshot()
    {
        JsonWriter w;
        w.beginObject();
        w.writeKeyInt("frame", frameCount);
        w.writeKeyNumber("sim_time", s.simTime_);
        w.writeKeyNumber("play_time", s.playTime_);
        w.writeKeyString("mode", modeString());
        w.writeKeyBool("paused", s.paused_);
        w.writeKeyBool("fade_active", s.fade_.active());
        w.writeKeyNumber("fade_alpha", s.fade_.alpha());
        w.writeKeyBool("death_sequence_active", s.deathSequenceActive_);
        w.writeKeyBool("wheel_open", s.wheel_.open());
        w.writeKeyBool("world_frozen", s.worldFrozenForRender());
        w.writeKeyString("last_toast", s.lastToastText_);
        w.writeKeyNumber("toast_remaining", s.saveToast_);
        w.writeKeyString("save_notice", s.saveNotice_);

        // scene
        const SceneDef* def = s.world_.findScene(s.activeScene_);
        w.name("scene");
        w.beginObject();
        w.writeKeyString("id", s.activeScene_);
        w.writeKeyString("name", def ? def->name : std::string());
        w.writeKeyString("kind", def ? def->kind : std::string());
        w.writeKeyInt("group", s.activeSceneGroup_);
        w.endObject();

        // player
        const PlayerState& ps = s.player_.state();
        const PlayerCombatState& pcs = s.combat_.snapshot().player;
        w.name("player");
        w.beginObject();
        w.name("pos");
        writeVec3(w, ps.pos);
        w.writeKeyNumber("yaw", ps.yaw);
        w.writeKeyNumber("speed", ps.speed);
        w.writeKeyBool("grounded", ps.grounded);
        w.writeKeyInt("hp_half", s.hpHalf_);
        w.writeKeyInt("max_hp_half", s.maxHpHalf_);
        // G8：Q 锁定与手柄状态（自动化脚本据此核对锁定生效）
        w.writeKeyBool("lock_active", s.lockActive());
        w.writeKeyString("lock_target", s.lockTargetId());
        w.writeKeyNumber("lock_distance", s.lockActive()
                                                ? glm::length(s.lockTargetPos() -
                                                              (ps.pos + glm::vec3(0.0f, 0.0f, 1.15f)))
                                                : 0.0f);
        w.writeKeyBool("gamepad", s.gamepadConnected());
        w.writeKeyBool("dead", pcs.dead);
        w.writeKeyBool("move_locked", s.moveGate_.locked);
        w.writeKeyString("element", elementStr(pcs.element));
        w.writeKeyNumber("cooldown", pcs.cooldown);
        w.writeKeyNumber("cooldown_total", pcs.cooldownTotal);
        w.writeKeyBool("sprinting", pcs.sprinting);
        w.writeKeyNumber("invulnerable", pcs.invulnerable);
        w.writeKeyInt("death_count", s.deathCount_);
        w.name("cast");
        w.beginObject();
        w.writeKeyString("phase", castPhaseStr(pcs.castPhase));
        w.writeKeyNumber("charge_time", pcs.chargeTime);
        w.writeKeyNumber("channel_time", pcs.channelTime);
        w.endObject();
        w.name("orbs");
        w.beginObject();
        w.writeKeyBool("wind", s.hasOrb("wind"));
        w.writeKeyBool("water", s.hasOrb("water"));
        w.writeKeyBool("fire", s.hasOrb("fire"));
        w.endObject();
        w.name("camera");
        w.beginObject();
        w.writeKeyNumber("yaw", s.camYaw_);
        w.writeKeyNumber("pitch", s.camPitch_);
        w.writeKeyNumber("dist", s.camDist_);
        w.writeKeyNumber("effective_dist", s.camEffDist_);
        w.endObject();
        w.endObject();

        // progress
        w.name("progress");
        w.beginObject();
        auto writeSet = [&](const char* key, const std::set<std::string>& set) {
            w.name(key);
            w.beginArray();
            for (const std::string& v : set) w.valueString(v);
            w.endArray();
        };
        writeSet("flags", s.save_.flags);
        writeSet("solved_puzzles", s.save_.solvedPuzzles);
        writeSet("orbs", s.save_.orbs);
        writeSet("defeated_captains", s.save_.defeatedCaptains);
        writeSet("diaries", s.save_.diaries);
        // G7：村庄收集进度（已开宝箱与心之碎片累计数）纳入观测，供自动化通关脚本核对。
        writeSet("chests", s.save_.chests);
        w.writeKeyInt("heart_shards", s.heartShardTotal());
        w.writeKeyInt("tide_level", s.tideLevel_);
        w.writeKeyString("checkpoint", s.checkpointId_);
        // G9：昼夜 / 天气 / 污染色阶 / 热扭曲热源数，供自动化脚本核对
        w.writeKeyNumber("hours", s.dayNight_.hours());
        w.writeKeyString("weather", s.weather_.kindName());
        w.writeKeyNumber("night", s.dayNight_.nightFactor());
        w.writeKeyNumber("pollution", s.pollutionGrade_);
        w.writeKeyInt("heat_points", s.heatPointCount_);
        auto writeBools = [&](const char* key, const bool* arr, int n) {
            w.name(key);
            w.beginArray();
            for (int i = 0; i < n; ++i) w.valueBool(arr[i]);
            w.endArray();
        };
        writeBools("clean", s.clean_, kBuildings);
        writeBools("seal_broken", s.sealBroken_, kBuildings);
        writeBools("corrupt", s.corrupt_, kFortresses);
        // G8：因果光线（环境提示层）当前连线，供自动化脚本定位并截图核对。
        w.name("causal_links");
        w.beginArray();
        for (const GameSession::CausalLink& cl : s.causalLinks_) {
            w.beginObject();
            w.writeKeyString("puzzle", cl.puzzle);
            w.name("from");
            writeVec3(w, cl.a);
            w.name("to");
            writeVec3(w, cl.b);
            w.endObject();
        }
        w.endArray();
        w.endObject();

        w.writeKeyString("objective", s.objectiveText());
        w.writeKeyString("prompt", s.promptText_);
        w.writeKeyInt("hint_queue_len", static_cast<int>(s.hintQueue_.size()));

        // modals
        w.name("story");
        w.beginObject();
        w.writeKeyBool("active", s.storyActive_);
        w.writeKeyString("name", s.storyName_);
        w.writeKeyInt("line", s.storyLine_);
        w.writeKeyInt("line_count", static_cast<int>(s.storyLineKeys_.size()));
        w.writeKeyBool("skippable", s.storyActive_);
        w.endObject();

        w.name("dialogue");
        w.beginObject();
        w.writeKeyBool("open", s.dialogueOpen_);
        w.writeKeyString("id", s.dialogueId_);
        w.writeKeyInt("reply_option", s.dialogueReplyOption_);
        {
            const DialogueDef* dlg = s.texts_.findDialogue(s.dialogueId_);
            w.writeKeyInt("option_count", dlg ? static_cast<int>(dlg->options.size()) : 0);
        }
        w.endObject();

        w.name("diary");
        w.beginObject();
        w.writeKeyBool("open", s.diaryOpen_);
        w.writeKeyString("key", s.diaryKey_);
        w.endObject();

        w.name("cinematic");
        w.beginObject();
        w.writeKeyBool("active", s.cinematic_.active());
        w.writeKeyString("id", s.cinematic_.id());
        w.writeKeyBool("skippable", s.cinematic_.skippable());
        w.endObject();

        w.name("ending_summary");
        w.beginObject();
        w.writeKeyBool("active", s.endingSummary_);
        w.writeKeyNumber("time", s.endingSummaryTime_);
        w.writeKeyNumber("play_time", s.playTime_);
        w.writeKeyInt("death_count", s.deathCount_);
        w.writeKeyInt("diary_count", static_cast<int>(s.save_.diaries.size()));
        {
            std::unordered_set<std::string> all;
            for (const InteractionDef& in : s.puzzleData_.interactions())
                if (!in.diaryKey.empty()) all.insert(in.diaryKey);
            w.writeKeyInt("diary_total", static_cast<int>(all.size()));
        }
        w.endObject();

        // anchors
        w.name("anchors");
        w.beginArray();
        if (s.scene_) {
            for (const Anchor& a : s.scene_->anchors) {
                if (a.sceneGroup != s.activeSceneGroup_) continue;
                if (a.name.rfind("ANCHOR_", 0) != 0) continue;
                w.beginObject();
                w.writeKeyString("name", a.name);
                w.name("pos");
                writeVec3(w, a.world);
                w.endObject();
            }
        }
        w.endArray();

        // exit / doors
        w.name("exit");
        w.beginObject();
        if (def && !def->isOutdoor()) {
            glm::vec3 ep(0.0f);
            if (s.anchorPosition(s.activeScene_, def->exitAnchor, ep)) {
                w.writeKeyBool("found", true);
                w.writeKeyString("anchor", def->exitAnchor);
                w.name("pos");
                writeVec3(w, ep);
                w.writeKeyNumber("radius", def->exitRadius);
                w.writeKeyBool("disarmed", s.disarmExit_);
            } else {
                w.writeKeyBool("found", false);
            }
        } else {
            w.writeKeyBool("found", false);
        }
        w.endObject();

        w.name("doors");
        w.beginArray();
        const SceneDef* outdoor = s.world_.outdoor();
        if (outdoor) {
            for (const DoorDef& d : outdoor->doors) {
                glm::vec3 dp(0.0f);
                const bool found = s.anchorPosition(s.activeScene_, d.anchor, dp);
                w.beginObject();
                w.writeKeyString("id", d.id);
                w.writeKeyString("anchor", d.anchor);
                w.writeKeyBool("found", found);
                if (found) {
                    w.name("pos");
                    writeVec3(w, dp);
                }
                w.writeKeyString("to_scene", d.toScene);
                w.writeKeyString("requires_orb", d.requiresOrb);
                w.writeKeyBool("gate_open", doorOrbGateOpen(d, s.hasOrb("wind"), s.hasOrb("water"),
                                                            s.hasOrb("fire")));
                w.writeKeyBool("disarmed", s.disarmDoorId_ == d.id);
                w.writeKeyNumber("radius", d.radius);
                w.endObject();
            }
        }
        w.endArray();

        // interactables
        w.name("interactables");
        w.beginArray();
        for (const auto& ai : s.sceneInteractions_) {
            const InteractionDef& in = *ai.def;
            w.beginObject();
            w.writeKeyString("id", in.id);
            w.writeKeyString("kind", interactionKind(in));
            w.writeKeyString("prompt", s.texts_.get(in.promptKey));
            w.name("pos");
            writeVec3(w, ai.pos);
            w.writeKeyNumber("radius", in.radius);
            w.writeKeyNumber("distance", horizontalDist(ps.pos, ai.pos));
            w.writeKeyBool("available", s.interactionAvailable(in));
            w.writeKeyString("requires_puzzle", in.requiresPuzzle);
            w.writeKeyString("requires_flag", in.requiresFlag);
            w.writeKeyString("solve_puzzle", in.solvePuzzle);
            w.writeKeyString("grant_orb", in.grantOrb);
            w.writeKeyString("diary_key", in.diaryKey);
            w.writeKeyString("dialogue_key", in.dialogueKey);
            w.writeKeyString("teleport_anchor", in.teleportAnchor);
            w.writeKeyBool("return_to_entry", in.returnToEntry);
            w.endObject();
        }
        w.endArray();

        // puzzles (current scene)
        w.name("puzzles");
        w.beginArray();
        for (const PuzzleDef& p : s.puzzleData_.puzzles()) {
            if (p.scene != s.activeScene_) continue;
            w.beginObject();
            w.writeKeyString("id", p.id);
            w.writeKeyString("scene", p.scene);
            w.writeKeyString("type", p.type);
            w.writeKeyString("step_action", p.stepAction);
            w.writeKeyBool("solved", s.puzzles_.isSolved(p.id));
            w.writeKeyInt("seq_index", s.puzzles_.sequenceIndex(p.id));
            w.writeKeyInt("seq_len", static_cast<int>(p.steps.size()));
            w.writeKeyNumber("progress", s.puzzles_.progressOf(p.id));
            w.writeKeyInt("counter", s.puzzles_.counterOf(p.id));
            w.writeKeyInt("counter_min", p.counterMin);
            w.writeKeyInt("counter_max", p.counterMax);
            w.writeKeyInt("counter_goal", p.counterGoal);
            w.writeKeyBool("drives_tide", p.drivesTide);
            w.name("steps");
            w.beginArray();
            for (const std::string& st : p.steps) w.valueString(st);
            w.endArray();
            w.name("requires");
            w.beginArray();
            for (const std::string& r : p.requiresPuzzles) w.valueString(r);
            w.endArray();
            w.name("locked_targets");
            w.beginArray();
            for (const std::string& r : p.lockAfterSolvedTargets) w.valueString(r);
            w.endArray();
            w.endObject();
        }
        w.endArray();

        // reaction targets
        w.name("targets");
        w.beginArray();
        for (const ReactionTarget& rt : s.combat_.targets()) {
            const TargetDef* td = nullptr;
            for (const TargetDef& t : s.combatData_.targets())
                if (t.id == rt.id) {
                    td = &t;
                    break;
                }
            const ReactionDef* rd = s.magicData_.findReaction(rt.reaction);
            (void)td;
            w.beginObject();
            w.writeKeyString("id", rt.id);
            w.writeKeyString("reaction", rt.reaction);
            w.writeKeyString("part", rt.part);
            w.name("center");
            writeVec3(w, rt.center);
            w.name("half_extents");
            writeVec3(w, rt.halfExtents);
            w.writeKeyBool("continuous", rt.continuous);
            w.name("actions");
            w.beginObject();
            const Element elems[3] = {Element::Wind, Element::Water, Element::Fire};
            for (Element el : elems) {
                w.name(elementStr(el));
                w.beginObject();
                w.writeKeyString("basic", rd ? rd->action(el, CastTier::Basic) : std::string());
                w.writeKeyString("charged", rd ? rd->action(el, CastTier::Charged) : std::string());
                w.endObject();
            }
            w.endObject();
            // 关联谜题进度
            const PuzzleDef* related = nullptr;
            for (const PuzzleDef& p : s.puzzleData_.puzzles()) {
                if (p.scene != s.activeScene_) continue;
                bool match = false;
                for (const std::string& st : p.steps)
                    if (st == rt.id) {
                        match = true;
                        break;
                    }
                if (!match) {
                    for (const CounterStepDef& cs : p.counterSteps)
                        if (cs.target == rt.id) {
                            match = true;
                            break;
                        }
                }
                if (match) {
                    related = &p;
                    break;
                }
            }
            w.name("puzzle");
            w.beginObject();
            w.writeKeyString("id", related ? related->id : std::string());
            w.writeKeyString("step_action", related ? related->stepAction : std::string());
            w.writeKeyBool("solved", related ? s.puzzles_.isSolved(related->id) : false);
            w.writeKeyInt("seq_index", related ? s.puzzles_.sequenceIndex(related->id) : 0);
            w.writeKeyInt("seq_len", related ? static_cast<int>(related->steps.size()) : 0);
            w.writeKeyNumber("progress", related ? s.puzzles_.progressOf(related->id) : 0.0f);
            w.writeKeyInt("counter", related ? s.puzzles_.counterOf(related->id) : 0);
            w.endObject();
            w.endObject();
        }
        w.endArray();

        // enemies
        w.name("enemies");
        w.beginArray();
        {
            const ActorRuntime& actors = s.combat_.actors();
            for (int i = 0; i < actors.count(); ++i) {
                const ActorSpawn& sp = actors.spawn(i);
                const EnemyDef* ed = actors.def(i);
                const bool dormant = actors.dormant(i);
                const bool alive = actors.alive(i);
                w.beginObject();
                w.writeKeyInt("index", i);
                w.writeKeyString("id", sp.id);
                w.writeKeyString("kind", sp.kind);
                w.writeKeyString("element", sp.element);
                w.name("pos");
                writeVec3(w, sp.pos);
                w.writeKeyNumber("distance", horizontalDist(ps.pos, sp.pos));
                w.writeKeyBool("alive", alive);
                w.writeKeyBool("dormant", dormant);
                w.writeKeyBool("dead", !alive && !dormant);
                w.writeKeyBool("is_boss", s.boss_.managesActor(sp.id));
                w.writeKeyBool("invulnerable", actors.invulnerable(i));
                w.writeKeyNumber("hp", actors.hp(i));
                w.writeKeyNumber("max_hp", ed ? ed->hp : 0.0f);
                w.writeKeyBool("hits_mode", ed ? ed->hitsMode : false);
                w.writeKeyInt("same_hits_taken", actors.sameHitsTaken(i));
                w.writeKeyInt("other_hits_taken", actors.otherHitsTaken(i));
                w.writeKeyInt("same_element_hits", ed ? ed->sameElementHits : 0);
                w.writeKeyInt("other_element_hits", ed ? ed->otherElementHits : 0);
                w.writeKeyBool("staggered", actors.staggered(i));
                w.writeKeyBool("wet", actors.wet(i));
                w.writeKeyBool("burning", actors.burning(i));
                w.writeKeyString("ai_state", s.ai_.managed(i) ? aiStateStr(s.ai_.state(i)) : "none");
                w.endObject();
            }
        }
        w.endArray();

        // boss
        w.name("boss");
        w.beginObject();
        w.writeKeyBool("configured", s.boss_.configured());
        if (s.boss_.configured()) {
            const BossDef& bd = s.boss_.def();
            w.writeKeyString("actor_id", s.boss_.actorId());
            w.writeKeyString("kind", s.combat_.actors().count() > s.boss_.actorIndex()
                                         ? s.combat_.actors().spawn(s.boss_.actorIndex()).kind
                                         : std::string());
            w.writeKeyString("template", bd.templateType);
            w.writeKeyString("phase", bossPhaseStr(s.boss_.phase()));
            w.writeKeyBool("phase2", s.boss_.phase2());
            w.writeKeyBool("defeated", s.boss_.defeated());
            w.writeKeyNumber("hp_fraction", s.boss_.hpFraction(s.combat_));
            w.writeKeyInt("shield_count", s.boss_.shieldCount());
            w.writeKeyInt("next_shield_index", s.boss_.rootIndex());
            w.writeKeyNumber("shield_exposure", s.boss_.rootExposure());
            w.writeKeyNumber("exposure_needed", bd.rootExposureNeeded);
            w.writeKeyBool("shield_washing", s.boss_.shieldWashing());
            w.writeKeyBool("window_open", s.boss_.windowOpen());
            w.writeKeyNumber("window_remaining", s.boss_.windowRemaining());
            w.writeKeyBool("enraged", s.boss_.enraged());
            w.writeKeyNumber("damage_gate_remaining", s.combat_.damageGateRemaining());
            w.name("shield_points");
            w.beginArray();
            for (int i = 0; i < s.boss_.shieldCount(); ++i) {
                const TargetDef* td = s.findShieldTarget(i);
                glm::vec3 pos(0.0f);
                if (i < static_cast<int>(s.cfgShieldPoints_.size())) pos = s.cfgShieldPoints_[static_cast<size_t>(i)];
                else if (td && s.anchorPosition(s.activeScene_, td->anchor, pos)) pos += td->offset;
                std::string elem;
                std::string tier;
                std::string action = bd.shieldAction;
                if (td) {
                    const ReactionDef* rd = s.magicData_.findReaction(td->reaction);
                    if (rd) {
                        const Element elems[3] = {Element::Fire, Element::Water, Element::Wind};
                        bool found = false;
                        for (Element el : elems) {
                            if (!found && rd->action(el, CastTier::Charged) == action) {
                                elem = elementStr(el);
                                tier = "charged";
                                found = true;
                            }
                        }
                        for (Element el : elems) {
                            if (!found && rd->action(el, CastTier::Basic) == action) {
                                elem = elementStr(el);
                                tier = "basic";
                                found = true;
                            }
                        }
                    }
                }
                w.beginObject();
                w.writeKeyInt("index", i);
                w.writeKeyString("target_id", td ? td->id : std::string());
                w.name("pos");
                writeVec3(w, pos);
                w.writeKeyBool("hidden", s.boss_.rootHidden(i));
                w.writeKeyNumber("exposure", i == s.boss_.rootIndex() ? s.boss_.rootExposure() : 0.0f);
                w.writeKeyString("action", action);
                w.writeKeyString("action_element", elem);
                w.writeKeyString("action_tier", tier);
                w.endObject();
            }
            w.endArray();
        }
        w.endObject();

        // ignitables
        w.name("ignitables");
        w.beginArray();
        {
            const IgnitableRuntime& ig = s.combat_.ignitables();
            for (int i = 0; i < ig.count(); ++i) {
                const IgnitableDef* d = ig.def(i);
                if (!d) continue;
                w.beginObject();
                w.writeKeyString("id", d->id);
                w.name("pos");
                writeVec3(w, d->position);
                w.writeKeyString("state", ignitableStateStr(ig.state(i)));
                w.writeKeyNumber("timer", ig.timer(i));
                w.endObject();
            }
        }
        w.endArray();

        w.endObject();
        return w.out;
    }

    std::string snapshotWithResult(const std::string& resultJson)
    {
        std::string snap = buildSnapshot();
        if (!snap.empty() && snap.back() == '}') snap.pop_back();
        snap += ",\"result\":";
        snap += resultJson;
        snap += "}";
        return snap;
    }

    CmdOutcome okResult(const std::string& resultJson)
    {
        CmdOutcome o;
        o.ok = true;
        o.data = snapshotWithResult(resultJson);
        return o;
    }

    CmdOutcome fail(const std::string& code, const std::string& message)
    {
        CmdOutcome o;
        o.ok = false;
        o.code = code;
        o.message = message;
        return o;
    }

    // ---------- 目标解析 ----------
    bool resolveByKind(const std::string& kind, const std::string& id, Resolved& out, std::string& err)
    {
        out = Resolved{};
        out.kind = kind;
        out.id = id;
        if (kind == "player") {
            out.pos = s.player_.state().pos;
            out.ok = true;
            return true;
        }
        if (kind == "anchor") {
            if (!s.anchorPosition(s.activeScene_, id, out.pos)) {
                err = "anchor not found in active scene: " + id;
                return false;
            }
            out.ok = true;
            return true;
        }
        if (kind == "interactable" || kind == "interact") {
            for (const auto& ai : s.sceneInteractions_) {
                if (ai.def->id == id) {
                    out.kind = "interactable";
                    out.pos = ai.pos;
                    out.ok = true;
                    return true;
                }
            }
            const InteractionDef* in = s.puzzleData_.findInteraction(id);
            if (!in || in->scene != s.activeScene_) {
                err = "interaction not found in active scene: " + id;
                return false;
            }
            out.kind = "interactable";
            if (in->hasPosition) {
                out.pos = in->position;
                if (s.activeSceneGroup_ == 0) out.pos.z = s.terrain_.heightAt(out.pos.x, out.pos.y);
                out.ok = true;
                return true;
            }
            glm::vec3 p(0.0f);
            if (!s.anchorPosition(s.activeScene_, in->anchor, p)) {
                err = "interaction anchor missing: " + in->anchor;
                return false;
            }
            out.pos = p + in->offset;
            out.ok = true;
            return true;
        }
        if (kind == "target") {
            for (const ReactionTarget& rt : s.combat_.targets()) {
                if (rt.id == id) {
                    out.kind = "target";
                    out.pos = rt.center;
                    out.ok = true;
                    return true;
                }
            }
            for (const TargetDef& td : s.combatData_.targets()) {
                if (td.id != id || td.scene != s.activeScene_) continue;
                glm::vec3 p(0.0f);
                if (!s.anchorPosition(s.activeScene_, td.anchor, p)) {
                    err = "target anchor missing: " + td.anchor;
                    return false;
                }
                out.kind = "target";
                out.pos = p + td.offset;
                out.ok = true;
                return true;
            }
            err = "target not found in active scene: " + id;
            return false;
        }
        if (kind == "actor") {
            const ActorRuntime& actors = s.combat_.actors();
            for (int i = 0; i < actors.count(); ++i) {
                const ActorSpawn& sp = actors.spawn(i);
                if ((id == "boss" && s.boss_.managesActor(sp.id)) || sp.id == id) {
                    out.kind = "actor";
                    out.id = sp.id;
                    out.pos = sp.pos;
                    out.ok = true;
                    return true;
                }
            }
            err = "actor not found in active scene: " + id;
            return false;
        }
        if (kind == "ignitable") {
            const IgnitableRuntime& ig = s.combat_.ignitables();
            for (int i = 0; i < ig.count(); ++i) {
                const IgnitableDef* d = ig.def(i);
                if (d && d->id == id) {
                    out.kind = "ignitable";
                    out.pos = d->position;
                    out.ok = true;
                    return true;
                }
            }
            err = "ignitable not found in active scene: " + id;
            return false;
        }
        err = "unknown target kind: " + kind;
        return false;
    }

    bool parsePointString(const std::string& text, glm::vec3& out)
    {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        if (std::sscanf(text.c_str(), "%f,%f,%f", &x, &y, &z) != 3) return false;
        out = glm::vec3(x, y, z);
        return true;
    }

    Resolved resolveTarget(const json::Value& v, std::string& err)
    {
        Resolved out;
        err.clear();
        if (v.isString()) {
            std::string text = v.string;
            if (text == "player") {
                resolveByKind("player", "player", out, err);
                return out;
            }
            const std::size_t colon = text.find(':');
            if (colon == std::string::npos) {
                err = "target string needs prefix (anchor:/interact:/target:/actor:/ignitable:/point:)";
                return out;
            }
            const std::string prefix = text.substr(0, colon);
            const std::string rest = text.substr(colon + 1);
            if (prefix == "point") {
                if (!parsePointString(rest, out.pos)) err = "invalid point: " + text;
                else {
                    out.kind = "point";
                    out.id = text;
                    out.ok = true;
                }
                return out;
            }
            std::string kind = prefix;
            if (kind == "interact") kind = "interactable";
            resolveByKind(kind, rest, out, err);
            return out;
        }
        if (v.isObject()) {
            const json::Value* pos = v.find("pos");
            if (pos && pos->isArray() && pos->array.size() == 3 && pos->array[0].isNumber() &&
                pos->array[1].isNumber() && pos->array[2].isNumber()) {
                out.kind = "point";
                out.id = "point";
                out.pos = glm::vec3(static_cast<float>(pos->array[0].number),
                                    static_cast<float>(pos->array[1].number),
                                    static_cast<float>(pos->array[2].number));
                out.ok = true;
                return out;
            }
            glm::vec3 offset(0.0f);
            if (const json::Value* off = v.find("offset")) {
                if (off->isArray() && off->array.size() == 3 && off->array[0].isNumber() &&
                    off->array[1].isNumber() && off->array[2].isNumber()) {
                    offset = glm::vec3(static_cast<float>(off->array[0].number),
                                       static_cast<float>(off->array[1].number),
                                       static_cast<float>(off->array[2].number));
                }
            }
            const std::string anchor = stringField(v, "anchor");
            if (!anchor.empty()) {
                glm::vec3 p(0.0f);
                if (!s.anchorPosition(s.activeScene_, anchor, p)) {
                    err = "anchor not found in active scene: " + anchor;
                    return out;
                }
                out.kind = "point";
                out.id = anchor;
                out.pos = p + offset;
                out.ok = true;
                return out;
            }
            std::string kind = stringField(v, "kind");
            std::string id = stringField(v, "id");
            if (kind.empty() && !id.empty()) kind = "anchor";
            if (kind == "point") {
                err = "point target needs pos or anchor";
                return out;
            }
            if (kind == "interact") kind = "interactable";
            if (!resolveByKind(kind, id, out, err)) return out;
            out.pos += offset;
            return out;
        }
        err = "target must be string or object";
        return out;
    }

    bool refreshTarget(Resolved& r)
    {
        if (r.kind == "actor" || r.kind == "target" || r.kind == "ignitable") {
            Resolved fresh;
            std::string err;
            if (!resolveByKind(r.kind, r.id, fresh, err)) return false;
            r.pos = fresh.pos;
        }
        return true;
    }

    glm::vec3 aimPointFor(const Resolved& r) const
    {
        if (r.kind == "actor") return r.pos + glm::vec3(0.0f, 0.0f, 1.0f);
        if (r.kind == "ignitable") return r.pos + glm::vec3(0.0f, 0.0f, 0.4f);
        if (r.kind == "interactable") return r.pos + glm::vec3(0.0f, 0.0f, 0.8f);
        return r.pos;
    }

    void computeAimAngles(const glm::vec3& aimPoint, float& yaw, float& pitch) const
    {
        // 越肩相机视线经过 camTarget_：让相机方向向量指向 camTarget_ - aimPoint，
        // 相机位于目标反侧，准星射线穿过 camTarget_ 后指向 aimPoint。
        glm::vec3 d = s.camTarget_ - aimPoint;
        const float len = glm::length(d);
        if (len < 1.0e-4f) {
            yaw = s.camYaw_;
            pitch = s.camPitch_;
            return;
        }
        d /= len;
        yaw = std::atan2(d.y, d.x);
        pitch = std::asin(std::clamp(d.z, -1.0f, 1.0f));
    }

    void applyLook(const Resolved& r, const std::function<void()>& extra)
    {
        (void)extra;
        float yaw = s.camYaw_;
        float pitch = s.camPitch_;
        computeAimAngles(aimPointFor(r), yaw, pitch);
        s.agentLook_ = true;
        s.agentYaw_ = yaw;
        s.agentPitch_ = std::clamp(pitch, -0.75f, 1.15f);
    }

    // ---------- 碰撞/移动 ----------
    bool requirePlaying(CmdOutcome& out)
    {
        const std::string mode = modeString();
        if (mode == "playing") return true;
        out = fail("WRONG_MODE", "action requires playing mode, current mode=" + mode);
        return false;
    }

    MoveResult doMoveTo(const Resolved& finalTarget, const std::vector<Resolved>& waypoints, float tolerance,
                        float timeout, bool allowJump, const std::string& shotPath)
    {
        MoveResult res;
        // 调用者传入的 waypoints 已包含最终目标；为空时退化为直接前往最终目标。
        std::vector<Resolved> wps = waypoints;
        if (wps.empty()) wps.push_back(finalTarget);
        std::size_t wi = 0;
        const float dt = kDefaultDt;
        float elapsed = 0.0f;
        float bestDist = 1.0e9f;
        float noProgress = 0.0f;
        float sideTimer = 0.0f;
        float jumpCooldown = 0.0f;
        int sideSign = 1;
        const int maxFrames = std::max(1, static_cast<int>(std::ceil(timeout / dt)));

        for (int f = 0; f < maxFrames; ++f) {
            if (wi >= wps.size()) {
                res.reached = true;
                break;
            }
            Resolved& cur = wps[wi];
            refreshTarget(cur);
            refreshTarget(wps.back());
            const glm::vec3 pp = s.player_.state().pos;
            const float finalDist = horizontalDist(pp, wps.back().pos);
            const float curDist = horizontalDist(pp, cur.pos);
            res.finalDistance = finalDist;
            const bool isFinal = (wi + 1 == wps.size());
            if (isFinal && finalDist <= tolerance) {
                res.reached = true;
                break;
            }
            if (!isFinal && curDist <= 0.55f) {
                ++wi;
                ++res.waypointsDone;
                bestDist = 1.0e9f;
                noProgress = 0.0f;
                continue;
            }
            const std::string mode = modeString();
            if (mode != "playing") {
                if (mode == "fade" && finalDist <= std::max(tolerance, 1.8f)) {
                    res.reached = true;
                } else {
                    res.errorCode = "WRONG_MODE";
                    res.errorMessage = "mode changed during move_to: " + mode;
                }
                break;
            }
            if (s.combat_.snapshot().player.dead) {
                res.errorCode = "DEAD";
                res.errorMessage = "player died during move_to";
                break;
            }
            if (elapsed >= timeout) {
                res.timedOut = true;
                break;
            }

            const glm::vec3 delta = cur.pos - pp;
            const float len = std::sqrt(delta.x * delta.x + delta.y * delta.y);
            if (len < 1.0e-4f) {
                if (isFinal && finalDist <= tolerance) res.reached = true;
                break;
            }
            glm::vec2 dir(delta.x / len, delta.y / len);
            if (len < bestDist - 0.05f) {
                bestDist = len;
                noProgress = 0.0f;
            } else {
                noProgress += dt;
            }
            bool jumpNow = false;
            if (jumpCooldown > 0.0f) jumpCooldown = std::max(0.0f, jumpCooldown - dt);
            if (noProgress > 0.8f) {
                if (sideTimer <= 0.0f) {
                    sideTimer = 0.5f;
                    sideSign = -sideSign;
                }
                if (allowJump && s.player_.state().grounded && jumpCooldown <= 0.0f) {
                    jumpNow = true;
                    jumpCooldown = 0.55f;
                }
            }
            if (sideTimer > 0.0f) {
                sideTimer -= dt;
                const glm::vec2 perp(-dir.y * static_cast<float>(sideSign), dir.x * static_cast<float>(sideSign));
                dir = glm::normalize(dir * 0.35f + perp);
            }
            if (noProgress > 2.6f) {
                res.stuck = true;
                res.errorCode = "STUCK";
                res.errorMessage = "no progress toward target";
                break;
            }

            const float yaw = std::atan2(-dir.y, -dir.x);
            const bool shotNow = false;
            std::string ferr;
            const bool ok = runFrames(
                1, dt,
                [&](int) {
                    s.agentLook_ = true;
                    s.agentYaw_ = yaw;
                    s.agentPitch_ = std::clamp(s.camPitch_, -0.75f, 1.15f);
                    s.agentMove_ = glm::vec2(0.0f, 1.0f);
                    if (jumpNow) s.agentRaw_[static_cast<std::size_t>(Action::Jump)] = true;
                },
                shotNow ? shotPath : std::string(), ferr);
            if (!ok) {
                res.errorCode = "INTERNAL";
                res.errorMessage = ferr;
                break;
            }
            elapsed += dt;
            ++res.frames;
        }
        res.elapsed = elapsed;
        if (!res.reached && res.errorCode.empty() && res.errorMessage.empty()) {
            res.timedOut = true;
        }
        return res;
    }

    std::string moveResultJson(const MoveResult& mr, const Resolved& finalTarget)
    {
        JsonWriter w;
        w.beginObject();
        w.writeKeyBool("reached", mr.reached);
        w.writeKeyBool("timed_out", mr.timedOut);
        w.writeKeyBool("stuck", mr.stuck);
        w.writeKeyNumber("elapsed", mr.elapsed);
        w.writeKeyNumber("distance", mr.finalDistance);
        w.writeKeyInt("waypoints_done", mr.waypointsDone);
        w.writeKeyInt("frames", mr.frames);
        w.writeKeyString("target_kind", finalTarget.kind);
        w.writeKeyString("target_id", finalTarget.id);
        if (!mr.errorCode.empty()) w.writeKeyString("error_code", mr.errorCode);
        if (!mr.errorMessage.empty()) w.writeKeyString("error_message", mr.errorMessage);
        w.endObject();
        return w.out;
    }

    // ---------- 施法 / 交互 / UI / debug 命令 ----------
    CmdOutcome cmdHello()
    {
        JsonWriter w;
        w.beginObject();
        w.writeKeyInt("protocol", 1);
        w.writeKeyString("game", "ThreeTower");
        w.name("actions");
        w.beginArray();
        for (const char* a : {"jump", "sprint", "interact", "basic_magic", "charged_magic", "wheel", "wheel_slot_1",
                              "wheel_slot_2", "wheel_slot_3", "wheel_slot_4", "pause", "debug_hud", "help",
                              "lock_on"})
            w.valueString(a);
        w.endArray();
        w.name("commands");
        w.beginArray();
        for (const char* c : {"hello", "observe", "step", "move_to", "look_at", "cast", "interact", "ui",
                              "wait", "screenshot", "debug", "quit"})
            w.valueString(c);
        w.endArray();
        w.writeKeyString("mode", modeString());
        w.writeKeyString("scene", s.activeScene_);
        w.writeKeyBool("debug_disabled", noDebug_);
        w.endObject();
        CmdOutcome o;
        o.ok = true;
        o.data = w.out;
        return o;
    }

    CmdOutcome cmdObserve()
    {
        CmdOutcome o;
        o.ok = true;
        o.data = buildSnapshot();
        return o;
    }

    CmdOutcome cmdStep(const json::Value& p)
    {
        CmdOutcome out;
        int frames = static_cast<int>(numberField(p, "frames", 1.0));
        if (frames < 1 || frames > 600) return fail("BAD_REQUEST", "frames must be in [1,600]");
        float dt = static_cast<float>(numberField(p, "dt", kDefaultDt));
        if (!(dt >= 1.0f / 240.0f - 1.0e-6f && dt <= 0.1f + 1.0e-6f))
            return fail("BAD_REQUEST", "dt must be in [1/240, 0.1]");
        std::string err;
        std::array<bool, kActionCount> act{};
        if (const json::Value* av = field(p, "actions")) {
            if (!av->isArray()) return fail("BAD_REQUEST", "actions must be array");
            for (const json::Value& a : av->array) {
                if (!a.isString()) return fail("BAD_REQUEST", "action name must be string");
                Action actEnum;
                if (!actionFromName(a.string, actEnum)) return fail("BAD_REQUEST", "unknown action: " + a.string);
                act[static_cast<std::size_t>(actEnum)] = true;
            }
        }
        bool hasMove = false;
        glm::vec2 worldDir(0.0f, 0.0f);
        if (const json::Value* mv = field(p, "move")) {
            if (!mv->isArray() || mv->array.size() < 2 || !mv->array[0].isNumber() || !mv->array[1].isNumber())
                return fail("BAD_REQUEST", "move must be [x,y]");
            worldDir = glm::vec2(static_cast<float>(mv->array[0].number), static_cast<float>(mv->array[1].number));
            const float len = glm::length(worldDir);
            if (len > 1.0e-4f) {
                worldDir /= len;
                hasMove = true;
            }
        }
        bool hasLookObj = false;
        float lookYaw = 0.0f, lookPitch = 0.0f;
        if (const json::Value* lv = field(p, "look")) {
            if (!lv->isObject()) return fail("BAD_REQUEST", "look must be object {yaw,pitch}");
            lookYaw = static_cast<float>(numberField(*lv, "yaw", s.camYaw_));
            lookPitch = static_cast<float>(numberField(*lv, "pitch", s.camPitch_));
            hasLookObj = true;
        }
        const json::Value* la = field(p, "look_at");
        Resolved lookTarget;
        if (la) {
            std::string terr;
            lookTarget = resolveTarget(*la, terr);
            if (!lookTarget.ok) return fail("NOT_FOUND", terr);
        }
        const std::string shot = stringField(p, "screenshot");
        const bool hasLookAt = (la != nullptr);
        bool anyAct = false;
        for (bool b : act) anyAct = anyAct || b;

        const bool ok = runFrames(
            frames, dt,
            [&](int) {
                float yaw = lookYaw;
                float pitch = lookPitch;
                bool haveLook = hasLookObj;
                if (hasLookAt) {
                    refreshTarget(lookTarget);
                    computeAimAngles(aimPointFor(lookTarget), yaw, pitch);
                    haveLook = true;
                }
                if (haveLook) {
                    s.agentLook_ = true;
                    s.agentYaw_ = yaw;
                    s.agentPitch_ = std::clamp(pitch, -0.75f, 1.15f);
                }
                if (hasMove) {
                    const float cy = haveLook ? yaw : s.camYaw_;
                    const glm::vec2 fwd(-std::cos(cy), -std::sin(cy));
                    const glm::vec2 right(fwd.y, -fwd.x);
                    s.agentMove_ = glm::vec2(glm::dot(worldDir, right), glm::dot(worldDir, fwd));
                }
                if (anyAct) s.agentRaw_ = act;
            },
            shot, err);
        if (!ok) return fail("INTERNAL", err);
        CmdOutcome o;
        o.ok = true;
        o.data = buildSnapshot();
        return o;
    }

    CmdOutcome cmdLookAt(const json::Value& p)
    {
        const json::Value* tv = field(p, "target");
        if (!tv) return fail("BAD_REQUEST", "target is required");
        std::string terr;
        Resolved r = resolveTarget(*tv, terr);
        if (!r.ok) return fail("NOT_FOUND", terr);
        std::string err;
        const bool ok = runFrames(
            2, kDefaultDt,
            [&](int) {
                refreshTarget(r);
                applyLook(r, nullptr);
            },
            std::string(), err);
        if (!ok) return fail("INTERNAL", err);
        JsonWriter w;
        w.beginObject();
        w.writeKeyString("target_kind", r.kind);
        w.writeKeyString("target_id", r.id);
        w.endObject();
        return okResult(w.out);
    }

    CmdOutcome cmdMoveTo(const json::Value& p)
    {
        CmdOutcome pre;
        if (!requirePlaying(pre)) return pre;
        const json::Value* tv = field(p, "target");
        if (!tv) return fail("BAD_REQUEST", "target is required");
        std::string terr;
        Resolved finalTarget = resolveTarget(*tv, terr);
        if (!finalTarget.ok) return fail("NOT_FOUND", terr);
        std::vector<Resolved> waypoints;
        if (const json::Value* wv = field(p, "waypoints")) {
            if (!wv->isArray()) return fail("BAD_REQUEST", "waypoints must be array");
            for (const json::Value& item : wv->array) {
                std::string e;
                Resolved r = resolveTarget(item, e);
                if (!r.ok) return fail("NOT_FOUND", e);
                waypoints.push_back(r);
            }
        }
        const float tolerance = std::max(0.05f, static_cast<float>(numberField(p, "tolerance", 0.35)));
        const float timeout = std::clamp(static_cast<float>(numberField(p, "timeout", 15.0)), 0.2f, 120.0f);
        const bool jump = boolField(p, "jump", false);
        const std::string shot = stringField(p, "screenshot");
        if (waypoints.empty() || waypoints.back().id != finalTarget.id || waypoints.back().kind != finalTarget.kind)
            waypoints.push_back(finalTarget);
        MoveResult mr = doMoveTo(finalTarget, waypoints, tolerance, timeout, jump, shot);
        if (!mr.reached) {
            if (!mr.errorCode.empty()) return fail(mr.errorCode, mr.errorMessage);
            if (mr.timedOut) return fail("TIMEOUT", "move_to timed out");
            return fail("STUCK", "move_to did not reach target");
        }
        if (!shot.empty()) {
            std::string err;
            if (!frameStep(0.0f, false, shot)) return fail("INTERNAL", "screenshot failed");
            (void)err;
        }
        return okResult(moveResultJson(mr, finalTarget));
    }

    CmdOutcome cmdCast(const json::Value& p)
    {
        CmdOutcome pre;
        if (!requirePlaying(pre)) return pre;
        const json::Value* tv = field(p, "target");
        if (!tv) return fail("BAD_REQUEST", "target is required");
        std::string terr;
        Resolved target = resolveTarget(*tv, terr);
        if (!target.ok) return fail("NOT_FOUND", terr);
        std::string elemName = stringField(p, "element");
        Element desired = s.combat_.snapshot().player.element;
        if (!elemName.empty()) {
            if (!parseElement(elemName, desired)) return fail("BAD_REQUEST", "unknown element: " + elemName);
        }
        const std::string mode = stringField(p, "mode", "basic");
        if (mode != "basic" && mode != "charged") return fail("BAD_REQUEST", "mode must be basic or charged");
        if (mode == "charged" && !s.hasOrb(elementStr(desired)))
            return fail("ORB_REQUIRED", std::string("charged cast needs orb: ") + elementStr(desired));
        const float waitSec = std::clamp(static_cast<float>(numberField(p, "wait", 4.0)), 0.2f, 15.0f);
        const std::string shot = stringField(p, "screenshot");
        const std::string beforeSig = stateSignature();
        const float dt = kDefaultDt;
        std::string err;

        auto checkMode = [&]() -> bool {
            const std::string m = modeString();
            return m == "playing" || m == "fade" || m == "cinematic" || m == "story" || m == "dialogue";
        };

        // 1) 切元素
        {
            float elapsed = 0.0f;
            while (elapsed < 2.0f) {
                const PlayerCombatState& pc = s.combat_.snapshot().player;
                if (pc.element == desired && pc.castPhase == CastPhase::Idle) break;
                if (!isPlaying()) return fail("WRONG_MODE", "mode changed while switching element: " + modeString());
                if (pc.castPhase != CastPhase::Idle) {
                    if (!stepEmpty(1, dt, std::string(), err)) return fail("INTERNAL", err);
                } else {
                    const Action slot = desired == Element::Wind   ? Action::WheelSlot1
                                        : desired == Element::Water ? Action::WheelSlot2
                                                                    : Action::WheelSlot3;
                    if (!runFrames(1, dt,
                                   [&](int) { s.agentRaw_[static_cast<std::size_t>(slot)] = true; }, std::string(),
                                   err))
                        return fail("INTERNAL", err);
                    if (!stepEmpty(1, dt, std::string(), err)) return fail("INTERNAL", err);
                }
                elapsed += 2.0f * dt;
            }
            const PlayerCombatState& pc = s.combat_.snapshot().player;
            if (pc.element != desired) return fail("TIMEOUT", "element switch did not take effect");
        }

        // 2) 等施法就绪
        {
            float elapsed = 0.0f;
            while (elapsed < 5.0f) {
                if (!isPlaying()) return fail("WRONG_MODE", "mode changed while waiting cast ready: " + modeString());
                const PlayerCombatState& pc = s.combat_.snapshot().player;
                if (pc.castPhase == CastPhase::Idle && pc.cooldown <= 1.0e-4f) break;
                if (!stepEmpty(1, dt, std::string(), err)) return fail("INTERNAL", err);
                elapsed += dt;
            }
            const PlayerCombatState& pc = s.combat_.snapshot().player;
            if (pc.castPhase != CastPhase::Idle || pc.cooldown > 1.0e-4f)
                return fail("TIMEOUT", "cast did not become ready");
        }

        const bool isChargedMode = (mode == "charged");
        const Action castAction = isChargedMode ? Action::ChargedMagic : Action::BasicMagic;
        auto aimAndRaw = [&](bool down) {
            refreshTarget(target);
            float yaw = s.camYaw_, pitch = s.camPitch_;
            computeAimAngles(aimPointFor(target), yaw, pitch);
            s.agentLook_ = true;
            s.agentYaw_ = yaw;
            s.agentPitch_ = std::clamp(pitch, -0.75f, 1.15f);
            if (down) s.agentRaw_[static_cast<std::size_t>(castAction)] = true;
        };

        bool finished = false;
        bool timedOut = false;
        if (mode == "basic") {
            // 左键基础魔法：按下 1 帧触发弹体 → 松开 → 等弹体消散
            if (!runFrames(1, dt, [&](int) { aimAndRaw(true); }, std::string(), err)) return fail("INTERNAL", err);
            if (!runFrames(1, dt, [&](int) { aimAndRaw(false); }, std::string(), err)) return fail("INTERNAL", err);
            float elapsed = 0.0f;
            while (elapsed < waitSec) {
                const CombatSnapshot& cs = s.combat_.snapshot();
                if (!checkMode()) break;
                if (cs.player.castPhase == CastPhase::Idle && cs.projectiles.empty() && elapsed >= dt) {
                    finished = true;
                    break;
                }
                if (!runFrames(1, dt, [&](int) { aimAndRaw(false); }, std::string(), err))
                    return fail("INTERNAL", err);
                elapsed += dt;
            }
            if (!finished && elapsed >= waitSec) timedOut = true;
        } else {
            // 右键强化流：按住直到满蓄（1.2s），继续按住 streamSec 秒持续喷射，再松开结束并冷却。
            const SpellDef* sp = s.magicData_.findSpell(elementStr(desired));
            const float need = (sp && sp->charged.chargeTime > 0.0f) ? sp->charged.chargeTime : 1.2f;
            const float streamSec = static_cast<float>(std::clamp(numberField(p, "hold_s", 1.2), 0.1, 8.0));
            const float totalHold = need + streamSec + 0.05f;
            float holdElapsed = 0.0f;
            bool sawChannel = false;
            while (holdElapsed < totalHold + 2.0f) {
                if (!checkMode()) {
                    runFrames(1, dt, nullptr, std::string(), err);
                    finished = true;
                    break;
                }
                const PlayerCombatState pc = s.combat_.snapshot().player;
                if (pc.castPhase == CastPhase::Channeling) {
                    sawChannel = true;
                    if (pc.channelTime + 1.0e-3f >= streamSec) break;
                }
                if (sawChannel && pc.castPhase == CastPhase::Idle) {
                    finished = true;   // 例如达到持续上限提前收束
                    break;
                }
                if (holdElapsed >= totalHold) {
                    // 达到设定按住时长仍未进入通道则视为失败
                    if (!sawChannel) break;
                }
                if (!runFrames(1, dt, [&](int) { aimAndRaw(true); }, std::string(), err))
                    return fail("INTERNAL", err);
                holdElapsed += dt;
            }
            if (!sawChannel && !finished) {
                runFrames(1, dt, nullptr, std::string(), err);
                return fail("TIMEOUT", "charged stream did not start within charge hold");
            }
            // 松开右键 2 帧，确保 released 边沿被 CombatRuntime 消费并启动冷却。
            if (!runFrames(2, dt, [&](int) { aimAndRaw(false); }, std::string(), err))
                return fail("INTERNAL", err);
            finished = (s.combat_.snapshot().player.castPhase == CastPhase::Idle);
            if (!finished) timedOut = true;
        }

        if (!shot.empty()) {
            if (!frameStep(0.0f, false, shot)) return fail("INTERNAL", "screenshot failed");
        }
        const std::string afterSig = stateSignature();
        JsonWriter w;
        w.beginObject();
        w.writeKeyString("element", elementStr(desired));
        w.writeKeyString("mode", mode);
        w.writeKeyBool("finished", finished);
        w.writeKeyBool("timed_out", timedOut);
        w.writeKeyBool("changed", beforeSig != afterSig);
        w.writeKeyString("target_kind", target.kind);
        w.writeKeyString("target_id", target.id);
        w.endObject();
        return okResult(w.out);
    }

    CmdOutcome cmdInteract(const json::Value& p)
    {
        CmdOutcome pre;
        if (!requirePlaying(pre)) return pre;
        std::string id = stringField(p, "id");
        const bool approach = boolField(p, "approach", true);
        const bool closeDiary = boolField(p, "close_diary", true);
        const auto* chosen = static_cast<const GameSession::ActiveInteraction*>(nullptr);
        // G7：村庄宝箱刻意不进 interactions.json（冻结白名单）。玩家已站在宝箱旁时按 E 就是开箱，
        // 该分支走「靠近 + 真实按 E」的输入路径，与玩家实际操作完全一致。
        const auto chestFallback = [&](std::string chestId) -> CmdOutcome {
            std::string cerr;
            const VillageChestDef* cd = s.villageData_.findChest(chestId);
            if (!cd) return fail("NOT_FOUND", "chest missing from asset manifest: " + chestId);
            const glm::vec3 cpos = cd->interactPos;
            if (horizontalDist(s.player_.state().pos, cpos) > 1.6f) {
                Resolved pt;
                pt.ok = true;
                pt.kind = "point";
                pt.id = "chest_point";
                pt.pos = cpos;
                std::vector<Resolved> wps{pt};
                doMoveTo(pt, wps, 1.1f, 12.0f, false, std::string());
                s.updateChestProximity();
                if (s.nearChestId_ != chestId)
                    return fail("OUT_OF_RANGE", "could not approach chest " + chestId);
            }
            const int shardsBefore = s.heartShardTotal();
            const int maxHpBefore = s.maxHpHalf_;
            if (!pressEdge(Action::Interact, kDefaultDt, cerr)) return fail("INTERNAL", cerr);
            if (!stepEmpty(14, kDefaultDt, std::string(), cerr)) return fail("INTERNAL", cerr);
            JsonWriter cw;
            cw.beginObject();
            cw.writeKeyString("interaction_id", chestId);
            cw.writeKeyString("kind", "chest");
            cw.writeKeyBool("opened", s.isChestOpened(chestId));
            cw.writeKeyInt("heart_shards", s.heartShardTotal());
            cw.writeKeyBool("shard_gained", s.heartShardTotal() > shardsBefore);
            cw.writeKeyBool("max_hp_up", s.maxHpHalf_ > maxHpBefore);
            cw.endObject();
            if (!s.isChestOpened(chestId)) return fail("INTERNAL", "chest not opened: " + chestId);
            return okResult(cw.out);
        };
        if (id.empty()) {
            s.updateChestProximity();
            if (!s.nearChestId_.empty()) return chestFallback(s.nearChestId_);
            float best = 1.0e9f;
            for (const auto& ai : s.sceneInteractions_) {
                if (!s.interactionAvailable(*ai.def)) continue;
                const float d = horizontalDist(s.player_.state().pos, ai.pos);
                if (d < best) {
                    best = d;
                    chosen = &ai;
                }
            }
            if (!chosen) return fail("NOT_FOUND", "no available interaction in active scene");
        } else {
            for (const auto& ai : s.sceneInteractions_) {
                if (ai.def->id == id) {
                    chosen = &ai;
                    break;
                }
            }
            if (!chosen) return fail("NOT_FOUND", "interaction not found in active scene: " + id);
            if (!s.interactionAvailable(*chosen->def)) {
                const InteractionDef& in = *chosen->def;
                std::string why = "interaction not available";
                if (!in.requiresPuzzle.empty() && !s.puzzles_.isSolved(in.requiresPuzzle))
                    why += " (requires puzzle " + in.requiresPuzzle + ")";
                if (!in.requiresFlag.empty() && s.save_.flags.count(in.requiresFlag) == 0)
                    why += " (requires flag " + in.requiresFlag + ")";
                return fail("NOT_AVAILABLE", why);
            }
        }
        const InteractionDef& def = *chosen->def;
        const std::string interId = def.id;
        const glm::vec3 ipos = chosen->pos;
        const float radius = def.radius;

        // 记录交互前状态
        const std::set<std::string> orbsBefore = s.save_.orbs;
        const std::set<std::string> diariesBefore = s.save_.diaries;
        const std::set<std::string> solvedBefore = s.save_.solvedPuzzles;
        const bool diaryBefore = s.diaryOpen_;
        const bool dialogueBefore = s.dialogueOpen_;
        const glm::vec3 posBefore = s.player_.state().pos;

        if (approach) {
            const float d0 = horizontalDist(s.player_.state().pos, ipos);
            if (d0 > std::max(0.3f, radius - 0.15f)) {
                Resolved pt;
                pt.ok = true;
                pt.kind = "point";
                pt.id = "interaction_point";
                pt.pos = ipos;
                std::vector<Resolved> wps{pt};
                const float tol = std::clamp(radius * 0.45f, 0.35f, 1.1f);
                MoveResult mr = doMoveTo(pt, wps, tol, 10.0f, false, std::string());
                const float d1 = horizontalDist(s.player_.state().pos, ipos);
                if (d1 > radius - 0.05f) {
                    return fail("OUT_OF_RANGE", "could not approach interaction " + interId +
                                                    " (dist=" + std::to_string(d1) + ", radius=" +
                                                    std::to_string(radius) + ")");
                }
                (void)mr;
            }
        }
        std::string err;
        if (!pressEdge(Action::Interact, kDefaultDt, err)) return fail("INTERNAL", err);
        if (!stepEmpty(2, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);

        const bool orbGranted = s.save_.orbs != orbsBefore;
        const bool diaryOpened = s.diaryOpen_ && !diaryBefore;
        const bool dialogueOpened = s.dialogueOpen_ && !dialogueBefore;
        const bool puzzleSolved = s.save_.solvedPuzzles != solvedBefore;
        const bool positionChanged = glm::length(s.player_.state().pos - posBefore) > 0.05f;
        if (diaryOpened && closeDiary) {
            if (!pressEdge(Action::Interact, kDefaultDt, err)) return fail("INTERNAL", err);
            float waited = 0.0f;
            while (s.diaryOpen_ && waited < 1.0f) {
                if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
                waited += kDefaultDt;
            }
            if (s.diaryOpen_) return fail("TIMEOUT", "diary did not close");
        }
        JsonWriter w;
        w.beginObject();
        w.writeKeyString("interaction_id", interId);
        w.writeKeyString("kind", interactionKind(def));
        w.writeKeyBool("orb_granted", orbGranted);
        w.writeKeyBool("diary_opened", diaryOpened);
        w.writeKeyBool("diary_closed", diaryOpened && closeDiary && !s.diaryOpen_);
        w.writeKeyBool("dialogue_opened", dialogueOpened);
        w.writeKeyBool("puzzle_solved", puzzleSolved);
        w.writeKeyBool("position_changed", positionChanged);
        w.endObject();
        return okResult(w.out);
    }

    CmdOutcome cmdUi(const json::Value& p)
    {
        const std::string action = stringField(p, "action");
        std::string err;
        auto resultAction = [&](const char* extraKey = nullptr, bool extraVal = false) {
            JsonWriter w;
            w.beginObject();
            w.writeKeyString("action", action);
            if (extraKey) w.writeKeyBool(extraKey, extraVal);
            w.endObject();
            return okResult(w.out);
        };
        if (action == "new_game") {
            if (!s.titleMenu_) return fail("WRONG_MODE", "title menu is not active");
            s.pendingTitleAction_ = 1;
            if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            if (s.newGameConfirmOpen()) s.confirmNewGameOverwrite(true);
            return resultAction();
        }
        if (action == "continue") {
            if (!s.titleMenu_) return fail("WRONG_MODE", "title menu is not active");
            if (!s.hasSaveFile_) return fail("WRONG_MODE", "no save file to continue");
            s.pendingTitleAction_ = 2;
            if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            return resultAction();
        }
        if (action == "skip_story") {
            if (!s.storyActive_) return fail("WRONG_MODE", "story is not active");
            if (!pressEdge(Action::Interact, kDefaultDt, err)) return fail("INTERNAL", err);
            if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            return resultAction();
        }
        if (action == "skip_cinematic") {
            if (!s.cinematic_.active()) return fail("WRONG_MODE", "cinematic is not active");
            float elapsed = 0.0f;
            while (s.cinematic_.active() && elapsed < 25.0f) {
                if (s.cinematic_.skippable()) {
                    if (!pressEdge(Action::Interact, kDefaultDt, err)) return fail("INTERNAL", err);
                } else {
                    if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
                }
                elapsed += 2.0f * kDefaultDt;
            }
            if (s.cinematic_.active()) return fail("TIMEOUT", "cinematic did not finish");
            return resultAction();
        }
        if (action == "close_diary") {
            if (!s.diaryOpen_) return fail("WRONG_MODE", "diary is not open");
            if (!pressEdge(Action::Interact, kDefaultDt, err)) return fail("INTERNAL", err);
            if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            if (s.diaryOpen_) return fail("TIMEOUT", "diary did not close");
            return resultAction();
        }
        if (action == "close_dialogue") {
            if (!s.dialogueOpen_) return fail("WRONG_MODE", "dialogue is not open");
            if (!pressEdge(Action::Interact, kDefaultDt, err)) return fail("INTERNAL", err);
            if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            if (s.dialogueOpen_) return fail("TIMEOUT", "dialogue did not close");
            return resultAction();
        }
        if (action == "dialogue_choice_1" || action == "dialogue_choice_2") {
            if (!s.dialogueOpen_) return fail("WRONG_MODE", "dialogue is not open");
            if (s.dialogueReplyOption_ >= 0) return fail("WRONG_MODE", "dialogue reply already chosen");
            const Action slot = action == "dialogue_choice_1" ? Action::WheelSlot1 : Action::WheelSlot2;
            if (!pressEdge(slot, kDefaultDt, err)) return fail("INTERNAL", err);
            if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            return resultAction();
        }
        if (action == "ending_return") {
            if (!s.endingSummary_) return fail("WRONG_MODE", "ending summary is not active");
            float waited = 0.0f;
            while (s.endingSummaryTime_ < 0.45f && waited < 1.5f) {
                if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
                waited += kDefaultDt;
            }
            if (!s.endingSummary_) return fail("WRONG_MODE", "ending summary closed unexpectedly");
            if (!pressEdge(Action::Interact, kDefaultDt, err)) return fail("INTERNAL", err);
            if (!stepEmpty(2, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            if (!s.titleMenu_) return fail("TIMEOUT", "did not return to title");
            return resultAction();
        }
        if (action == "pause") {
            if (s.paused_) return fail("WRONG_MODE", "already paused");
            if (!isPlaying()) return fail("WRONG_MODE", "cannot pause in mode " + modeString());
            if (!pressEdge(Action::Pause, kDefaultDt, err)) return fail("INTERNAL", err);
            if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            if (!s.paused_) return fail("TIMEOUT", "pause did not activate");
            return resultAction();
        }
        if (action == "resume") {
            if (!s.paused_) return fail("WRONG_MODE", "not paused");
            if (!pressEdge(Action::Pause, kDefaultDt, err)) return fail("INTERNAL", err);
            if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            if (s.paused_) return fail("TIMEOUT", "resume did not take effect");
            return resultAction();
        }
        return fail("BAD_REQUEST", "unknown ui action: " + action);
    }

    CmdOutcome cmdWait(const json::Value& p)
    {
        const float seconds = static_cast<float>(numberField(p, "seconds", 1.0));
        if (seconds < 0.0f || seconds > 60.0f) return fail("BAD_REQUEST", "seconds must be in [0,60]");
        const int frames = std::max(1, static_cast<int>(std::ceil(seconds / kDefaultDt)));
        const std::string shot = stringField(p, "screenshot");
        std::string err;
        if (!stepEmpty(frames, kDefaultDt, shot, err)) return fail("INTERNAL", err);
        JsonWriter w;
        w.beginObject();
        w.writeKeyNumber("seconds", seconds);
        w.writeKeyInt("frames", frames);
        w.endObject();
        return okResult(w.out);
    }

    CmdOutcome cmdScreenshot(const json::Value& p)
    {
        const std::string path = stringField(p, "path");
        if (path.empty()) return fail("BAD_REQUEST", "path is required");
        if (!frameStep(0.0f, false, path)) return fail("INTERNAL", "screenshot failed: " + path);
        JsonWriter w;
        w.beginObject();
        w.writeKeyString("path", path);
        w.writeKeyBool("captured", true);
        w.endObject();
        return okResult(w.out);
    }

    bool noDebug_ = false;

    CmdOutcome cmdDebug(const json::Value& p)
    {
        if (noDebug_) return fail("DEBUG_DISABLED", "agent started with --no-debug: debug commands are disabled");
        CmdOutcome pre;
        if (!requirePlaying(pre)) return pre;
        const std::string op = stringField(p, "op");
        std::string err;
        JsonWriter w;
        w.beginObject();
        w.writeKeyBool("debug", true);
        w.writeKeyString("op", op);
        if (op == "teleport") {
            const json::Value* tv = field(p, "target");
            if (!tv) return fail("BAD_REQUEST", "teleport needs target");
            std::string terr;
            Resolved r = resolveTarget(*tv, terr);
            if (!r.ok) return fail("NOT_FOUND", terr);
            glm::vec3 offset(0.0f);
            if (const json::Value* ov = field(p, "offset")) {
                if (ov->isArray() && ov->array.size() == 3 && ov->array[0].isNumber() &&
                    ov->array[1].isNumber() && ov->array[2].isNumber()) {
                    offset = glm::vec3(static_cast<float>(ov->array[0].number),
                                       static_cast<float>(ov->array[1].number),
                                       static_cast<float>(ov->array[2].number));
                }
            }
            s.debugSetPosition(r.pos + offset);
            if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            w.writeKeyString("target_kind", r.kind);
            w.writeKeyString("target_id", r.id);
        } else if (op == "grant_orbs") {
            const std::string orb = stringField(p, "orb");
            if (orb.empty() || orb == "all") {
                s.debugGrantAllOrbs();
            } else if (orb == "wind" || orb == "water" || orb == "fire") {
                if (!s.grantOrb(orb)) return fail("INTERNAL", "grantOrb failed");
            } else {
                return fail("BAD_REQUEST", "unknown orb: " + orb);
            }
            if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            w.writeKeyString("orb", orb.empty() ? "all" : orb);
        } else if (op == "set_flag") {
            const std::string flag = stringField(p, "flag");
            if (flag.empty()) return fail("BAD_REQUEST", "set_flag needs flag");
            s.debugSetFlag(flag);
            if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            w.writeKeyString("flag", flag);
        } else if (op == "solve_puzzle") {
            const std::string id = stringField(p, "id");
            if (id.empty() || !s.puzzleData_.findPuzzle(id)) return fail("NOT_FOUND", "unknown puzzle: " + id);
            s.debugMarkSolved(id);
            s.debugRestoreActiveScene();
            if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            w.writeKeyString("puzzle", id);
        } else if (op == "set_hp") {
            const int half = static_cast<int>(numberField(p, "half", 10.0));
            if (half < 1) return fail("BAD_REQUEST", "half must be >= 1");
            s.debugSetHpHalf(half);
            if (!stepEmpty(1, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            w.writeKeyInt("half", half);
        } else if (op == "set_hours") {
            // G9：立即设定时刻（0..24 循环），用于核对昼夜光照与夜景
            const float hours = static_cast<float>(numberField(p, "hours", 12.0));
            s.debugSetHours(hours);
            s.debugSyncWeatherNow();
            if (!stepEmpty(2, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            w.writeKeyNumber("hours", s.debugHours());
        } else if (op == "set_weather") {
            // G9：手动锁定天气（clear / rain / fog），lock=false 时恢复自动轮换
            const std::string name = stringField(p, "weather");
            bool okName = false;
            WeatherState::kindFromName(name, &okName);
            if (!okName) return fail("BAD_REQUEST", "unknown weather: " + name);
            s.debugSetWeather(name, boolField(p, "lock", true));
            if (!stepEmpty(2, kDefaultDt, std::string(), err)) return fail("INTERNAL", err);
            w.writeKeyString("weather", s.debugWeatherName());
        } else {
            return fail("BAD_REQUEST", "unknown debug op: " + op);
        }
        w.endObject();
        return okResult(w.out);
    }

    // ---------- 命令分发 ----------
    std::string handleCommand(const std::string& line)
    {
        json::Value req;
        std::string perr;
        if (!json::parse(line, req, perr)) {
            std::string snap = buildSnapshot();
            return makeError(0, "BAD_REQUEST", "JSON parse error: " + perr, &snap);
        }
        long long id = 0;
        if (const json::Value* idv = req.find("id"); idv && idv->isNumber())
            id = static_cast<long long>(idv->number);
        const std::string cmd = stringField(req, "cmd");
        json::Value emptyParams;
        emptyParams.type = json::Value::Type::Object;
        const json::Value* params = req.find("params");
        if (!params || !params->isObject()) params = &emptyParams;

        CmdOutcome out;
        if (cmd == "hello") out = cmdHello();
        else if (cmd == "observe") out = cmdObserve();
        else if (cmd == "step") out = cmdStep(*params);
        else if (cmd == "look_at") out = cmdLookAt(*params);
        else if (cmd == "move_to") out = cmdMoveTo(*params);
        else if (cmd == "cast") out = cmdCast(*params);
        else if (cmd == "interact") out = cmdInteract(*params);
        else if (cmd == "ui") out = cmdUi(*params);
        else if (cmd == "wait") out = cmdWait(*params);
        else if (cmd == "screenshot") out = cmdScreenshot(*params);
        else if (cmd == "debug") out = cmdDebug(*params);
        else if (cmd == "quit") {
            quitRequested = true;
            out.ok = true;
            out.data = "{\"bye\":true}";
        } else {
            out = fail("BAD_REQUEST", "unknown cmd: " + cmd);
        }
        if (out.ok) return makeOk(id, out.data);
        std::string snap = out.data.empty() ? buildSnapshot() : out.data;
        return makeError(id, out.code.empty() ? "INTERNAL" : out.code,
                         out.message.empty() ? "command failed" : out.message, &snap);
    }
};

// ---------------------------------------------------------------------------
// PlaytestAgent wrapper
// ---------------------------------------------------------------------------
PlaytestAgent::PlaytestAgent(GameSession& session, FrameFn frameStep, int port)
    : impl_(std::make_unique<PlaytestAgentImpl>(session, std::move(frameStep), port))
{
}

PlaytestAgent::~PlaytestAgent() = default;

bool PlaytestAgent::listen(std::string& error)
{
    return impl_ && impl_->listen(error);
}

void PlaytestAgent::setNoDebug(bool on)
{
    if (impl_) impl_->noDebug_ = on;
}

bool PlaytestAgent::noDebug() const
{
    return impl_ && impl_->noDebug_ != false;
}


int PlaytestAgent::serve()
{
    return impl_ ? impl_->serve() : 1;
}

} // namespace game
