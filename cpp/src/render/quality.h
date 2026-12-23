// ---------------------------------------------------------------------------
//  How hard the graphics card is worked.
// ---------------------------------------------------------------------------
#pragma once

namespace cityscape {

struct Quality {
    int   level   = 1;                  // 0 low, 1 medium, 2 high, 3 ultra
    float reach   = 1.0f;               // how much further off things keep their detail
    int   samples = 0;                  // edge smoothing in the picture buffer; 0 draws straight to the window
    int   shade   = 0;                  // samples of shading in corners and creases; 0 none
    int   shadows = 4096, near = 0;     // shadow map sizes: the whole view, and a sharp one for close by
    int   overhead = 1024;
    float mirror  = 0.5f;               // size of the picture the water reflects
    float glow    = 0.0f;               // light spilling from bright things
    int   blades  = 0;                  // grass: blades along one side of the patch round the camera
    static Quality of(int level) {
        Quality q; q.level = level;
        if (level <= 0) { q.reach = 0.7f; q.shadows = 2048; q.overhead = 512; }
        if (level == 2) { q.reach = 1.6f; q.samples = 4; q.shade = 10; q.near = 2048; q.glow = 0.6f; q.mirror = 0.75f; q.blades = 300; q.overhead = 1536; }
        if (level >= 3) { q.reach = 2.6f; q.samples = 8; q.shade = 20; q.shadows = 8192; q.near = 4096; q.glow = 0.7f; q.mirror = 1.0f; q.blades = 640; q.overhead = 2048; }
        return q;
    }
};
inline Quality gQuality;

} // namespace cityscape
