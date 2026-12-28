#include "ui/main_menu.h"
#include "sim/ages.h"
#include "ui/pixel_font.h"

#include <algorithm>
#include <cmath>
#include <ctime>

namespace cityscape {
namespace {

const Color kInk = palette::hex("FFF4E6"), kDim = palette::hex("C9B8DC"), kPanel = palette::hex("150B2B").withAlpha(0.90f);
const Color kPink = palette::hex("FF4F9A"), kGold = palette::hex("FFC04A"), kCyan = palette::hex("49E3FF"), kRow = palette::hex("2B1A4D");
const Color kBad = palette::hex("FF9C8F");
constexpr int kPreview = 60;

struct Land { const char* name; const char* note; float ocean, mountain, lake; int rivers; float forest; };
const Land kLands[] = {
    {"River valley", "Rivers through good farmland", 0.10f, 0.35f, 0.20f, 4, 0.45f},
    {"Coast",        "Beaches, and room by the sea",  0.32f, 0.30f, 0.20f, 2, 0.40f},
    {"Highlands",    "Mountains, valleys and forest", 0.06f, 0.85f, 0.35f, 3, 0.70f},
    {"Lakeland",     "Water everywhere you look",     0.10f, 0.30f, 0.95f, 3, 0.55f},
    {"Open plains",  "Flat, dry and easy to build",   0.08f, 0.08f, 0.10f, 1, 0.20f},
};
const struct { const char* name; int tiles; } kSizes[] = {{"Small", 128}, {"Medium", 192}, {"Large", 256}};
const struct { const char* name; int64_t funds; } kMoney[] = {{"Easy", 60000}, {"Normal", 30000}, {"Hard", 15000}};

std::string commas(int64_t v) {
    std::string d = std::to_string(v < 0 ? -v : v), out;
    for (size_t i = 0; i < d.size(); ++i) { if (i > 0 && (d.size() - i) % 3 == 0) out += ','; out += d[i]; }
    return (v < 0 ? "-" : "") + out;
}

} // namespace

struct MainMenu::Frame {
    MainMenu& menu; UiRenderer& ui; const InputState& in; UiSettings& settings; float S; float time;
    float W() const { return float(ui.screenWidth()) / S; }
    float H() const { return float(ui.screenHeight()) / S; }
    void box(float x, float y, float w, float h, float r, const Color& c) { ui.box(x * S, y * S, w * S, h * S, r * S, c); }
    void outline(float x, float y, float w, float h, float r, float t, const Color& c) { ui.outline(x * S, y * S, w * S, h * S, r * S, t * S, c); }
    void text(float x, float cy, float size, const Color& c, const std::string& s, TextAlign a = TextAlign::Left) { ui.text(x * S, cy * S, size * S, c, s, a); }
    bool over(float x, float y, float w, float h) const {
        const float mx = float(in.mouseX) / S, my = float(in.mouseY) / S;
        return mx >= x && mx < x + w && my >= y && my < y + h;
    }
    // A row that can be clicked, or reached with the arrows and Enter.
    bool item(float x, float y, float w, float h, const std::string& label, bool enabled = true, bool picked = false,
              const std::string& note = "", float size = 18.0f, TextAlign align = TextAlign::Left) {
        const int id = menu.count_++;
        const bool hover = enabled && over(x, y, w, h);
        if (hover && (in.mouseDX != 0 || in.mouseDY != 0)) menu.focus_ = id;
        const bool focus = menu.focus_ == id;
        box(x, y, w, h, 8, picked ? kPink.withAlpha(0.92f) : focus ? palette::hex("4A2C80") : kRow);
        if (focus) outline(x - 2, y - 2, w + 4, h + 4, 10, 2.5f, kCyan);
        const Color ink = !enabled ? kDim.withAlpha(0.45f) : picked ? palette::hex("1A0A22") : kInk;
        const float tx = align == TextAlign::Centre ? x + w * 0.5f : x + 16;
        text(tx, note.empty() ? y + h * 0.5f : y + h * 0.36f, size, ink, label, align);
        if (!note.empty()) text(tx, y + h * 0.72f, 12.5f, picked ? ink : kDim, note, align);
        return enabled && ((hover && in.pressed(MouseButton::Left)) || (focus && in.pressed(Key::Enter) && !menu.typing_));
    }
    void panel(float x, float y, float w, float h) {
        box(x, y, w, h, 16, kPanel);
        outline(x, y, w, h, 16, 1.5f, kPink.withAlpha(0.7f));
    }
};

int64_t MainMenu::startingFunds() const { return kMoney[money_].funds; }

void MainMenu::open(Screen screen, bool inGame) {
    screen_ = screen; inGame_ = inGame;
    focus_ = 0; page_ = 0; typing_ = false;
    confirmDelete_.clear(); message_.clear();
    saves_ = savegame::list();
    if (screen == Screen::NewCity) {
        terrain_.seed = int32_t(std::time(nullptr) % 900000 + 100000);
        previewStale_ = true;
    }
}

// Hot pink at the foot, gold at the top, with a hard cyan shadow behind.
void MainMenu::logo(Frame& f, float cx, float y, float height) {
    const std::string word = "CITYSCAPE";
    const PixelFont& font = PixelFont::instance();
    const float px = height / float(PixelFont::kGlyphHeight);
    const float w = float(font.measureWidth(word)) * px;
    float x = cx - w * 0.5f;
    for (int pass = 0; pass < 2; ++pass) {
        float gx = x;
        for (char c : word) {
            int cell = 0;
            if (font.glyphCell(c, cell))
                for (int r = 0; r < PixelFont::kGlyphHeight; ++r)
                    for (int k = 0; k < PixelFont::kGlyphWidth; ++k) {
                        if (font.atlas()[size_t(r * font.atlasWidth() + cell + k)] == 0) continue;
                        const float bx = gx + float(k) * px, by = y + float(r) * px;
                        if (pass == 0) f.box(bx + px * 0.45f, by + px * 0.45f, px * 1.02f, px * 1.02f, 0, palette::hex("1E8FB8"));
                        else {
                            const float t = float(r) / float(PixelFont::kGlyphHeight - 1);
                            f.box(bx, by, px * 1.02f, px * 1.02f, 0, lerp(kGold, kPink, t));
                            // The bright bar that sweeps across every so often.
                            const float sweep = std::fmod(f.time * 0.35f, 2.2f) * w - w * 0.2f;
                            if (std::fabs(bx - x + float(r) * px - sweep) < px * 1.4f) f.box(bx, by, px * 1.02f, px * 1.02f, 0, Color{1, 1, 1, 0.55f});
                        }
                    }
            gx += float(PixelFont::kGlyphWidth + PixelFont::kTracking) * px;
        }
    }
}

void MainMenu::title(Frame& f) {
    const float w = 340, rows = 6, h = rows * 52 + 28;
    const float roomy = std::min(118.0f, (f.H() - h - 60) * 0.42f);
    const float size = std::clamp(std::min(roomy, f.W() * 0.13f), 30.0f, 118.0f);
    const float top = std::max(14.0f, (f.H() - size - h - 70) * 0.45f);
    logo(f, f.W() * 0.5f, top, size);
    f.text(f.W() * 0.5f, top + size + 26, 16, kInk, "Build it. Run it. Keep the lights on.", TextAlign::Centre);

    const float x = (f.W() - w) * 0.5f;
    float y = top + size + 52;
    f.panel(x - 14, y - 14, w + 28, h);
    auto row = [&](const std::string& label, bool enabled = true, const std::string& note = "") {
        const bool used = f.item(x, y, w, 44, label, enabled, false, note, note.empty() ? 18.0f : 16.0f);
        y += 52; return used;
    };
    if (inGame_) { if (row("Back to the city")) action_ = Action::Back; }
    else if (!saves_.empty()) {
        if (row("Continue", true, saves_[0].name + ", " + commas(saves_[0].population) + " people")) { chosen_ = saves_[0].path; action_ = Action::LoadCity; }
    } else row("Continue", false);
    if (row("New city"))  open(Screen::NewCity, inGame_);
    if (row("Load a city", !saves_.empty())) open(Screen::Load, inGame_);
    if (row("Visit Rivermouth", true, "A finished town to look round")) action_ = Action::Demo;
    if (row("Settings"))  open(Screen::Settings, inGame_);
    if (row("Quit"))      action_ = Action::Quit;
    f.text(f.W() * 0.5f, f.H() - 14, 12, kDim, "Arrow keys and Enter, or the mouse", TextAlign::Centre);
}

void MainMenu::refreshPreview() {
    previewStale_ = false;
    const Land& land = kLands[kind_];
    terrain_.width = terrain_.depth = kSizes[size_].tiles;
    terrain_.oceanShare = land.ocean; terrain_.mountainAmount = land.mountain; terrain_.lakeAmount = land.lake;
    terrain_.riverCount = land.rivers; terrain_.forestAmount = land.forest;
    terrain_.oceanEdge = int(uint32_t(terrain_.seed) % 4u);
    const auto grid = terrain::generate(terrain_);
    preview_.assign(size_t(kPreview * kPreview), Color{});
    const float step = float(grid->width()) / float(kPreview);
    for (int j = 0; j < kPreview; ++j)
        for (int i = 0; i < kPreview; ++i) {
            const int x = int((float(i) + 0.5f) * step), z = int((float(j) + 0.5f) * step);
            const Tile t = grid->get(x, z);
            Color c;
            if (t.isWater()) c = lerp(palette::hex("6FB3C8"), palette::hex("1C4F7A"), saturate(grid->waterDepthAt(x, z) / 3.0f));
            else {
                c = lerp(palette::hex("8FA85C"), palette::hex("B7A987"), saturate(t.height / 14.0f));
                if (t.height > 15.0f) c = palette::hex("E4E4E0");
                c = lerp(c, palette::hex("3E6138"), float(t.treeDensity) / 255.0f * 0.8f);
                // Lit from the top left, so hills read as hills.
                c = c.shaded(clampf(1.0f + (grid->get(x + 1, z + 1).height - t.height) * -0.28f, 0.6f, 1.35f));
            }
            preview_[size_t(j * kPreview + i)] = c;
        }
}

void MainMenu::newCity(Frame& f) {
    if (previewStale_) refreshPreview();
    const bool wide = f.W() >= 860;
    const float w = std::min(f.W() - 20, wide ? 880.0f : 460.0f), h = std::min(f.H() - 16, wide ? 682.0f : 722.0f);
    const float x = (f.W() - w) * 0.5f, y = (f.H() - h) * 0.5f;
    f.panel(x, y, w, h);
    f.text(x + 26, y + 36, 24, kGold, "Start a new city");
    const float lw = wide ? 440.0f : w - 48, lx = x + 26;
    float cy = y + 66;

    // Name.
    f.text(lx, cy + 8, 14, kDim, "Name");
    const int nameId = count_;
    if (f.item(lx, cy + 20, lw, 40, typing_ && std::fmod(f.time, 1.0f) < 0.5f ? name_ + "|" : name_, true, false)) typing_ = true;
    if (focus_ != nameId) typing_ = false;
    if (focus_ == nameId) {
        // Letters go straight in; no need to press anything first.
        for (char c : f.in.textInput) if (uint8_t(c) >= 32 && name_.size() < 24) { name_ += c; typing_ = true; }
        if (f.in.pressed(Key::Backspace)) {
            while (!name_.empty() && (uint8_t(name_.back()) & 0xC0) == 0x80) name_.pop_back();
            if (!name_.empty()) name_.pop_back();
        }
    }
    cy += 72;

    f.text(lx, cy + 8, 14, kDim, "Land");
    cy += 20;
    for (int i = 0; i < 5; ++i) {
        const float cw = (lw - 8) * 0.5f, ix = lx + float(i % 2) * (cw + 8), iy = cy + float(i / 2) * 54.0f;
        if (f.item(ix, iy, cw, 48, kLands[i].name, true, kind_ == i, kLands[i].note, 15.5f)) { kind_ = i; previewStale_ = true; }
    }
    {
        const float cw = (lw - 8) * 0.5f;
        if (f.item(lx + cw + 8, cy + 108, cw, 48, "Another map", true, false, "Map number " + std::to_string(terrain_.seed), 15.5f)) {
            terrain_.seed = int32_t((uint32_t(terrain_.seed) * 48271u + 11u) % 900000u + 100000u); previewStale_ = true;
        }
    }
    cy += 170;
    auto choice = [&](const char* label, int& v, int n, auto nameOf, auto noteOf, bool map) {
        f.text(lx, cy + 8, 14, kDim, label);
        const float cw = (lw - 16) / 3.0f;
        for (int i = 0; i < n; ++i)
            if (f.item(lx + float(i) * (cw + 8), cy + 20, cw, 46, nameOf(i), true, v == i, noteOf(i), 15.0f, TextAlign::Centre)) { v = i; if (map) previewStale_ = true; }
        cy += 76;
    };
    choice("Size", size_, 3, [](int i) { return std::string(kSizes[i].name); }, [](int i) { return std::to_string(kSizes[i].tiles) + " tiles across"; }, true);
    choice("Money to start with", money_, 3, [](int i) { return std::string(kMoney[i].name); }, [](int i) { return "$" + commas(kMoney[i].funds); }, false);
    f.text(lx, cy + 8, 14, kDim, "Streets and vehicles");
    { const float cw = (lw - 8) * 0.5f; const char* names[] = {"USA", "UK"}; for (int i = 0; i < 2; ++i) if (f.item(lx + float(i) * (cw + 8), cy + 20, cw, 34, names[i], true, region_ == i, "", 15, TextAlign::Centre)) region_ = i; }
    cy += 62;
    f.text(lx, cy + 8, 14, kDim, "Start in the");
    for (int i = 0; i < kAges; ++i) { const float cw = (lw - 8 * float(kAges - 1)) / float(kAges); std::string n = Ages::name(i); if (f.item(lx + float(i) * (cw + 8), cy + 20, cw, 34, n, true, age_ == i, "", lw > 420 ? 11.5f : 10.5f, TextAlign::Centre)) age_ = i; }
    cy += 64;

    const float by = y + h - 60;
    if (wide) {
        const float side = std::min(w - lw - 78, h - 160), px = x + w - side - 26, py = y + 66, cell = side / float(kPreview);
        for (int j = 0; j < kPreview; ++j)
            for (int i = 0; i < kPreview; ++i)
                f.box(px + float(i) * cell, py + float(j) * cell, cell + 0.4f, cell + 0.4f, 0, preview_[size_t(j * kPreview + i)]);
        f.outline(px - 2, py - 2, side + 4, side + 4, 4, 2, kPink);
        f.text(px, py + side + 22, 13, kDim, "Seen from above. Blue is water, dark green is forest.");
    }
    if (f.item(x + w - 26 - 200, by, 200, 44, "Start building", !name_.empty(), true, "", 18, TextAlign::Centre)) action_ = Action::NewCity;
    if (f.item(lx, by, 110, 44, "Back", true, false, "", 17, TextAlign::Centre)) open(Screen::Title, inGame_);
}

void MainMenu::load(Frame& f) {
    const float w = std::min(f.W() - 20, 640.0f), h = std::min(f.H() - 16, 540.0f);
    const float x = (f.W() - w) * 0.5f, y = (f.H() - h) * 0.5f;
    f.panel(x, y, w, h);
    f.text(x + 26, y + 36, 24, kGold, "Load a city");
    if (!message_.empty()) f.text(x + 26, y + 62, 14, kBad, message_);
    const int perPage = std::max(1, int((h - 150) / 62.0f)), pages = std::max(1, (int(saves_.size()) + perPage - 1) / perPage);
    page_ = std::clamp(page_, 0, pages - 1);
    static const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    float cy = y + 78;
    if (saves_.empty()) f.text(x + 26, cy + 20, 16, kInk, "No saved cities yet.");
    for (int i = page_ * perPage; i < std::min(int(saves_.size()), (page_ + 1) * perPage); ++i) {
        const SaveInfo s = saves_[size_t(i)];
        char when[40] = "";
        const std::time_t t = std::time_t(s.savedAt);
        if (const std::tm* tm = std::localtime(&t)) std::strftime(when, sizeof when, "%d %b %Y, %H:%M", tm);
        const std::string note = commas(s.population) + " people, $" + commas(s.funds) + ", " + months[(s.month + 11) % 12] +
                                 " of year " + std::to_string(s.year) + ". Saved " + when;
        if (f.item(x + 26, cy, w - 52 - 96, 54, s.name + (s.automatic ? " (autosave)" : ""), true, false, note, 17)) { chosen_ = s.path; action_ = Action::LoadCity; }
        const bool sure = confirmDelete_ == s.path;
        if (f.item(x + w - 26 - 88, cy, 88, 54, sure ? "Sure?" : "Delete", true, sure, "", 14, TextAlign::Centre)) {
            if (sure) { savegame::remove(s.path); saves_ = savegame::list(); confirmDelete_.clear(); return; }
            confirmDelete_ = s.path;
        }
        cy += 62;
    }
    const float by = y + h - 58;
    if (f.item(x + 26, by, 110, 42, "Back", true, false, "", 17, TextAlign::Centre)) {
        if (inGame_) action_ = Action::Back; else open(Screen::Title, false);
        return;
    }
    if (pages > 1) {
        f.text(x + w - 26 - 150, by + 21, 14, kDim, std::to_string(page_ + 1) + " of " + std::to_string(pages), TextAlign::Centre);
        if (f.item(x + w - 26 - 250, by, 54, 42, "<", page_ > 0, false, "", 18, TextAlign::Centre)) --page_;
        if (f.item(x + w - 26 - 54, by, 54, 42, ">", page_ + 1 < pages, false, "", 18, TextAlign::Centre)) ++page_;
    }
}

void MainMenu::settingsScreen(Frame& f) {
    const float w = std::min(f.W() - 20, 480.0f), h = 500, x = (f.W() - w) * 0.5f, y = std::max(8.0f, (f.H() - h) * 0.5f);
    f.panel(x, y, w, h);
    f.text(x + 26, y + 36, 24, kGold, "Settings");
    f.text(x + 26, y + 88, 16, kInk, "Text and menu size");
    int& size = f.settings.textPercent;
    if (f.item(x + w - 200, y + 66, 48, 44, "-", size > 75, false, "", 20, TextAlign::Centre)) { size -= 25; action_ = Action::SettingsChanged; }
    f.text(x + w - 113, y + 88, 17, kInk, std::to_string(size) + "%", TextAlign::Centre);
    if (f.item(x + w - 74, y + 66, 48, 44, "+", size < 250, false, "", 20, TextAlign::Centre)) { size += 25; action_ = Action::SettingsChanged; }
    auto toggle = [&](float ty, const char* label, bool& v) {
        if (f.item(x + 26, ty, w - 52, 48, label, true, v, v ? "On" : "Off", 16)) { v = !v; action_ = Action::SettingsChanged; }
    };
    toggle(y + 126, "High contrast menus", f.settings.highContrast);
    toggle(y + 184, "Colour-blind friendly", f.settings.colourSafe);
    auto level = [&](float ty, const char* label, int& v) {
        f.text(x + 26, ty + 22, 16, kInk, label);
        if (f.item(x + w - 200, ty, 48, 42, "-", v > 0, false, "", 20, TextAlign::Centre)) { v = std::max(0, v - 10); action_ = Action::SettingsChanged; }
        f.text(x + w - 113, ty + 22, 17, kInk, v ? std::to_string(v) + "%" : "Off", TextAlign::Centre);
        if (f.item(x + w - 74, ty, 48, 42, "+", v < 100, false, "", 20, TextAlign::Centre)) { v = std::min(100, v + 10); action_ = Action::SettingsChanged; }
    };
    level(y + 246, "Sounds", f.settings.soundPercent);
    level(y + 298, "Music", f.settings.musicPercent);
    f.text(x + 26, y + 372, 16, kInk, "Streets and vehicles"); for (int i = 0; i < 2; ++i) if (f.item(x + w - 200 + float(i) * 88, y + 350, 82, 42, i ? "UK" : "USA", true, region_ == i, "", 16, TextAlign::Centre) && region_ != i) { region_ = i; action_ = Action::RegionChanged; }
    if (f.item(x + 26, y + h - 62, 110, 42, "Back", true, false, "", 17, TextAlign::Centre)) open(Screen::Title, inGame_);
}

MainMenu::Action MainMenu::draw(UiRenderer& ui, const InputState& input, UiSettings& settings, float time, float pixelScale) {
    action_ = Action::None;
    const float base = clampf(float(ui.screenHeight()) / pixelScale / 900.0f, 0.8f, 3.0f);
    // Never so large that a screen's own buttons fall off the edge.
    const float want = base * float(settings.textPercent) / 100.0f;
    const float fit = std::min(float(ui.screenWidth()) / pixelScale / 480.0f, float(ui.screenHeight()) / pixelScale / (screen_ == Screen::NewCity ? 690.0f : 560.0f));
    Frame f{*this, ui, input, settings, std::min(want, std::max(fit, 0.6f)) * pixelScale, time};

    if (count_ > 0 && !input.pressed(Key::Enter)) {
        const int step = int(input.pressed(Key::Down) || input.pressed(Key::Right) || (input.pressed(Key::Tab) && !input.shift())) -
                         int(input.pressed(Key::Up) || input.pressed(Key::Left) || (input.pressed(Key::Tab) && input.shift()));
        if (step != 0) { focus_ = (focus_ + step + count_) % count_; typing_ = false; }
    }
    if (input.pressed(Key::Escape)) {
        if (screen_ != Screen::Title && !(screen_ == Screen::Load && inGame_)) open(Screen::Title, inGame_);
        else if (inGame_) return Action::Back;
    }
    // Dusk over the city, so the lettering stands out.
    for (int i = 0; i < 24; ++i) {
        const float t = float(i) / 23.0f;
        ui.box(0, float(ui.screenHeight()) * float(i) / 24.0f, float(ui.screenWidth()), float(ui.screenHeight()) / 24.0f + 1.0f, 0,
               lerp(palette::hex("1A0636"), palette::hex("7A1C5C"), t).withAlpha(0.46f));
    }
    count_ = 0;
    switch (screen_) {
        case Screen::Title:    title(f); break;
        case Screen::NewCity:  newCity(f); break;
        case Screen::Load:     load(f); break;
        case Screen::Settings: settingsScreen(f); break;
    }
    if (count_ > 0) focus_ = std::min(focus_, count_ - 1);
    return action_;
}

void MainMenu::drawWait(UiRenderer& ui, const std::string& what) {
    const float w = float(ui.screenWidth()), h = float(ui.screenHeight()), s = h / 900.0f;
    ui.box(0, 0, w, h, 0, palette::hex("150B2B").withAlpha(0.92f));
    ui.text(w * 0.5f, h * 0.5f, 30 * s, kGold, what, TextAlign::Centre);
}

} // namespace cityscape
