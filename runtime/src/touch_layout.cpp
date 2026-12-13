// Drawn touch controls (docs/nvn/ANDROID-PORT.md A4): a fixed layout of round buttons per game, hit-tested by
// platform_android_input.cpp and drawn by the NVN present pass (nvn_present.cpp, tools/shaders/present/overlay.frag)
// over the picture, each with its label.
//
// Super Mario Bros. Wonder, landscape: A (jump, the big one) at the bottom right with B (jump), Y (dash, action) and
// X (action) around it; ZR (roll), R, L, + and - along the top. The left half is the stick (platform_android_input.cpp):
// it appears where the thumb lands, and pushed nearly all the way it also holds Y, so running needs no second thumb.
//
// Persona 5 Royal, landscape: the four face buttons in the Switch diamond at the bottom right (A confirm/talk, B back,
// X menu, Y), L / ZL and R / ZR stacked in the top corners, - and + at the top centre, the d-pad on the left above
// the stick, with a gap (the d-pad's down arrow touched the stick's ring). The left half is the stick; the rest of
// the right half drags the right stick (the camera). The launcher's editor (games/p5r/java: ControlsEditor.java, which
// has a copy of this table) moves any of them, the stick's ring included (NX_TOUCH_LAYOUT).
//
// Games without a layout here keep their own touch handling (Hades: zones around the thumb).
//
// Elsewhere touch_overlay() draws nothing, except with NX_OVERLAY_DEMO=1 (the buttons at rest), to check the look
// on the PC or the Mac with NX_PRESENT_TEST.
#include "touch_layout.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <nx/game.h>

namespace nx::plat {

namespace {

struct Named {
    const char* name;  // for NX_TOUCH_LAYOUT
    TouchButton b;
};

// x, y: 0..1 across the landscape screen; r: a fraction of the screen height.
const Named kWonder[] = {
    {"A", {0.905f, 0.74f, 0.105f, kA, touch_label(kGlyphA)}},
    {"B", {0.775f, 0.86f, 0.085f, kB, touch_label(kGlyphB)}},
    {"Y", {0.775f, 0.60f, 0.085f, kY, touch_label(kGlyphY)}},
    {"X", {0.905f, 0.47f, 0.075f, kX, touch_label(kGlyphX)}},
    {"ZR", {0.955f, 0.25f, 0.055f, kZR, touch_label(kGlyphZ, kGlyphR)}},
    {"R", {0.955f, 0.07f, 0.045f, kR, touch_label(kGlyphR)}},
    {"L", {0.045f, 0.07f, 0.045f, kL, touch_label(kGlyphL)}},
    {"PLUS", {0.545f, 0.07f, 0.040f, kPlus, touch_label(kGlyphPlus)}},
    {"MINUS", {0.455f, 0.07f, 0.040f, kMinus, touch_label(kGlyphMinus)}},
};

const Named kP5R[] = {
    {"A", {0.940f, 0.66f, 0.068f, kA, touch_label(kGlyphA)}},
    {"B", {0.875f, 0.80f, 0.068f, kB, touch_label(kGlyphB)}},
    {"X", {0.875f, 0.52f, 0.068f, kX, touch_label(kGlyphX)}},
    {"Y", {0.810f, 0.66f, 0.068f, kY, touch_label(kGlyphY)}},
    {"R", {0.945f, 0.08f, 0.052f, kR, touch_label(kGlyphR)}},
    {"ZR", {0.945f, 0.24f, 0.052f, kZR, touch_label(kGlyphZ, kGlyphR)}},
    {"L", {0.055f, 0.08f, 0.052f, kL, touch_label(kGlyphL)}},
    {"ZL", {0.055f, 0.24f, 0.052f, kZL, touch_label(kGlyphZ, kGlyphL)}},
    {"MINUS", {0.440f, 0.07f, 0.045f, kMinus, touch_label(kGlyphMinus)}},
    {"PLUS", {0.560f, 0.07f, 0.045f, kPlus, touch_label(kGlyphPlus)}},
    {"UP", {0.135f, 0.31f, 0.048f, kUp, touch_label(kGlyphUp)}},
    {"DOWN", {0.135f, 0.49f, 0.048f, kDown, touch_label(kGlyphDown)}},
    {"LEFT", {0.085f, 0.40f, 0.048f, kLeft, touch_label(kGlyphLeft)}},
    {"RIGHT", {0.185f, 0.40f, 0.048f, kRight, touch_label(kGlyphRight)}},
    {"L3", {0.055f, 0.58f, 0.046f, kStickL, touch_label(kGlyphL, kGlyph3)}},
    {"R3", {0.740f, 0.82f, 0.046f, kStickR, touch_label(kGlyphR, kGlyph3)}},
};

// Octopath Traveler II v2 layout (20:9 / 392 dp reference; automatically adapted by DPI & aspect ratio):
// contoured swept ZL/ZR over rounded L/R bumper pills, joined X-gap cross D-pad, symmetric chamfered-octagon
// L3/R3 badges, bottom-center -/+ pills, and ergonomic right-thumb A/B/X/Y arc.
const Named kOctopath2[] = {
    {"A", {0.905f, 0.725f, 0.064f, kA, touch_label(kGlyphA), kOverlayCircle}},
    {"B", {0.840f, 0.870f, 0.064f, kB, touch_label(kGlyphB), kOverlayCircle}},
    {"X", {0.840f, 0.580f, 0.064f, kX, touch_label(kGlyphX), kOverlayCircle}},
    {"Y", {0.775f, 0.725f, 0.064f, kY, touch_label(kGlyphY), kOverlayCircle}},
    {"R", {0.912f, 0.265f, 0.072f, kR, touch_label(kGlyphR), kOverlayBumper}},
    {"ZR", {0.912f, 0.105f, 0.072f, kZR, touch_label(kGlyphZ, kGlyphR), kOverlayTriggerR}},
    {"L", {0.088f, 0.265f, 0.072f, kL, touch_label(kGlyphL), kOverlayBumper}},
    {"ZL", {0.088f, 0.105f, 0.072f, kZL, touch_label(kGlyphZ, kGlyphL), kOverlayTriggerL}},
    {"MINUS", {0.448f, 0.920f, 0.042f, kMinus, touch_label(kGlyphMinus), kOverlayUtilityPill}},
    {"PLUS", {0.552f, 0.920f, 0.042f, kPlus, touch_label(kGlyphPlus), kOverlayUtilityPill}},
    {"DPAD", {0.285f, 0.785f, 0.125f, kUp | kDown | kLeft | kRight, 0u, kOverlayDpadCross}},
    {"L3", {0.074f, 0.455f, 0.062f, kStickL, touch_label(kGlyphL, kGlyph3), kOverlayOctagon}},
    {"R3", {0.926f, 0.455f, 0.062f, kStickR, touch_label(kGlyphR, kGlyph3), kOverlayOctagon}},
};

struct Layout {
    const char* game;
    const Named* buttons;
    size_t count;
    bool right_stick;
    uint64_t stick_full;
    float stick_x, stick_y;  // where the stick's ring is drawn at rest (radius kStickRing)
    bool require_v2_dpad;    // ignore legacy v1 NX_TOUCH_LAYOUT strings lacking DPAD:
};

const Layout kLayouts[] = {
    {"wonder", kWonder, std::size(kWonder), false, kY, 0.15f, 0.72f, false},
    {"p5r", kP5R, std::size(kP5R), true, 0, 0.15f, 0.76f, false},
    {"dread", kP5R, std::size(kP5R), false, 0, 0.15f, 0.76f, false},
    {"prime", kP5R, std::size(kP5R), true, 0, 0.15f, 0.76f, false},
    {"fe3h", kP5R, std::size(kP5R), true, 0, 0.15f, 0.76f, false},
    {"octopath2", kOctopath2, std::size(kOctopath2), true, 0, 0.125f, 0.695f, true},
};

const Layout* layout() {
    static const Layout* l = [] () -> const Layout* {
        for (const auto& k : kLayouts)
            if (std::strcmp(game::kInfo.id, k.game) == 0) return &k;
        return nullptr;
    }();
    return l;
}

bool is_button_hidden(const char* name) {
    const char* e = std::getenv("NX_TOUCH_HIDDEN");
    if (!e || !*e) return false;
    const std::string all = e;
    const size_t len = std::strlen(name);
    size_t pos = 0;
    while (pos < all.size()) {
        size_t end = all.find_first_of(",;", pos);
        if (end == std::string::npos) end = all.size();
        size_t lo = pos, hi = end;
        while (lo < hi && all[lo] == ' ') lo++;
        while (hi > lo && all[hi - 1] == ' ') hi--;
        if (hi - lo == len && all.compare(lo, len, name) == 0) return true;
        pos = end + 1;
    }
    return false;
}

// NX_TOUCH_LAYOUT=A:x,y,r;B:...: the launcher's place for `name` (x, y across the screen, r a fraction of its height).
bool layout_entry(const char* name, float& x, float& y, float& r) {
    const char* e = std::getenv("NX_TOUCH_LAYOUT");
    if (!e) return false;
    const Layout* l = layout();
    if (l && l->require_v2_dpad && std::strstr(e, "DPAD:") == nullptr) return false;
    const std::string all = e;
    const size_t len = std::strlen(name);
    size_t pos = 0;
    while (pos < all.size()) {
        size_t end = all.find(';', pos);
        if (end == std::string::npos) end = all.size();
        const std::string item = all.substr(pos, end - pos);
        pos = end + 1;
        float ix, iy, ir;
        if (item.size() <= len || item.compare(0, len, name) != 0 || item[len] != ':' ||
            std::sscanf(item.c_str() + len + 1, "%f,%f,%f", &ix, &iy, &ir) != 3)
            continue;
        if (ix < 0 || ix > 1 || iy < 0 || iy > 1 || ir <= 0.01f || ir >= 0.3f) return false;
        x = ix, y = iy, r = ir;
        return true;
    }
    return false;
}

int env_int(const char* name, int fallback) {
    const char* e = std::getenv(name);
    return e && *e ? std::atoi(e) : fallback;
}

// Adapt 20:9 / 392dp reference coordinates to the active device's physical screen height (DPI) and aspect ratio
// (matches ControlsEditor.java adaptDefault() 1:1). Applied only to default positions without saved v2 overrides.
void adapt_default_for_device(float& x, float& y, float& r) {
    static constexpr float kRefAspect = 20.0f / 9.0f;
    uint32_t sw = 0, sh = 0;
    screen_size(sw, sh);
    const float aspect = (sw > 0 && sh > 0) ? std::max(1.33f, float(sw) / float(sh)) : kRefAspect;
    const float sw_dp = std::max(240.0f, screen_smallest_width_dp());
    const float dev_scale = std::clamp(392.0f / sw_dp, 0.72f, 1.15f);
    const float sx = (kRefAspect / aspect) * dev_scale;

    r *= dev_scale;
    if (std::abs(x - 0.5f) < 0.12f) {
        x = std::clamp(0.5f + (x - 0.5f) * sx, 0.25f, 0.75f);
    } else if (x < 0.5f) {
        x = std::clamp(x * sx, 0.03f, 0.46f);
    } else {
        x = std::clamp(1.0f - (1.0f - x) * sx, 0.54f, 0.97f);
    }
    if (y < 0.35f) {
        y = std::clamp(y * dev_scale, 0.04f, 0.45f);
    } else if (y > 0.55f) {
        y = std::clamp(1.0f - (1.0f - y) * dev_scale, 0.50f, 0.96f);
    }
}

// The layout as the launcher set it (config.txt, which becomes the environment): NX_TOUCH_LAYOUT replaces the positions
// and radii of the named buttons, NX_TOUCH_SIZE (50..160, percent) scales every radius. Read once.
const std::vector<TouchButton>& buttons() {
    static const std::vector<TouchButton> v = [] {
        std::vector<TouchButton> out;
        const Layout* l = layout();
        if (!l) return out;
        for (size_t k = 0; k < l->count; k++) {
            if (is_button_hidden(l->buttons[k].name)) continue;
            TouchButton tb = l->buttons[k].b;
            if (!layout_entry(l->buttons[k].name, tb.x, tb.y, tb.r) && l->require_v2_dpad) {
                adapt_default_for_device(tb.x, tb.y, tb.r);
            }
            out.push_back(tb);
        }
        float scale = float(std::clamp(env_int("NX_TOUCH_SIZE", 100), 50, 160)) / 100.0f;
        for (auto& b : out) b.r *= scale;
        return out;
    }();
    return v;
}

}  // namespace

// NX_TOUCH_SHOW=0 (launcher: On-screen buttons off): nothing is drawn and touches are ignored.
bool touch_enabled() {
    static const bool on = [] {
        const char* e = std::getenv("NX_TOUCH_SHOW");
        return !(e && e[0] == '0');
    }();
    return on;
}

// NX_TOUCH_HIDE=1: on-screen controls are invisible (not drawn), but touch inputs continue to register.
bool touch_hidden() {
    static const bool h = [] {
        const char* e_hide = std::getenv("NX_TOUCH_HIDE");
        if (e_hide && e_hide[0] == '1') return true;
        const char* e_show = std::getenv("NX_TOUCH_SHOW");
        if (e_show && (e_show[0] == '2' || std::strcmp(e_show, "hide") == 0 || std::strcmp(e_show, "hidden") == 0)) return true;
        const char* e_op = std::getenv("NX_TOUCH_OPACITY");
        if (e_op && std::strcmp(e_op, "0") == 0) return true;
        return false;
    }();
    return h;
}

// NX_TOUCH_MIRROR=1 (left-handed): the stick takes the right half of the screen instead of the left.
bool touch_mirrored() {
    static const bool on = [] {
        const char* e = std::getenv("NX_TOUCH_MIRROR");
        return e && e[0] == '1';
    }();
    return on;
}

bool touch_stick_visible() {
    static const bool vis = !is_button_hidden("STICK");
    return vis;
}

// NX_TOUCH_OPACITY (10..100, default 85): the drawn buttons' brightness relative to the original look.
float touch_opacity_scale() {
    static const float s = float(std::clamp(env_int("NX_TOUCH_OPACITY", 85), 10, 100)) / 85.0f;
    return s;
}

const TouchButton* touch_buttons(size_t& count) {
    count = buttons().size();
    return count ? buttons().data() : nullptr;
}

bool touch_right_stick() { return layout() && layout()->right_stick; }

// The stick's ring at rest: the layout's place (NX_TOUCH_MIRROR=1: mirrored), or the launcher's (STICK:x,y,r).
void touch_stick_rest(float& x, float& y, float& r) {
    struct Rest {
        float x, y, r;
    };
    static const Rest rest = [] {
        const Layout* l = layout();
        Rest v{l ? l->stick_x : 0.15f, l ? l->stick_y : 0.72f, kStickRing};
        if (touch_mirrored()) v.x = 1 - v.x;
        if (!layout_entry("STICK", v.x, v.y, v.r) && l && l->require_v2_dpad) {
            adapt_default_for_device(v.x, v.y, v.r);
        }
        return v;
    }();
    x = rest.x, y = rest.y, r = rest.r;
}

bool touch_stick_side(float x) {
    float sx, sy, sr;
    touch_stick_rest(sx, sy, sr);
    return sx < 0.5f ? x < 0.5f : x >= 0.5f;
}

uint64_t touch_stick_full_button() { return layout() ? layout()->stick_full : 0; }

namespace {
uint64_t dpad_cross_dir(float vx, float vy) {
    const float ax = std::abs(vx), ay = std::abs(vy);
    uint64_t dir = 0;
    // 8-way sector split (tan 22.5 deg = 0.4142): clean cardinals + smooth diagonals.
    if (ax > 0.4142f * ay) dir |= (vx < 0.0f ? kLeft : kRight);
    if (ay > 0.4142f * ax) dir |= (vy < 0.0f ? kUp : kDown);
    if (!dir) dir = (ax >= ay) ? (vx < 0.0f ? kLeft : kRight) : (vy < 0.0f ? kUp : kDown);
    return dir;
}
}  // namespace

uint64_t touch_hit(float x, float y, float aspect) {
    size_t n = 0;
    const TouchButton* b = touch_buttons(n);
    uint64_t best = 0;
    float best_d = 1e9f;
    constexpr uint64_t kDpadMask = kUp | kDown | kLeft | kRight;
    uint64_t dpad_hits = 0;
    for (size_t k = 0; k < n; k++) {
        const float vx = (x - b[k].x) * aspect;
        const float vy = y - b[k].y;
        const float r = b[k].r;
        if (b[k].kind == kOverlayDpadCross) {
            const float d = std::hypot(vx, vy) / r;
            if (d < 1.28f && d < best_d) {
                best = dpad_cross_dir(vx, vy);
                best_d = d;
            }
            continue;
        }
        if (b[k].kind == kOverlayBumper || b[k].kind == kOverlayTriggerL || b[k].kind == kOverlayTriggerR) {
            const float d = std::max(std::abs(vx) / (1.85f * r), std::abs(vy) / (0.88f * r));
            if (d < 1.22f && d < best_d) best = b[k].button, best_d = d;
            continue;
        }
        if (b[k].kind == kOverlayUtilityPill) {
            const float d = std::max(std::abs(vx) / (1.42f * r), std::abs(vy) / (0.82f * r));
            if (d < 1.30f && d < best_d) best = b[k].button, best_d = d;
            continue;
        }
        float d = std::hypot(vx, vy) / r;
        if ((b[k].button & kDpadMask) && d < 1.45f) dpad_hits |= b[k].button;
        if (d < 1.25f && d < best_d) best = b[k].button, best_d = d;  // a little past the drawn edge still counts
    }
    if ((best & kDpadMask) && dpad_hits) {
        if ((dpad_hits & (kUp | kDown)) == (kUp | kDown)) dpad_hits &= (best & (kUp | kDown)) | kLeft | kRight;
        if ((dpad_hits & (kLeft | kRight)) == (kLeft | kRight)) dpad_hits &= (best & (kLeft | kRight)) | kUp | kDown;
        return dpad_hits;
    }
    return best;
}

uint64_t touch_hit_dpad_slide(float x, float y, float aspect) {
    size_t n = 0;
    const TouchButton* b = touch_buttons(n);
    for (size_t k = 0; k < n; k++) {
        if (b[k].kind != kOverlayDpadCross) continue;
        const float vx = (x - b[k].x) * aspect;
        const float vy = y - b[k].y;
        const float d = std::hypot(vx, vy) / b[k].r;
        if (d < 1.85f) return d < 0.14f ? 0u : dpad_cross_dir(vx, vy);
        return 0u;
    }
    return touch_hit(x, y, aspect);
}

#if !defined(__ANDROID__)
size_t touch_overlay(OverlayShape* out, size_t max) {
    static const bool demo = std::getenv("NX_OVERLAY_DEMO") != nullptr;
    if (!demo) return 0;
    size_t n = 0, k = 0;
    const TouchButton* b = touch_buttons(n);
    for (; k < n && k < max; k++) out[k] = {b[k].x, b[k].y, b[k].r, 0.22f, b[k].label};
    float sx, sy, sr;
    touch_stick_rest(sx, sy, sr);
    if (k < max) out[k++] = {sx, sy, sr, 0.10f};  // where the stick usually goes
    return k;
}
#endif

}  // namespace nx::plat
