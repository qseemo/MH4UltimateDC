#include "ui/game_hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <SDL.h>
#include <imgui.h>
#include <imgui_internal.h>

#include "common/file_util.h"
#include "common/logging/log.h"
#include "config.h"

namespace App::Ui {

namespace {

struct Piece {
    float x = 0, y = 0, w = 0, h = 0;
};

struct Skin {
    std::string name;             // hud_skin it was loaded for
    std::string problem;          // empty: loaded
    ImTextureData* texture = nullptr;
    float width = 0, height = 0;  // the picture's size
    float design_height = 1080;   // the screen height the pieces are sized for
    std::map<std::string, Piece> pieces;
};

Skin skin;

std::string Trim(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r");
    const auto b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

/// skin.ini: [skin] picture = NAME.bmp, height = N; [pieces] name = x y w h (pixels of the picture).
void Load(const std::string& name) {
    skin = Skin{};
    skin.name = name;
    const std::string dir = FileUtil::GetUserPath(FileUtil::UserPath::UserDir) + "hud/" + name + "/";
    std::ifstream ini(dir + "skin.ini");
    if (!ini) {
        skin.problem = "no " + dir + "skin.ini";
        return;
    }
    std::string line, section, picture;
    while (std::getline(ini, line)) {
        line = Trim(line.substr(0, line.find('#')));
        if (line.empty()) {
            continue;
        }
        if (line.front() == '[') {
            section = line;
            continue;
        }
        const auto eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = Trim(line.substr(0, eq)), value = Trim(line.substr(eq + 1));
        if (section == "[skin]" && key == "picture") {
            picture = value;
        } else if (section == "[skin]" && key == "height") {
            skin.design_height = std::max(1.0f, std::strtof(value.c_str(), nullptr));
        } else if (section == "[pieces]") {
            Piece p;
            std::istringstream in(value);
            if (in >> p.x >> p.y >> p.w >> p.h) {
                skin.pieces[key] = p;
            }
        }
    }
    SDL_Surface* loaded = SDL_LoadBMP((dir + picture).c_str());
    if (!loaded) {
        skin.problem = "can't read " + dir + picture + ": " + SDL_GetError();
        return;
    }
    // RGBA bytes in memory order, as Dear ImGui's RGBA32 textures take them
    SDL_Surface* rgba = SDL_ConvertSurfaceFormat(loaded, SDL_PIXELFORMAT_ABGR8888, 0);
    SDL_FreeSurface(loaded);
    if (!rgba) {
        skin.problem = std::string("can't convert the picture: ") + SDL_GetError();
        return;
    }
    auto* tex = IM_NEW(ImTextureData)();
    tex->Create(ImTextureFormat_RGBA32, rgba->w, rgba->h);
    for (int y = 0; y < rgba->h; ++y) {
        std::memcpy(static_cast<unsigned char*>(tex->GetPixels()) + static_cast<size_t>(y) * rgba->w * 4,
                    static_cast<const unsigned char*>(rgba->pixels) + static_cast<size_t>(y) * rgba->pitch,
                    static_cast<size_t>(rgba->w) * 4);
    }
    skin.width = static_cast<float>(rgba->w);
    skin.height = static_cast<float>(rgba->h);
    SDL_FreeSurface(rgba);
    ImGui::RegisterUserTexture(tex);
    skin.texture = tex;
    LOG_INFO(Frontend, "HUD skin {}: {} pieces, {}x{}", name, skin.pieces.size(), skin.width, skin.height);
}

/// The preview's made-up hunt: values that move, so the bars can be judged.
HudState Preview() {
    const float t = static_cast<float>(ImGui::GetTime());
    HudState s;
    s.valid = true;
    s.health_max = 150;
    s.health = 95 + 40 * std::sin(t * 0.4f);
    s.health_red = std::min(s.health_max, s.health + 25);
    s.stamina_max = 150;
    s.stamina = 75 + 70 * std::sin(t * 0.9f);
    s.sharpness = 4;
    s.sharpness_left = 0.5f + 0.45f * std::sin(t * 0.3f);
    s.quest_seconds = 50 * 60 - std::fmod(t, 50 * 60);
    s.objective = "Hunt a Rathalos";
    s.area = "Area 5";
    s.item = "Potion";
    s.item_count = 10;
    return s;
}

const Piece* Get(const char* name) {
    const auto it = skin.pieces.find(name);
    return it == skin.pieces.end() ? nullptr : &it->second;
}

ImTextureRef Ref() {
    ImTextureRef ref;
    ref._TexData = skin.texture;
    return ref;
}

/// Draws piece `name` with its top-left at `pos` (screen pixels), `scale` screen pixels a skin
/// pixel; `fill` (0-1) keeps that much of it from the left. Returns its size on the screen.
ImVec2 Draw(ImDrawList* dl, const char* name, ImVec2 pos, float scale, float fill = 1.0f,
            ImU32 colour = IM_COL32_WHITE) {
    const Piece* p = Get(name);
    if (!p) {
        return {};
    }
    fill = std::clamp(fill, 0.0f, 1.0f);
    const ImVec2 size{p->w * scale, p->h * scale};
    const ImVec2 uv0{p->x / skin.width, p->y / skin.height};
    const ImVec2 uv1{(p->x + p->w * fill) / skin.width, (p->y + p->h) / skin.height};
    if (fill > 0.0f) {
        dl->AddImage(Ref(), pos, ImVec2(pos.x + size.x * fill, pos.y + size.y), uv0, uv1, colour);
    }
    return size;
}

void Text(ImDrawList* dl, ImVec2 pos, float size, const std::string& text, ImU32 colour = IM_COL32_WHITE) {
    ImFont* font = ImGui::GetFont();
    const float o = std::max(1.0f, size / 14.0f);
    for (const ImVec2 d : {ImVec2(-o, 0), ImVec2(o, 0), ImVec2(0, -o), ImVec2(0, o)}) {
        dl->AddText(font, size, ImVec2(pos.x + d.x, pos.y + d.y), IM_COL32(0, 0, 0, 220), text.c_str());
    }
    dl->AddText(font, size, pos, colour, text.c_str());
}

constexpr ImU32 SHARPNESS_COLOURS[] = {IM_COL32(220, 40, 40, 255),  IM_COL32(240, 140, 40, 255),
                                       IM_COL32(240, 220, 50, 255), IM_COL32(80, 200, 60, 255),
                                       IM_COL32(60, 120, 250, 255), IM_COL32(245, 245, 245, 255),
                                       IM_COL32(190, 90, 240, 255)};

void DrawHud(const HudState& s) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float k = screen.y / skin.design_height; // screen pixels a skin pixel
    const float m = 32 * k;                         // the margin

    // top left: the clock, then health over stamina, then sharpness
    const ImVec2 clock = Draw(dl, "clock", ImVec2(m, m), k);
    if (s.quest_seconds >= 0) {
        char t[16];
        std::snprintf(t, sizeof t, "%d", static_cast<int>(s.quest_seconds / 60));
        const float ts = 26 * k;
        const ImVec2 ext = ImGui::GetFont()->CalcTextSizeA(ts, FLT_MAX, 0, t);
        Text(dl, ImVec2(m + clock.x / 2 - ext.x / 2, m + clock.y / 2 - ext.y / 2), ts, t);
    }
    const float bx = m + clock.x + 4 * k;
    const float per = 3.2f * k; // bar length per point of health or stamina, as the games grow it
    const Piece* hf = Get("health_frame");
    const float frame_len = hf ? hf->w * k : 0;
    const float hp_len = s.health_max * per, st_len = s.stamina_max * per;
    if (hf) {
        Draw(dl, "health_frame", ImVec2(bx, m + 6 * k), k, std::min(1.0f, (hp_len + 30 * k) / frame_len));
        Draw(dl, "health_red", ImVec2(bx + 12 * k, m + 13 * k), k, s.health_red * per / (Get("health_red") ? Get("health_red")->w * k : 1));
        Draw(dl, "health_fill", ImVec2(bx + 12 * k, m + 13 * k), k, s.health * per / (Get("health_fill") ? Get("health_fill")->w * k : 1));
    }
    if (const Piece* sf = Get("stamina_frame")) {
        Draw(dl, "stamina_frame", ImVec2(bx - 6 * k, m + 42 * k), k, std::min(1.0f, (st_len + 30 * k) / (sf->w * k)));
        Draw(dl, "stamina_fill", ImVec2(bx + 8 * k, m + 49 * k), k, s.stamina * per / (Get("stamina_fill") ? Get("stamina_fill")->w * k : 1));
    }
    if (s.sharpness >= 0) {
        const ImVec2 sp{bx - 6 * k, m + 78 * k};
        const ImVec2 ss = Draw(dl, "sharpness_frame", sp, k);
        const float x0 = sp.x + 18 * k, y0 = sp.y + ss.y * 0.32f, y1 = sp.y + ss.y * 0.62f;
        const float len = 70 * k * std::clamp(s.sharpness_left, 0.05f, 1.0f);
        dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + len, y1), SHARPNESS_COLOURS[std::clamp(s.sharpness, 0, 6)]);
    }

    // top right: the map's ring and the area
    const Piece* ring = Get("map_ring");
    if (ring) {
        const float rs = 1.9f * k;
        const ImVec2 rp{screen.x - m - ring->w * rs, m};
        dl->AddCircleFilled(ImVec2(rp.x + ring->w * rs / 2, rp.y + ring->h * rs / 2), ring->w * rs * 0.46f,
                            IM_COL32(20, 24, 28, 140));
        Draw(dl, "map_ring", rp, rs);
        if (!s.area.empty()) {
            Text(dl, ImVec2(rp.x + 10 * k, rp.y + ring->h * rs + 6 * k), 22 * k, s.area);
        }
    }
    // left, under the bars: the objective
    if (!s.objective.empty()) {
        Text(dl, ImVec2(m, m + 150 * k), 22 * k, s.objective, IM_COL32(255, 228, 170, 255));
    }
    // bottom right: the item
    if (!s.item.empty()) {
        const ImVec2 bar = Draw(dl, "item_bar", ImVec2(screen.x - m - 340 * k, screen.y - m - 110 * k), k * 1.4f);
        const ImVec2 slot_pos{screen.x - m - 120 * k, screen.y - m - 190 * k};
        const ImVec2 slot = Draw(dl, "item_slot", slot_pos, k * 1.3f);
        if (const Piece* icon = Get("item_icon")) {
            const float is = 1.1f * k;
            Draw(dl, "item_icon", ImVec2(slot_pos.x + slot.x / 2 - icon->w * is / 2, slot_pos.y + slot.y / 2 - icon->h * is / 2),
                 is, 1.0f, IM_COL32(120, 225, 120, 255));
        }
        char count[16];
        std::snprintf(count, sizeof count, "x%d", s.item_count);
        Text(dl, ImVec2(screen.x - m - 335 * k, screen.y - m - 110 * k + bar.y + 4 * k), 24 * k, s.item + "   " + count);
    }
}

} // namespace

bool GameHudOn(const Config& config) {
    return config.game_hud == "preview";
}

void DrawGameHud(const Config& config) {
    if (skin.name != config.hud_skin) {
        Load(config.hud_skin);
        if (!skin.problem.empty()) {
            LOG_WARNING(Frontend, "HUD skin {}: {}", config.hud_skin, skin.problem);
        }
    }
    if (!skin.texture) {
        return;
    }
    DrawHud(Preview());
}

std::string GameHudProblem() {
    return skin.problem;
}

} // namespace App::Ui
