# 音效来源与许可（`资源/音效/`）

本目录 22 个 WAV（44.1kHz/22.05kHz 单声道 16-bit PCM，统一转码为 **22050 Hz 单声道 16-bit**，时长上限 1.5s）
由本地参考项目 `D:\game\A_Broom_Journey\majo-no-tabitabi\assets\audio\sfx\` 的 OGG 用 ffmpeg 转码而来；
许可逐条取自该项目的 `assets/manifest.json`。

| WAV | 源文件（OGG） | 许可 | 作者 / 来源 |
|---|---|---|---|
| `cast_fire.wav` | sfx_cast_fire.ogg | CC0 | rubberduck — opengameart.org/content/80-cc0-rpg-sfx |
| `cast_wind.wav` | sfx_whoosh_1.ogg | CC0 | rubberduck — opengameart.org/content/100-cc0-sfx-2 |
| `cast_water.wav` | sfx_splash_1.ogg | CC0 | rubberduck — opengameart.org/content/40-cc0-water-splash-slime-sfx |
| `charge.wav` | sfx_charge.ogg | **CC BY 4.0** | leohpaz — opengameart.org/content/8-magic-attacks |
| `hit_fire.wav` | sfx_hit_fire_2.ogg | CC0 | rubberduck — opengameart.org/content/80-cc0-rpg-sfx |
| `hit_water.wav` | sfx_hit_water.ogg | CC0 | rubberduck — opengameart.org/content/40-cc0-water-splash-slime-sfx |
| `hit_wind.wav` | sfx_hit_wind.ogg | CC0 | IgnasD — opengameart.org/content/wind |
| `hit_body.wav` | sfx_hit_body_1.ogg | CC0 | Kenney — kenney.nl/assets/impact-sounds |
| `hit_heavy.wav` | sfx_hit_heavy.ogg | CC0 | Kenney — kenney.nl/assets/impact-sounds |
| `explosion_small.wav` | sfx_explosion_small.ogg | CC0 | rubberduck — opengameart.org/content/25-cc0-bang-firework-sfx |
| `explosion_large.wav` | sfx_explosion_large.ogg | CC0 | rubberduck — opengameart.org/content/25-cc0-bang-firework-sfx |
| `player_hurt.wav` | sfx_voice_hurt_2.ogg | CC0 | cicifyre — opengameart.org/content/female-rpg-voice-starter-pack |
| `enemy_hurt.wav` | sfx_creature_hurt_1.ogg | CC0 | rubberduck — opengameart.org/content/80-cc0-creature-sfx |
| `steam.wav` | sfx_steam_sizzle.ogg | CC0 | rubberduck — opengameart.org/content/40-cc0-water-splash-slime-sfx |
| `orb.wav` | sfx_pickup_gem.ogg | CC0 | rubberduck — opengameart.org/content/80-cc0-rpg-sfx |
| `chime.wav` | sfx_wind_chime_1.ogg | CC0 | PWL — opengameart.org/content/bell-dingschimes |
| `ui_confirm.wav` | sfx_ui_confirm.ogg | CC0 | Kenney — kenney.nl/assets/interface-sounds |
| `ui_cancel.wav` | sfx_ui_cancel.ogg | CC0 | Kenney — kenney.nl/assets/interface-sounds |
| `ui_move.wav` | sfx_ui_move.ogg | CC0 | Kenney — kenney.nl/assets/interface-sounds |
| `ui_open.wav` | sfx_ui_open.ogg | CC0 | Kenney — kenney.nl/assets/interface-sounds |
| `ui_close.wav` | sfx_ui_close.ogg | CC0 | Kenney — kenney.nl/assets/interface-sounds |
| `land.wav` | sfx_land.ogg | CC0 | MentalSanityOff — opengameart.org/content/jump-landing-sound |

## 署名（CC BY 4.0）

- **`charge.wav`**（蓄力音效）：原作为 **leohpaz**，"8 Magic Attacks"，遵循
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) 许可，来源 https://opengameart.org/content/8-magic-attacks 。
  本仓库对其做了格式转码（OGG → 22050Hz 单声道 WAV，最长 1.5s 截断），未改动内容实质。

其余 21 个文件均为 **CC0 1.0**（公有领域，无需署名）。

<!-- experience-audio-begin -->

## 新增 CC0 音效与环境音（`tools/experience/prepare_audio_assets.py` 离线转码）

以下 WAV 全部来自 majo-no-tabitabi `assets/manifest.json` 中许可精确为 **CC0** 的条目，
转码前逐个通过 `verify_majo_manifest.verify_key` 校验并再次确认 `license == CC0`。
处理：ffmpeg 解码 OGG → Python 重采样 22050 Hz 单声道 16-bit → 去 DC / 首尾静音修剪；
SFX 做 5ms 淡入淡出并峰值归一到 -3 dBFS；7 个循环音做等功率 crossfade 无缝循环并峰值归一到 -6 dBFS。
许可链接：<https://creativecommons.org/publicdomain/zero/1.0/>。

| 输出 WAV（相对 `资源/音效/`） | majo key | 原始 OGG 路径 | 作者 | 来源 | 许可 | 时长(s) | 循环 | 本项目改动 |
|---|---|---|---|---|---|---|---|---|
| `ambience/amb_meadow.wav` | `amb_meadow` | `audio/ambience/amb_meadow.ogg` | baryy | https://freesound.org/people/baryy/sounds/409146/ | CC0 | 26.99 | 是 | 转码 22050Hz 单声道 16-bit、去 DC(+0.0000)、等功率 crossfade 循环、峰值 -6.0dBFS |
| `ambience/amb_night.wav` | `amb_night` | `audio/ambience/amb_night.ogg` | Nox_Sound | https://freesound.org/people/Nox_Sound/sounds/637083/ | CC0 | 26.99 | 是 | 转码 22050Hz 单声道 16-bit、去 DC(+0.0000)、等功率 crossfade 循环、峰值 -6.0dBFS |
| `ambience/amb_wind_high.wav` | `amb_wind_high` | `audio/ambience/amb_wind_high.ogg` | android_lime | https://freesound.org/people/android_lime/sounds/570890/ | CC0 | 28.2693 | 是 | 转码 22050Hz 单声道 16-bit、去 DC(+0.0000)、等功率 crossfade 循环、峰值 -6.0dBFS |
| `ambience/amb_river.wav` | `amb_river` | `audio/ambience/amb_river.ogg` | Nox_Sound | https://freesound.org/people/Nox_Sound/sounds/548373/ | CC0 | 26.89 | 是 | 转码 22050Hz 单声道 16-bit、去 DC(-0.0000)、等功率 crossfade 循环、峰值 -6.0dBFS |
| `ambience/amb_rain.wav` | `amb_rain` | `audio/ambience/amb_rain.ogg` | Ylmir | https://opengameart.org/content/rain-loopable | CC0 | 23.99 | 是 | 转码 22050Hz 单声道 16-bit、去 DC(+0.0000)、等功率 crossfade 循环、峰值 -6.0dBFS |
| `ambience/amb_fire.wav` | `amb_fire` | `audio/ambience/amb_fire.ogg` | PagDev | https://opengameart.org/content/fireplace-sound-loop | CC0 | 26.25 | 是 | 转码 22050Hz 单声道 16-bit、去 DC(+0.0000)、等功率 crossfade 循环、峰值 -6.0dBFS |
| `ambience/broom_whoosh_loop.wav` | `sfx_broom_whoosh_loop` | `audio/sfx/sfx_broom_whoosh_loop.ogg` | SketchMan3 | https://opengameart.org/content/wind-whoosh-loop | CC0 | 6.5 | 是 | 转码 22050Hz 单声道 16-bit、去 DC(+0.0000)、等功率 crossfade 循环、峰值 -6.0dBFS |
| `sfx_step_grass_1.wav` | `sfx_step_grass_1` | `audio/sfx/sfx_step_grass_1.ogg` | Kenney | https://kenney.nl/assets/impact-sounds | CC0 | 0.1315 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_step_grass_2.wav` | `sfx_step_grass_2` | `audio/sfx/sfx_step_grass_2.ogg` | Kenney | https://kenney.nl/assets/impact-sounds | CC0 | 0.1468 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_step_grass_3.wav` | `sfx_step_grass_3` | `audio/sfx/sfx_step_grass_3.ogg` | Kenney | https://kenney.nl/assets/impact-sounds | CC0 | 0.1481 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_step_grass_4.wav` | `sfx_step_grass_4` | `audio/sfx/sfx_step_grass_4.ogg` | Kenney | https://kenney.nl/assets/impact-sounds | CC0 | 0.1177 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_step_stone_1.wav` | `sfx_step_stone_1` | `audio/sfx/sfx_step_stone_1.ogg` | Kenney | https://kenney.nl/assets/impact-sounds | CC0 | 0.0817 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_step_stone_2.wav` | `sfx_step_stone_2` | `audio/sfx/sfx_step_stone_2.ogg` | Kenney | https://kenney.nl/assets/impact-sounds | CC0 | 0.0836 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_step_stone_3.wav` | `sfx_step_stone_3` | `audio/sfx/sfx_step_stone_3.ogg` | Kenney | https://kenney.nl/assets/impact-sounds | CC0 | 0.0855 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_step_wood_1.wav` | `sfx_step_wood_1` | `audio/sfx/sfx_step_wood_1.ogg` | Kenney | https://kenney.nl/assets/impact-sounds | CC0 | 0.2714 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_step_wood_2.wav` | `sfx_step_wood_2` | `audio/sfx/sfx_step_wood_2.ogg` | Kenney | https://kenney.nl/assets/impact-sounds | CC0 | 0.0964 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_step_wood_3.wav` | `sfx_step_wood_3` | `audio/sfx/sfx_step_wood_3.ogg` | Kenney | https://kenney.nl/assets/impact-sounds | CC0 | 0.1093 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_step_water_1.wav` | `sfx_step_water_1` | `audio/sfx/sfx_step_water_1.ogg` | rubberduck | https://opengameart.org/content/100-cc0-sfx-2 | CC0 | 0.2361 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_step_water_2.wav` | `sfx_step_water_2` | `audio/sfx/sfx_step_water_2.ogg` | rubberduck | https://opengameart.org/content/100-cc0-sfx-2 | CC0 | 0.3178 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_voice_jump_1.wav` | `sfx_voice_jump_1` | `audio/sfx/sfx_voice_jump_1.ogg` | cicifyre | https://opengameart.org/content/female-rpg-voice-starter-pack | CC0 | 0.2295 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_voice_jump_2.wav` | `sfx_voice_jump_2` | `audio/sfx/sfx_voice_jump_2.ogg` | cicifyre | https://opengameart.org/content/female-rpg-voice-starter-pack | CC0 | 0.1875 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_land.wav` | `sfx_land` | `audio/sfx/sfx_land.ogg` | MentalSanityOff | https://opengameart.org/content/jump-landing-sound | CC0 | 0.356 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_whoosh_1.wav` | `sfx_whoosh_1` | `audio/sfx/sfx_whoosh_1.ogg` | rubberduck | https://opengameart.org/content/100-cc0-sfx-2 | CC0 | 1.2 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_whoosh_2.wav` | `sfx_whoosh_2` | `audio/sfx/sfx_whoosh_2.ogg` | rubberduck | https://opengameart.org/content/100-cc0-sfx-2 | CC0 | 0.239 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_whoosh_3.wav` | `sfx_whoosh_3` | `audio/sfx/sfx_whoosh_3.ogg` | rubberduck | https://opengameart.org/content/100-cc0-sfx-2 | CC0 | 0.9812 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_splash_1.wav` | `sfx_splash_1` | `audio/sfx/sfx_splash_1.ogg` | rubberduck | https://opengameart.org/content/40-cc0-water-splash-slime-sfx | CC0 | 0.889 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_splash_2.wav` | `sfx_splash_2` | `audio/sfx/sfx_splash_2.ogg` | rubberduck | https://opengameart.org/content/40-cc0-water-splash-slime-sfx | CC0 | 0.8484 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_splash_3.wav` | `sfx_splash_3` | `audio/sfx/sfx_splash_3.ogg` | rubberduck | https://opengameart.org/content/40-cc0-water-splash-slime-sfx | CC0 | 0.4819 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_steam_sizzle.wav` | `sfx_steam_sizzle` | `audio/sfx/sfx_steam_sizzle.ogg` | rubberduck | https://opengameart.org/content/40-cc0-water-splash-slime-sfx | CC0 | 1.557 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_wood_break_1.wav` | `sfx_wood_break_1` | `audio/sfx/sfx_wood_break_1.ogg` | rubberduck | https://opengameart.org/content/75-cc0-breaking-falling-hit-sfx | CC0 | 0.1349 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_wood_break_2.wav` | `sfx_wood_break_2` | `audio/sfx/sfx_wood_break_2.ogg` | rubberduck | https://opengameart.org/content/75-cc0-breaking-falling-hit-sfx | CC0 | 0.2883 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_heal_2.wav` | `sfx_heal_2` | `audio/sfx/sfx_heal_2.ogg` | Augmentality (Brandon Morris) | https://opengameart.org/content/spell-sounds | CC0 | 1.3513 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_book_open.wav` | `sfx_book_open` | `audio/sfx/sfx_book_open.ogg` | Kenney | https://kenney.nl/assets/rpg-audio | CC0 | 0.094 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_book_close.wav` | `sfx_book_close` | `audio/sfx/sfx_book_close.ogg` | Kenney | https://kenney.nl/assets/rpg-audio | CC0 | 0.1983 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_paper_1.wav` | `sfx_paper_1` | `audio/sfx/sfx_paper_1.ogg` | Kenney | https://kenney.nl/assets/rpg-audio | CC0 | 0.6296 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_ui_stamp.wav` | `sfx_ui_stamp` | `audio/sfx/sfx_ui_stamp.ogg` | rubberduck | https://opengameart.org/content/75-cc0-breaking-falling-hit-sfx | CC0 | 0.2218 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_ui_confirm_2.wav` | `sfx_ui_confirm_2` | `audio/sfx/sfx_ui_confirm_2.ogg` | MouseBYTE | https://opengameart.org/content/chimey-ui-sounds | CC0 | 1.1239 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_wind_chime_1.wav` | `sfx_wind_chime_1` | `audio/sfx/sfx_wind_chime_1.ogg` | PWL | https://opengameart.org/content/bell-dingschimes | CC0 | 2.3436 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_levelup_chime.wav` | `sfx_levelup_chime` | `audio/sfx/sfx_levelup_chime.ogg` | MouseBYTE | https://opengameart.org/content/chimey-ui-sounds | CC0 | 1.5816 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
| `sfx_voice_hurt_1.wav` | `sfx_voice_hurt_1` | `audio/sfx/sfx_voice_hurt_1.ogg` | cicifyre | https://opengameart.org/content/female-rpg-voice-starter-pack | CC0 | 0.2136 | 否 | 转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 -3.0dBFS |
<!-- experience-audio-begin -->-end
