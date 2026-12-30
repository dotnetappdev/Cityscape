#include "world/region.h"
#include "sim/construction.h"
#include "ui/hud.h"
#include "buildings/mods.h"
#include "render/daylight.h"
#include "buildings/building_database.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>

namespace cityscape {
namespace {

struct CategoryEntry { BuildCategory category; const char* label; const char* key; const char* colour; };

// The two that can undo the player's work sit at the far end.
constexpr std::array<CategoryEntry, 13> kCategories = {{
    {BuildCategory::Zoning,     "Zones",     "1", "3E9F5C"},
    {BuildCategory::Roads,      "Roads",     "2", "5F6B78"},
    {BuildCategory::Buildings,  "Buildings", "3", "A8713C"},
    {BuildCategory::Farming,    "Farming",   "4", "8B8A2C"},
    {BuildCategory::Power,      "Power",     "5", "C98A12"},
    {BuildCategory::WaterWorks, "Water",     "6", "2583BE"},
    {BuildCategory::Services,   "Services",  "7", "C7443B"},
    {BuildCategory::Education,  "Schools",   "8", "6A5BB8"},
    {BuildCategory::Leisure,    "Parks",     "9", "4F9A35"},
    {BuildCategory::Transport,  "Transport", "0", "1F8C96"},
    {BuildCategory::Industry,   "Industry",  "-", "96683A"},
    {BuildCategory::Terraform,  "Land",      "=", "80664C"},
    {BuildCategory::Demolish,   "Bulldoze",  "B", "B5532A"},
}};

std::string money(int64_t v) {
    std::string digits = std::to_string(v < 0 ? -v : v), out;
    for (size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return (v < 0 ? "-$" : "$") + out;
}
std::string number(int64_t v) { std::string s = money(v); s.erase(s.find('$'), 1); return s; }
std::string percent(float v) { return std::to_string(int(saturate(v) * 100.0f + 0.5f)) + "%"; }

} // namespace

bool UiSettings::load(const std::string& path) {
    std::ifstream in(path);
    std::string key; int value = 0;
    if (!in) return false;
    while (in >> key) {
        if (key == "card") { std::getline(in, card); card.erase(0, card.find_first_not_of(' ') == std::string::npos ? card.size() : card.find_first_not_of(' ')); continue; }
        if (!(in >> value)) break;
        if (key == "graphics") graphics = std::clamp(value, -1, 3);
        if (key == "sharpness") sharpness = std::clamp(value, 75, 200);
        if (key == "text")     textPercent  = std::clamp(value, 75, 250);
        if (key == "contrast") highContrast = value != 0;
        if (key == "colours")  colourSafe   = value != 0;
        if (key == "sound")    soundPercent = std::clamp(value, 0, 100);
        if (key == "music")    musicPercent = std::clamp(value, 0, 100);
        if (key == "region") region = std::clamp(value, 0, 1);
        if (key == "background") background = std::clamp(value, 0, 2);
    }
    return true;
}
bool UiSettings::save(const std::string& path) const {
    std::ofstream out(path);
    out << "text " << textPercent << "\ncontrast " << int(highContrast)
        << "\ncolours " << int(colourSafe) << "\nsound " << soundPercent << "\nmusic " << musicPercent << "\nbackground " << background << "\nregion " << region << "\ngraphics " << graphics << "\nsharpness " << sharpness << "\ncard " << card << "\n";
    return bool(out);
}

const char* Hud::shortcutFor(int i) { return kCategories[size_t(i)].key; }
BuildCategory Hud::categoryAt(int i) { return kCategories[size_t(i)].category; }
int Hud::categoryCount() { return int(kCategories.size()); }

// Every pair used for text here keeps at least 4.5:1 contrast.
struct Hud::Theme {
    Color panel, raised, edge, ink, dim, accent, onAccent, good, bad, track, focus;
};

// One frame's worth of context, and the widgets built on it.
struct Hud::Frame {
    Hud& hud; UiRenderer& ui; CityState& city; const CitySimulation& sim;
    const BuildingRegistry& registry; const Thumbnails& thumbs; const BuildingDef* tool;
    float speed; const HudInput& in; float S; Theme t; HudActions out;
    float barTop = 0.0f;

    float W() const { return float(ui.screenWidth()) / S; }
    float H() const { return float(ui.screenHeight()) / S; }
    void box(float x, float y, float w, float h, float r, const Color& c) { ui.box(x * S, y * S, w * S, h * S, r * S, c); }
    void line(float x0, float y0, float x1, float y1, float th, const Color& c) { ui.line(x0 * S, y0 * S, x1 * S, y1 * S, th * S, c); }
    void outline(float x, float y, float w, float h, float r, float th, const Color& c) { ui.outline(x * S, y * S, w * S, h * S, r * S, th * S, c); }
    void text(float x, float cy, float size, const Color& c, const std::string& s, TextAlign a = TextAlign::Left) { ui.text(x * S, cy * S, size * S, c, s, a); }
    float width(const std::string& s, float size) const { return ui.textWidth(s, size * S) / S; }
    bool over(float x, float y, float w, float h) const {
        const float mx = float(in.mouseX) / S, my = float(in.mouseY) / S;
        return mx >= x && mx < x + w && my >= y && my < y + h;
    }
    // A surface that swallows the pointer, so clicks do not reach the city.
    void surface(float x, float y, float w, float h, float r) {
        box(x - 1, y + 3, w + 2, h + 1, r + 2, Color{0, 0, 0, 0.22f});
        box(x, y, w, h, r, t.panel);
        outline(x, y, w, h, r, hud.settings_.highContrast ? 2.0f : 1.0f, t.edge);
        if (over(x, y, w, h)) hud.pointerOverUi_ = true;
    }
    // Registers a control for mouse and keyboard. True when it is used.
    bool control(float x, float y, float w, float h, float r, bool enabled, bool& hot) {
        const int id = hud.widgets_++;
        hot = enabled && over(x, y, w, h);
        const bool focused = hud.focus_ == id;
        if (focused) outline(x - 3, y - 3, w + 6, h + 6, r + 3, 3.0f, t.focus);
        if (hot) hud.pointerOverUi_ = true;
        return enabled && ((hot && in.clicked) || (focused && in.activate));
    }
    bool button(float x, float y, float w, float h, const std::string& label, bool selected = false,
                bool enabled = true, float size = 14.0f) {
        bool hot = false;
        const bool used = control(x, y, w, h, 7, enabled, hot);
        box(x, y, w, h, 7, selected ? t.accent : hot ? t.edge : t.raised);
        outline(x, y, w, h, 7, 1, selected ? t.accent : t.edge);
        text(x + w * 0.5f, y + h * 0.5f, size, selected ? t.onAccent : enabled ? t.ink : t.dim, label, TextAlign::Centre);
        return used;
    }
    void close(float x, float y) { if (button(x, y, 32, 32, "X")) hud.window_ = Window::None; }

    // Minus, a bar that can be dragged, plus. Returns the new value.
    int slider(float x, float y, float w, int value, int lo, int hi, int step, int neutral,
               const std::string& shown, const Color& colour) {
        if (button(x, y, 32, 32, "-", false, value > lo, 18)) value = std::max(lo, value - step);
        if (button(x + w - 32, y, 32, 32, "+", false, value < hi, 18)) value = std::min(hi, value + step);
        const float bx = x + 44, bw = w - 88 - 62;
        const int id = hud.widgets_ * 1000;
        if (over(bx - 6, y, bw + 12, 32)) { hud.pointerOverUi_ = true; if (in.clicked) hud.dragging_ = id; }
        if (hud.dragging_ == id && in.held) {
            const float k = saturate((float(in.mouseX) / S - bx) / bw);
            value = lo + int(k * float(hi - lo) / float(step) + 0.5f) * step;
        }
        const float k = float(value - lo) / float(hi - lo), n = float(neutral - lo) / float(hi - lo);
        box(bx, y + 13, bw, 6, 3, t.track);
        box(bx, y + 13, bw * k, 6, 3, colour);
        box(bx + bw * n - 1, y + 8, 2, 16, 1, t.dim);           // the usual setting
        box(bx + bw * k - 8, y + 8, 16, 16, 8, t.panel);
        outline(bx + bw * k - 8, y + 8, 16, 16, 8, 3, colour);
        text(x + w - 42, y + 16, 15, t.ink, shown, TextAlign::Right);
        return value;
    }
    void picture(const std::string& id, float x, float y, float w, float h, float alpha = 1.0f) {
        if (const Thumbnails::Rect* r = thumbs.find(id))
            ui.image(x * S, y * S, w * S, h * S, r->u0, r->v0, r->u1, r->v1, Color{1, 1, 1, alpha});
    }
    // Five stars, filled to the nearest half.
    void stars(float x, float cy, float r, float value) {
        const Color gold = hud.settings_.highContrast ? palette::hex("FFD400") : palette::hex("D98E04");
        auto star = [&](float cx, const Color& c, bool halfOnly) {
            for (int k = 0; k < 5; ++k) {
                const float a = -kPi * 0.5f + float(k) * kTwoPi / 5.0f, in = r * 0.45f;
                const Vec2 tip{cx + std::cos(a) * r, cy + std::sin(a) * r};
                const Vec2 l{cx + std::cos(a - kPi / 5) * in, cy + std::sin(a - kPi / 5) * in};
                const Vec2 m{cx + std::cos(a + kPi / 5) * in, cy + std::sin(a + kPi / 5) * in};
                if (halfOnly && (k == 1 || k == 2)) continue;
                if (halfOnly && k == 0) { ui.triangle(tip.x * S, tip.y * S, l.x * S, l.y * S, cx * S, cy * S, c); continue; }
                ui.triangle(tip.x * S, tip.y * S, l.x * S, l.y * S, m.x * S, m.y * S, c);
                ui.triangle(cx * S, cy * S, l.x * S, l.y * S, m.x * S, m.y * S, c);
            }
        };
        for (int i = 0; i < 5; ++i) {
            const float cx = x + r + float(i) * r * 2.25f, part = value - float(i);
            star(cx, t.track, false);
            if (part >= 0.75f) star(cx, gold, false); else if (part >= 0.25f) star(cx, gold, true);
        }
    }
    void icon(BuildCategory c, float cx, float cy, float u, const Color& k);
};

// Icons are strokes and boxes on a grid of +-8, so they scale like the text.
void Hud::Frame::icon(BuildCategory c, float cx, float cy, float u, const Color& k) {
    auto L = [&](float a, float b, float d, float e, float w = 2.0f) { line(cx + a * u, cy + b * u, cx + d * u, cy + e * u, w * u, k); };
    auto B = [&](float a, float b, float w, float h, float r = 1.0f) { box(cx + a * u, cy + b * u, w * u, h * u, r * u, k); };
    auto T = [&](float a, float b, float d, float e, float f, float g) {
        ui.triangle((cx + a * u) * S, (cy + b * u) * S, (cx + d * u) * S, (cy + e * u) * S, (cx + f * u) * S, (cy + g * u) * S, k); };
    switch (c) {
        case BuildCategory::Zoning:     B(-7, -7, 6, 6); B(1, -7, 6, 6); B(-7, 1, 6, 6); outline(cx + u, cy + u, 6 * u, 6 * u, u, 1.6f * u, k); break;
        case BuildCategory::Roads:      L(-6, 7, -2, -7); L(6, 7, 2, -7); L(0, 6, 0, 3); L(0, 0, 0, -2); L(0, -5, 0, -6); break;
        case BuildCategory::Buildings:  T(-8, 0, 0, -8, 8, 0); B(-6, 0, 4.4f, 7, 0.5f); B(1.6f, 0, 4.4f, 7, 0.5f); B(-3, 0, 6, 2.5f, 0); break;
        case BuildCategory::Farming:    L(0, 8, 0, -6); for (float y : {-4.0f, 0.0f, 4.0f}) { L(0, y + 2, -4, y - 1); L(0, y + 2, 4, y - 1); } break;
        case BuildCategory::Power:      T(2, -8, -5, 1, 1, 1); T(-2, 8, 5, -1, -1, -1); break;
        case BuildCategory::WaterWorks: T(0, -8, -4.6f, 1, 4.6f, 1); box(cx - 5 * u, cy - 2 * u, 10 * u, 10 * u, 5 * u, k); break;
        case BuildCategory::Services:   B(-2, -7, 4, 14); B(-7, -2, 14, 4); break;
        case BuildCategory::Education:  T(-8, -2, 0, -7, 8, -2); T(-8, -2, 0, 3, 8, -2); L(-4, 1, -4, 5); L(4, 1, 4, 5); L(-4, 5, 4, 5); break;
        case BuildCategory::Leisure:    box(cx - 6 * u, cy - 8 * u, 12 * u, 11 * u, 5.5f * u, k); L(0, 2, 0, 7, 2.4f); break;
        case BuildCategory::Transport:  T(-1.6f, -2, 1.6f, -2, 0, -8); L(0, -5, 0, 6, 2.6f); L(0, -1, -7, 3); L(0, -1, 7, 3); L(0, 5, -3, 7); L(0, 5, 3, 7); break;
        case BuildCategory::Industry:   B(-7, 1, 14, 6); T(-7, 1, -7, -3, -2, 1); T(-2, 1, -2, -3, 3, 1); B(3.6f, -8, 3, 9); break;
        case BuildCategory::Terraform:  T(-8, 6, -2, -6, 4, 6); T(0, 6, 4, -1, 8, 6); break;
        case BuildCategory::Demolish:   B(-3, -6, 8, 6); B(-7, 1, 13, 5, 2.5f); L(-8, -3, -8, 5, 2.4f); break;
        default: break;
    }
}

void Hud::drawBar(Frame& f) {
    const Theme& t = f.t;
    const float W = f.W(), H = f.H(), bh = 66.0f, left = 262.0f, rci = 92.0f, right = 344.0f;
    const float cell = 66.0f, all = cell * float(kCategories.size()) + 12.0f;
    // Beside the readouts when there is room, on rows of its own when not.
    const bool inlineTools = W >= left + rci + right + all + 20.0f;
    const float y = H - bh;
    f.surface(0, y, W, bh, 0);

    // Name, date and clock.
    const bool narrow = W < left + rci + right;
    f.text(14, y + 20, 17, t.ink, f.city.name);
    char date[48];
    static const char* kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    std::snprintf(date, sizeof date, "%s, year %d", kMonths[(f.city.month + 11) % 12], f.city.year);
    f.text(14, y + 45, 13, t.dim, date);
    // The clock, with a sun or a moon beside it.
    f.text(254, y + 18, 18, t.ink, f.city.clockText(), TextAlign::Right);
    const bool night = Daylight::at(f.city.hour, f.city.season01).day < 0.4f;
    f.box(180, y + 10, 16, 16, 8, night ? t.dim : palette::hex("E0A021"));
    if (night) f.box(186, y + 8, 14, 14, 7, t.panel.withAlpha(1.0f));
    const char* names[] = {"II", "1x", "3x", "10x"};
    const float* speeds = kClockSpeeds;
    for (int i = 0; i < 4; ++i)
        if (f.button(130 + float(i) * 32.0f, y + 30, 30, 28, names[i], std::fabs(f.speed - speeds[i]) < 0.5f, true, 12))
            f.out.speed = speeds[i];

    // Demand: how much each kind of zone is wanted.
    if (!narrow) {
        const struct { const char* l; float v; const char* c; } bars[] = {
            {"R", f.city.demandR, "3E9F5C"}, {"C", f.city.demandC, "2583BE"}, {"I", f.city.demandI, "C98A12"}};
        for (int i = 0; i < 3; ++i) {
            const float x = left + 12 + float(i) * 25.0f, h = 34.0f * saturate(bars[i].v);
            f.box(x, y + 8, 16, 34, 3, t.track);
            f.box(x, y + 42 - h, 16, h, 3, palette::hex(bars[i].c));
            f.text(x + 8, y + 54, 13, t.ink, bars[i].l, TextAlign::Centre);
        }
    }

    // Money, people, mood. The money opens the budget.
    const float mx = W - 336.0f;
    bool hot = false;
    if (f.control(mx, y + 6, 136, bh - 12, 8, true, hot))
        window_ = window_ == Window::Budget ? Window::None : Window::Budget;
    f.box(mx, y + 6, 136, bh - 12, 8, window_ == Window::Budget || hot ? t.edge : t.raised);
    f.text(mx + 12, y + 23, 18, f.city.funds < 0 ? t.bad : t.ink, money(f.city.funds));
    const int net = f.city.balancePerDay();
    f.text(mx + 12, y + 45, 13, net < 0 ? t.bad : t.good, (net < 0 ? "Down " : "Up ") + money(std::abs(net)) + " an hour");
    f.text(mx + 150, y + 23, 18, t.ink, number(f.city.population));
    f.text(mx + 150, y + 45, 13, t.dim, "people");
    // A face, with the rating beside it, so mood never relies on colour. It
    // opens what people think.
    bool faceHot = false;
    if (f.control(mx + 216, y + 6, 78, bh - 12, 8, true, faceHot))
        window_ = window_ == Window::People ? Window::None : Window::People;
    if (faceHot || window_ == Window::People) f.box(mx + 216, y + 6, 78, bh - 12, 8, t.edge);
    const float hx = mx + 236, hy = y + 33, mood = f.city.happiness;
    f.box(hx - 14, hy - 14, 28, 28, 14, mood > 0.6f ? t.good : mood > 0.4f ? palette::hex("C98A12") : t.bad);
    for (float e : {-5.0f, 5.0f}) f.box(hx + e - 1.8f, hy - 6, 3.6f, 3.6f, 1.8f, t.panel);
    const float bend = (mood - 0.45f) * 14.0f;
    f.line(hx - 6, hy + 5 - bend * 0.35f, hx, hy + 5 + bend * 0.35f, 2, t.panel);
    f.line(hx, hy + 5 + bend * 0.35f, hx + 6, hy + 5 - bend * 0.35f, 2, t.panel);
    { char s[8]; std::snprintf(s, sizeof s, "%.1f", double(1.0f + 4.0f * mood));
      f.text(hx + 19, hy - 7, 15, t.ink, s); f.text(hx + 19, hy + 10, 10.5f, t.dim, "of 5"); }
    if (f.button(W - 36, y + 17, 30, 32, "", window_ == Window::Menu))
        window_ = window_ == Window::Menu ? Window::None : Window::Menu;
    for (float d : {-6.0f, 0.0f, 6.0f}) f.box(W - 28, y + 32 + d, 14, 2.4f, 1.2f, window_ == Window::Menu ? t.onAccent : t.ink);

    // The toolbar.
    float x0, y0; int columns = int(kCategories.size());
    if (inlineTools) { x0 = left + rci + (W - left - rci - right - all) * 0.5f; y0 = y; f.barTop = y; }
    else {
        columns = std::clamp(int((W - 24.0f) / cell), 1, columns);
        const int rows = (int(kCategories.size()) + columns - 1) / columns;
        const float w = float(columns) * cell + 12.0f, h = float(rows) * 64.0f + 6.0f;
        x0 = (W - w) * 0.5f; y0 = y - h - 6.0f;
        f.surface(x0, y0, w, h, 10);
        f.barTop = y0;
    }
    for (int i = 0; i < int(kCategories.size()); ++i) {
        const CategoryEntry& e = kCategories[size_t(i)];
        const float x = x0 + 6 + float(i % columns) * cell, cy = y0 + float(i / columns) * 64.0f;
        const bool open = category_ == e.category;
        bool over = false;
        if (f.control(x + 2, cy + 3, cell - 4, 60, 8, true, over)) {
            if (open) { category_ = BuildCategory::Count; f.out.toolCleared = true; }
            else {
                openCategory(e.category);
                // One tool in the box: pick it up straight away.
                const auto options = buildingdb::inCategory(e.category, f.city.level, f.city.ages.age);
                if (options.size() == 1) f.out.tool = options[0];
            }
        }
        if (open || over) f.box(x + 2, cy + 3, cell - 4, 60, 8, open ? t.edge : t.raised);
        const Color c = palette::hex(e.colour);
        f.box(x + cell * 0.5f - 18, cy + 6, 36, 36, 18, c);
        if (open) f.outline(x + cell * 0.5f - 21, cy + 3, 42, 42, 21, 2.5f, t.ink);
        f.icon(e.category, x + cell * 0.5f, cy + 24, 1.28f, Color{1, 1, 1, 1});
        f.text(x + cell * 0.5f, cy + 53, 12, t.ink, e.label, TextAlign::Centre);
        f.text(x + 7, cy + 11, 10.5f, t.dim, e.key);
    }

    if (!status_.empty()) {
        const float w = f.width(status_, 15) + 28.0f;
        const float sy = category_ != BuildCategory::Count ? 14.0f : f.barTop - 42.0f;
        f.surface((W - w) * 0.5f, sy, w, 32, 8);
        f.text(W * 0.5f, sy + 16, 15, t.ink, status_, TextAlign::Centre);
    }
}

void Hud::drawToolbox(Frame& f) {
    if (category_ == BuildCategory::Count) return;
    const Theme& t = f.t;
    std::vector<const BuildingDef*> items = buildingdb::inCategory(category_, 99);
    // What can be built now comes first, then what is to come. What has gone out of use is left out.
    const int era = f.city.ages.age;
    items.erase(std::remove_if(items.begin(), items.end(), [era](const BuildingDef* d) { return d->lastAge < era; }), items.end());
    std::stable_sort(items.begin(), items.end(), [era](const BuildingDef* a, const BuildingDef* b) { const int x = std::max(0, a->age - era), y = std::max(0, b->age - era); return x != y ? x < y : a->requiredLevel < b->requiredLevel; });
    if (items.empty()) return;

    const float cw = 138, ch = 142, W = f.W();
    const int columns = std::clamp(int((W - 40) / cw), 1, std::min(8, std::max(3, int(items.size()))));
    const int rowsFit = std::clamp(int((f.barTop - 170) / ch), 1, 2);
    const int perPage = columns * rowsFit, pages = (int(items.size()) + perPage - 1) / perPage;
    page_ = std::clamp(page_, 0, pages - 1);
    const int onPage = std::min(perPage, int(items.size()) - page_ * perPage);
    const int rows = (onPage + columns - 1) / columns;
    const float w = std::max(430.0f, float(columns) * cw + 20), h = float(rows) * ch + 118;
    const float x = (W - w) * 0.5f, y = f.barTop - h - 10;
    f.surface(x, y, w, h, 12);

    const char* title = ""; Color colour = t.accent;
    for (const auto& e : kCategories) if (e.category == category_) { title = e.label; colour = palette::hex(e.colour); }
    f.box(x + 14, y + 14, 5, 22, 2.5f, colour);
    f.text(x + 28, y + 25, 19, t.ink, title);
    if (f.button(x + w - 44, y + 9, 32, 32, "X")) { category_ = BuildCategory::Count; f.out.toolCleared = true; return; }
    if (category_ == BuildCategory::Education || category_ == BuildCategory::Transport) {
        // How many buses go out, right where the schools and depots are.
        const bool school = category_ == BuildCategory::Education;
        int& n = school ? f.city.budget.schoolBuses : f.city.budget.cityBuses;
        const std::string label = school ? "School buses" : "City buses";
        const float bx = x + 34 + f.width(title, 19) + 22;
        f.text(bx, y + 26, 14, t.ink, label);
        const float sx = bx + f.width(label, 14) + 12;
        if (f.button(sx, y + 11, 28, 28, "-", false, n > 0, 17)) --n;
        f.text(sx + 44, y + 26, 16, t.ink, std::to_string(n), TextAlign::Centre);
        if (f.button(sx + 60, y + 11, 28, 28, "+", false, n < Budget::kMostBuses, 17)) ++n;
        if (w > (school ? 620 : 900)) f.text(sx + 100, y + 26, 13, t.dim, money(n * Budget::kBusCost) + " an hour" + (school ? ". Out at school time only" : ". Fewer cars on the road"));
    }
    if (category_ == BuildCategory::Zoning && f.button(x + w - (pages > 1 ? 350 : 188), y + 9, 134, 32, "Districts  (N)", false, true, 13)) { window_ = Window::Districts; category_ = BuildCategory::Count; f.out.toolCleared = true; return; }
    if (category_ == BuildCategory::Transport && f.button(x + w - (pages > 1 ? 350 : 188), y + 9, 134, 32, "Bus lines  (L)", false, true, 13)) { window_ = Window::Lines; category_ = BuildCategory::Count; f.out.toolCleared = true; return; }
    if (category_ == BuildCategory::Power) {
        // How the grid is doing right now, next to the things that fix it.
        const int make = int(f.city.powerSupplied + 0.5f), use = int(f.city.powerDemanded + 0.5f);
        const bool dark = f.city.powerServed < 0.995f;
        std::string s = "Making " + number(make) + ", using " + number(use);
        if (use > make) s += ": not enough"; else if (dark) s += ": some streets not reached";
        f.text(x + 100, y + 26, 14, use > make || dark ? t.bad : t.good, s);
    }
    if (pages > 1) {
        if (f.button(x + w - 206, y + 9, 32, 32, "<", false, page_ > 0)) --page_;
        f.text(x + w - 128, y + 25, 13, t.dim, "Page " + std::to_string(page_ + 1) + " of " + std::to_string(pages), TextAlign::Centre);
        if (f.button(x + w - 84, y + 9, 32, 32, ">", false, page_ + 1 < pages)) ++page_;
        if (f.over(x, y, w, h) && f.in.wheel != 0.0f) page_ = std::clamp(page_ + (f.in.wheel < 0 ? 1 : -1), 0, pages - 1);
    }

    const BuildingDef* shown = f.tool && f.tool->category == category_ ? f.tool : nullptr;
    for (int i = 0; i < onPage; ++i) {
        const BuildingDef* d = items[size_t(page_ * perPage + i)];
        const float cx = x + 10 + float(i % columns) * cw, cy = y + 48 + float(i / columns) * ch;
        const bool later = d->age > f.city.ages.age, locked = later || d->requiredLevel > f.city.level, picked = f.tool == d;
        const bool poor = int64_t(d->cost) > f.city.funds;
        bool hot = false;
        const int id = widgets_;
        if (f.control(cx + 4, cy + 3, cw - 8, ch - 8, 8, true, hot) && !locked) f.out.tool = d;
        if (hot || focus_ == id) shown = d;
        f.box(cx + 4, cy + 3, cw - 8, ch - 8, 8, hot || picked ? t.edge : t.raised);
        if (picked) f.outline(cx + 4, cy + 3, cw - 8, ch - 8, 8, 3, t.accent);
        if (f.thumbs.find(d->id)) f.picture(d->id, cx + 12, cy + 6, cw - 24, 88, locked ? 0.35f : 1.0f);
        else {
            const Color k = d->isZoneTool || d->isRoadTool ? d->iconColor : colour;
            f.box(cx + cw * 0.5f - 28, cy + 20, 56, 56, 10, locked ? k.withAlpha(0.35f) : k);
            f.icon(category_, cx + cw * 0.5f, cy + 48, 1.9f, Color{1, 1, 1, locked ? 0.5f : 1.0f});
        }
        std::string name = d->displayName;
        while (name.size() > 3 && f.width(name, 13) > cw - 16) name = name.substr(0, name.size() - 3) + "..";
        f.text(cx + cw * 0.5f, cy + 104, 13, locked ? t.dim : t.ink, name, TextAlign::Centre);
        f.text(cx + cw * 0.5f, cy + 122, 13, locked ? t.dim : poor ? t.bad : t.dim,
               later ? std::string(Ages::name(d->age)) : locked ? "Opens at level " + std::to_string(d->requiredLevel)
                      : money(d->cost) + (poor ? " (too dear)" : ""), TextAlign::Centre);
    }

    // What the pointed-at thing does, in words.
    const float ny = y + h - 60;
    f.line(x + 14, ny, x + w - 14, ny, 1, t.edge);
    if (!shown) { f.text(x + 16, ny + 28, 14, t.dim, "Point at something to see what it does."); return; }
    std::string facts;
    auto add = [&](const std::string& s) { facts += (facts.empty() ? "" : "   ") + s; };
    if (shown->upkeepPerDay > 0)  add(money(shown->upkeepPerDay) + " an hour to run");
    if (shown->residents > 0)     add("homes for " + std::to_string(shown->residents));
    if (shown->jobs > 0)          add(std::to_string(shown->jobs) + " jobs");
    if (shown->powerProduced > 0) add("makes " + std::to_string(int(shown->powerProduced)) + " power");
    if (shown->waterProduced > 0) add("makes " + std::to_string(int(shown->waterProduced)) + " water");
    if (shown->sizeX > 1 || shown->sizeZ > 1) add(std::to_string(shown->sizeX) + " by " + std::to_string(shown->sizeZ) + " tiles");
    const auto lines = f.ui.wrap(shown->displayName + ": " + (shown->description.empty() ? "grows in its zone, or place it yourself." : shown->description), 14 * f.S, (w - 32) * f.S);
    f.text(x + 16, ny + 18, 14, t.ink, lines.empty() ? "" : lines[0] + (lines.size() > 1 ? ".." : ""));
    f.text(x + 16, ny + 40, 13, t.dim, facts);
}

void Hud::drawBudget(Frame& f) {
    const Theme& t = f.t;
    Budget& b = f.city.budget;
    const float W = f.W(), avail = f.barTop - 20;
    const bool wide = W >= 860 && avail >= 520;
    // Too little room for both halves at this text size: show one at a time.
    static int half = 0;
    const float w = wide ? 840.0f : std::min(W - 16, 440.0f), h = std::min(avail, 540.0f);
    const float x = (W - w) * 0.5f, y = std::max(10.0f, (avail - h) * 0.5f);
    f.surface(x, y, w, h, 14);
    f.text(x + 22, y + 32, 22, t.ink, "City budget");
    f.close(x + w - 46, y + 15);
    if (!wide) {
        if (f.button(x + 160, y + 15, 84, 32, "Settings", half == 0, true, 13)) half = 0;
        if (f.button(x + 250, y + 15, 84, 32, "Accounts", half == 1, true, 13)) half = 1;
    }
    const float cw = wide ? 400.0f : w - 24, lx = x + 18, rx = wide ? x + 436 : x + 18;

    if (wide || half == 0) {
        float cy = y + 66;
        const float row = std::min(52.0f, (h - 118) / 8.4f);
        const bool tight = row < 47;
        f.text(lx, cy, 15, t.accent, "Taxes");
        if (!tight) f.text(lx + cw - 4, cy, 12, t.dim, "people expect 9%", TextAlign::Right);
        cy += tight ? 9 : 14;
        const float label = wide ? 104.0f : 100.0f;
        auto tax = [&](const char* name, int& v, const char* c) {
            f.text(lx, cy + 16, 14, t.ink, name);
            v = f.slider(lx + label, cy, cw - label, v, 0, Budget::kMaxTax, 1, Budget::kNeutralTax, std::to_string(v) + "%", palette::hex(c));
            cy += row * 0.86f;
        };
        tax("Homes", b.taxResidential, "3E9F5C");
        tax("Business", b.taxCommercial, "2583BE");
        tax("Industry", b.taxIndustrial, "C98A12");
        cy += 12;
        f.text(lx, cy, 15, t.accent, "Department funding");
        cy += tight ? 9 : 14;
        const char* names[] = {"Transport", "Police, fire", "Health", "Schools", "Parks"};
        for (int d = 0; d < int(Department::Count); ++d) {
            f.text(lx, cy + 16, 14, t.ink, names[d]);
            b.funding[d] = f.slider(lx + label, cy, cw - label, b.funding[d], 50, 150, 10, 100, std::to_string(b.funding[d]) + "%", t.accent);
            cy += row * 0.86f;
        }
    }
    if (wide || half == 1) {
        if (wide) f.line(rx - 18, y + 62, rx - 18, y + h - 20, 1, t.edge);
        const float rw = wide ? 386.0f : w - 36, step = std::min(24.0f, (h - 170) / 21.0f);
        float cy = y + 66;
        auto entry = [&](const std::string& name, int v, bool out, bool strong = false) {
            f.text(rx, cy, strong ? 15.0f : 14.0f, strong ? t.ink : t.dim, name);
            f.text(rx + rw, cy, strong ? 15.0f : 14.0f, t.ink, (out && v > 0 ? "-" : "") + money(v), TextAlign::Right);
            cy += step;
        };
        f.text(rx, cy, 15, t.accent, "Money in, each hour"); cy += step;
        entry("Tax on homes", b.inResidential, false);
        entry("Tax on business", b.inCommercial, false);
        entry("Tax on industry", b.inIndustrial, false);
        entry("Shops, shows and sport", b.inSales + b.inTickets + b.inMatches, false);
        entry("Travel tickets", b.inTravel, false);
        entry("Defence grant", b.inDefence, false);
        entry("Satellites", b.inSpace, false);
        entry("Bus fares", b.inBuses, false);
        entry("Amusement park", b.inRides, false);
        cy += 5; f.text(rx, cy, 15, t.accent, "Money out, each hour"); cy += step;
        entry("Transport", b.out[0], true);
        entry("Police and fire", b.out[1], true);
        entry("Health", b.out[2], true);
        entry("Schools and parks", b.out[3] + b.out[4], true);
        entry("Power and water", b.outUtilities, true);
        entry("Everything else", b.outOther, true);
        entry("District policies", b.outPolicies, true);
        entry("Loan payments", b.outLoans, true);
        f.line(rx, cy - step * 0.4f, rx + rw, cy - step * 0.4f, 1, t.edge);
        cy += 5;
        const int net = f.city.balancePerDay();
        f.text(rx, cy, 17, t.ink, net < 0 ? "Losing each hour" : "Gaining each hour");
        f.text(rx + rw, cy, 17, net < 0 ? t.bad : t.good, money(net), TextAlign::Right);
        cy += step * 0.75f + 4;
        const bool can = b.loanCount() < Budget::kMaxLoans;
        if (f.button(rx, cy, 158, 34, "Borrow $10,000", false, can)) {
            for (int& d : b.loanDaysLeft) if (d <= 0) { d = Budget::kLoanDays; break; }
            f.city.funds += Budget::kLoanSize;
        }
        f.text(rx + 168, cy + 9, 12, t.dim, can ? "$125 an hour for 100 hours" : "No more until one is paid");
        f.text(rx + 168, cy + 26, 12, t.dim, std::to_string(b.loanCount()) + " of 3 loans out");
    }
}

void Hud::drawBuilding(Frame& f) {
    const BuildingInstance* b = nullptr;
    for (const BuildingInstance& i : f.registry.buildings()) if (i.id == inspected_ && i.def) b = &i;
    if (!b) { window_ = Window::None; return; }
    const Theme& t = f.t;
    const int needs = 1 + (b->def->powerDemand > 0.01f) + (b->def->waterDemand > 0.01f) + (b->def->sewageOutput > 0.01f);
    const bool lived = b->occupants > 0;
    const Household kin = lived ? f.city.families.at(f.registry, b->id, 0, f.city.elapsedDays + f.city.clockOffset) : Household{};
    const float familyH = lived ? 66.0f + 19.0f * float(std::min<size_t>(6, kin.members.size())) : 0.0f;
    const bool stage = MusicScene::seats(*b) > 0;
    const Service force = Forces::of(*b);
    const bool base = force != Service::Count;
    const std::string& kind = b->def->id;
    const bool goes = kind == "train_station" || kind == "ferry_terminal" || kind == "airport_terminal" || kind == "airport_pier" || kind == "travel_agent";
    const float w = 320, h = 164.0f + (stage ? 178.0f : 0.0f) + (base ? 118.0f : 0.0f) + (goes ? 76.0f : 0.0f) + (kind == "space_centre" ? 142.0f : 0.0f) + (Funfair::holds(*b) > 0 ? 188.0f : 0.0f) + (Matches::seats(*b) > 0 ? 150.0f : 0.0f) + (lived ? 76.0f : 0.0f) + familyH + (Families::plots(*b) ? 162.0f : 0.0f) + float(needs) * 25.0f + (b->isShop() ? 74.0f : 0.0f) + 6.0f;
    const float x = f.W() - w - 14, y = 14;
    f.surface(x, y, w, h, 14);
    f.text(x + 16, y + 28, 18, t.ink, b->def->displayName);
    f.close(x + w - 44, y + 12);
    f.picture(b->def->id, x + 12, y + 46, 124, 104);
    float cy = y + 62;
    auto side = [&](const std::string& a, const std::string& v) {
        f.text(x + 146, cy, 13, t.dim, a);
        f.text(x + w - 16, cy, 14, t.ink, v, TextAlign::Right); cy += 25;
    };
    if (!b->isComplete()) {
        side("Being built", percent(b->buildProgress)); side("Builders", std::to_string(b->staffedJobs) + " of " + std::to_string(construction::crew(*b)));
        f.text(x + 146, cy, 13, t.accent, construction::stage(b->buildProgress));
        f.text(x + 16, y + 168, 13, t.dim, "It opens when the builders are done."); return;
    }
    if (b->def->residents > 0) side("Living here", std::to_string(b->occupants) + " of " + std::to_string(b->def->residents));
    if (b->def->jobs > 0)      side(base ? "Serving" : "Staff", std::to_string(b->staffedJobs) + " of " + std::to_string(b->def->jobs));
    side("Condition", percent(b->condition));
    side("Running cost", money(b->def->upkeepPerDay));
    cy = y + 168;
    if (lived) {
        const Opinion o = f.sim.opinionOf(*b, f.city);
        f.text(x + 16, cy, 15, t.accent, "Residents say");
        f.stars(x + 200, cy, 9, o.stars());
        const uint32_t who = uint32_t(b->id) * 131u;
        f.text(x + 16, cy + 24, 13.5f, t.ink, "\"" + (o.score[int(o.worst)] < opinions::kComplainAt
            ? opinions::complaint(o.worst, who) : opinions::praise(who)) + "\"");
        f.text(x + 16, cy + 45, 12.5f, t.dim, opinions::personName(who));
        cy += 76;
    }
    if (stage) {
        MusicScene& m = f.city.music;
        const bool act = m.tonight >= 0 && m.tonight < int(m.bands.size());
        f.text(x + 16, cy, 15, t.accent, m.playing ? "On stage now" : "Tonight at 20:00");
        f.text(x + 16, cy + 24, 16, t.ink, act ? m.bands[size_t(m.tonight)].name() : "No band yet. They form as the city grows.");
        if (act) f.text(x + w - 16, cy + 24, 13, t.dim, genreName(m.bands[size_t(m.tonight)].genre), TextAlign::Right);
        const float full = m.capacity > 0 ? float(m.sold()) / float(m.capacity) : 0.0f;
        f.text(x + 16, cy + 48, 13.5f, t.dim, number(m.sold()) + " of " + number(m.capacity) + " tickets sold");
        f.box(x + 16, cy + 60, w - 32, 7, 3.5f, t.track);
        if (full > 0.0f) f.box(x + 16, cy + 60, std::max(7.0f, (w - 32) * std::min(1.0f, full)), 7, 3.5f, t.good);
        f.text(x + 16, cy + 92, 14, t.ink, "Ticket price");
        const int step = m.ticketPrice >= 20 ? 5 : m.ticketPrice >= 10 ? 2 : 1;
        if (f.button(x + w - 156, cy + 76, 38, 32, "-", false, m.ticketPrice > MusicScene::kCheapest, 17)) m.ticketPrice = std::max(MusicScene::kCheapest, m.ticketPrice - step);
        f.text(x + w - 87, cy + 92, 16, t.ink, money(m.ticketPrice), TextAlign::Centre);
        if (f.button(x + w - 54, cy + 76, 38, 32, "+", false, m.ticketPrice < MusicScene::kDearest, 17)) m.ticketPrice = std::min(MusicScene::kDearest, m.ticketPrice + step);
        if (f.button(x + 16, cy + 122, w - 32, 34, "Local bands")) window_ = Window::Bands;
        cy += 178;
    }
    if (base) {
        Forces& m = f.city.forces; const int k = int(force);
        f.text(x + 16, cy, 15, t.accent, std::string("In the ") + Forces::name(force));
        f.text(x + 16, cy + 24, 14, t.ink, number(m.serving[k]) + " serving, room for " + number(m.room[k]));
        f.text(x + 16, cy + 45, 12.5f, t.dim, "Anyone aged 18 or over can sign up.");
        if (f.button(x + 16, cy + 62, w - 32, 36, m.recruiting[k] ? "Recruiting: on" : "Recruiting: off", m.recruiting[k])) m.recruiting[k] = !m.recruiting[k];
        cy += 118;
    }
    if (lived) {
        const int more = Families::homesIn(*b) - 1;
        f.text(x + 16, cy, 15, t.accent, kin.members.size() > 1 ? "The " + kin.surname + " family" : kin.members.empty() ? "Nobody in" : kin.nameOf(0));
        f.text(x + w - 16, cy, 13, t.dim, more > 0 ? "and " + number(more) + (more == 1 ? " other home" : " other homes") : "", TextAlign::Right);
        for (size_t i = 0; i < std::min<size_t>(6, kin.members.size()); ++i) { const Member& m = kin.members[i]; f.text(x + 16, cy + 22 + float(i) * 19, 13.5f, t.ink, m.first + ", " + std::to_string(m.age)); f.text(x + 118, cy + 22 + float(i) * 19, 13, t.dim, m.job); }
        if (f.button(x + 16, cy + familyH - 44, w - 32, 34, "Their life and money", true, !kin.members.empty())) { flat_ = 0; window_ = Window::Family; }
        cy += familyH;
    }
    if (const int plots = Families::plots(*b)) { drawGraves(f, *b, x, cy, w); cy += 162.0f; (void)plots; }
    if (Matches::seats(*b) > 0) {
        Matches& v = f.city.matches; const Sport sp = Matches::sportAt(*b); const Matches::Game* g = v.at(b->id); const int k = int(sp);
        const std::string home = Matches::homeName(sp, f.city.name);
        if (g && g->on) {
            f.text(x + 16, cy, 15, t.ink, home); f.text(x + w - 16, cy, 18, t.accent, std::to_string(g->score[0]), TextAlign::Right);
            f.text(x + 16, cy + 23, 15, t.ink, Matches::awayName(*g)); f.text(x + w - 16, cy + 23, 18, t.accent, std::to_string(g->score[1]), TextAlign::Right);
            f.text(x + 16, cy + 46, 13, t.dim, Matches::clockText(*g) + ". " + number(g->crowd) + " watching.");
        } else {
            f.text(x + 16, cy, 15, t.accent, home); char s[40]; std::snprintf(s, sizeof s, "Next match today at %02d:%02d", int(Matches::starts(sp)), int(std::fmod(Matches::starts(sp), 1.0f) * 60.0f)); std::string when = s; if (f.city.hour > Matches::starts(sp)) when.replace(11, 5, "tomorrow");
            f.text(x + 16, cy + 23, 13.5f, t.ink, when);
            if (g && !g->events.empty()) f.text(x + 16, cy + 46, 13, t.dim, "Last time: " + std::to_string(g->score[0]) + " to " + std::to_string(g->score[1]) + " against " + Matches::awayName(*g));
        }
        f.text(x + 16, cy + 70, 13, t.dim, "Won " + number(v.won[k]) + ", drew " + number(v.drawn[k]) + ", lost " + number(v.lost[k]));
        f.text(x + 16, cy + 104, 14, t.ink, "Ticket price");
        const int step = v.price >= 20 ? 5 : 1;
        if (f.button(x + w - 156, cy + 88, 38, 32, "-", false, v.price > Matches::kCheapest, 17)) v.price = std::max(Matches::kCheapest, v.price - (v.price > 20 ? 5 : 1));
        f.text(x + w - 87, cy + 104, 16, t.ink, money(v.price), TextAlign::Centre);
        if (f.button(x + w - 54, cy + 88, 38, 32, "+", false, v.price < Matches::kDearest, 17)) v.price = std::min(Matches::kDearest, v.price + step);
        cy += 150;
    }
    if (Funfair::holds(*b) > 0) {
        Funfair& v = f.city.fair; const bool wooden = kind == "thrill_park", big = wooden || kind == "amusement_park";
        f.text(x + 16, cy, 15, t.accent, !Funfair::open(f.city.hour) ? "Closed until 10 in the morning" : number(v.visitors) + " people here, room for " + number(v.room));
        f.text(x + 16, cy + 22, 13, t.dim, "Making " + money(v.perHour) + " an hour. " + number(v.total) + " visits so far.");
        f.text(x + 16, cy + 50, 14, t.ink, "Ticket price");
        if (f.button(x + w - 156, cy + 34, 38, 32, "-", false, v.price > Funfair::kCheapest, 17)) --v.price;
        f.text(x + w - 87, cy + 50, 16, t.ink, money(v.price), TextAlign::Centre);
        if (f.button(x + w - 54, cy + 34, 38, 32, "+", false, v.price < Funfair::kDearest, 17)) ++v.price;
        // Somebody different every few minutes.
        const uint32_t who = uint32_t(b->id) * 97u + uint32_t(f.city.elapsedDays * 3.0) * 13u;
        const char* rides[] = {"the big wheel", "the carousel", "the chair swing", wooden ? "The Timberjack" : "The Comet", "the sky drop", "the dodgems", "the helter-skelter"};
        f.text(x + 16, cy + 84, 13, t.ink, v.visitors > 0 ? opinions::personName(who) + " is on " + rides[who % (big ? 7u : 3u)] : "The rides are quiet");
        if (f.button(x + 16, cy + 100, w - 32, 32, big ? "Ride the rollercoaster" : "Ride the big wheel", false, Funfair::open(f.city.hour), 14)) { f.out.ride = big ? 0 : 1; f.out.rideAt = b->id; }
        if (big && f.button(x + 16, cy + 136, w - 32, 32, "Ride the big wheel", false, Funfair::open(f.city.hour), 14)) { f.out.ride = 1; f.out.rideAt = b->id; }
        cy += 188;
    }
    if (kind == "space_centre") {
        SpaceProgram& v = f.city.space;
        const double clock = f.city.elapsedDays + f.city.clockOffset, wait = v.next - clock;
        std::string when = v.hold ? "Launches are on hold" : v.flying() ? (v.flight < 0.0f ? "Lift-off in " + std::to_string(int(-v.flight) + 1) + " seconds" : v.flight < SpaceProgram::kLanding ? "In flight" : v.flight < SpaceProgram::kDown ? "Booster coming in to land" : "Booster safely down")
                         : wait < 24.0 ? "Next launch in " + std::to_string(std::max(1, int(wait))) + " hours" : "Next launch in " + std::to_string(int(wait / 24.0 + 0.5)) + (wait < 36.0 ? " day" : " days");
        f.text(x + 16, cy, 15, t.accent, when);
        f.text(x + 16, cy + 24, 14, t.ink, number(v.satellites) + " satellites, earning " + money(v.perHour()) + " an hour");
        f.text(x + 16, cy + 46, 12.5f, t.dim, number(v.launches) + " launches, " + number(v.landed) + " boosters landed");
        if (f.button(x + 16, cy + 62, w - 32, 32, "Launch now", false, !v.flying() && !v.hold, 14)) v.launchNow(clock);
        if (f.button(x + 16, cy + 100, w - 32, 32, v.hold ? "Launches: on hold" : "Launches: every few days", !v.hold, !v.flying(), 14)) v.hold = !v.hold;
        cy += 142;
    }
    if (goes) {
        int people = 0; for (int g : f.city.travel.going) people += g;
        f.text(x + 16, cy, 14, t.ink, number(people) + " people an hour travelling");
        if (f.button(x + 16, cy + 18, w - 32, 36, "Destinations and tickets")) window_ = Window::Travel;
        cy += 76;
    }
    if (b->isShop()) {
        f.text(x + 16, cy, 15, t.accent, "Trade"); cy += 24;
        auto trade = [&](const char* a, int people, int cash) {
            f.text(x + 16, cy, 14, t.dim, a);
            f.text(x + 206, cy, 14, t.ink, number(people) + " served", TextAlign::Right);
            f.text(x + w - 16, cy, 14, t.ink, money(cash), TextAlign::Right); cy += 25;
        };
        trade("This hour", b->visitsToday, b->takingsToday);
        trade("Last hour", b->visitsYesterday, b->takingsYesterday);
    }
    auto service = [&](const char* name, bool needed, bool has) {
        if (!needed) return;
        f.text(x + 16, cy, 14, t.dim, name);
        f.text(x + w - 16, cy, 14, has ? t.good : t.bad, has ? "Connected" : "Missing", TextAlign::Right); cy += 25;
    };
    if (b->onFire) { f.text(x + w * 0.5f, y + 154, 14, t.bad, "On fire!", TextAlign::Centre); }
    service("Road", true, b->hasRoadAccess);
    service("Power", b->def->powerDemand > 0.01f, b->hasPower);
    service("Water", b->def->waterDemand > 0.01f, b->hasWater);
    service("Sewage", b->def->sewageOutput > 0.01f, b->hasSewage);
}

void Hud::drawSettings(Frame& f) {
    const Theme& t = f.t;
    const float w = std::min(440.0f, f.W() - 16), h = 424.0f + 56.0f + 58.0f, x = (f.W() - w) * 0.5f, y = std::max(8.0f, (f.barTop - h) * 0.5f);
    f.surface(x, y, w, h, 14);
    f.text(x + 22, y + 32, 22, t.ink, "Settings");
    if (f.button(x + w - 170, y + 14, 112, 34, "Graphics", true, true, 14)) window_ = Window::Graphics;
    f.close(x + w - 46, y + 15);
    const UiSettings before = settings_;
    f.text(x + 22, y + 82, 15, t.ink, "Text and menu size");
    if (f.button(x + w - 176, y + 64, 40, 36, "-", false, settings_.textPercent > 75, 18)) settings_.textPercent -= 25;
    f.text(x + w - 98, y + 82, 16, t.ink, std::to_string(settings_.textPercent) + "%", TextAlign::Centre);
    if (f.button(x + w - 62, y + 64, 40, 36, "+", false, settings_.textPercent < 250, 18)) settings_.textPercent += 25;
    f.text(x + 22, y + 108, 12.5f, t.dim, "Or press Ctrl with + or -");
    auto toggle = [&](float ty, const char* name, const char* note, bool& v) {
        f.text(x + 22, ty + 12, 15, t.ink, name);
        f.text(x + 22, ty + 33, 12.5f, t.dim, note);
        if (f.button(x + w - 92, ty + 2, 70, 36, v ? "On" : "Off", v)) v = !v;
    };
    toggle(y + 134, "High contrast", "White on black, heavier outlines", settings_.highContrast);
    toggle(y + 188, "Colour-blind friendly", "Blue and orange, not green and red", settings_.colourSafe);
    auto level = [&](float ty, const char* name, int& v) {
        f.text(x + 22, ty + 18, 15, t.ink, name);
        if (f.button(x + w - 176, ty, 40, 36, "-", false, v > 0, 18)) v = std::max(0, v - 10);
        f.text(x + w - 98, ty + 18, 16, t.ink, v ? std::to_string(v) + "%" : "Off", TextAlign::Centre);
        if (f.button(x + w - 62, ty, 40, 36, "+", false, v < 100, 18)) v = std::min(100, v + 10);
    };
    level(y + 244, "Sounds", settings_.soundPercent);
    level(y + 290, "Music", settings_.musicPercent);
    {
        // What the game does while you are in another window.
        static const char* names[] = {"Pause", "Carry on", "Years go by"}, *notes[] = {"The city waits for you", "At the speed you left it, even minimised", "About a year every 40 seconds"};
        f.text(x + 22, y + 350, 15, t.ink, "In the background"); f.text(x + 22, y + 371, 12.5f, t.dim, notes[settings_.background]);
        if (f.button(x + w - 146, y + 341, 124, 36, names[settings_.background], settings_.background > 0, true, 13.5f)) settings_.background = (settings_.background + 1) % 3;
    }
    {
        const mods::Report& m = mods::report();
        f.text(x + 22, y + 410, 15, t.ink, "Mods"); f.text(x + w - 22, y + 410, 14, t.dim, m.files == 0 ? "None" : number(m.added) + (m.added == 1 ? " building from " : " buildings from ") + number(m.files) + (m.files == 1 ? " file" : " files"), TextAlign::Right);
        const auto lines = f.ui.wrap(m.problems.empty() ? "Put your own buildings in the mods folder. It has a guide." : m.problems[0] + (m.problems.size() > 1 ? " (and " + number(int(m.problems.size()) - 1) + " more)" : ""), 12.5f * f.S, (w - 44) * f.S);
        for (size_t i = 0; i < std::min<size_t>(2, lines.size()); ++i) f.text(x + 22, y + 432 + float(i) * 17, 12.5f, m.problems.empty() ? t.dim : t.bad, lines[i]);
    }
    if (f.button(x + 22, y + h - 58, w - 44, 38, "Back")) window_ = Window::Menu;
    f.out.settingsChanged = before.textPercent != settings_.textPercent ||
        before.highContrast != settings_.highContrast || before.colourSafe != settings_.colourSafe ||
        before.soundPercent != settings_.soundPercent || before.musicPercent != settings_.musicPercent || before.background != settings_.background;
}

std::string Hud::oneLine(Frame& f, const std::string& s, float size, float width) { const auto l = f.ui.wrap(s, size, width); return l.empty() ? "" : l.size() > 1 ? l[0] + "..." : l[0]; }

void Hud::drawGraphics(Frame& f) {
    const Theme& t = f.t; const int cards = std::max(1, int(graphics_.cards.size()));
    const float w = std::min(480.0f, f.W() - 16), h = 398.0f + 46.0f * float(cards), x = (f.W() - w) * 0.5f, y = std::max(8.0f, (f.barTop - h) * 0.5f); const UiSettings before = settings_;
    f.surface(x, y, w, h, 14); f.text(x + 22, y + 32, 22, t.ink, "Graphics"); f.close(x + w - 46, y + 15);
    f.text(x + 22, y + 66, 12.5f, t.dim, oneLine(f, "Running on " + graphics_.running, 12.5f * f.S, (w - 44) * f.S));
    // How much to ask of the card.
    static const char* names[] = {"Low", "Medium", "High", "Ultra"}, *notes[] = {"For older laptops and built-in graphics", "Shadows and reflections, no extras", "Softer shadows, shaded corners, glow and grass, for RTX 20 or RX 5000", "Everything, much further off, for RTX 30, RX 6000 and newer"};
    const int now = settings_.graphics < 0 ? graphics_.suits : settings_.graphics; f.text(x + 22, y + 98, 15, t.ink, "Quality"); float bx = x + 22; const float bw = (w - 44 - 4 * 6) / 5;
    if (f.button(bx, y + 114, bw, 38, "Auto", settings_.graphics < 0, true, 14)) settings_.graphics = -1;
    for (int i = 0; i < 4; ++i) { bx += bw + 6; if (f.button(bx, y + 114, bw, 38, names[i], settings_.graphics == i, true, 14)) settings_.graphics = i; }
    f.text(x + 22, y + 170, 12.5f, t.dim, oneLine(f, settings_.graphics < 0 ? std::string("Auto: ") + names[std::clamp(graphics_.now, 0, 3)] + (graphics_.now < graphics_.suits ? ", lowered to keep it smooth" : " suits this card") : notes[std::clamp(now, 0, 3)], 12.5f * f.S, (w - 44) * f.S));
    f.text(x + 22, y + 206, 15, t.ink, "Picture size"); f.text(x + 22, y + 227, 12.5f, t.dim, "Over 100% is sharper and slower");
    if (f.button(x + w - 176, y + 196, 40, 36, "-", false, settings_.sharpness > 75, 18)) settings_.sharpness -= 25; f.text(x + w - 98, y + 214, 16, t.ink, std::to_string(settings_.sharpness) + "%", TextAlign::Centre); if (f.button(x + w - 62, y + 196, 40, 36, "+", false, settings_.sharpness < 200, 18)) settings_.sharpness += 25;
    f.text(x + 22, y + 262, 15, t.ink, "Speed"); f.text(x + w - 22, y + 262, 15, t.ink, graphics_.frames > 0 ? std::to_string(graphics_.frames) + " pictures a second" : "", TextAlign::Right);
    f.text(x + 22, y + 296, 15, t.ink, "Graphics card"); float cy = y + 312;
    if (graphics_.cards.empty()) { f.text(x + 22, cy + 18, 12.5f, t.dim, "This system shares out the cards itself."); cy += 46; }
    for (const auto& c : graphics_.cards) {
        const bool chosen = settings_.card.empty() ? c.inUse : settings_.card == c.name; const std::string label = c.name + (c.memoryMb >= 900 ? ", " + std::to_string((c.memoryMb + 512) / 1024) + " GB" : "") + (c.builtIn ? ", built in" : "") + (c.inUse ? "  (in use)" : "");
        if (f.button(x + 22, cy, w - 44, 40, oneLine(f, label, 14 * f.S, (w - 70) * f.S).c_str(), chosen, true, 14)) { settings_.card = c.name; } cy += 46;
    }
    const bool waiting = [&] { for (const auto& c : graphics_.cards) if (c.name == settings_.card) return !c.inUse; return false; }();
    f.text(x + 22, cy + 8, 12.5f, waiting ? t.bad : t.dim, waiting ? "Close the game and start it again to change card." : graphics_.cards.size() > 1 ? "Changing card takes effect the next time you start." : "");
    if (f.button(x + 22, y + h - 52, w - 44, 38, "Back")) window_ = Window::Settings;
    f.out.settingsChanged |= before.graphics != settings_.graphics || before.sharpness != settings_.sharpness || before.card != settings_.card;
}

void Hud::drawMenu(Frame& f) {
    const Theme& t = f.t;
    const float w = std::min(360.0f, f.W() - 16), h = 62 + 12 * 42 + 10, x = (f.W() - w) * 0.5f, y = std::max(6.0f, (f.barTop - h) * 0.5f);
    f.surface(x, y, w, h, 14);
    f.text(x + 22, y + 31, 21, t.ink, f.city.name);
    f.close(x + w - 46, y + 15);
    float cy = y + 60;
    auto row = [&](const char* label, bool main = false) { const bool used = f.button(x + 22, cy, w - 44, 37, label, main, true, 15); cy += 42; return used; };
    if (row("Back to the city", true)) window_ = Window::None;
    if (row("Save  (Ctrl S)"))   { f.out.save = true; window_ = Window::None; }
    if (row("Load a city"))      f.out.load = true;
    if (row("Walk around the city  (F)")) { f.out.walk = true; window_ = Window::None; }
    if (row("Take a photo  (P)")) { f.out.photo = true; window_ = Window::None; }
    if (row("Let time pass")) window_ = Window::Time;
    if (row("Ages and other worlds  (G)")) window_ = Window::Ages;
    if (row("Weather and time of day  (T)")) window_ = Window::Weather;
    if (row("Natural disasters  (X)")) window_ = Window::Disasters;
    if (row("Settings"))         window_ = Window::Settings;
    if (row("Main menu"))        f.out.mainMenu = true;
    if (row("Quit the game"))    f.out.quit = true;
}

// Watch the years go by.
void Hud::drawTime(Frame& f) {
    const Theme& t = f.t; const float w = std::min(400.0f, f.W() - 16), h = absence.passing ? 178.0f : 262.0f, x = (f.W() - w) * 0.5f, y = std::max(8.0f, (f.barTop - h) * 0.5f);
    f.surface(x, y, w, h, 14); f.text(x + 22, y + 32, 21, t.ink, absence.passing ? "Time is passing" : "Let time pass");
    if (absence.passing) {
        f.text(x + 22, y + 64, 14, t.dim, std::to_string(f.city.year) + (f.city.year == 1 ? " year" : " years") + " since the city was founded. " + number(f.city.population) + " people.");
        f.box(x + 22, y + 84, w - 44, 10, 5, t.track); f.box(x + 22, y + 84, std::max(10.0f, (w - 44) * saturate(absence.done)), 10, 5, t.good);
        if (f.button(x + 22, y + h - 58, w - 44, 38, "Stop here", true)) f.out.stopPassing = true; return;
    }
    f.close(x + w - 46, y + 15);
    const auto lines = f.ui.wrap("People grow up, have families, move house and grow old, and the bills still have to be paid. No disasters strike while you are away.", 14 * f.S, (w - 44) * f.S);
    for (size_t i = 0; i < lines.size(); ++i) f.text(x + 22, y + 66 + float(i) * 19, 14, t.dim, lines[i]);
    static const int years[] = {1, 5, 10, 25}; const float bw = (w - 44 - 24) / 4;
    for (int i = 0; i < 4; ++i) if (f.button(x + 22 + float(i) * (bw + 8), y + 138, bw, 42, std::to_string(years[i]) + (years[i] == 1 ? " year" : " years"), true)) f.out.passYears = years[i];
    f.text(x + 22, y + 204, 12.5f, t.dim, "You can leave the game running in another window too:"); f.text(x + 22, y + 221, 12.5f, t.dim, "see Settings, In the background.");
}

void Hud::drawReturn(Frame& f) {
    const Theme& t = f.t; const Absence& a = absence; const float rows = float(std::min<size_t>(5, a.news.size())), w = std::min(420.0f, f.W() - 16), h = 254.0f + (rows > 0 ? 30.0f + rows * 20.0f : 0.0f), x = (f.W() - w) * 0.5f, y = std::max(8.0f, (f.barTop - h) * 0.5f);
    f.surface(x, y, w, h, 14); f.text(x + 22, y + 32, 21, t.ink, "While you were away"); f.close(x + w - 46, y + 15);
    const int years = a.months / 12, months = a.months % 12; std::string went = years ? number(years) + (years == 1 ? " year" : " years") : ""; if (months || !years) went += (years ? " and " : "") + std::to_string(months) + (months == 1 ? " month" : " months");
    f.text(x + 22, y + 60, 14, t.dim, went + " went by");
    const auto line = [&](float ly, const char* l, const std::string& v, const Color& c) { f.text(x + 22, ly, 14.5f, t.ink, l); f.text(x + w - 22, ly, 14.5f, c, v, TextAlign::Right); };
    line(y + 90, "Born", number(a.births), t.ink); line(y + 112, "Married", number(a.weddings), t.ink); line(y + 134, "Died", number(a.deaths), t.ink);
    line(y + 156, "People", (a.people >= 0 ? "+" : "-") + number(std::abs(a.people)), a.people < 0 ? t.bad : t.good); line(y + 178, "Money", (a.money >= 0 ? "Up " : "Down ") + money(int(std::min<int64_t>(2000000000, std::llabs(a.money)))), a.money < 0 ? t.bad : t.good);
    if (rows > 0) { f.text(x + 22, y + 210, 15, t.accent, "In the news"); for (size_t i = 0; i < size_t(rows); ++i) f.text(x + 22, y + 232 + float(i) * 20, 13, t.dim, a.news[a.news.size() - 1 - i]); }
    if (f.button(x + 22, y + h - 54, w - 44, 38, "Back to the city", true)) window_ = Window::None;
}

// Which layer of the city to look at, with a key to what the colours mean.
void Hud::drawLayers(Frame& f) {
    const Theme& t = f.t;
    const float bx = 14, bw = 104, by = f.barTop - 46;
    if (f.button(bx, by, bw, 34, layersOpen_ ? "Layers  X" : "Layers  V", layer_ != CityLayer::Normal, true, 14)) toggleLayers();
    if (category_ == BuildCategory::Count) {   // Which age this is, and how near the next one.
        const Ages& a = f.city.ages; const bool ready = a.ready(f.city.population); const float aw = 178; bool hot = false;
        if (f.control(bx + bw + 8, by, aw, 34, 8, true, hot)) window_ = window_ == Window::Ages ? Window::None : Window::Ages;
        f.surface(bx + bw + 8, by, aw, 34, 8); f.box(bx + bw + 16, by + 9, 16, 16, 8, palette::hex(Ages::info(a.age).colour)); f.text(bx + bw + 40, by + (a.last() ? 17 : 13), 14, t.ink, Ages::name(a.age));
        if (!a.last()) { f.box(bx + bw + 40, by + 24, aw - 52, 4, 2, t.track); f.box(bx + bw + 40, by + 24, std::max(4.0f, (aw - 52) * a.progress(f.city.population)), 4, 2, ready ? t.good : t.accent); if (ready) f.text(bx + bw + aw - 2, by + 13, 12, t.good, "Ready", TextAlign::Right); }
    }
    if (!layersOpen_) return;
    const float w = 236, rows = float(int(CityLayer::Count));
    const float row = std::min(31.0f, (by - 130.0f) / rows), h = rows * row + 104, x = 14, y = std::max(6.0f, by - h - 8);
    f.surface(x, y, w, h, 12);
    for (int i = 0; i < int(CityLayer::Count); ++i) {
        const CityLayer l = CityLayer(i);
        const float ry = y + 8 + float(i) * row;
        bool hot = false;
        if (f.control(x + 8, ry, w - 16, row - 3, 6, true, hot)) layer_ = l;
        if (layer_ == l) f.box(x + 8, ry, w - 16, row - 3, 6, t.accent); else if (hot) f.box(x + 8, ry, w - 16, row - 3, 6, t.edge);
        static const char* chips[] = {"9AA3AD", "3FA9F5", "6FBF4A", "FFD23F", "4F7FD4", "E0562A", "D43A6B", "6A5BB8", "4F9A35", "C98A12", "7A6A58", "5F6B78", "2F9E8F"};
        f.box(x + 16, ry + row * 0.5f - 7.5f, 12, 12, 6, palette::hex(chips[i]));
        f.text(x + 38, ry + row * 0.5f - 1.5f, 14, layer_ == l ? t.onAccent : t.ink, CityLayers::name(l));
    }
    const float ky = y + 14 + rows * row;
    f.line(x + 14, ky, x + w - 14, ky, 1, t.edge);
    if (layer_ == CityLayer::Normal) { f.text(x + 16, ky + 22, 12.5f, t.dim, "Pick one to see under the"); f.text(x + 16, ky + 39, 12.5f, t.dim, "streets or map the city."); return; }
    const auto lines = f.ui.wrap(CityLayers::about(layer_), 12.5f * f.S, (w - 32) * f.S);
    for (size_t i = 0; i < std::min<size_t>(2, lines.size()); ++i) f.text(x + 16, ky + 18 + float(i) * 16, 12.5f, t.dim, lines[i]);
    if (layer_ == CityLayer::Districts) { if (f.button(x + 14, ky + 48, w - 28, 30, "Open districts", false, true, 13)) window_ = Window::Districts; }
    else if (CityLayers::isMap(layer_)) {
        const bool safe = settings_.colourSafe;
        for (int i = 0; i < 24; ++i) {
            const float k = float(i) / 23.0f;
            const Color bad = palette::hex(safe ? "E88A1E" : "D23B35"), mid = palette::hex(safe ? "CFCCC4" : "E5BE3A"), fine = palette::hex(safe ? "2F72D6" : "3FAE55");
            f.box(x + 50 + float(i) * 5.4f, ky + 56, 5.6f, 11, 0, k < 0.5f ? lerp(bad, mid, k * 2) : lerp(mid, fine, k * 2 - 1));
        }
        const bool backwards = layer_ == CityLayer::Pollution || layer_ == CityLayer::Traffic;
        f.text(x + 16, ky + 62, 12, t.ink, backwards ? "Bad" : "Poor");
        f.text(x + w - 16, ky + 62, 12, t.ink, backwards ? "Clear" : "Good", TextAlign::Right);
    } else {
        const CityState& c = f.city;
        const float have = layer_ == CityLayer::Water ? c.waterSupplied : layer_ == CityLayer::Sewage ? c.sewageCapacity : c.powerSupplied;
        const float want = layer_ == CityLayer::Water ? c.waterDemanded : layer_ == CityLayer::Sewage ? c.sewageProduced : c.powerDemanded;
        const float reach = layer_ == CityLayer::Water ? c.waterServed : layer_ == CityLayer::Sewage ? c.sewageServed : c.powerServed;
        f.text(x + 16, ky + 56, 13, want > have ? t.bad : t.good, (layer_ == CityLayer::Sewage ? "Can treat " : "Makes ") + number(int(have)) + ", needs " + number(int(want)));
        f.text(x + 16, ky + 74, 13, reach < 0.95f ? t.bad : t.good, "Reaches " + percent(reach) + " of buildings");
    }
}

// What to do first, ticked off as it is done. It goes away by itself.
void Hud::drawGuide(Frame& f) {
    if (guideHidden_ || window_ != Window::None || category_ != BuildCategory::Count) return;
    const Theme& t = f.t;
    int homes = 0, trade = 0;
    bool road = false;
    for (int z = 1; z < int(ZoneType::Count); ++z) {
        const int n = f.sim.zoneTiles(ZoneType(z));
        const ZoneType k = ZoneType(z);
        if (k == ZoneType::ResidentialLow || k == ZoneType::ResidentialMedium || k == ZoneType::ResidentialHigh) homes += n;
        if (k == ZoneType::CommercialLow || k == ZoneType::CommercialHigh || k == ZoneType::Industrial || k == ZoneType::Office) trade += n;
    }
    bool sewage = false, help = false;
    for (const BuildingInstance& b : f.registry.buildings()) {
        if (!b.def) continue;
        sewage |= b.def->sewageCapacity > 0.01f;
        help |= b.def->service == ServiceKind::Police || b.def->service == ServiceKind::Fire;
    }
    road = f.sim.roadTiles() > 5;
    const struct { const char* what; const char* key; bool done; } steps[] = {
        {"Draw a street", "2", road},
        {"Build a coal power station beside it", "5", f.city.powerSupplied > 1.0f},
        {"Build a water tower or river pump", "6", f.city.waterSupplied > 1.0f},
        {"Add a septic works for the drains", "6", sewage},
        {"Paint homes along the street", "1", homes > 3},
        {"Paint shops and industry for jobs", "1", trade > 3},
        {"Build a police post and a fire post", "7", help}};
    int left = 0;
    for (const auto& s : steps) left += !s.done;
    if (left == 0) { guideHidden_ = true; return; }
    const float w = 330, x = 14, y = 14, h = 50 + 7 * 26 + 10;
    f.surface(x, y, w, h, 12);
    f.text(x + 16, y + 24, 17, t.ink, "Getting started");
    if (f.button(x + w - 40, y + 9, 28, 28, "X", false, true, 12)) guideHidden_ = true;
    bool next = true;
    for (size_t i = 0; i < std::size(steps); ++i) {
        const float cy = y + 58 + float(i) * 26;
        const auto& s = steps[i];
        f.box(x + 16, cy - 8, 16, 16, 8, s.done ? t.good : t.track);
        if (s.done) { f.line(x + 20, cy, x + 23, cy + 3.5f, 2, t.panel); f.line(x + 23, cy + 3.5f, x + 28.5f, cy - 3.5f, 2, t.panel); }
        const bool now = !s.done && next;
        if (!s.done) next = false;
        f.text(x + 42, cy, 13.5f, s.done ? t.dim : t.ink, std::string(s.what) + (now ? "  (key " + std::string(s.key) + ")" : ""));
        if (now) f.outline(x + 13, cy - 11, 22, 22, 11, 2, t.accent);
    }
}

void Hud::drawAlerts(Frame& f) {
    const Theme& t = f.t;
    if (window_ != Window::None) return;
    float y = 14;
    int shown = 0;
    const auto& all = f.sim.alerts();
    for (auto it = all.rbegin(); it != all.rend() && shown < 3; ++it) {
        if (f.city.elapsedDays - it->atDay > 5.0 || it->atDay <= dismissedBefore_) break;
        const float w = std::min(std::max(330.0f, f.width(it->detail, 12.5f) + (it->hasPlace ? 150.0f : 96.0f)), f.W() - 28), x = f.W() - w - 14;
        f.surface(x, y, w, 56, 10);
        const bool bad = it->severity >= 2;
        f.box(x + 12, y + 15, 26, 26, 13, bad ? t.bad : t.good);
        f.text(x + 25, y + 28, 16, t.panel, bad ? "!" : "i", TextAlign::Centre);
        std::string title = it->title;
        if (std::none_of(title.begin(), title.end(), [](unsigned char c) { return std::islower(c) != 0; })) for (size_t i = 1; i < title.size(); ++i) title[i] = char(std::tolower(title[i]));
        f.text(x + 50, y + 19, 14, t.ink, title);
        f.text(x + 50, y + 39, 12.5f, t.dim, it->detail);
        if (it->hasPlace && f.button(x + w - 88, y + 13, 48, 28, "Go", false, true, 13)) { f.out.goTo = true; f.out.place = it->place; }
        if (f.button(x + w - 36, y + 13, 28, 28, "X", false, true, 12)) dismissedBefore_ = f.city.elapsedDays;
        y += 62; ++shown;
    }
}

// Pins over whatever needs the mayor's attention. Shape as well as colour says
// which kind of trouble it is.
void Hud::drawPins(Frame& f) {
    for (const Pin& p : pins_) {
        const float x = p.x / f.S, y = p.y / f.S;
        if (x < 0 || x > f.W() || y < 20 || y > f.H() - 90) continue;
        static const char* colours[] = {"FFC53D", "FF6A3D", "6FA8FF", "FF8FA0", "FFFFFF"};
        const Color c = palette::hex(colours[int(p.kind)]), back = palette::hex("1B1F24");
        const bool urgent = p.kind != PinKind::Power && p.kind != PinKind::Complaint;
        const float r = urgent ? 17.0f : 13.0f, cy = y - r + 11;
        f.line(x, cy + r - 2, x, y + 24, 2.0f, c);
        f.box(x - r, cy - r, r * 2, r * 2, r, c);
        f.box(x - r + 1.8f, cy - r + 1.8f, r * 2 - 3.6f, r * 2 - 3.6f, r - 1.8f, back);
        auto T = [&](float a, float b, float d, float e, float g, float h, const Color& k) {
            f.ui.triangle((x + a) * f.S, (cy + b) * f.S, (x + d) * f.S, (cy + e) * f.S, (x + g) * f.S, (cy + h) * f.S, k); };
        switch (p.kind) {
            case PinKind::Power:   f.icon(BuildCategory::Power, x, cy, 0.95f, c); break;
            case PinKind::Fire:    f.box(x - 6, cy - 3, 12, 12, 6, c); T(-6, 2, 1, -11, 6, 2, c); f.box(x - 2.5f, cy + 2, 5, 6, 2.5f, back); break;
            case PinKind::Crime:   f.box(x - 6.5f, cy - 8, 13, 9, 1.5f, c); T(-6.5f, 0, 6.5f, 0, 0, 9, c); break;
            case PinKind::Medical: f.box(x - 2.5f, cy - 8, 5, 16, 1, c); f.box(x - 8, cy - 2.5f, 16, 5, 1, c); break;
            case PinKind::Complaint: f.text(x, cy + 0.5f, 17, c, "!", TextAlign::Centre); break;
        }
    }
}

void Hud::drawPeople(Frame& f) {
    const Theme& t = f.t;
    const CityOpinion& o = f.sim.opinion();
    const float avail = f.barTop - 16, w = std::min(f.W() - 16, 620.0f), h = std::min(avail, 560.0f);
    const float x = (f.W() - w) * 0.5f, y = std::max(8.0f, (avail - h) * 0.5f + 4);
    f.surface(x, y, w, h, 14);
    f.text(x + 22, y + 30, 21, t.ink, "What people think");
    f.close(x + w - 46, y + 14);
    char s[64];
    f.stars(x + 22, y + 66, 11, o.stars());
    std::snprintf(s, sizeof s, "%.1f of 5 from %s people", double(o.stars()), number(f.city.population).c_str());
    f.text(x + 156, y + 66, 15, t.ink, s);

    // Worst first: that is the list a mayor works down.
    int order[kTopics];
    for (int i = 0; i < kTopics; ++i) order[i] = i;
    std::sort(order, order + kTopics, [&](int a, int b) {
        return o.unhappy[a] != o.unhappy[b] ? o.unhappy[a] > o.unhappy[b] : o.score[a] < o.score[b]; });

    // The three loudest complaints, in somebody's words, with a way to go there.
    float cy = y + 92;
    int said = 0;
    for (int i = 0; i < kTopics && said < 3; ++i) {
        const int k = order[i];
        if (o.unhappy[k] < 0.01f || o.home[k] < 0) continue;
        const uint32_t who = uint32_t(o.home[k]) * 31u + uint32_t(k);
        f.box(x + 18, cy, w - 36, 48, 8, t.raised);
        f.text(x + 30, cy + 16, 14.5f, t.ink, "\"" + opinions::complaint(Topic(k), who) + "\"");
        f.text(x + 30, cy + 35, 12.5f, t.dim, opinions::personName(who) + ", with " + percent(o.unhappy[k]) + " of the city");
        if (f.button(x + w - 100, cy + 8, 70, 32, "Show", false, true, 13)) {
            const auto& all = f.registry.buildings();
            if (size_t(o.home[k]) < all.size() && all[size_t(o.home[k])].def) {
                f.out.goTo = true; f.out.place = all[size_t(o.home[k])].worldCentre;
                inspect(o.home[k]);
            }
        }
        cy += 54; ++said;
    }
    if (said == 0) { f.text(x + 22, cy + 14, 15, t.good, "Nobody is complaining. Well done, mayor."); cy += 34; }

    // Everything, two columns.
    const float left = y + h - cy - 14, step = std::min(40.0f, left / 6.0f), cw = (w - 56) * 0.5f;
    for (int i = 0; i < kTopics; ++i) {
        const int k = order[i];
        const float ix = x + 22 + float(i / 6) * (cw + 14), iy = cy + 6 + float(i % 6) * step;
        const float v = o.score[k];
        const Color c = v > 0.65f ? t.good : v > opinions::kComplainAt ? palette::hex("C98A12") : t.bad;
        f.text(ix, iy + 8, 13.5f, t.ink, opinions::name(Topic(k)));
        f.text(ix + cw, iy + 8, 13.5f, v > opinions::kComplainAt ? t.ink : t.bad, percent(v), TextAlign::Right);
        f.box(ix, iy + 19, cw, 6, 3, t.track);
        f.box(ix, iy + 19, std::max(6.0f, cw * saturate(v)), 6, 3, c);
    }
}

// Who is playing in the city, who is in each band, and who goes on next.
void Hud::drawBands(Frame& f) {
    const Theme& t = f.t;
    MusicScene& m = f.city.music;
    const float avail = f.barTop - 16, w = std::min(f.W() - 16, 640.0f);
    const int fit = std::max(1, int((avail - 150.0f) / 66.0f)), shown = std::min(int(m.bands.size()), fit);
    const float h = 128.0f + 66.0f * float(std::max(1, shown)), x = (f.W() - w) * 0.5f, y = std::max(8.0f, (avail - h) * 0.5f + 4);
    f.surface(x, y, w, h, 14);
    f.text(x + 22, y + 30, 21, t.ink, "Local bands");
    f.close(x + w - 46, y + 14);
    f.text(x + 22, y + 56, 13.5f, t.dim, m.capacity <= 0 ? "Build a bandstand or a concert arena and they can play."
        : m.lastBand >= 0 ? "Last night " + m.bands[size_t(m.lastBand)].name() + " drew " + number(m.lastAudience) + " people and made the city " + money(m.lastTakings) + "."
                          : "A band plays every evening at 20:00. The city keeps 60% of the tickets.");
    float cy = y + 76;
    if (m.bands.empty()) f.text(x + 22, cy + 22, 15, t.ink, "Nobody has formed a band yet. It takes about 60 people.");
    for (int i = 0; i < shown; ++i, cy += 66) {
        const Band& b = m.bands[size_t(i)];
        f.box(x + 16, cy, w - 32, 60, 8, i == m.tonight ? t.edge : t.raised);
        f.text(x + 28, cy + 17, 15.5f, t.ink, b.name());
        f.text(x + 28, cy + 36, 12.5f, t.dim, std::string(genreName(b.genre)) + ", " + std::to_string(b.gigs) + (b.gigs == 1 ? " show" : " shows") + (i == m.tonight ? (m.playing ? ", on stage now" : ", playing tonight") : ""));
        std::string who;
        for (size_t k = 0; k < b.members.size() && k < 3; ++k) who += (k ? ", " : "") + opinions::personName(b.members[k]);
        if (w > 520.0f) f.text(x + 28, cy + 51, 11.5f, t.dim, who + (b.members.size() > 3 ? " and " + std::to_string(b.members.size() - 3) + " more" : ""));
        f.stars(x + w - 252, cy + 20, 8, 1.0f + 4.0f * b.fame);
        f.text(x + w - 252, cy + 42, 12.5f, t.dim, "Would draw " + number(std::min(std::max(1, m.capacity), m.demandFor(b, f.city.population, f.city.happiness))));
        const bool on = m.booked == i;
        if (f.button(x + w - 118, cy + 13, 90, 34, on ? "Booked" : "Book", on, m.capacity > 0, 13.5f)) m.booked = on ? -1 : i;
    }
    f.text(x + 22, y + h - 22, 12.5f, t.dim, m.booked >= 0 ? "Your choice plays every night from tomorrow. Press Booked to let the venue decide." : "The venue picks who plays, unless you book somebody.");
}

// Where people can go, what a ticket costs, and how many are going.
void Hud::drawTravel(Frame& f) {
    const Theme& t = f.t;
    Travel& v = f.city.travel;
    const float avail = f.barTop - 16, w = std::min(f.W() - 16, 660.0f);
    static int page = 0;
    const float row = 58.0f; const int fit = std::clamp(int((avail - 138.0f) / row), 1, Travel::kPlaces), pages = (Travel::kPlaces + fit - 1) / fit;
    page = std::min(page, pages - 1);
    const float h = 132.0f + row * float(std::min(fit, Travel::kPlaces)), x = (f.W() - w) * 0.5f, y = std::max(8.0f, (avail - h) * 0.5f + 4);
    f.surface(x, y, w, h, 14);
    f.text(x + 22, y + 30, 21, t.ink, "Destinations");
    f.close(x + w - 46, y + 14);
    f.text(x + 22, y + 56, 13.5f, t.dim, "Tickets are making the city " + money(v.perHour) + " an hour. " + number(v.carried) + " trips so far.");
    static const char* need[] = {"Needs a railway station", "Needs a ferry terminal", "Needs an airport"};
    static const char* by[] = {"Train", "Ferry", "Plane"}; static const char* hue[] = {"8E2430", "1F5F8B", "9A5F00"};
    float cy = y + 74;
    for (int i = page * fit; i < std::min(Travel::kPlaces, (page + 1) * fit); ++i, cy += row) {
        const Place& p = Travel::place(i); const int k = int(p.ride); const bool can = v.capacity[k] > 0;
        f.box(x + 16, cy, w - 32, row - 6, 8, t.raised);
        f.box(x + 26, cy + 8, 48, 20, 6, palette::hex(hue[k])); f.text(x + 50, cy + 18, 11.5f, palette::hex("FFFFFF"), by[k], TextAlign::Centre);
        f.text(x + 84, cy + 17, 15, t.ink, p.name);
        if (w > 600.0f) f.text(x + 26, cy + 39, 11.5f, t.dim, p.about);
        if (!can) { f.text(x + w - 28, cy + 26, 13, t.dim, need[k], TextAlign::Right); continue; }
        const int step = p.fair >= 60 ? 10 : p.fair >= 20 ? 2 : 1;
        f.text(x + w - 266, cy + 17, 13, t.dim, v.open[i] ? number(v.going[i]) + " an hour" : "Closed", TextAlign::Right);
        if (f.button(x + w - 256, cy + 10, 34, 32, "-", false, v.open[i] && v.price[i] > Travel::cheapest(i), 16)) v.price[i] = std::max(Travel::cheapest(i), v.price[i] - step);
        f.text(x + w - 192, cy + 26, 15, t.ink, money(v.price[i]), TextAlign::Centre);
        if (f.button(x + w - 162, cy + 10, 34, 32, "+", false, v.open[i] && v.price[i] < Travel::dearest(i), 16)) v.price[i] = std::min(Travel::dearest(i), v.price[i] + step);
        if (f.button(x + w - 118, cy + 10, 92, 32, v.open[i] ? "Selling" : "Closed", v.open[i], true, 13)) v.open[i] = !v.open[i];
    }
    if (pages > 1) { if (f.button(x + 22, y + h - 46, 96, 32, "Previous", false, page > 0, 13)) --page; if (f.button(x + 126, y + h - 46, 96, 32, "More", false, page + 1 < pages, 13)) ++page; }
    else f.text(x + 22, y + h - 28, 12.5f, t.dim, "Dearer tickets put people off. A travel agent in town sends more people away for the day.");
}

void Hud::drawGraves(Frame& f, const BuildingInstance& b, float x, float cy, float w) {
    const Theme& t = f.t; const Families& all = f.city.families; const int room = Families::plots(b), used = all.buried(b.id), waiting = all.waiting();
    f.text(x + 16, cy, 15, t.accent, "Resting here"); f.text(x + w - 16, cy, 13.5f, t.ink, number(used) + " of " + number(room), TextAlign::Right);
    f.box(x + 16, cy + 14, w - 32, 7, 3.5f, t.track); if (used) f.box(x + 16, cy + 14, std::max(7.0f, (w - 32) * std::min(1.0f, float(used) / float(std::max(1, room)))), 7, 3.5f, used >= room ? t.bad : t.good);
    int row = 0; for (size_t i = all.graves.size(); i-- > 0 && row < 4;) { const Families::Grave& g = all.graves[i]; if (g.place != b.id) continue; f.text(x + 16, cy + 42 + float(row) * 20, 13.5f, t.ink, g.name); f.text(x + w - 16, cy + 42 + float(row) * 20, 13, t.dim, "aged " + std::to_string(g.age), TextAlign::Right); ++row; }
    if (!row) f.text(x + 16, cy + 42, 13.5f, t.dim, "Nobody yet");
    f.text(x + 16, cy + 128, 13, waiting ? t.bad : t.dim, waiting ? number(waiting) + " more waiting. The town needs another graveyard." : used >= room ? "Full. The next one will need somewhere else." : "Funerals are held late in the morning.");
}

// A family: who they are, what comes in and goes out, and what has been going on.
void Hud::drawFamily(Frame& f) {
    const auto& all = f.registry.buildings(); const BuildingInstance* b = inspected_ >= 0 && size_t(inspected_) < all.size() ? &all[size_t(inspected_)] : nullptr;
    if (!b || !b->def || b->occupants <= 0) { window_ = Window::None; return; }
    Families& fam = f.city.families; const double day = f.city.elapsedDays + f.city.clockOffset; const int homes = Families::homesIn(*b); flat_ = std::clamp(flat_, 0, homes - 1);
    const Household h = fam.at(f.registry, b->id, flat_, day); if (h.members.empty()) { window_ = Window::None; return; }
    const Theme& t = f.t; const Account& a = h.books; int cost[kBills]; Household on = h; on.books.off = 0; fam.bills(on, *b, cost); const int owe = fam.owed(h, *b);
    int notes = 0; while (notes < 5 && a.diary[notes].what != Moment::None) ++notes;
    const float w = 392, rows = float(std::min<size_t>(7, h.members.size())), H = 398.0f + rows * 21.0f + 19.0f * float(std::max(1, notes)), x = f.W() - w - 14, y = 14;
    f.surface(x, y, w, H, 14);
    f.text(x + 16, y + 28, 18, t.ink, h.members.size() > 1 ? "The " + h.surname + " family" : h.nameOf(0)); f.close(x + w - 44, y + 12);
    f.text(x + 16, y + 50, 13, t.dim, b->def->displayName + (homes > 1 ? ", home " + std::to_string(flat_ + 1) + " of " + std::to_string(homes) : std::string()));
    if (homes > 1) { if (f.button(x + w - 122, y + 12, 34, 30, "<", false, true, 15)) flat_ = (flat_ + homes - 1) % homes; if (f.button(x + w - 84, y + 12, 34, 30, ">", false, true, 15)) flat_ = (flat_ + 1) % homes; }
    float cy = y + 78;
    for (size_t i = 0; i < size_t(rows); ++i, cy += 21) {
        const Member& m = h.members[i]; f.text(x + 16, cy, 13.5f, t.ink, m.first + (m.age ? ", " + std::to_string(m.age) : std::string()));
        f.text(x + 112, cy, 13, t.dim, m.expecting ? "Expecting. " + m.job : m.job); f.text(x + w - 16, cy, 13, t.ink, m.wage ? money(m.wage) + " a week" : m.child && m.age >= 5 && m.work >= 0 ? std::string("Grade ") + Families::grade(m.learned) : "", TextAlign::Right);
    }
    cy += 8; const float mood = float(a.mood) * 0.01f; f.text(x + 16, cy, 13, t.dim, mood > 0.75f ? "Very happy" : mood > 0.55f ? "Getting on fine" : mood > 0.35f ? "Finding it hard" : "Struggling"); f.box(x + 142, cy - 4, w - 158, 8, 4, t.track); f.box(x + 142, cy - 4, std::max(8.0f, (w - 158) * mood), 8, 4, mood > 0.55f ? t.good : mood > 0.35f ? palette::hex("C98A12") : t.bad);
    cy += 30; const int in = Families::incoming(h, f.city.ages.age); f.text(x + 16, cy, 15, t.accent, "Each month"); f.text(x + w - 16, cy, 13.5f, t.ink, money(in) + " coming in", TextAlign::Right); cy += 23;
    int out = 0;
    for (int i = 0; i < kBills; ++i) {
        const float bx = x + 16 + float(i % 2) * (w * 0.5f - 6), by = cy + float(i / 2) * 20, right = bx + w * 0.5f - 32; const bool off = a.off & (1 << i); if (!off) out += cost[i];
        f.text(bx, by, 12.5f, t.dim, fam.billName(i)); f.text(right, by, 12.5f, off || a.late[i] ? t.bad : t.ink, off ? "Cut off" : a.late[i] ? std::to_string(int(a.late[i])) + " late" : cost[i] ? money(cost[i]) : "None", TextAlign::Right);
    }
    cy += 84; f.text(x + 16, cy, 13.5f, t.ink, "Bills come to " + money(out)); f.text(x + w - 16, cy, 13.5f, owe ? t.bad : t.good, owe ? "They owe " + money(owe) : money(int(a.savings)) + " in the bank", TextAlign::Right);
    cy += 30; f.text(x + 16, cy, 15, t.accent, "Lately"); cy += 22;
    if (!notes) { f.text(x + 16, cy, 13, t.dim, "Nothing out of the ordinary."); cy += 19; }
    for (int i = 0; i < notes; ++i, cy += 19) { const int ago = std::max(0, int((day - double(a.diary[i].day)) / 24.0)); f.text(x + 16, cy, 12.5f, t.ink, fam.say(a.diary[i], h)); f.text(x + w - 16, cy, 12, t.dim, ago == 0 ? "now" : ago < 12 ? std::to_string(ago) + "m" : std::to_string(ago / 12) + "y", TextAlign::Right); }
    cy = y + H - 88; const float bw = (w - 40) * 0.5f; bool pupils = false; for (const Member& m : h.members) pupils |= m.child && m.age >= 5;
    if (f.button(x + 16, cy, bw, 34, a.starred ? "Following them" : "Follow their news", a.starred, h.known, 13.5f)) fam.star(b->id, flat_);
    if (f.button(x + 24 + bw, cy, bw, 34, owe ? "Pay the " + money(owe) + " they owe" : "Nothing owed", false, h.known && owe > 0 && f.city.funds >= owe, 13.5f)) { f.city.funds -= owe; fam.settle(b->id, flat_, day); }
    if (f.button(x + 16, cy + 40, bw, 34, a.due >= 0.0f ? "Baby on the way" : "Suggest a baby", false, h.known && fam.canTry(h), 13.5f)) fam.tryForBaby(b->id, flat_, day);
    if (f.button(x + 24 + bw, cy + 40, bw, 34, "Change school", false, h.known && pupils, 13.5f)) { fam.nextSchool(f.registry, b->id, flat_, day); const Household now = fam.at(f.registry, b->id, flat_, day); for (const Member& m : now.members) if (m.child && m.age >= 5 && m.work >= 0) { const BuildingInstance& s = all[size_t(m.work)]; note_ = m.first + " goes to the " + s.def->displayName + " at " + std::to_string(s.origin.x) + ", " + std::to_string(s.origin.z); noteUntil_ = now_ + 4; f.out.goTo = true; f.out.place = s.worldCentre; break; } }
}

void Hud::drawPerson(Frame& f) {
    const Theme& t = f.t;
    const float w = 340, mind = citizen_.doing.empty() ? 0.0f : 214.0f, h = (citizen_.gift.empty() ? 206.0f : 250.0f) + mind, x = f.W() - w - 14, y = 14;
    f.surface(x, y, w, h, 14);
    f.text(x + 16, y + 28, 18, t.ink, citizen_.name);
    f.close(x + w - 44, y + 12);
    f.text(x + 16, y + 52, 13.5f, t.dim, (citizen_.age > 0 ? "Aged " + std::to_string(citizen_.age) + ". " : std::string()) + citizen_.job);
    f.stars(x + 16, y + 80, 9, citizen_.stars);
    char s[32]; std::snprintf(s, sizeof s, "%.1f of 5", double(citizen_.stars));
    f.text(x + 128, y + 80, 14, t.ink, s);
    f.box(x + 14, y + 100, w - 28, 44, 8, t.raised);
    f.text(x + 26, y + 122, 14, t.ink, "\"" + citizen_.says + "\"");
    if (mind > 0.0f) {
        // What they are up to, what is on their mind, and how they are.
        const float my = y + h - mind - 54;
        f.text(x + 16, my + 14, 14.5f, t.ink, citizen_.doing);
        f.text(x + 16, my + 34, 13, t.dim, citizen_.thought);
        static const char* what[] = {"Food", "Rest", "Fun", "Company"};
        for (int i = 0; i < 4; ++i) {
            const float bx = x + 16 + float(i % 2) * 158, by = my + 56 + float(i / 2) * 26, k = saturate(1.0f - citizen_.need[i]);
            f.text(bx, by, 12.5f, t.dim, what[i]); f.box(bx + 62, by - 4, 78, 8, 4, t.track); f.box(bx + 62, by - 4, std::max(8.0f, 78 * k), 8, 4, k > 0.55f ? t.good : k > 0.28f ? palette::hex("C98A12") : t.bad);
        }
        f.text(x + 16, my + 112, 12.5f, t.dim, citizen_.likes); f.text(x + 16, my + 130, 12.5f, t.dim, citizen_.looks);
        const auto kin = f.ui.wrap(citizen_.family, 13 * f.S, (w - 32) * f.S);
        for (size_t i = 0; i < std::min<size_t>(2, kin.size()); ++i) f.text(x + 16, my + 152 + float(i) * 18, 13, t.ink, kin[i]);
    }
    if (!citizen_.gift.empty()) {
        f.text(x + 16, y + 160, 14, t.accent, citizen_.gift);
        if (!citizen_.band.empty()) f.text(x + 16, y + 180, 13, t.dim, "Plays in " + citizen_.band);
    }
    if (f.button(x + 14, y + h - 50, 84, 36, "Follow", true)) { f.out.followPerson = true; window_ = Window::None; }
    if (f.button(x + 104, y + h - 50, 112, 36, "Be them")) { f.out.walk = true; f.out.walkAs = citizen_.seed; window_ = Window::None; }
    if (f.button(x + 222, y + h - 50, w - 236, 36, "Their family", false, citizen_.home >= 0)) {
        const auto& all = f.registry.buildings();
        if (size_t(citizen_.home) < all.size() && all[size_t(citizen_.home)].def) {
            f.out.goTo = true; f.out.place = all[size_t(citizen_.home)].worldCentre;
            visit(citizen_.home, citizen_.flat);
        }
    }
}

Hud::Theme Hud::theme() const {
    Theme t{palette::hex("F7F9FB"), palette::hex("E8EDF2"), palette::hex("C6D0DA"), palette::hex("17222E"),
            palette::hex("4A5866"), palette::hex("0F6FAE"), palette::hex("FFFFFF"), palette::hex("1E7A3E"),
            palette::hex("B3261E"), palette::hex("CDD6DF"), palette::hex("E07A00")};
    t.panel.a = 0.97f;
    if (settings_.highContrast)
        t = {palette::hex("000000"), palette::hex("1A1A1A"), palette::hex("FFFFFF").shaded(0.55f), palette::hex("FFFFFF"),
             palette::hex("DADADA"), palette::hex("FFD400"), palette::hex("000000"), palette::hex("6CFF8E"),
             palette::hex("FF8A80"), palette::hex("4A4A4A"), palette::hex("00E5FF")};
    if (settings_.colourSafe) {
        t.good = palette::hex(settings_.highContrast ? "7CC4FF" : "0B5FA5");
        t.bad  = palette::hex(settings_.highContrast ? "FFB066" : "A84300");
    }
    return t;
}

float Hud::scale(const UiRenderer& ui, float pixelScale) const {
    // One unit is a pixel at 900 lines; taller screens get larger everything.
    const float base = clampf(float(ui.screenHeight()) / pixelScale / 900.0f, 0.8f, 3.0f);
    return base * pixelScale * float(settings_.textPercent) / 100.0f;
}

void Hud::drawDistricts(Frame& f) {
    const Theme& t = f.t;
    Districts& d = f.city.districts;
    const float avail = f.barTop - 16, w = std::min(f.W() - 16, 720.0f), h = std::min(avail, 470.0f), x = (f.W() - w) * 0.5f, y = std::max(8.0f, (avail - h) * 0.5f + 4);
    f.surface(x, y, w, h, 14);
    f.text(x + 22, y + 30, 21, t.ink, "Districts");
    f.close(x + w - 46, y + 14);
    f.text(x + 136, y + 32, 13.5f, t.dim, "Policies cost " + money(int(d.cost() + 0.5f)) + " an hour in all");
    const float lw = 196, top = y + 58, row = std::min(44.0f, (h - 118) / float(Districts::kMost));
    int firstFree = -1;
    for (int i = 0; i < Districts::kMost; ++i) {
        const float ry = top + float(i) * row;
        const bool made = !d.list[i].name.empty();
        if (!made) { if (firstFree < 0) firstFree = i; else { f.box(x + 16, ry, lw, row - 5, 7, t.raised.withAlpha(0.4f)); continue; } }
        bool hot = false;
        if (f.control(x + 16, ry, lw, row - 5, 7, true, hot)) { d.active = i; if (!made) { f.out.tool = buildingdb::get("district_paint"); category_ = BuildCategory::Count; window_ = Window::None; return; } }
        const bool on = d.active == i && made;
        f.box(x + 16, ry, lw, row - 5, 7, on ? t.accent : hot ? t.edge : t.raised);
        f.box(x + 25, ry + row * 0.5f - 10, 14, 14, 4, palette::hex(Districts::colour(i)));
        f.text(x + 48, ry + (row - 5) * 0.5f, 14, on ? t.onAccent : made ? t.ink : t.dim, made ? d.list[i].name : "New district");
    }
    const float px = x + lw + 34, pw = w - lw - 52;
    District& v = d.list[d.active];
    if (v.name.empty()) {
        f.text(px, top + 20, 15, t.ink, "Paint part of the city to make a district.");
        f.text(px, top + 44, 13.5f, t.dim, "Then give it its own rules and its own tax.");
        if (f.button(px, top + 66, 190, 36, "Paint a district")) { if (firstFree >= 0) d.active = firstFree; f.out.tool = buildingdb::get("district_paint"); window_ = Window::None; }
        return;
    }
    f.text(px, top + 14, 18, t.ink, v.name);
    f.text(px, top + 36, 13, t.dim, number(v.people) + " people, " + number(v.jobs) + " at work, " + number(v.roads) + " street tiles");
    if (f.button(px + pw - 202, top, 92, 30, "Rename", false, true, 13)) d.rename(d.active);
    if (f.button(px + pw - 102, top, 100, 30, "Paint more", false, true, 13)) { f.out.tool = buildingdb::get("district_paint"); window_ = Window::None; }
    float cy = top + 52;
    const float pr = std::min(39.0f, (h - 205) / float(kPolicies));
    for (int i = 0; i < kPolicies; ++i, cy += pr) {
        const Policy p = Policy(i); const bool on = v.has(p); bool hot = false;
        if (f.control(px, cy, pw, pr - 4, 7, true, hot)) v.toggle(p);
        f.box(px, cy, pw, pr - 4, 7, hot ? t.edge : t.raised);
        // A switch: the side the knob is on says it as well as the colour.
        const float sy = cy + (pr - 4) * 0.5f;
        f.box(px + 9, sy - 9, 34, 18, 9, on ? t.good : t.track); f.box(px + (on ? 27.0f : 11.0f), sy - 7, 14, 14, 7, t.panel);
        f.text(px + 52, sy - 7.5f, 13.5f, t.ink, Districts::name(p)); f.text(px + 52, sy + 8, 11, t.dim, Districts::about(p));
        const float r = Districts::rate(v, p);
        f.text(px + pw - 10, sy - 7.5f, 12, t.dim, r > 0.0f ? money(std::max(1, int(r + 0.5f))) + " an hour" : "Free", TextAlign::Right);
    }
    cy += 6;
    f.text(px, cy + 16, 14, t.ink, "Local tax");
    const int s = v.taxShift;
    v.taxShift = f.slider(px + 82, cy, pw - 82, s, -Districts::kMostShift, Districts::kMostShift, 1, 0, (s > 0 ? "+" : "") + std::to_string(s) + "%", t.accent);
    if (f.button(x + 16, y + h - 48, lw, 34, "Remove this district", false, true, 13)) d.remove(d.active);
    f.text(px, y + h - 22, 12, t.dim, "Added to the city's taxes, for homes and businesses here.");
}

void Hud::drawLines(Frame& f) {
    const Theme& t = f.t;
    BusLines& b = f.city.lines;
    const float avail = f.barTop - 16, w = std::min(f.W() - 16, 600.0f), row = 58, h = 124 + row * float(BusLines::kMost), x = (f.W() - w) * 0.5f, y = std::max(8.0f, (avail - h) * 0.5f + 4);
    f.surface(x, y, w, h, 14);
    f.text(x + 22, y + 30, 21, t.ink, "Bus lines");
    f.close(x + w - 46, y + 14);
    f.text(x + 22, y + 55, 13.5f, t.dim, "Fares bring in " + money(b.fares()) + " an hour. Buses cost " + money(b.buses() * Budget::kBusCost) + ".");
    float cy = y + 72; bool room = false;
    for (int i = 0; i < BusLines::kMost; ++i, cy += row) {
        BusLine& l = b.line[i];
        f.box(x + 16, cy, w - 32, row - 6, 8, l.stops.empty() ? t.raised.withAlpha(0.45f) : t.raised);
        f.box(x + 26, cy + 11, 30, 30, 8, palette::hex(BusLines::colour(i)).withAlpha(l.stops.empty() ? 0.35f : 1.0f)); f.text(x + 41, cy + 26, 15, palette::hex("FFFFFF"), std::to_string(i + 1), TextAlign::Centre);
        if (l.stops.empty()) { room = true; f.text(x + 70, cy + 26, 14, t.dim, "Not drawn yet"); continue; }
        f.text(x + 70, cy + 17, 14.5f, t.ink, std::to_string(l.stops.size()) + (l.stops.size() == 1 ? " stop" : " stops"));
        f.text(x + 70, cy + 37, 12.5f, t.dim, number(l.riders) + " riders an hour, " + money(l.fares) + " in fares");
        f.text(x + w - 268, cy + 26, 13, t.dim, "Buses", TextAlign::Right);
        if (f.button(x + w - 258, cy + 10, 32, 32, "-", false, l.buses > 0, 16)) { --l.buses; ++b.version; }
        f.text(x + w - 208, cy + 26, 16, t.ink, std::to_string(l.buses), TextAlign::Centre);
        if (f.button(x + w - 190, cy + 10, 32, 32, "+", false, l.buses < BusLines::kMostBuses, 16)) { ++l.buses; ++b.version; }
        if (f.button(x + w - 118, cy + 10, 92, 32, "Remove", false, true, 13)) b.remove(i);
    }
    if (f.button(x + 16, y + h - 46, 180, 34, "Draw a new line", false, room)) { b.startNew(); f.out.tool = buildingdb::get("bus_line"); window_ = Window::None; }
    f.text(x + 208, y + h - 29, 12.5f, t.dim, "People use buses that stop near their home and work.");
}

void Hud::drawAges(Frame& f) {
    const Theme& t = f.t; Ages& a = f.city.ages; const Ages::Info& now = Ages::info(a.age); const int people = f.city.population;
    const float w = std::min(f.W() - 16, 640.0f), h = 470, x = (f.W() - w) * 0.5f, y = std::max(8.0f, (f.barTop - h) * 0.5f);
    f.surface(x, y, w, h, 14); f.text(x + 22, y + 30, 21, t.ink, now.name); f.close(x + w - 46, y + 14); f.text(x + 22, y + 56, 14, t.dim, now.about);
    // The road so far.
    const float cw = (w - 44) / float(kAges);
    for (int i = 0; i < kAges; ++i) {
        const float cx = x + 22 + cw * (float(i) + 0.5f), cy = y + 98; const Color c = palette::hex(Ages::info(i).colour);
        if (i) f.box(cx - cw + 18, cy - 2, cw - 36, 4, 2, i <= a.age ? t.accent : t.track);
        f.box(cx - 15, cy - 15, 30, 30, 15, i <= a.age ? c : t.track); if (i == a.age) f.outline(cx - 19, cy - 19, 38, 38, 19, 2.5f, t.ink); f.text(cx, cy, 14, i <= a.age ? Color{1, 1, 1, 1} : t.dim, std::to_string(i + 1), TextAlign::Centre); f.text(cx, cy + 32, 12.5f, i == a.age ? t.ink : t.dim, Ages::name(i), TextAlign::Centre);
    }
    float cy = y + 158; f.line(x + 22, cy, x + w - 22, cy, 1, t.edge);
    if (!a.last()) {
        const Ages::Info& next = Ages::info(a.age + 1); f.text(x + 22, cy + 24, 16, t.ink, std::string("To reach the ") + next.name);
        const struct { std::string what, have; float share; bool met; } needs[] = {
            {"People", number(people) + " of " + number(now.people), float(people) / float(now.people), a.peopleMet(people)},
            {"Knowledge", number(int(a.knowledge)) + " of " + number(int(now.knowledge)), a.knowledge / now.knowledge, a.knowledgeMet()},
            {now.landmarkName, a.hasLandmark ? "Built" : "Not built yet", a.hasLandmark ? 1.0f : 0.0f, a.hasLandmark}};
        for (int i = 0; i < 3; ++i) { const float ny = cy + 46 + float(i) * 40; f.text(x + 22, ny + 14, 15, t.ink, needs[i].what); f.box(x + 180, ny + 8, w - 370, 12, 6, t.track); f.box(x + 180, ny + 8, std::max(12.0f, (w - 370) * saturate(needs[i].share)), 12, 6, needs[i].met ? t.good : t.accent); f.text(x + w - 22, ny + 14, 14, needs[i].met ? t.good : t.dim, needs[i].have, TextAlign::Right); }
        char rate[96]; std::snprintf(rate, sizeof rate, "Your people learn %.1f an hour. More people and more places to learn speed it up.", double(a.perHour)); f.text(x + 22, cy + 182, 13, t.dim, rate);
        f.text(x + 22, cy + 206, 13.5f, t.ink, std::string("It brings: ") + next.opens + ".");
        const bool ready = a.ready(people); if (f.button(x + 22, y + h - 66, w - 44, 46, ready ? std::string("Enter the ") + next.name : "Not ready yet", ready, ready, 17)) { f.out.advance = true; window_ = Window::None; }
    } else {
        const bool centre = f.city.space.centre >= 0; f.text(x + 22, cy + 24, 16, t.ink, "Other worlds"); f.text(x + 22, cy + 48, 13.5f, t.dim, centre ? "Fly the lander down yourself, walk about, and build a base." : "Build a space centre to fly to them.");
        const struct { const char* name; const char* note; int cost; int flags; const char* c; bool open; } worlds[] = {{"The Moon", "One sixth of the weight you have at home", 8000, a.flags, "B9BDC2", centre}, {"Mars", a.flags ? "Red dust, thin air and a pink sky" : "Land on the Moon first", 20000, a.marsFlags, "C2603A", centre && a.flags > 0}};
        for (int i = 0; i < 2; ++i) { const float by = cy + 70 + float(i) * 84; const auto& q = worlds[i]; f.box(x + 22, by, w - 44, 74, 10, t.raised); f.box(x + 36, by + 14, 46, 46, 23, palette::hex(q.c)); f.text(x + 98, by + 24, 17, t.ink, q.name); f.text(x + 98, by + 48, 13, t.dim, q.flags ? std::string(q.note) + ". Landed " + std::to_string(q.flags) + (q.flags == 1 ? " time" : " times") : q.note); const bool can = q.open && f.city.funds >= q.cost; if (f.button(x + w - 176, by + 16, 140, 42, "Fly  " + money(q.cost), can, can, 15)) { f.out.voyage = i + 1; window_ = Window::None; } }
        if (a.bases) f.text(x + 22, y + h - 24, 13.5f, t.ink, number(a.bases) + " base modules built on other worlds");
    }
}

// The hour, what is coming down now, and what may.
void Hud::drawWeather(Frame& f) {
    const Theme& t = f.t; Skies& s = f.city.skies;
    const float w = std::min(f.W() - 16, 600.0f), h = 484, x = (f.W() - w) * 0.5f, y = std::max(8.0f, (f.barTop - h) * 0.5f);
    f.surface(x, y, w, h, 14); f.text(x + 22, y + 30, 21, t.ink, "Weather and time of day"); f.close(x + w - 46, y + 14);
    char clock[16]; std::snprintf(clock, sizeof clock, "%02d:%02d", int(f.city.hour), int(std::fmod(f.city.hour, 1.0f) * 60.0f));
    f.text(x + 22, y + 66, 15, t.accent, "Time of day"); f.text(x + 130, y + 66, 17, t.ink, clock);
    if (f.button(x + w - 202, y + 50, 180, 32, s.stopped ? "Clock stopped" : "Stop the clock", s.stopped, true, 13)) s.stopped = !s.stopped;
    static const struct { const char* name; float hour; } hours[] = {{"Dawn", 6.2f}, {"Morning", 9}, {"Midday", 12.5f}, {"Afternoon", 16}, {"Dusk", 19.6f}, {"Night", 23}};
    const float cell = (w - 44 - 5 * 6) / 6;
    for (int i = 0; i < 6; ++i) if (f.button(x + 22 + float(i) * (cell + 6), y + 92, cell, 34, hours[i].name, std::fabs(f.city.hour - hours[i].hour) < 0.75f, true, 13)) f.city.clockOffset += std::fmod(double(hours[i].hour) - std::fmod(f.city.elapsedDays + f.city.clockOffset, 24.0) + 24.0, 24.0);
    if (f.button(x + 22, y + 132, 120, 30, "An hour back", false, true, 12)) f.city.clockOffset -= f.city.elapsedDays + f.city.clockOffset > 1.0 ? 1.0 : 0.0;
    if (f.button(x + 148, y + 132, 120, 30, "An hour on", false, true, 12)) f.city.clockOffset += 1.0;
    { Disasters& d = f.city.disasters; const bool may = d.allows(Calamity::Tornado) && d.often > 0; if (f.button(x + w - 202, y + 132, 180, 30, may ? "Tornadoes: rare" : "Tornadoes: off", may, true, 13)) { d.allow(Calamity::Tornado, !may); if (!may && d.often == 0) d.often = 1; d.next = -1.0; } }
    f.line(x + 22, y + 176, x + w - 22, y + 176, 1, t.edge);
    static const char* names[] = {"Clear", "Cloud", "Rain", "Storm", "Snow", "Fog", "Ice", "Strong wind"}; static const char* about[] = {"", "", "Wet roads and puddles", "Heavy rain and gusts", "Settles on roofs and roads", "Hard to see far", "Frost, icy roads, frozen lakes", "Trees and waves sway"};
    char now[96]; std::snprintf(now, sizeof now, "%s, %d C, wind %d mph", names[std::clamp(s.now, 0, 7)], int(std::lround(s.temperature)), int(std::lround(s.wind * 13.0f)));
    f.text(x + 22, y + 196, 15, t.accent, "Weather now"); f.text(x + 130, y + 196, 14, t.ink, now);
    if (f.button(x + w - 202, y + 182, 180, 30, "Let it change", s.hold < 0, true, 13)) { s.hold = -1; s.changed = true; }
    f.text(x + 22, y + 230, 13, t.dim, "Pick one to have it now and keep it. The switches say what may come on its own.");
    const float bw = (w - 52) * 0.5f; static const char* hue[] = {"F2B53A", "9AA6B2", "3C82C4", "56509A", "A9C4DC", "8F9A9E", "6FB7D6", "5E9C86"};
    for (int i = 0; i < 8; ++i) {
        const float bx = x + 22 + float(i % 2) * (bw + 8), by = y + 246 + float(i / 2) * 56; bool hot = false; const bool on = s.hold == i, may = s.allows(i), fixed = i < 2;
        if (f.control(bx, by, bw - (fixed ? 0 : 74), 50, 8, true, hot)) { s.hold = int8_t(i); s.changed = true; }
        f.box(bx, by, bw, 50, 8, on ? t.accent : hot ? t.edge : t.raised); f.box(bx + 10, by + 12, 26, 26, 13, palette::hex(hue[i]));
        f.text(bx + 46, by + (fixed ? 25 : 16), 14.5f, on ? t.onAccent : t.ink, names[i]); if (!fixed) f.text(bx + 46, by + 34, 11, on ? t.onAccent : t.dim, may ? about[i] : "Switched off");
        if (!fixed && f.button(bx + bw - 66, by + 9, 58, 32, may ? "On" : "Off", may, true, 13)) { s.allowed = uint8_t(may ? s.allowed & ~(1u << i) : s.allowed | (1u << i)); }
    }
    f.text(x + 22, y + h - 6 - 4, 12, t.dim, "");
}

void Hud::drawDisasters(Frame& f) {
    const Theme& t = f.t;
    Disasters& d = f.city.disasters;
    const float w = std::min(f.W() - 16, 600.0f), h = 474, x = (f.W() - w) * 0.5f, y = std::max(8.0f, (f.barTop - h) * 0.5f);
    f.surface(x, y, w, h, 14);
    f.text(x + 22, y + 30, 21, t.ink, "Natural disasters");
    f.close(x + w - 46, y + 14);
    f.text(x + 22, y + 66, 14, t.ink, "On their own");
    static const char* how[] = {"Never", "Now and then", "Often"};
    for (int i = 0; i < 3; ++i) if (f.button(x + 126 + float(i) * 126, y + 50, 120, 32, how[i], d.often == i, true, 13)) { d.often = i; d.next = -1.0; }
    static const char* hue[] = {"6B7785", "8A6A4A", "2F7FC0", "C8502D", "6C63C7", "D9793B"};
    const float bw = (w - 52) * 0.5f;
    for (int i = 0; i < kCalamities; ++i) {
        const float bx = x + 22 + float(i % 2) * (bw + 8), by = y + 100 + float(i / 2) * 62; bool hot = false; const Calamity k = Calamity(i);
        const bool may = d.allows(k), on = d.active() && d.kind == k;
        if (f.control(bx, by, bw - 74, 54, 8, may && !d.active(), hot)) { f.out.disaster = i; }
        f.box(bx, by, bw, 54, 8, on ? t.accent : hot ? t.edge : t.raised); f.box(bx + 10, by + 13, 28, 28, 14, may ? palette::hex(hue[i]) : t.edge);
        f.text(bx + 48, by + 18, 14.5f, on ? t.onAccent : may ? t.ink : t.dim, Disasters::name(k)); f.text(bx + 48, by + 37, 11.5f, on ? t.onAccent : t.dim, may ? Disasters::about(k) : "Switched off");
        if (f.button(bx + bw - 66, by + 11, 58, 32, may ? "On" : "Off", may, true, 13)) { d.allow(k, !may); d.next = -1.0; }
    }
    float cy = y + 306;
    f.line(x + 22, cy - 8, x + w - 22, cy - 8, 1, t.edge);
    if (d.warned()) f.text(x + 22, cy + 12, 15, t.bad, std::string(Disasters::name(d.kind)) + " in " + std::to_string(int(-d.t) + 1) + " seconds");
    else if (d.active()) f.text(x + 22, cy + 12, 15, t.bad, std::string(Disasters::name(d.kind)) + " happening now");
    else f.text(x + 22, cy + 12, 15, t.ink, d.total ? "Last one: " + std::string(Disasters::name(d.kind)) : "Pick one to start it now, or switch off any you don't want.");
    if (d.total) f.text(x + 22, cy + 36, 13.5f, t.dim, number(d.destroyed) + " buildings lost, " + number(d.damaged) + " damaged, " + number(d.hurt) + " people hurt");
    f.text(x + 22, cy + 60, 13, t.dim, d.shelters ? "You have a storm shelter, so people get more warning." : "Build a storm shelter (Services) for more warning and fewer people hurt.");
    const int cost = d.rebuildCost(); const bool any = !d.lost.empty() || !d.torn.empty();
    if (f.button(x + 22, y + h - 78, w - 44, 40, any ? "Rebuild everything that was lost: " + money(cost) : "Nothing needs rebuilding", any && !d.active(), any && !d.active(), 14)) f.out.rebuild = true;
    f.text(x + 22, y + h - 20, 12.5f, t.dim, any ? "Half price, with help from the government." : "Damaged buildings mend themselves in time.");
}

void Hud::drawJunction(Frame& f) {
    const Theme& t = f.t;
    using J = RoadNetwork::Junction;
    const float w = 330, x = f.W() - w - 14, y = 14; const bool lights = junction_.lights; const float h = lights ? 352.0f : 232.0f;
    f.surface(x, y, w, h, 14);
    f.text(x + 16, y + 28, 18, t.ink, "Junction");
    f.close(x + w - 44, y + 12);
    f.text(x + 16, y + 54, 13, junction_.jam > 0.6f ? t.bad : t.dim, junction_.jam > 0.6f ? "Badly jammed" : junction_.jam > 0.3f ? "Busy, but moving" : "Flowing well");
    RoadNetwork::Control c = junction_.control; const RoadNetwork::Control was = c;
    const struct { J k; const char* n; } kinds[] = {{J::Automatic, "Automatic"}, {J::Lights, "Traffic lights"}, {J::Roundabout, "Roundabout"}, {J::GiveWay, region::uk() ? "Give way" : "Stop signs"}};
    for (int i = 0; i < 4; ++i) { const bool can = kinds[i].k != J::Roundabout || junction_.ways == 4; if (f.button(x + 14 + float(i % 2) * 152, y + 74 + float(i / 2) * 42, 148, 36, kinds[i].n, c.kind == kinds[i].k, can, 13)) c.kind = kinds[i].k; }
    static const char* say[] = {"The city decides what suits it.", "Best where two busy roads cross.", "Keeps moving. Good for steady traffic.", "Fine for quiet streets."};
    f.text(x + 16, y + 176, 13, t.dim, junction_.ways < 4 && c.kind == J::Automatic ? "Three ways in, so no roundabout here." : say[int(c.kind)]);
    f.text(x + 16, y + 206, 12.5f, t.dim, "Press V and pick Traffic to see the jams.");
    if (lights) {
        f.text(x + 16, y + 238, 14, t.ink, "Longer green for");
        static const char* who[] = {"Both", "East-west", "North-south"};
        for (int i = 0; i < 3; ++i) if (f.button(x + 14 + float(i) * 101, y + 252, 97, 32, who[i], c.favour == i, true, 12)) c.favour = i;
        static const char* pace[] = {"Normal", "Quick", "Long"};
        for (int i = 0; i < 3; ++i) if (f.button(x + 14 + float(i) * 101, y + 302, 97, 32, pace[i], c.length == i, true, 12)) c.length = i;
    }
    if (c.kind != was.kind || c.favour != was.favour || c.length != was.length) { junction_.control = c; f.out.junction = true; }
}

HudActions Hud::drawPhoto(UiRenderer& ui, CityState& city, const CitySimulation& sim, const BuildingRegistry& registry, const Thumbnails& thumbs, Photo& p, const HudInput& input, float pixelScale) {
    pointerOverUi_ = false; if (!input.held) dragging_ = -1; if (input.clicked) focus_ = -1; widgets_ = 0;
    const Theme t = theme();
    Frame f{*this, ui, city, sim, registry, thumbs, nullptr, 0.0f, input, scale(ui, pixelScale), t, {}};
    const float w = std::min(f.W() - 16, 860.0f), h = 104, x = (f.W() - w) * 0.5f, y = f.H() - h - 12;
    f.surface(x, y, w, h, 14);
    f.text(x + 16, y + 26, 14, t.ink, "Time of day");
    const int at = int(p.hour * 4.0f + 0.5f); char clock[8]; std::snprintf(clock, sizeof clock, "%02d:%02d", at / 4 % 24, at % 4 * 15);
    p.hour = float(f.slider(x + 104, y + 10, w * 0.5f - 112, at, 0, 95, 1, 48, clock, t.accent)) / 4.0f;
    f.text(x + w * 0.5f + 8, y + 26, 14, t.ink, "Lens");
    static const char* lens[] = {"Wide", "", "Normal", "", "Close"}; const int zoom = std::clamp(int((58.0f - p.lens) / 10.0f + 0.5f), 0, 4);
    p.lens = 58.0f - 10.0f * float(f.slider(x + w * 0.5f + 52, y + 10, w * 0.5f - 66, zoom, 0, 4, 1, 2, lens[zoom], t.accent));
    static const char* skies[] = {"As it is", "Clear", "Cloud", "Rain", "Snow", "Fog"};
    if (f.button(x + 14, y + 54, 150, 38, std::string("Sky: ") + skies[p.sky])) p.sky = (p.sky + 1) % 6;
    if (f.button(x + 172, y + 54, 150, 38, p.blur ? "Soft focus: on" : "Soft focus: off", p.blur)) p.blur = !p.blur;
    if (f.button(x + w - 270, y + 54, 150, 38, "Take the picture", true)) p.take = true;
    if (f.button(x + w - 112, y + 54, 98, 38, "Done  (P)")) p.on = false;
    if (!note_.empty() && now_ < noteUntil_) { const float nw = f.width(note_, 15) + 32; f.surface((f.W() - nw) * 0.5f, y - 46, nw, 36, 9); f.text(f.W() * 0.5f, y - 28, 15, t.ink, note_, TextAlign::Centre); }
    return f.out;
}

HudActions Hud::drawPlayer(UiRenderer& ui, CityState& city, const CitySimulation& sim, const BuildingRegistry& registry, const Thumbnails& thumbs, const Player::View& v, bool walking, bool throttle, const HudInput& input, float pixelScale) {
    pointerOverUi_ = false; if (!input.held) dragging_ = -1; if (input.clicked) focus_ = -1;
    if (widgets_ > 0 && (input.next || input.previous)) focus_ = focus_ < 0 ? (input.next ? 0 : widgets_ - 1) : (focus_ + (input.next ? 1 : widgets_ - 1)) % widgets_;
    widgets_ = 0;
    const Theme t = theme();
    Frame f{*this, ui, city, sim, registry, thumbs, nullptr, 0.0f, input, scale(ui, pixelScale), t, {}};
    const Life& life = city.life; const float W = f.W(), H = f.H();
    if (v.fade > 0) f.box(0, 0, W, H, 0, Color{0, 0, 0, std::min(1.0f, v.fade)});
    // How you are.
    f.surface(14, H - 92, 236, 78, 12);
    const std::string what[] = {v.bars ? v.barName[0] : "Health", v.bars ? v.barName[1] : "Energy"}; const float full[] = {v.bars ? v.bar[0] : life.health / 100, v.bars ? v.bar[1] : life.energy / 100};
    for (int i = 0; i < 2; ++i) { const float y = H - 72 + float(i) * 22; f.text(28, y, 13, t.ink, what[i]); f.box(88, y - 4, 148, 8, 4, t.track); f.box(88, y - 4, std::max(8.0f, 148 * saturate(full[i])), 8, 4, full[i] > 0.5f ? t.good : full[i] > 0.25f ? palette::hex("C98A12") : t.bad); }
    f.text(28, H - 28, 14.5f, t.ink, money(v.bars ? city.funds : int64_t(life.cash))); f.text(236, H - 28, 13, t.dim, city.clockText(), TextAlign::Right);
    // Speed, height and throttle.
    if (v.vehicle) {
        const float w = v.flying ? 250.0f : 130.0f, x = W - w - 14; f.surface(x, H - 92, w, 78, 12); char s[32];
        std::snprintf(s, sizeof s, "%d", int(v.speed + 0.5f)); f.text(x + 18, H - 60, 28, t.ink, s); f.text(x + 18, H - 32, 13, t.dim, v.unit);
        if (v.flying) { std::snprintf(s, sizeof s, "%d", int(v.height + 0.5f)); f.text(x + 112, H - 60, 28, t.ink, s); f.text(x + 112, H - 32, 13, t.dim, "metres up"); if (throttle) { f.box(x + w - 30, H - 82, 12, 58, 5, t.track); f.box(x + w - 30, H - 24 - 58 * v.throttle, 12, 58 * v.throttle, 5, t.accent); } }
    }
    const auto banner = [&](const std::string& s, float y, float size, const Color& ink) { const float w = f.width(s, size) + 34; f.surface((W - w) * 0.5f, y, w, size + 21, 10); f.text(W * 0.5f, y + (size + 21) * 0.5f, size, ink, s, TextAlign::Centre); };
    float top = 14;
    if (!v.title.empty() && v.choices.empty()) {
        const float w = std::max({260.0f, f.width(v.title, 18) + 44, f.width(v.detail, 13.5f) + 110}); const float x = (W - w) * 0.5f; f.surface(x, top, w, 62, 12); f.text(x + 18, top + 22, 18, t.ink, v.title); f.text(x + 18, top + 44, 13.5f, t.dim, v.detail);
        if (v.score >= 0) f.text(x + w - 18, top + 31, 26, t.ink, std::to_string(v.score), TextAlign::Right);
        if (v.goes > 0) for (int i = 0; i < v.goes; ++i) f.box(x + 18 + float(i) * 16, top + 55, 11, 3, 1.5f, i < v.tries ? t.accent : t.track);
        top += 72;
    }
    if (v.target) {
        // An arrow to where you are going, and how far.
        char s[96]; std::snprintf(s, sizeof s, "%s, %d m", v.goal.c_str(), int(v.far * 12)); const float w = f.width(s, 15) + 84; f.surface((W - w) * 0.5f, top, w, 40, 10); f.text((W - w) * 0.5f + 54, top + 20, 15, t.ink, s);
        const float a = v.bearing * kDeg2Rad, cx = (W - w) * 0.5f + 28, cy = top + 20; const Vec2 d{std::sin(a), -std::cos(a)}, r{-d.y, d.x};
        for (int i = 0; i < 10; ++i) { const float k = float(i) / 9.0f, wide = 9.0f * (1 - k); const Vec2 p{cx + d.x * (-7 + 18 * k), cy + d.y * (-7 + 18 * k)}; for (float e : {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f}) f.box(p.x + r.x * wide * e - 1.6f, p.y + r.y * wide * e - 1.6f, 3.2f, 3.2f, 1.6f, t.accent); }
        top += 50;
    } else if (!v.goal.empty()) { banner(v.goal, top, 15, t.ink); top += 46; }
    if (!v.note.empty()) banner(v.note, top, 15, t.ink);
    if (!v.choices.empty()) {
        // Indoors: pick with the mouse, a number, or Tab and Enter.
        const float w = std::min(W - 16, 420.0f), h = 88 + 46 * float(v.choices.size()), x = (W - w) * 0.5f, y = std::max(60.0f, (H - h) * 0.5f); f.surface(x, y, w, h, 14); f.text(x + 22, y + 30, 21, t.ink, v.title); f.text(x + 22, y + 56, 13.5f, t.dim, v.detail);
        for (size_t i = 0; i < v.choices.size(); ++i) if (f.button(x + 22, y + 74 + 46 * float(i), w - 44, 40, std::to_string(i + 1) + "   " + v.choices[i], i == 0, true, 15)) f.out.answer = int(i);
    }
    if (v.power >= 0) {
        const float w = 340, x = (W - w) * 0.5f, y = H - 128; f.surface(x - 14, y - 14, w + 28, 44, 12); f.box(x, y, w, 16, 8, t.track); if (v.to > v.from) f.box(x + w * saturate(v.from), y, w * (saturate(v.to) - saturate(v.from)), 16, 5, t.good); f.box(x + w * saturate(v.power) - 3, y - 6, 6, 28, 3, t.ink);
    }
    if (!v.prompt.empty()) banner(v.prompt, H - 74, 16, t.ink);
    else if (walking || !v.hint.empty()) { const std::string s = !v.hint.empty() ? v.hint : "Shift run   Space jump   C car   V view   Esc back to being mayor"; if (W > 1000) banner(s, H - 48, 13, t.dim); }
    return f.out;
}

HudActions Hud::draw(UiRenderer& ui, CityState& city, const CitySimulation& sim,
                     const BuildingRegistry& registry, const Thumbnails& thumbs,
                     const BuildingDef* tool, float gameSpeed, const HudInput& input,
                     float pixelScale) {
    pointerOverUi_ = false;
    if (!input.held) dragging_ = -1;
    if (input.clicked) focus_ = -1;
    if (widgets_ > 0 && (input.next || input.previous))
        focus_ = focus_ < 0 ? (input.next ? 0 : widgets_ - 1)
                            : (focus_ + (input.next ? 1 : widgets_ - 1)) % widgets_;
    widgets_ = 0;

    const Theme t = theme();
    const float S = scale(ui, pixelScale);
    Frame f{*this, ui, city, sim, registry, thumbs, tool, gameSpeed, input, S, t, {}};
    drawPins(f);
    drawBar(f);
    drawToolbox(f);
    if (window_ == Window::Menu) drawMenu(f);
    drawGuide(f);
    drawLayers(f);
    if (!note_.empty() && now_ < noteUntil_) {
        const float w = f.width(note_, 16) + 36;
        f.surface((f.W() - w) * 0.5f, 14, w, 38, 10);
        f.text(f.W() * 0.5f, 33, 16, f.t.ink, note_, TextAlign::Centre);
    }
    if (window_ == Window::People) drawPeople(f);
    if (window_ == Window::Person) drawPerson(f);
    if (window_ == Window::Family) drawFamily(f);
    drawAlerts(f);
    if      (window_ == Window::Budget)   drawBudget(f);
    else if (window_ == Window::Settings) drawSettings(f);
    else if (window_ == Window::Graphics) drawGraphics(f);
    else if (window_ == Window::Building) drawBuilding(f);
    else if (window_ == Window::Bands)    drawBands(f);
    else if (window_ == Window::Travel)   drawTravel(f);
    else if (window_ == Window::Districts) drawDistricts(f);
    else if (window_ == Window::Lines)    drawLines(f);
    else if (window_ == Window::Disasters) drawDisasters(f);
    else if (window_ == Window::Weather)  drawWeather(f);
    else if (window_ == Window::Ages) drawAges(f);
    else if (window_ == Window::Junction) drawJunction(f);
    else if (window_ == Window::Time) drawTime(f);
    else if (window_ == Window::Return) drawReturn(f);
    if (focus_ >= widgets_) focus_ = -1;
    return f.out;
}

} // namespace cityscape
