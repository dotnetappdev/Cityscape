#include "buildings/mods.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace cityscape::mods {
namespace {
std::vector<std::string> g_folders{"mods"};
Report g_report;

std::string trim(const std::string& s) { const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r"); return a == std::string::npos ? std::string() : s.substr(a, b - a + 1); }
bool isHex(const std::string& s) { return s.size() == 6 && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isxdigit(c); }); }

const char* set(BuildingDef& d, const std::string& key, const std::string& value) {
    std::istringstream in(value);
    const auto number = [&](auto& v, float lo, float hi) -> const char* { float x = 0; if (!(in >> x) || x < lo || x > hi) return "that number is missing or out of range"; v = std::decay_t<decltype(v)>(x); return nullptr; };
    if (key == "name")        { if (value.empty() || value.size() > 40) return "names are 1 to 40 letters"; d.displayName = value; return nullptr; }
    if (key == "about")       { d.description = value.substr(0, 160); return nullptr; }
    if (key == "size")        { int x = 0, z = 0; if (!(in >> x >> z) || x < 1 || z < 1 || x > 12 || z > 12) return "size is two numbers from 1 to 12"; d.sizeX = x; d.sizeZ = z; return nullptr; }
    if (key == "floors")      return number(d.floors, 1, 60);
    if (key == "cost")        return number(d.cost, 0, 1000000);
    if (key == "running")     return number(d.upkeepPerDay, 0, 5000);
    if (key == "homes")       return number(d.residents, 0, 2000);
    if (key == "jobs")        return number(d.jobs, 0, 2000);
    if (key == "level")       return number(d.requiredLevel, 0, 50);
    if (key == "power_makes") return number(d.powerProduced, 0, 5000);
    if (key == "power_needs") return number(d.powerDemand, 0, 5000);
    if (key == "water_makes") return number(d.waterProduced, 0, 5000);
    if (key == "water_needs") return number(d.waterDemand, 0, 5000);
    if (key == "sewage")      return number(d.sewageOutput, 0, 5000);
    if (key == "pollution")   return number(d.pollutionPerDay, 0, 500);
    if (key == "noise")       return number(d.noisePerDay, 0, 500);
    if (key == "nice_to_live_near") return number(d.landValueBonus, -50, 50);
    if (key == "reach")       return number(d.serviceRadius, 0, 80);
    if (key == "service") {
        const std::pair<const char*, ServiceKind> all[] = {{"none", ServiceKind::None}, {"police", ServiceKind::Police}, {"fire", ServiceKind::Fire}, {"health", ServiceKind::Health}, {"education", ServiceKind::Education}, {"leisure", ServiceKind::Leisure}, {"faith", ServiceKind::Faith}};
        for (const auto& [n, k] : all) if (value == n) { d.service = k; return nullptr; }
        return "service is none, police, fire, health, education, leisure or faith";
    }
    if (key == "toolbox") {
        const std::pair<const char*, BuildCategory> all[] = {{"buildings", BuildCategory::Buildings}, {"farming", BuildCategory::Farming}, {"power", BuildCategory::Power}, {"water", BuildCategory::WaterWorks}, {"services", BuildCategory::Services}, {"schools", BuildCategory::Education}, {"parks", BuildCategory::Leisure}, {"transport", BuildCategory::Transport}, {"industry", BuildCategory::Industry}};
        for (const auto& [n, k] : all) if (value == n) { d.category = k; return nullptr; }
        return "toolbox is buildings, farming, power, water, services, schools, parks, transport or industry";
    }
    if (key == "colour")      { if (!isHex(value)) return "colours are six letters or numbers, like C0392B"; d.iconColor = palette::hex(value.c_str()); return nullptr; }
    // The model, a piece at a time.
    const std::pair<const char*, ModPart::Shape> shapes[] = {{"box", ModPart::Shape::Box}, {"cylinder", ModPart::Shape::Cylinder}, {"ball", ModPart::Shape::Ball}, {"roof", ModPart::Shape::Roof}, {"window", ModPart::Shape::Window}, {"light", ModPart::Shape::Light}, {"tree", ModPart::Shape::Tree}, {"stone", ModPart::Shape::Stone}, {"brick", ModPart::Shape::Brick}};
    for (const auto& [n, k] : shapes) if (key == n) {
        ModPart p; p.shape = k; std::string colour;
        if (!(in >> p.at.x >> p.at.y >> p.at.z >> p.size.x >> p.size.y >> p.size.z >> colour) || !isHex(colour)) return "a piece is x y z, then width height depth, then a colour";
        for (float v : {p.at.x, p.at.y, p.at.z}) if (v < -12.0f || v > 40.0f) return "that piece is too far away";
        for (float v : {p.size.x, p.size.y, p.size.z}) if (v <= 0.0f || v > 40.0f) return "a piece has to be bigger than nothing and under 40";
        in >> p.turn; p.colour = palette::hex(colour.c_str());
        if (d.parts.size() >= 400) return "too many pieces: 400 is the most";
        d.parts.push_back(p); return nullptr;
    }
    return "I do not know that word";
}
}

void setFolders(std::vector<std::string> folders) { g_folders = std::move(folders); }
const Report& report() { return g_report; }

std::vector<BuildingDef> load(const std::vector<BuildingDef>& known) {
    g_report = Report{}; std::vector<BuildingDef> out; std::error_code ec; std::vector<fs::path> files;
    for (const std::string& f : g_folders) for (fs::directory_iterator i(fs::u8path(f), ec), end; !ec && i != end; i.increment(ec)) if (i->path().extension() == ".txt") files.push_back(i->path());
    std::sort(files.begin(), files.end());
    for (const fs::path& path : files) {
        std::ifstream in(path); if (!in) continue;
        ++g_report.files; const std::string file = path.filename().u8string(); std::string line; int n = 0; bool open = false, bad = false; BuildingDef d;
        const auto complain = [&](const std::string& why) { if (g_report.problems.size() < 40) g_report.problems.push_back(file + ", line " + std::to_string(n) + ": " + why); };
        const auto close = [&] {
            if (!open) return; open = false;
            if (bad) return;
            if (d.displayName.empty()) { complain("this building has no name"); return; }
            d.xpReward = std::max(10, d.cost / 10); d.isGrowable = false; d.growsIn = ZoneType::None;
            out.push_back(d); ++g_report.added;
        };
        while (std::getline(in, line) && n < 4000) {
            ++n; if (const size_t hash = line.find('#'); hash != std::string::npos) line.resize(hash);
            line = trim(line); if (line.empty()) continue;
            if (line.front() == '[') {
                close(); std::string id = trim(line.substr(1, line.find(']') - 1)); bad = false; d = BuildingDef{}; open = true;
                if (id.empty() || id.size() > 40 || !std::all_of(id.begin(), id.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; })) { complain("ids are letters, numbers and _"); bad = true; continue; }
                d.id = "mod_" + id; d.category = BuildCategory::Buildings; d.archetype = BuildingArchetype::House; d.displayName.clear();
                if (std::any_of(out.begin(), out.end(), [&](const BuildingDef& o) { return o.id == d.id; })) { complain("there is already a building called " + id); bad = true; }
                continue;
            }
            if (!open) { complain("start with the building's id in square brackets"); break; }
            const size_t eq = line.find('='); if (eq == std::string::npos) { complain("expected something = something"); bad = true; continue; }
            const std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
            if (key == "like") {
                const auto it = std::find_if(known.begin(), known.end(), [&](const BuildingDef& k) { return k.id == value; });
                if (it == known.end() || it->isZoneTool || it->isRoadTool || it->isCityTool || it->terrainOp != BuildingDef::TerrainOp::None) { complain("there is no building called " + value + " to copy"); bad = true; continue; }
                const std::string id = d.id, name = d.displayName; d = *it; d.like = it->id; d.id = id; d.displayName = name; continue;
            }
            if (const char* why = set(d, key, value)) { complain(key + ": " + why); bad = true; }
        }
        close();
    }
    return out;
}

} // namespace cityscape::mods
