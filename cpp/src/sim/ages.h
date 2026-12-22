// ---------------------------------------------------------------------------
//  The ages a city lives through, from huts round a fire to a flag on the
//  Moon. People and schools gather knowledge; with enough of it, enough people
//  and the right landmark, the mayor can take the city into the next age.
// ---------------------------------------------------------------------------
#pragma once

#include <cstdint>
#include <string>

namespace cityscape {

class BuildingRegistry;

enum class Age : uint8_t { Stone = 0, Medieval, Machine, Tech, Space, Count };
inline constexpr int kAges = int(Age::Count);

struct Ages {
    struct Info {
        const char* name; const char* about; const char* colour;
        int people; float knowledge; const char* landmark; const char* landmarkName;   // to leave this age
        const char* opens;                                                               // what arriving in it brings
    };
    static const Info& info(int age);
    static const char* name(int age) { return info(age).name; }

    int32_t age = int(Age::Space);          // cities from before there were ages have everything
    float   knowledge = 0.0f, perHour = 0.0f;
    bool    hasLandmark = false;
    int32_t flags = 0, bases = 0, marsFlags = 0;      // beyond the Earth

    bool last() const { return age >= kAges - 1; }
    bool peopleMet(int population) const { return population >= info(age).people; }
    bool knowledgeMet() const { return knowledge >= info(age).knowledge; }
    bool ready(int population) const { return !last() && peopleMet(population) && knowledgeMet() && hasLandmark; }
    float progress(int population) const;   // 0-1, how near the next age is
    void update(float hours, int population, const BuildingRegistry& buildings);
    void advance() { if (!last()) { ++age; knowledge = 0; hasLandmark = false; } }
};

} // namespace cityscape
