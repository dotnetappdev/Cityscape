// ---------------------------------------------------------------------------
//  The in-game interface: status bar, build toolbar, minimap and tooltips.
// ---------------------------------------------------------------------------
#pragma once

#include "buildings/building_def.h"
#include "sim/city_state.h"
#include "ui/ui_renderer.h"
#include "world/grid.h"

#include <string>
#include <vector>

namespace cityscape {

struct HudInput {
    int   mouseX = 0, mouseY = 0;
    bool  clicked = false;
};

class Hud {
public:
    void setScale(float scale) { scale_ = clampf(scale, 0.5f, 3.0f); }
    float scale() const { return scale_; }

    // Returns the category the player clicked this frame, or Count for none.
    BuildCategory draw(UiRenderer& ui, const CityState& city, const HudInput& input);

    void setSelectedCategory(BuildCategory c) { selected_ = c; }
    BuildCategory selectedCategory() const { return selected_; }

    void setStatusLine(const std::string& s) { status_ = s; }

    // True when the pointer is over interface rather than the world, so the
    // world does not react to a click meant for a button.
    bool pointerOverUi() const { return pointerOverUi_; }

private:
    void drawStatusBar(UiRenderer& ui, const CityState& city);
    BuildCategory drawToolbar(UiRenderer& ui, const HudInput& input);
    void drawMeters(UiRenderer& ui, const CityState& city);
    void drawCategoryIcon(UiRenderer& ui, BuildCategory c,
                          float x, float y, float size, const Color& tint);

    float scale_ = 2.0f;
    BuildCategory selected_ = BuildCategory::Roads;
    std::string status_;
    bool pointerOverUi_ = false;
};

} // namespace cityscape
