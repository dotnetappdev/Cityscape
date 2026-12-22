#include "sim/ages.h"
#include "buildings/building_registry.h"

#include <algorithm>

namespace cityscape {

const Ages::Info& Ages::info(int age) {
    static const Info all[kAges] = {
        {"Stone Age", "Huts, fires and stories", "A8834E", 90, 30.0f, "stone_circle", "Stone circle", "Huts, dirt tracks and the first farms"},
        {"Middle Ages", "Timber houses and castles", "8E5BA6", 220, 180.0f, "castle", "Castle", "Timber houses, cobbled streets, carts, windmills, markets and castles"},
        {"Machine Age", "Brick, coal and steam", "B0562F", 600, 600.0f, "train_station", "Railway station", "Brick houses, power, water mains, railways, factories and the first cars"},
        {"Tech Age", "Towers, airports and computers", "2583BE", 1200, 1500.0f, "university", "University", "Towers, airports, hospitals, stadiums and clean energy"},
        {"Space Age", "Rockets, fusion and other worlds", "5B4FC4", 0, 0.0f, "", "", "The space centre, fusion power, sky gardens, and flights to the Moon and Mars"}};
    return all[std::clamp(age, 0, kAges - 1)];
}

float Ages::progress(int population) const {
    if (last()) return 1.0f;
    const Info& i = info(age);
    return (std::min(1.0f, float(population) / float(i.people)) + std::min(1.0f, knowledge / i.knowledge) + (hasLandmark ? 1.0f : 0.0f)) / 3.0f;
}

void Ages::update(float hours, int population, const BuildingRegistry& buildings) {
    float teaching = 0.0f; hasLandmark = false;
    for (const BuildingInstance& b : buildings.buildings()) {
        if (!b.def || !b.isComplete()) continue;
        if (b.def->service == ServiceKind::Education) teaching += float(b.staffedJobs) * 0.11f + 0.2f;
        if (!last() && b.def->id == info(age).landmark) hasLandmark = true;
    }
    perHour = float(population) * 0.008f + teaching;
    if (!last()) knowledge = std::min(info(age).knowledge, knowledge + perHour * hours);
}

} // namespace cityscape
