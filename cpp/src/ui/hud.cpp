#include "ui/hud.h"

#include <array>
#include <algorithm>
#include <cstdio>

namespace cityscape {
namespace {

struct CategoryEntry {
    BuildCategory category;
    const char*   label;
    const char*   shortcut;
};

// Terraform and Demolish sit at the end, away from the building tools, so a
// mis-click does not bulldoze anything.
constexpr std::array<CategoryEntry, 13> kCategories = {{
    {BuildCategory::Zoning,     "ZONE",   "1"},
    {BuildCategory::Roads,      "ROAD",   "2"},
    // Houses, shops and offices, placed directly rather than waiting for a
    // zone to grow them.
    {BuildCategory::Buildings,  "BUILD",  "3"},
    {BuildCategory::Farming,    "FARM",   "4"},
    {BuildCategory::Power,      "POWER",  "5"},
    {BuildCategory::WaterWorks, "WATER",  "6"},
    {BuildCategory::Services,   "SERV",   "7"},
    {BuildCategory::Education,  "EDU",    "8"},
    {BuildCategory::Leisure,    "PARK",   "9"},
    {BuildCategory::Transport,  "TRANS",  "0"},
    {BuildCategory::Industry,   "IND",    "I"},
    {BuildCategory::Terraform,  "LAND",   "-"},
    {BuildCategory::Demolish,   "RAZE",   "="},
}};

Color categoryColor(BuildCategory c) {
    switch (c) {
        case BuildCategory::Zoning:     return palette::hex("5BC27A");
        case BuildCategory::Roads:      return palette::hex("9A9A94");
        case BuildCategory::Buildings:  return palette::hex("C8A878");
        case BuildCategory::Farming:    return palette::hex("C2B45A");
        case BuildCategory::Power:      return palette::hex("E8C54A");
        case BuildCategory::WaterWorks: return palette::hex("4FA8D4");
        case BuildCategory::Services:   return palette::hex("E05A4A");
        case BuildCategory::Education:  return palette::hex("7A8CD4");
        case BuildCategory::Leisure:    return palette::hex("8FD46A");
        case BuildCategory::Transport:  return palette::hex("46B0E0");
        case BuildCategory::Industry:   return palette::hex("D4A03A");
        case BuildCategory::Terraform:  return palette::hex("A3866A");
        case BuildCategory::Demolish:   return palette::hex("E04A3A");
        default:                        return palette::UiAccent;
    }
}

std::string compactNumber(int value) {
    char buffer[24];
    if (value >= 1000000)      std::snprintf(buffer, sizeof buffer, "%.1fM", double(value) / 1e6);
    else if (value >= 10000)   std::snprintf(buffer, sizeof buffer, "%.1fK", double(value) / 1e3);
    else                       std::snprintf(buffer, sizeof buffer, "%d", value);
    return buffer;
}

} // namespace

void Hud::drawCategoryIcon(UiRenderer& ui, BuildCategory c,
                           float x, float y, float size, const Color& tint) {
    // Each icon is a few rectangles. At this size a recognisable silhouette
    // beats any amount of detail, and it keeps the UI asset-free like the
    // rest of the game.
    const float u = size / 8.0f;
    switch (c) {
        case BuildCategory::Zoning:
            ui.frame(x + u, y + u, size - u * 2.0f, size - u * 2.0f, u, tint);
            ui.rect(x + u * 3.0f, y + u * 3.0f, u * 2.0f, u * 2.0f, tint);
            break;
        case BuildCategory::Roads:
            ui.rect(x + u, y + u * 3.0f, size - u * 2.0f, u * 2.0f, tint);
            for (int i = 0; i < 3; ++i)
                ui.rect(x + u * (1.5f + float(i) * 2.0f), y + u * 3.7f, u, u * 0.6f,
                        palette::UiPanel);
            break;
        case BuildCategory::Buildings: {
            // A low block beside a taller one, with windows: the plainest
            // thing that reads as "put up a building" at this size.
            ui.rect(x + u * 1.2f, y + u * 3.2f, u * 2.6f, u * 3.6f, tint);
            ui.rect(x + u * 4.4f, y + u * 1.4f, u * 2.4f, u * 5.4f, tint);
            for (int i = 0; i < 2; ++i)
                for (int j = 0; j < 2; ++j)
                    ui.rect(x + u * (1.7f + float(i) * 1.2f), y + u * (3.8f + float(j) * 1.3f),
                            u * 0.7f, u * 0.8f, palette::UiPanel);
            for (int j = 0; j < 3; ++j)
                ui.rect(x + u * 5.1f, y + u * (2.0f + float(j) * 1.4f), u * 0.9f, u * 0.8f,
                        palette::UiPanel);
            break;
        }
        case BuildCategory::Farming:
            for (int i = 0; i < 3; ++i)
                ui.rect(x + u * (1.5f + float(i) * 2.0f), y + u * 2.0f, u, u * 4.0f, tint);
            ui.rect(x + u, y + u * 6.0f, size - u * 2.0f, u, tint);
            break;
        case BuildCategory::Power:
            ui.rect(x + u * 4.0f, y + u, u, u * 3.0f, tint);
            ui.rect(x + u * 2.5f, y + u * 3.5f, u * 3.0f, u, tint);
            ui.rect(x + u * 3.0f, y + u * 4.0f, u, u * 3.0f, tint);
            break;
        case BuildCategory::WaterWorks:
            ui.rect(x + u * 3.0f, y + u, u * 2.0f, u * 3.0f, tint);
            ui.rect(x + u * 2.0f, y + u * 4.0f, u * 4.0f, u * 2.0f, tint);
            break;
        case BuildCategory::Services:
            ui.rect(x + u * 3.0f, y + u, u * 2.0f, size - u * 2.0f, tint);
            ui.rect(x + u, y + u * 3.0f, size - u * 2.0f, u * 2.0f, tint);
            break;
        case BuildCategory::Education:
            ui.rect(x + u, y + u * 3.0f, size - u * 2.0f, u * 3.0f, tint);
            ui.rect(x + u * 2.0f, y + u * 1.5f, size - u * 4.0f, u * 1.5f, tint);
            break;
        case BuildCategory::Leisure:
            ui.rect(x + u * 3.5f, y + u * 4.0f, u, u * 3.0f, tint);
            ui.rect(x + u * 1.5f, y + u * 1.5f, u * 5.0f, u * 2.5f, tint);
            break;
        case BuildCategory::Transport:
            ui.rect(x + u, y + u * 2.5f, size - u * 2.0f, u * 3.0f, tint);
            ui.rect(x + u * 1.5f, y + u * 5.5f, u, u, tint);
            ui.rect(x + u * 5.5f, y + u * 5.5f, u, u, tint);
            break;
        case BuildCategory::Industry:
            ui.rect(x + u, y + u * 4.0f, size - u * 2.0f, u * 3.0f, tint);
            ui.rect(x + u * 2.0f, y + u * 1.5f, u, u * 2.5f, tint);
            ui.rect(x + u * 4.5f, y + u * 2.5f, u, u * 1.5f, tint);
            break;
        case BuildCategory::Terraform:
            ui.rect(x + u, y + u * 5.0f, size - u * 2.0f, u * 2.0f, tint);
            ui.rect(x + u * 2.0f, y + u * 3.0f, u * 4.0f, u * 2.0f, tint);
            ui.rect(x + u * 3.0f, y + u * 1.5f, u * 2.0f, u * 1.5f, tint);
            break;
        case BuildCategory::Demolish:
            ui.rect(x + u * 2.0f, y + u * 3.5f, size - u * 4.0f, u, tint);
            ui.rect(x + u * 3.5f, y + u * 2.0f, u, u * 4.0f, tint);
            break;
        default:
            ui.rect(x + u * 2.0f, y + u * 2.0f, size - u * 4.0f, size - u * 4.0f, tint);
            break;
    }
}

void Hud::drawStatusBar(UiRenderer& ui, const CityState& city) {
    const float s = scale_;
    const float barHeight = 26.0f * s;
    const float width = float(ui.screenWidth());

    ui.rect(0.0f, 0.0f, width, barHeight, palette::UiPanel.withAlpha(0.94f));
    ui.rect(0.0f, barHeight - 2.0f, width, 2.0f, palette::UiPanelEdge);

    const float textY = (barHeight - ui.textHeight(s)) * 0.5f;
    float x = 10.0f * s;

    ui.text(x, textY, s, palette::UiText, city.name);
    x += ui.textWidth(city.name, s) + 18.0f * s;

    ui.text(x, textY, s, palette::UiTextDim, city.dateText());
    x += ui.textWidth(city.dateText(), s) + 18.0f * s;

    // Funds turn red once the city is in the red, which is the one number a
    // player must never have to hunt for.
    const Color fundsColor = city.funds < 0 ? palette::UiDanger : palette::UiPositive;
    ui.text(x, textY, s, fundsColor, city.fundsText());
    x += ui.textWidth(city.fundsText(), s) + 10.0f * s;

    const int balance = city.balancePerDay();
    char balanceText[32];
    std::snprintf(balanceText, sizeof balanceText, "%s%d/DAY", balance >= 0 ? "+" : "", balance);
    ui.text(x, textY, s, balance >= 0 ? palette::UiTextDim : palette::UiWarning, balanceText);

    // Population and level sit on the right.
    const std::string level = "LVL " + std::to_string(city.level);
    ui.text(width - 10.0f * s, textY, s, palette::UiAccentWarm, level, TextAlign::Right);

    const std::string pop = "POP " + compactNumber(city.population);
    ui.text(width - 10.0f * s - ui.textWidth(level, s) - 18.0f * s, textY, s,
            palette::UiText, pop, TextAlign::Right);
}

void Hud::drawMeters(UiRenderer& ui, const CityState& city) {
    const float s = scale_;
    const float barW = 96.0f * s;
    const float barH = 8.0f * s;
    const float rowGap = 4.0f * s;
    const float labelW = 26.0f * s;
    const float pad = 6.0f * s;

    struct Meter { const char* label; float value; Color color; };
    const Meter meters[] = {
        // Supply and reach both matter, and the worse of the two is the one
        // that is actually limiting the city.
        {"PWR", std::min(city.powerServed,
                         CityState::coverage(city.powerSupplied, city.powerDemanded)),
                palette::hex("E8C54A")},
        {"WTR", std::min(city.waterServed,
                         CityState::coverage(city.waterSupplied, city.waterDemanded)),
                palette::hex("4FA8D4")},
        {"SEW", std::min(city.sewageServed,
                         CityState::coverage(city.sewageCapacity, city.sewageProduced)),
                palette::hex("8C8A82")},
        {"JOY", city.happiness, palette::hex("5BC27A")},
    };
    constexpr int rows = int(sizeof(meters) / sizeof(meters[0]));

    const float panelW = labelW + barW + pad * 2.0f;
    const float panelH = float(rows) * barH + float(rows - 1) * rowGap + pad * 2.0f;
    const float panelX = float(ui.screenWidth()) - panelW - 10.0f * s;
    const float panelY = 32.0f * s;

    // Without a backing panel the labels sit straight on the world and are
    // unreadable over anything busy, which is most of a city.
    ui.panel(panelX, panelY, panelW, panelH,
             palette::UiPanel.withAlpha(0.88f), palette::UiPanelEdge);

    float y = panelY + pad;
    const float barX = panelX + pad + labelW;

    for (const Meter& m : meters) {
        ui.text(barX - 4.0f * s, y + (barH - ui.textHeight(s)) * 0.5f, s,
                palette::UiTextDim, m.label, TextAlign::Right);

        ui.rect(barX, y, barW, barH, palette::UiPanelRaised);

        // A short bar is the warning, so it is tinted by how bad it is rather
        // than always drawing in its own colour.
        const float fill = saturate(m.value);
        const Color bar = fill < 0.55f ? palette::UiDanger
                        : fill < 0.85f ? palette::UiWarning : m.color;
        if (fill > 0.0f)
            ui.rect(barX + 1.0f, y + 1.0f, (barW - 2.0f) * fill, barH - 2.0f, bar);

        // The percentage, so an empty bar still says what it means.
        char readout[8];
        std::snprintf(readout, sizeof readout, "%d%%", int(fill * 100.0f + 0.5f));
        ui.text(barX + barW * 0.5f, y + (barH - ui.textHeight(s * 0.75f)) * 0.5f, s * 0.75f,
                fill > 0.45f ? palette::UiPanel : palette::UiText, readout, TextAlign::Centre);

        ui.frame(barX, y, barW, barH, 1.0f, palette::UiPanelEdge);
        y += barH + rowGap;
    }
}

BuildCategory Hud::drawToolbar(UiRenderer& ui, const HudInput& input) {
    const float s = scale_;
    const float button = 34.0f * s;
    const float gap    = 3.0f * s;
    const float count  = float(kCategories.size());
    const float barW   = count * button + (count + 1.0f) * gap;
    const float barH   = button + gap * 2.0f + 11.0f * s;
    const float x0     = (float(ui.screenWidth()) - barW) * 0.5f;
    const float y0     = float(ui.screenHeight()) - barH - 8.0f * s;

    ui.panel(x0, y0, barW, barH, palette::UiPanel.withAlpha(0.94f), palette::UiPanelEdge);

    BuildCategory clicked = BuildCategory::Count;

    for (size_t i = 0; i < kCategories.size(); ++i) {
        const CategoryEntry& entry = kCategories[i];
        const float bx = x0 + gap + float(i) * (button + gap);
        const float by = y0 + gap;

        const bool hovered = float(input.mouseX) >= bx && float(input.mouseX) < bx + button &&
                             float(input.mouseY) >= by && float(input.mouseY) < by + button;
        const bool isSelected = entry.category == selected_;

        if (hovered) pointerOverUi_ = true;

        const Color face = isSelected ? palette::UiPanelEdge
                         : hovered    ? palette::UiPanelRaised
                                      : palette::UiPanel;
        ui.rect(bx, by, button, button, face);

        const Color accent = categoryColor(entry.category);
        drawCategoryIcon(ui, entry.category, bx, by, button,
                         isSelected || hovered ? accent : accent.shaded(0.72f));

        if (isSelected) ui.frame(bx, by, button, button, 2.0f, palette::UiFocusRing);

        ui.text(bx + button * 0.5f, by + button + 2.0f * s, s * 0.8f,
                isSelected ? palette::UiText : palette::UiTextDim,
                entry.label, TextAlign::Centre);

        // The shortcut sits in the corner of the key itself.
        ui.text(bx + 3.0f * s, by + 2.0f * s, s * 0.7f, palette::UiTextDim, entry.shortcut);

        if (hovered && input.clicked) clicked = entry.category;
    }

    if (!status_.empty())
        ui.textShadowed(float(ui.screenWidth()) * 0.5f, y0 - 14.0f * s, s,
                        palette::UiText, status_, TextAlign::Centre);

    return clicked;
}

BuildCategory Hud::draw(UiRenderer& ui, const CityState& city, const HudInput& input) {
    pointerOverUi_ = false;

    // The status bar also swallows clicks, so note it before the toolbar.
    if (float(input.mouseY) < 26.0f * scale_) pointerOverUi_ = true;

    drawStatusBar(ui, city);
    drawMeters(ui, city);
    const BuildCategory clicked = drawToolbar(ui, input);
    if (clicked != BuildCategory::Count) selected_ = clicked;
    return clicked;
}

} // namespace cityscape
