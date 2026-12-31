// ---------------------------------------------------------------------------
//  GLSL 3.30 core shader sources.
//
//  Kept as string literals so a built game is a single executable with no
//  loose data files beside it.
// ---------------------------------------------------------------------------
#pragma once

#include <string>

namespace cityscape::shaders {

// Common vertex stage: everything in the world is flat-shaded vertex-coloured
// geometry, so one vertex shader serves the whole scene.

// The lie of the land: the same sums as math/bend.h.
#define CITYSCAPE_BEND_GLSL "uniform float uBend;\n" \
    "vec4 bend(vec4 p) { if (uBend > 0.5) p.xz += vec2(3.0 * sin(p.z * 0.050 + 0.6 + p.x * 0.012) + 0.80 * sin(p.z * 0.128 - p.x * 0.040 + 2.1), -3.0 * sin(p.x * 0.046 + 1.9 - p.z * 0.010) + 0.80 * sin(p.x * 0.121 + p.z * 0.043 + 4.0)); return p; }\n"

// Depth-only, for filling the shadow map. Position is all that matters, so
// the vertex format is shared with the lit pass and the rest is ignored.
inline constexpr const char* kShadowDepthVS = R"GLSL(
#version 330 core

layout(location = 0) in vec3 aPosition;
layout(location = 3) in vec4 aSurface;

uniform mat4 uLightViewProjection;
uniform mat4 uModel;
out vec4 vSurface;

void main() {
    vSurface = aSurface;
    gl_Position = uLightViewProjection * uModel * vec4(aPosition, 1.0);
}
)GLSL";

inline constexpr const char* kShadowDepthFS = R"GLSL(
#version 330 core
in vec4 vSurface;
void main() {
    // Leaves throw a ragged shadow, not a square one.
    int material = int(vSurface.w * 255.0 + 0.5);
    vec2 p = vSurface.yz * 2.0 - 1.0;
    if (material == 14 && (length(p) > 0.88 || fract(sin(dot(floor(p * 6.0), vec2(127.1, 311.7))) * 43758.5) < 0.30)) discard;
    if (material == 15 && (abs(p.y) > (1.0 - p.x) * 0.5 || fract(vSurface.y * 9.0 - abs(p.y) * 1.4) < 0.25)) discard;
    if (material == 31) {
        int cut = int(vSurface.x * 255.0 + 0.5) / 16;
        if (cut == 3 || cut == 7) { if (abs(fract(vSurface.y * 14.0) - 0.5) > (vSurface.z > 0.72 && cut == 3 ? 0.30 : 0.14)) discard; }
        else if (abs(p.y) > sqrt(max(0.0, 1.0 - p.x * p.x))) discard;
    }
}
)GLSL";

inline constexpr const char* kVertexColorLitVS = R"GLSL(
#version 330 core

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec4 aSurface;   // roughness, metalness, specular, spare

uniform mat4 uViewProjection;
)GLSL" CITYSCAPE_BEND_GLSL R"GLSL(uniform mat4 uModel;
uniform vec4 uSway;            // which way the wind blows, the time, and how hard

out vec3 vNormal;
out vec4 vColor;
out vec4 vSurface;
out vec3 vWorldPos;
out vec2 vTex;
flat out vec4 vWhole;           // the surface again, not blended across a triangle

void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    vWorldPos  = world.xyz;
    // Model transforms are rigid (rotation and uniform scale only), so the
    // normal can ride the same matrix without an inverse-transpose.
    vNormal    = normalize(mat3(uModel) * aNormal);
    vColor     = aColor;
    vSurface   = aSurface; vWhole = aSurface;
    // People carry a place on a photograph where everything else has a colour:
    // two numbers of sixteen bits.
    vec4 b = floor(aColor * 255.0 + 0.5);
    vTex = vec2(b.x + b.y * 256.0, b.z + b.w * 256.0) / 65535.0;
    int whose = int(aSurface.w * 255.0 + 0.5); if (whose >= 21 && whose < 31) vColor = vec4(1.0);
    // Leaves and crops in the wind: all lean with it, and each flutters in its own time.
    if ((whose == 14 || whose == 15 || whose == 31) && uSway.w > 0.0) { float a = uSway.z * (1.6 + uSway.w * 0.5) + world.x * 1.1 + world.z * 0.8, b = uSway.z * 6.5 + world.x * 9.0 + world.y * 13.0; world.xz += uSway.xy * (0.007 + 0.010 * sin(a) + 0.004 * sin(b)) * uSway.w; world.y += sin(b * 1.3) * 0.0018 * uSway.w; }
    gl_Position = uViewProjection * bend(world);
}
)GLSL";

// Shared by the world, water and sky shaders, so what a window or a river
// reflects is the same sky that is behind the hills.
// What a window has to show for itself besides the sky: the roofs and walls over the road,
// as blocks of a likely height, and the street below them.
#define CITYSCAPE_OPPOSITE_GLSL R"GLSL(
// Skin, with eyes, brows and a mouth on it: `q` is from the middle of the head.
vec3 faceOf(vec3 q, vec3 skin) {
    if (q.z < 0.03) return skin; float x = abs(q.x);
    if (abs(x - 0.030) < 0.014 && abs(q.y - 0.012) < 0.0075) return abs(x - 0.030) < 0.006 ? vec3(0.03, 0.02, 0.015) : vec3(0.55);
    if (abs(x - 0.031) < 0.018 && abs(q.y - 0.033) < 0.004) return skin * 0.25;
    if (x < 0.026 && abs(q.y + 0.052) < 0.006) return skin * vec3(0.72, 0.42, 0.42);
    return x < 0.010 && q.y > -0.03 && q.y < 0.005 ? skin * 1.12 : skin;
}
vec3 opposite(vec3 r, vec3 at, vec3 light) {
    float turn = atan(r.x, r.z) * 7.0 + (at.x + at.z) * 0.35, near = floor(turn), far = floor(turn * 1.7 + 31.0); float rise = r.y / max(length(r.xz), 0.05);
    float h1 = 0.03 + 0.34 * hash21(vec2(near, 5.1)) * step(0.22, hash21(vec2(near, 1.7))), h2 = 0.10 + 0.22 * hash21(vec2(far, 8.3)); float soft = 0.012 + fwidth(rise) * 1.5;
    vec3 sky = skyAt(normalize(vec3(r.x, max(r.y, 0.02), r.z)));
    float tone = hash21(vec2(near, 9.0)); vec3 wall = (tone < 0.4 ? vec3(0.30, 0.17, 0.12) : tone < 0.7 ? vec3(0.42, 0.40, 0.36) : vec3(0.22, 0.25, 0.28)) * light;
    vec2 g = fract(vec2(turn * 5.0, rise * 26.0)); float panes = smoothstep(0.25, 0.35, g.x) * smoothstep(0.85, 0.75, g.x) * smoothstep(0.3, 0.4, g.y) * smoothstep(0.9, 0.8, g.y) * (1.0 - smoothstep(0.02, 0.09, fwidth(turn) + fwidth(rise) * 5.0));
    vec3 col = mix(sky, mix(vec3(0.30, 0.32, 0.34) * light, sky, 0.35), smoothstep(h2 + soft, h2 - soft, rise)); col = mix(col, mix(wall, vec3(0.05, 0.06, 0.08) * light, panes * 0.7), smoothstep(h1 + soft, h1 - soft, rise));
    return mix(col, vec3(0.10, 0.10, 0.10) * light, smoothstep(0.0, -0.05, rise));
}
)GLSL"

// The room behind a pane of glass. There is nothing modelled in there: the line
// of sight is followed into a box the size of the room and tested against the
// furniture, in metres, so it shifts properly as the camera moves.
#define CITYSCAPE_ROOM_GLSL R"GLSL(
struct Look { vec3 col; float glow; };       // colour, and how much light it gives of its own
// Nearest face of a box, or a big number.
float hitBox(vec3 ro, vec3 inv, vec3 c, vec3 h, out vec3 n) {
    vec3 a = (c - ro) * inv, k = abs(inv) * h, t0 = a - k, t1 = a + k;
    float near = max(max(t0.x, t0.y), t0.z), far = min(min(t1.x, t1.y), t1.z);
    n = -sign(inv) * step(t0.yzx, t0.xyz) * step(t0.zxy, t0.xyz);
    return near > far || near < 0.0 ? 1e5 : near;
}
float hitEgg(vec3 ro, vec3 rd, vec3 c, vec3 r, out vec3 n) {
    vec3 o = (ro - c) / r, d = rd / r; float a = dot(d, d), b = dot(o, d), k = b * b - a * (dot(o, o) - 1.0);
    n = vec3(0.0, 1.0, 0.0); if (k < 0.0) return 1e5;
    float t = (-b - sqrt(k)) / a; if (t < 0.0) return 1e5;
    n = normalize((o + d * t) / r); return t;
}
vec3 dye(float h) { return h < 0.22 ? vec3(0.62, 0.68, 0.76) : h < 0.40 ? vec3(0.05, 0.08, 0.17) : h < 0.54 ? vec3(0.70, 0.69, 0.66) : h < 0.66 ? vec3(0.30, 0.05, 0.06) : h < 0.78 ? vec3(0.06, 0.17, 0.15) : h < 0.90 ? vec3(0.10, 0.10, 0.11) : vec3(0.42, 0.27, 0.10); }
vec3 skinOf(float h) { return mix(vec3(0.58, 0.34, 0.23), vec3(0.17, 0.085, 0.05), h * h); }
vec3 hairOf(float h) { return h < 0.5 ? vec3(0.018, 0.013, 0.010) : h < 0.8 ? vec3(0.09, 0.045, 0.02) : h < 0.9 ? vec3(0.32, 0.20, 0.08) : vec3(0.33, 0.32, 0.31); }

float tBest; vec3 nBest, wears = vec3(-1.0); float size = 1.0;      // what the next body has on, if it matters, and how big they are
void put(inout Look l, float t, vec3 n, vec3 col, float glow) { if (t < tBest) { tBest = t; nBest = n; l.col = col; l.glow = glow; } }
// A rod with round ends.
float hitRod(vec3 ro, vec3 rd, vec3 a, vec3 b, float r, out vec3 n) {
    vec3 ba = b - a, oa = ro - a; float bb = dot(ba, ba), bd = dot(ba, rd), bo = dot(ba, oa), A = bb - bd * bd, B = bb * dot(rd, oa) - bo * bd, C = bb * dot(oa, oa) - bo * bo - r * r * bb, h = B * B - A * C;
    n = vec3(0.0, 1.0, 0.0); if (h < 0.0) return 1e5; float t = (-B - sqrt(h)) / max(A, 1e-7), y = bo + t * bd;
    if (y <= 0.0 || y >= bb) { vec3 oc = y <= 0.0 ? oa : ro - b; float k = dot(rd, oc); h = k * k - dot(oc, oc) + r * r; if (h < 0.0) return 1e5; t = -k - sqrt(h); }
    if (t < 0.0) return 1e5; vec3 p = oa + rd * t; n = normalize(p - ba * clamp(dot(p, ba) / bb, 0.0, 1.0)); return t;
}
// Somebody. `seat` is how high they sit; a stander passes 0.86. Sitters face away from the glass, standers towards it.
void body(inout Look l, vec3 ro, vec3 rd, vec3 at, float seat, bool sat, float who) {
    ro = (ro - at) / size; vec3 n; float t = hitEgg(ro, rd, vec3(0.0, seat + 0.10, 0.1), vec3(0.42, 1.05, 0.62), n); if (t > 9e4 && dot(ro, ro) > 2.5) return;
    float h2 = hash21(vec2(who, 3.7)), h3 = hash21(vec2(who, 8.1)), f = sat ? 1.0 : -1.0; vec3 wear = wears.x < 0.0 ? dye(h2) : wears, skin = skinOf(h3), hair = hairOf(h3 * 0.7 + h2 * 0.3), legs = wears.x < 0.0 ? (h2 > 0.5 ? vec3(0.035, 0.038, 0.05) : vec3(0.05, 0.08, 0.15)) : wear * 0.85;
    t = hitEgg(ro, rd, vec3(0.0, seat + 0.27, 0.0), vec3(0.165, 0.30, 0.115), n); put(l, t * size, n, wear, 0.0);
    t = hitRod(ro, rd, vec3(-0.125, seat + 0.475, 0.0), vec3(0.125, seat + 0.475, 0.0), 0.068, n); put(l, t * size, n, wear, 0.0);
    t = hitRod(ro, rd, vec3(0.0, seat + 0.50, 0.0), vec3(0.0, seat + 0.63, 0.012 * f), 0.044, n); put(l, t * size, n, skin, 0.0);
    for (float e = -1.0; e < 2.0; e += 2.0) {
        vec3 elbow = sat ? vec3(e * 0.225, seat + 0.22, 0.11) : vec3(e * 0.225, seat + 0.20, 0.02), hand = sat ? vec3(e * 0.13, seat + 0.275, 0.36) : vec3(e * 0.21, seat - 0.045, 0.09 * f);
        t = hitRod(ro, rd, vec3(e * 0.175, seat + 0.47, 0.0), elbow, 0.046, n); put(l, t * size, n, wear, 0.0);
        t = hitRod(ro, rd, elbow, hand, 0.036, n); put(l, t * size, n, h2 > 0.35 ? wear : skin, 0.0);
        t = hitEgg(ro, rd, hand + (sat ? vec3(0.0, 0.0, 0.05) : vec3(0.0, -0.06, 0.0)), sat ? vec3(0.034, 0.022, 0.06) : vec3(0.026, 0.065, 0.040), n); put(l, t * size, n, skin, 0.0);
        vec3 hip = vec3(e * 0.080, seat + 0.05, 0.0), knee = sat ? vec3(e * 0.10, seat + 0.03, 0.40) : vec3(e * 0.088, 0.48, 0.015 * f), foot = sat ? vec3(e * 0.10, 0.10, 0.42) : vec3(e * 0.092, 0.09, 0.0);
        t = hitRod(ro, rd, hip, knee, 0.075, n); put(l, t * size, n, legs, 0.0); t = hitRod(ro, rd, knee, foot, 0.054, n); put(l, t * size, n, legs, 0.0);
        t = hitEgg(ro, rd, foot + vec3(0.0, -0.055, 0.05 * f), vec3(0.045, 0.045, 0.115), n); put(l, t * size, n, vec3(0.025), 0.0);
    }
    // The face: eyes, brows, a nose and a mouth. Hair lies over the top and back, and longer on some.
    vec3 c = vec3(0.0, seat + 0.74, 0.012 * f); t = hitEgg(ro, rd, c, vec3(0.076, 0.112, 0.092), n); vec3 q = ro + rd * t - c, face = skin; float front = q.z * f;
    if (front > 0.03) { vec2 eye = vec2(abs(q.x) - 0.030, q.y - 0.014); face = length(eye * vec2(1.0, 1.5)) < 0.0135 ? (abs(eye.x) < 0.0055 ? vec3(0.02) : vec3(0.62)) : abs(eye.x) < 0.017 && abs(eye.y - 0.021) < 0.004 ? hair : abs(q.x) < 0.021 && abs(q.y + 0.053) < 0.0045 ? skin * vec3(0.72, 0.42, 0.42) : skin; }
    put(l, t * size, n, face, 0.0); t = hitEgg(ro, rd, c + vec3(0.0, -0.014, 0.091 * f), vec3(0.012, 0.022, 0.015), n); put(l, t * size, n, skin, 0.0);
    t = hitEgg(ro, rd, c + vec3(0.0, 0.020, -0.016 * f), vec3(0.085, 0.112, 0.096), n); q = ro + rd * t - c; if (q.z * f < 0.022 - 0.25 * max(0.0, -q.y) || q.y > 0.062) put(l, t * size, n, hair, 0.0);
    if (h2 > 0.52) { t = hitEgg(ro, rd, c + vec3(0.0, -0.055, -0.048 * f), vec3(0.079, 0.125, 0.044), n); put(l, t * size, n, hair * (0.8 + 0.5 * step(0.5, fract((ro + rd * t).x * 70.0))), 0.0); }
}
// kind 1 an office, 2 a home, 3 a shop, 4 a classroom, 5 a hospital ward. x across, y up from the floor, z in from the glass.
Look roomAt(vec3 ro, vec3 rd, float W, float H, float D, int kind, float id, float busy, float t_, out vec3 p, out vec3 n) {
    vec3 inv = 1.0 / (rd + vec3(1e-5) * (vec3(1.0) - abs(sign(rd)))); Look l; l.glow = 0.0; vec3 m; float t;
    float r0 = hash21(vec2(id, 1.3)), r1 = hash21(vec2(id, 2.9)), r2 = hash21(vec2(id, 5.3)), r3 = hash21(vec2(id, 7.7));
    // The six sides, from within.
    vec3 lo = vec3(-W * 0.5, 0.0, -1.0), hi = vec3(W * 0.5, H, D), far = max((lo - ro) * inv, (hi - ro) * inv);
    tBest = min(min(far.x, far.y), far.z); p = ro + rd * tBest;
    vec3 paint = kind == 2 ? mix(vec3(0.62, 0.54, 0.42), vec3(0.46, 0.53, 0.52), r0) * (0.8 + 0.3 * r1) : kind == 3 ? vec3(0.62, 0.60, 0.55) : kind == 4 ? mix(vec3(0.66, 0.62, 0.48), vec3(0.50, 0.60, 0.62), step(0.5, r0)) : kind == 5 ? vec3(0.62, 0.68, 0.68) : mix(vec3(0.60, 0.61, 0.60), vec3(0.42, 0.50, 0.56), step(0.7, r0));
    if (tBest == far.y) {
        nBest = vec3(0.0, -sign(rd.y), 0.0);
        if (rd.y > 0.0) {
            l.col = vec3(0.66);
            if (kind != 2) { vec2 g = abs(fract(vec2(p.x / 2.1 + 0.5, p.z / 1.9)) - 0.5); if (g.x < 0.29 && g.y < 0.075) l.glow = 1.0; l.col *= 1.0 - 0.22 * step(0.485, max(abs(fract(p.x / 0.6) - 0.5), abs(fract(p.z / 0.6) - 0.5))); }
        } else l.col = kind == 5 ? vec3(0.36, 0.42, 0.44) * (0.94 + 0.12 * hash21(floor(p.xz * 1.4))) : kind == 4 ? mix(vec3(0.16, 0.22, 0.30), vec3(0.34, 0.24, 0.14), step(0.5, r2)) * (0.92 + 0.16 * hash21(floor(p.xz * 2.0))) : kind == 1 ? mix(vec3(0.12, 0.14, 0.17), vec3(0.22, 0.20, 0.17), step(0.5, r1)) * (0.9 + 0.2 * hash21(floor(p.xz * 2.0))) : kind == 2 ? vec3(0.26, 0.15, 0.075) * (0.75 + 0.5 * hash21(vec2(floor(p.x * 7.0), floor(p.z * 0.8)))) : vec3(0.42, 0.40, 0.37);
    } else if (tBest == far.z) {
        nBest = vec3(0.0, 0.0, -1.0); l.col = paint;
        if (kind == 1) { if (abs(p.x - (r2 - 0.5) * W * 0.6) < 0.45 && p.y < 2.1) l.col = vec3(0.20, 0.13, 0.08); else if (p.y > 1.1 && p.y < 2.0 && abs(p.x + (r2 - 0.5) * W * 0.7) < 0.7) l.col = r3 > 0.5 ? vec3(0.78) : vec3(0.30, 0.42, 0.55); }
        if (kind == 4) {
            // The board, with the lesson on it, and the class's own paintings either side.
            float x = p.x + 0.2, y = p.y;
            if (abs(x) < 1.55 && y > 0.95 && y < 2.15) { l.col = abs(x) > 1.50 || y < 1.0 || y > 2.10 ? vec3(0.45) : vec3(0.82, 0.84, 0.84); float row = floor((y - 1.05) / 0.17), k = hash21(vec2(row, r1 * 50.0)); if (abs(x) < 1.35 && y > 1.1 && y < 2.03 && fract((y - 1.05) / 0.17) > 0.55 && x < 1.3 - 1.9 * k && hash21(vec2(floor(x * 22.0), row + r2 * 9.0)) > 0.28) l.col = k > 0.7 ? vec3(0.55, 0.08, 0.06) : vec3(0.05, 0.12, 0.36); }
            else if (y > 1.05 && y < 2.0) { vec2 g = vec2(p.x / 0.46, (y - 1.05) / 0.475), c = floor(g), q = abs(fract(g) - 0.5); if (max(q.x, q.y) < 0.40) l.col = max(q.x, q.y) > 0.34 ? vec3(0.80) : mix(vec3(0.75, 0.30, 0.10), mix(vec3(0.12, 0.45, 0.62), vec3(0.80, 0.65, 0.12), step(0.5, hash21(c + r3))), step(0.33, hash21(floor(g * 5.0) + c * 7.0))); }
        }
        if (kind == 5 && p.y > 0.9 && p.y < 1.02) l.col = vec3(0.30, 0.42, 0.50);
        if (kind == 2 && p.y > 1.2 && p.y < 1.9 && abs(p.x - (r2 - 0.5) * 1.6) < 0.5) l.col = mix(vec3(0.5, 0.25, 0.12), vec3(0.12, 0.28, 0.42), step(0.5, hash21(floor(p.xy * 5.0) + r3)));
    } else { nBest = vec3(-sign(rd.x), 0.0, 0.0); l.col = paint * 0.9; }

    if (kind == 1) {
        // Desks in two rows, a screen on each, and whoever is in today sitting at them.
        float across = W > 3.4 ? 1.0 : 0.0;
        for (int row = 0; row < 2; ++row) for (float e = -across; e < 1.5; e += 2.0) {
            float seat = id * 7.0 + float(row) * 3.1 + e, a = hash21(vec2(seat, 11.0)), x = e * W * 0.245, z = 1.55 + 2.25 * float(row);
            t = hitBox(ro, inv, vec3(x, 0.73, z), vec3(0.78, 0.02, 0.38), m); put(l, t, m, vec3(0.50, 0.38, 0.25), 0.0);
            t = hitBox(ro, inv, vec3(x, 0.40, z + 0.34), vec3(0.76, 0.32, 0.012), m); put(l, t, m, vec3(0.33, 0.34, 0.36), 0.0);
            t = hitBox(ro, inv, vec3(x - 0.62, 0.36, z), vec3(0.14, 0.34, 0.33), m); put(l, t, m, vec3(0.24, 0.25, 0.27), 0.0);
            // One screen or two, tilted to nobody.
            float two = step(0.6, a); for (float k = -two; k < two + 0.5; k += 2.0) {
                vec3 c = vec3(x + 0.10 + k * 0.29, 1.06, z + 0.20); t = hitBox(ro, inv, c, vec3(0.27, 0.165, 0.014), m); vec3 q = (ro + rd * t - c) / vec3(0.27, 0.165, 1.0);
                float on = step(0.25, a) * busy, face = step(m.z, -0.5) * step(max(abs(q.x), abs(q.y)), 0.92); vec3 s = vec3(0.012);
                if (face > 0.5 && on > 0.5) { float line = step(0.45, fract(q.y * 6.0)) * step(q.x, hash21(vec2(floor(q.y * 6.0), seat)) * 1.5 - 0.6); s = a > 0.62 ? mix(vec3(0.80, 0.84, 0.90), vec3(0.16, 0.28, 0.55), line) : mix(vec3(0.03, 0.05, 0.09), vec3(0.25, 0.62, 0.60), line); if (q.y > 0.78) s = vec3(0.10, 0.28, 0.62); }
                put(l, t, m, s, face * on * 0.8);
                t = hitBox(ro, inv, c - vec3(0.0, 0.24, 0.0), vec3(0.03, 0.09, 0.03), m); put(l, t, m, vec3(0.05), 0.0);
            }
            t = hitBox(ro, inv, vec3(x + 0.10, 0.757, z - 0.10), vec3(0.21, 0.010, 0.07), m); put(l, t, m, vec3(0.06), 0.0);                              // keyboard
            t = hitBox(ro, inv, vec3(x - 0.55, 0.79, z - 0.05), vec3(0.11, 0.04, 0.15), m); put(l, t, m, vec3(0.75, 0.74, 0.70), 0.0);                       // papers
            vec3 chair = vec3(x + 0.10 + (hash21(vec2(seat, 4.0)) - 0.5) * 0.3, 0.0, z - 0.62);
            t = hitBox(ro, inv, chair + vec3(0.0, 0.74, -0.20), vec3(0.21, 0.25, 0.025), m); put(l, t, m, vec3(0.030, 0.032, 0.036), 0.0);
            t = hitBox(ro, inv, chair + vec3(0.0, 0.46, 0.0), vec3(0.22, 0.035, 0.21), m); put(l, t, m, vec3(0.030, 0.032, 0.036), 0.0);
            t = hitBox(ro, inv, chair + vec3(0.0, 0.22, 0.0), vec3(0.028, 0.22, 0.028), m); put(l, t, m, vec3(0.25), 0.0);
            if (a * 0.999 > 1.0 - 0.80 * busy) body(l, ro, rd, chair + vec3(0.0, 0.0, 0.03 + 0.012 * sin(t_ * 0.9 + a * 40.0)), 0.50, true, seat);
        }
        if (r3 < 0.42 * busy) body(l, ro, rd, vec3((r2 - 0.5) * W * 0.55, 0.0, 2.75 + r1), 0.86, false, id + 9.0);
        if (r1 > 0.45) { t = hitBox(ro, inv, vec3(W * 0.5 - 0.32, 0.20, 0.45), vec3(0.15, 0.20, 0.15), m); put(l, t, m, vec3(0.62), 0.0); for (int i = 0; i < 3; ++i) { float f = float(i); t = hitEgg(ro, rd, vec3(W * 0.5 - 0.32 + 0.10 * sin(f * 2.4), 0.72 + 0.20 * f, 0.45 + 0.08 * cos(f * 2.4)), vec3(0.24 - 0.04 * f, 0.20, 0.22), m); put(l, t, m, vec3(0.04, 0.13, 0.035) * (0.8 + 0.3 * f), 0.0); } }
    } else if (kind == 2) {
        float s = r1 < 0.5 ? -1.0 : 1.0; vec3 cloth = dye(r3) * 0.6 + 0.08;
        t = hitBox(ro, inv, vec3(s * 0.35, 0.24, D - 1.0), vec3(0.95, 0.22, 0.42), m); put(l, t, m, cloth, 0.0);
        t = hitBox(ro, inv, vec3(s * 0.35, 0.56, D - 0.62), vec3(0.95, 0.36, 0.12), m); put(l, t, m, cloth * 0.9, 0.0);
        t = hitBox(ro, inv, vec3(s * 0.35, 0.22, D - 2.1), vec3(0.45, 0.20, 0.25), m); put(l, t, m, vec3(0.20, 0.11, 0.05), 0.0);
        t = hitBox(ro, inv, vec3(-s * (W * 0.5 - 0.28), 0.80, D - 0.4), vec3(0.24, 0.80, 0.30), m); put(l, t, m, mix(vec3(0.24, 0.13, 0.06), dye(hash21(floor((ro + rd * t).yx * vec2(3.2, 14.0)))), 0.5), 0.0);
        vec3 lamp = vec3(s * (W * 0.5 - 0.35), 1.45, D - 0.7); t = hitEgg(ro, rd, lamp, vec3(0.20, 0.17, 0.20), m); put(l, t, m, vec3(0.85, 0.68, 0.42), 0.9); t = hitBox(ro, inv, lamp - vec3(0.0, 0.75, 0.0), vec3(0.02, 0.70, 0.02), m); put(l, t, m, vec3(0.06), 0.0);
        if (r2 < 0.40) body(l, ro, rd, vec3(s * (r3 - 0.2), 0.0, 1.1 + r0), 0.86, false, id); else if (r2 < 0.62) body(l, ro, rd, vec3(s * 0.6, 0.0, D - 1.05), 0.52, false, id);
    } else if (kind == 4) {
        // Two to a table, all facing the board, and whoever is teaching beside it.
        for (int row = 0; row < 2; ++row) for (float e = -1.0; e < 1.5; e += 1.0) {
            float s = id * 5.0 + float(row) * 4.3 + e * 1.7, z = 1.35 + 1.45 * float(row), x = e * 1.95;
            t = hitBox(ro, inv, vec3(x, 0.61, z), vec3(0.62, 0.02, 0.26), m); put(l, t, m, vec3(0.62, 0.50, 0.33), 0.0);
            for (float k = -1.0; k < 2.0; k += 2.0) {
                t = hitBox(ro, inv, vec3(x + k * 0.56, 0.30, z), vec3(0.018, 0.30, 0.22), m); put(l, t, m, vec3(0.28), 0.0);
                float a = hash21(vec2(s, k + 5.0)); t = hitBox(ro, inv, vec3(x + k * 0.30, 0.638, z - 0.02), vec3(0.12, 0.008, 0.09), m); put(l, t, m, a > 0.5 ? vec3(0.80) : mix(vec3(0.60, 0.12, 0.10), vec3(0.10, 0.30, 0.55), step(0.25, a)), 0.0);
                vec3 chair = vec3(x + k * 0.30, 0.0, z - 0.45), paint2 = r1 > 0.5 ? vec3(0.09, 0.22, 0.48) : vec3(0.50, 0.12, 0.09);
                t = hitBox(ro, inv, chair + vec3(0.0, 0.62, -0.15), vec3(0.16, 0.11, 0.014), m); put(l, t, m, paint2, 0.0); t = hitBox(ro, inv, chair + vec3(0.0, 0.38, 0.0), vec3(0.16, 0.014, 0.16), m); put(l, t, m, paint2, 0.0);
                for (float q = -1.0; q < 2.0; q += 2.0) { t = hitBox(ro, inv, chair + vec3(q * 0.14, 0.28, -0.14), vec3(0.010, 0.28, 0.010), m); put(l, t, m, vec3(0.30), 0.0); }
                if (a > 1.0 - 0.86 * busy) { size = 0.76; body(l, ro, rd, chair + vec3(0.0, 0.0, 0.02 + 0.012 * sin(t_ * 0.7 + a * 50.0)), 0.50, true, s + k * 0.31); size = 1.0; }
            }
        }
        t = hitBox(ro, inv, vec3(-2.35, 0.37, D - 0.8), vec3(0.55, 0.37, 0.32), m); put(l, t, m, vec3(0.36, 0.22, 0.11), 0.0);
        if (busy > 0.25) body(l, ro, rd, vec3(1.75 + 0.35 * sin(t_ * 0.11 + id), 0.0, D - 0.85), 0.86, false, id + 3.0);
    } else if (kind == 5) {
        // Two beds with their heads to the wall, a curtain between, a monitor each, and a nurse.
        for (float e = -1.0; e < 1.5; e += 2.0) {
            float s = id * 3.0 + e, a = hash21(vec2(s, 12.0)), x = e * 1.45, z = D - 1.15;
            t = hitBox(ro, inv, vec3(x, 0.46, z), vec3(0.46, 0.05, 1.02), m); put(l, t, m, vec3(0.50, 0.53, 0.55), 0.0);
            t = hitBox(ro, inv, vec3(x, 0.22, z), vec3(0.34, 0.20, 0.70), m); put(l, t, m, vec3(0.26, 0.29, 0.32), 0.0);
            t = hitBox(ro, inv, vec3(x, 0.59, z), vec3(0.43, 0.08, 0.99), m); put(l, t, m, vec3(0.80, 0.82, 0.82), 0.0);
            t = hitBox(ro, inv, vec3(x, 0.68, z - 1.03), vec3(0.45, 0.24, 0.022), m); put(l, t, m, vec3(0.38, 0.25, 0.14), 0.0); t = hitBox(ro, inv, vec3(x, 0.82, D - 0.09), vec3(0.45, 0.38, 0.022), m); put(l, t, m, vec3(0.38, 0.25, 0.14), 0.0);
            t = hitEgg(ro, rd, vec3(x, 0.71, D - 0.42), vec3(0.32, 0.085, 0.20), m); put(l, t, m, vec3(0.86), 0.0);
            vec3 cover = a > 0.5 ? vec3(0.24, 0.44, 0.56) : vec3(0.36, 0.52, 0.44); t = hitBox(ro, inv, vec3(x, 0.655, z - 0.30), vec3(0.45, 0.045, 0.70), m); put(l, t, m, cover, 0.0);
            if (a > 0.22 && busy > 0.5) {                         // somebody in it
                t = hitEgg(ro, rd, vec3(x, 0.70, z - 0.20), vec3(0.23, 0.17, 0.80), m); put(l, t, m, cover, 0.0); t = hitEgg(ro, rd, vec3(x, 0.72, z + 0.42), vec3(0.22, 0.13, 0.24), m); put(l, t, m, vec3(0.62, 0.72, 0.76), 0.0);
                float h = hash21(vec2(s, 8.0)); vec3 c = vec3(x, 0.84, D - 0.44); t = hitEgg(ro, rd, c, vec3(0.085, 0.10, 0.115), m); put(l, t, m, (ro + rd * t).z > c.z + 0.035 || (ro + rd * t).y > c.y + 0.07 ? hairOf(fract(h * 3.0)) : skinOf(h), 0.0);
            }
            vec3 c = vec3(x + 0.72, 1.36, D - 0.36); t = hitBox(ro, inv, c, vec3(0.19, 0.14, 0.05), m); vec2 q = (ro + rd * t - c).xy / vec2(0.19, 0.14); float in_ = step(m.z, -0.5) * step(max(abs(q.x), abs(q.y)), 0.86);
            float beat = fract(q.x * 1.6 - t_ * 0.5), wave = 0.30 + 0.45 * smoothstep(0.08, 0.0, abs(beat - 0.5)) - 0.25 * smoothstep(0.05, 0.0, abs(beat - 0.62));
            vec3 trace = abs(q.y - wave) < 0.09 ? vec3(0.15, 0.95, 0.30) : abs(q.y + 0.42) < 0.07 && a > 0.22 ? vec3(0.15, 0.55, 0.90) : vec3(0.01, 0.03, 0.03); put(l, t, m, in_ > 0.5 ? trace : vec3(0.62), in_ * 0.8);
            t = hitBox(ro, inv, vec3(c.x, 0.62, c.z), vec3(0.018, 0.62, 0.018), m); put(l, t, m, vec3(0.45), 0.0);
            t = hitBox(ro, inv, vec3(x - 0.68, 0.95, D - 0.5), vec3(0.010, 0.95, 0.010), m); put(l, t, m, vec3(0.55), 0.0); t = hitEgg(ro, rd, vec3(x - 0.68, 1.72, D - 0.5), vec3(0.055, 0.12, 0.03), m); put(l, t, m, vec3(0.72, 0.80, 0.84), 0.0);
        }
        t = hitBox(ro, inv, vec3(0.0, 1.30, D - 0.75), vec3(0.025 + 0.012 * sin((ro + rd * tBest).z * 30.0), 1.0, 0.72), m); put(l, t, m, vec3(0.36, 0.58, 0.62), 0.0);
        if (r3 < 0.75 && busy > 0.5) { wears = r2 < 0.65 ? vec3(0.10, 0.30, 0.50) : vec3(0.74, 0.76, 0.76); body(l, ro, rd, vec3((r1 < 0.5 ? -0.55 : 0.62) + 0.10 * sin(t_ * 0.2 + id), 0.0, D - 1.9), 0.86, false, id + 6.0); wears = vec3(-1.0); }
        if (r0 < 0.35 && busy > 0.5) body(l, ro, rd, vec3(r1 < 0.5 ? 2.35 : -2.35, 0.0, D - 1.3), 0.50, false, id + 8.0);
    } else {
        // Shelves of goods down both sides and along the back, a counter, and people looking.
        for (int i = 0; i < 3; ++i) {
            vec3 c = i == 2 ? vec3(0.0, 0.95, D - 0.25) : vec3((i == 0 ? -1.0 : 1.0) * (W * 0.5 - 0.22), 0.95, D * 0.55), h = i == 2 ? vec3(W * 0.42, 0.95, 0.22) : vec3(0.20, 0.95, D * 0.36);
            t = hitBox(ro, inv, c, h, m); vec3 q = ro + rd * t; float a = i == 2 ? q.x : q.z; float shelf = fract(q.y / 0.38), k = hash21(vec2(floor(a / 0.13), floor(q.y / 0.38) + float(i) * 9.0) + r0 * 7.0);
            put(l, t, m, abs(m.y) > 0.5 || shelf < 0.09 ? vec3(0.55, 0.52, 0.47) : shelf > 0.55 + 0.35 * k ? vec3(0.07) : mix(vec3(0.75, 0.18, 0.10), mix(vec3(0.10, 0.34, 0.62), vec3(0.85, 0.66, 0.16), step(0.6, fract(k * 7.0))), step(0.35, k)), 0.0);
        }
        t = hitBox(ro, inv, vec3((r1 - 0.5) * W * 0.3, 0.5, 1.9), vec3(0.62, 0.5, 0.30), m); put(l, t, m, vec3(0.34, 0.21, 0.11), 0.0);
        if (busy > 0.25) { body(l, ro, rd, vec3((r1 - 0.5) * W * 0.3 + 0.1, 0.0, 2.5), 0.86, false, id + 2.0); if (r2 < 0.7) body(l, ro, rd, vec3((r3 - 0.5) * W * 0.5, 0.0, 1.0 + r0 * 0.4), 0.86, false, id + 5.0); }
    }
    p = ro + rd * tBest; n = nBest; return l;
}
)GLSL"

// Halls that run the whole width of a front: a bowling alley, an arcade, a gym or a cinema's
// foyer. x is a place in the street rather than in the pane, so every pane along the front
// looks into the same hall. What repeats is found from where the line of sight reaches it.
#define CITYSCAPE_HALL_GLSL R"GLSL(
// Somebody with their back to the glass, on their feet.
void turned(inout Look l, vec3 ro, vec3 rd, vec3 at, float who) { const vec3 F = vec3(-1.0, 1.0, -1.0); float was = tBest; body(l, ro * F, rd * F, at * F, 0.86, false, who); if (tBest < was) nBest *= F; }
vec3 neonOf(float h) { return h < 0.25 ? vec3(1.0, 0.16, 0.45) : h < 0.5 ? vec3(0.12, 0.50, 1.0) : h < 0.75 ? vec3(1.0, 0.68, 0.08) : vec3(0.15, 0.85, 0.40); }
Look hallAt(vec3 ro, vec3 rd, float H, float D, int sort, float id, float busy, float t_, out vec3 p, out vec3 n) {
    vec3 inv = 1.0 / (rd + vec3(1e-5) * (vec3(1.0) - abs(sign(rd)))); Look l; l.glow = 0.0; l.col = vec3(0.1); vec3 m; float t; float slope = rd.x * inv.z;
    float up = rd.y > 0.0 ? (H - ro.y) * inv.y : -ro.y * inv.y, back = ((rd.z > 0.0 ? D : -1.0) - ro.z) * inv.z; tBest = min(up, back); p = ro + rd * tBest;
    if (tBest == up) {
        nBest = vec3(0.0, -sign(rd.y), 0.0);
        if (rd.y > 0.0) { l.col = sort == 2 ? vec3(0.22) : sort == 3 ? vec3(0.30, 0.20, 0.16) : vec3(0.05, 0.045, 0.09); if (sort < 2) { float q = abs(fract(p.x / 2.4) - 0.5); if (q < 0.03) { l.col = neonOf(fract(floor(p.x / 2.4) * 0.37)); l.glow = 0.8; } } else { vec2 g = abs(fract(p.xz / vec2(2.2, 1.8)) - 0.5); if (sort == 2 ? g.x < 0.30 && g.y < 0.05 : length(g) < 0.07) { l.col = vec3(1.0, 0.92, 0.80); l.glow = 0.9; } } }
        else if (sort == 0) {
            // Carpet, then boards, then the lanes with a gutter either side.
            float x = fract(p.x / 1.76) * 1.76 - 0.88, board = hash21(vec2(floor(p.x / 0.10), floor(p.z / 2.0)));
            if (p.z < 4.4) { vec2 c = floor(p.xz * 5.0); l.col = hash21(c) > 0.93 ? neonOf(hash21(c + 7.0)) * 0.7 : vec3(0.045, 0.035, 0.12); } else if (p.z < 8.0) l.col = vec3(0.50, 0.34, 0.18) * (0.88 + 0.2 * board);
            else { l.col = abs(x) < 0.53 ? vec3(0.66, 0.46, 0.25) * (0.90 + 0.16 * board) : abs(x) < 0.76 ? vec3(0.05, 0.055, 0.07) : vec3(0.08, 0.07, 0.16); if (abs(x) > 0.80) { l.col = neonOf(fract(floor(p.x / 1.76 + 0.5) * 0.25 + 0.1)); l.glow = 0.8; } if (abs(x) < 0.50 && abs(p.z - 10.6 + abs(x) * 0.7) < 0.10 && fract(x / 0.13 + 0.5) < 0.45) l.col = vec3(0.10, 0.05, 0.03); }
        } else if (sort == 1) { vec2 c = floor(p.xz * 4.0); float h = hash21(c); vec2 q = fract(p.xz * 4.0) - 0.5; l.col = h > 0.80 && dot(q, q) < 0.12 ? neonOf(fract(h * 31.0)) * 0.55 : vec3(0.055, 0.04, 0.11); }
        else if (sort == 2) l.col = p.z > 5.0 ? vec3(0.42, 0.27, 0.14) * (0.9 + 0.2 * hash21(vec2(floor(p.x * 6.0), floor(p.z * 0.7)))) : vec3(0.070, 0.074, 0.080) * (0.8 + 0.5 * hash21(floor(p.xz * 30.0)));
        else { vec2 q = abs(fract(p.xz / 0.9) - 0.5); l.col = q.x + q.y < 0.22 ? vec3(0.42, 0.26, 0.07) : vec3(0.26, 0.025, 0.035); }
    } else {
        nBest = vec3(0.0, 0.0, -1.0);
        if (sort == 0) {
            // The pins in the light under the hood, and the picture above them.
            float x = fract(p.x / 1.76) * 1.76 - 0.88, y = p.y;
            if (y < 0.86) { l.col = vec3(0.012); if (abs(x) < 0.53 && y < 0.40) { float row = abs(fract(x / 0.152 + 0.5) - 0.5) * 0.152, w = y < 0.20 ? 0.032 + 0.028 * sin(y * 15.0) : y < 0.28 ? 0.026 : 0.030; if (row < w && y < 0.38) { l.col = abs(y - 0.265) < 0.018 ? vec3(0.75, 0.05, 0.04) : vec3(0.95, 0.94, 0.90); l.glow = 0.8; } } if (y > 0.80) { l.col = vec3(1.0, 0.94, 0.80); l.glow = 0.9; } }
            else { vec2 q = vec2(fract(p.x / 7.04) * 7.04 - 3.52, y - 0.9); float a = atan(q.y, q.x) / 0.1963; l.col = fract(a * 0.5) < 0.5 ? vec3(0.20, 0.07, 0.42) : vec3(0.075, 0.03, 0.20); if (length(q) < 0.65) l.col = vec3(1.0, 0.20, 0.42); if (y > H - 0.35) l.col = vec3(0.10, 0.45, 0.90); l.glow = 0.55; }
        } else if (sort == 1) { l.col = vec3(0.09, 0.05, 0.20); float y = abs(p.y - 2.62); if (y < 0.05) { l.col = neonOf(0.1); l.glow = 0.8; } else if (abs(p.y - 2.80) < 0.035) { l.col = neonOf(0.3); l.glow = 0.8; } }
        else if (sort == 2) { float q = abs(fract(p.x / 1.5) - 0.5); l.col = p.y > 0.5 && p.y < 2.3 ? (q > 0.485 ? vec3(0.15) : vec3(0.30, 0.34, 0.37) * (0.8 + 0.2 * p.y)) : vec3(0.50, 0.17, 0.04); }
        else {
            // Film posters in lit frames, with a door to the screens every so often.
            float c = floor(p.x / 1.5), h = hash21(vec2(c, 4.0)); vec2 q = vec2(abs(fract(p.x / 1.5) - 0.5) * 1.5, p.y); l.col = vec3(0.24, 0.05, 0.06); if (mod(c, 4.0) == 0.0) { if (q.x < 0.62 && q.y < 2.2) l.col = q.x < 0.02 || q.x > 0.56 ? vec3(0.45, 0.30, 0.10) : vec3(0.10, 0.02, 0.02); else if (q.x < 0.5 && q.y < 2.55) { l.col = vec3(1.0, 0.75, 0.30); l.glow = 0.8; } }
            else if (q.x < 0.50 && q.y > 0.75 && q.y < 2.25) { vec2 e = vec2(q.x, q.y - 1.65); l.col = q.x > 0.45 || q.y < 0.80 || q.y > 2.20 ? vec3(0.50, 0.34, 0.12) : length(e) < 0.24 ? vec3(1.0, 0.82, 0.50) : q.y < 1.15 && fract(q.y * 9.0) > 0.5 && q.x < 0.32 ? vec3(0.85) : mix(neonOf(h), vec3(0.10, 0.08, 0.16), 0.35 + 0.4 * (2.2 - q.y)); l.glow = q.x > 0.45 ? 0.0 : 0.6; }
        }
    }
    // The nearest of a row of things `gap` apart whose fronts are at depth z.
    #define ROW(deep_, gap) ((gap) * (floor((ro.x + slope * ((deep_) - ro.z)) / (gap)) + 0.5))
    float side = rd.x < 0.0 ? -1.0 : 1.0;
    if (sort == 0) {
        // Seats, the machines that send the balls back, screens over the lanes, and people.
        t = hitBox(ro, inv, vec3(ro.x, 0.22, 5.0), vec3(90.0, 0.22, 0.26), m); vec3 q = ro + rd * t; float seat = floor(q.x / 0.68); vec3 cloth = mod(seat, 2.0) < 0.5 ? vec3(0.55, 0.05, 0.04) : vec3(0.03, 0.28, 0.30); put(l, t, m, cloth, 0.0);
        t = hitBox(ro, inv, vec3(ro.x, 0.68, 4.76), vec3(90.0, 0.26, 0.05), m); q = ro + rd * t; seat = floor(q.x / 0.68); cloth = mod(seat, 2.0) < 0.5 ? vec3(0.55, 0.05, 0.04) : vec3(0.03, 0.28, 0.30); put(l, t, m, abs(fract(q.x / 0.68) - 0.5) > 0.47 ? vec3(0.02) : cloth, 0.0);
        float x = ROW(6.2, 3.52); for (int i = 0; i < 2; ++i) { t = hitBox(ro, inv, vec3(x, 0.38, 6.4), vec3(0.23, 0.38, 0.8), m); put(l, t, m, vec3(0.50, 0.05, 0.05), 0.0); for (int k = 0; k < 4; ++k) { t = hitEgg(ro, rd, vec3(x + (k % 2 == 0 ? 0.07 : -0.07), 0.86, 5.9 + 0.23 * float(k)), vec3(0.109), m); put(l, t, m, neonOf(fract(float(k) * 0.27 + x)) * 0.6, 0.0); } x += side * 3.52; }
        t = hitBox(ro, inv, vec3(ROW(8.2, 1.76), 2.80, 8.2), vec3(0.72, 0.30, 0.04), m); q = ro + rd * t; { float c = fract(q.x / 1.76) * 1.76 - 0.88, y = q.y - 2.80; bool in_ = abs(c) < 0.68 && abs(y) < 0.26; vec3 s = y > 0.12 ? vec3(0.12, 0.35, 0.80) : vec3(0.03, 0.05, 0.16); if (y < 0.10 && fract(c / 0.136) > 0.12 && hash21(floor(vec2(c / 0.034, y / 0.05)) + floor(q.x / 1.76)) > 0.62) s = vec3(0.95, 0.85, 0.40); put(l, t, m, in_ ? s : vec3(0.02), in_ ? 0.8 : 0.0); }
        for (int i = 0; i < 2; ++i) { float at = ROW(7.2, 1.76) + side * 1.76 * float(i), h = hash21(vec2(floor(at / 1.76), id)); if (h < 0.75 * busy) turned(l, ro, rd, vec3(at + 0.3 * sin(t_ * 0.3 + h * 40.0), 0.0, 7.0 + 0.5 * sin(t_ * 0.5 + h * 60.0)), h * 90.0 + 3.0); at = ROW(5.0, 0.68) + side * 0.68 * float(i); h = hash21(vec2(floor(at / 0.68), id + 5.0)); if (h < 0.38 * busy) body(l, ro, rd, vec3(at, 0.0, 5.02), 0.44, true, h * 70.0 + 9.0); }
        float at = ROW(2.2, 3.1), h = hash21(vec2(floor(at / 3.1), id + 2.0)); if (h < 0.5 * busy) body(l, ro, rd, vec3(at + 1.6 * (h - 0.25), 0.0, 2.0 + h), 0.86, false, h * 50.0);
    } else if (sort == 1) {
        // Rows of machines, each playing to itself or to somebody.
        for (int row = 0; row < 2; ++row) for (int i = 0; i < 2; ++i) {
            float z = 2.7 + 3.0 * float(row), at = ROW(z - 0.3, 1.10) + side * 1.10 * float(i), k = floor(at / 1.10), h = hash21(vec2(k, float(row) * 3.0 + id)); if (h > 0.90) continue; vec3 paint = neonOf(fract(h * 17.0)) * 0.42 + 0.02;
            t = hitBox(ro, inv, vec3(at, 0.46, z + 0.10), vec3(0.36, 0.46, 0.40), m); vec3 q = ro + rd * t - vec3(at, 0.46, z); put(l, t, m, abs(m.z) > 0.5 && abs(q.x) < 0.17 && abs(q.y + 0.10) < 0.20 ? vec3(0.04) : m.y > 0.5 ? (length(vec2(abs(q.x) - 0.16, q.z + 0.18)) < 0.035 ? vec3(0.9, 0.1, 0.1) : vec3(0.05)) : paint, 0.0);
            t = hitBox(ro, inv, vec3(at, 1.42, z + 0.24), vec3(0.36, 0.50, 0.26), m); q = ro + rd * t - vec3(at, 1.42, z); vec3 col = paint; float glow = 0.0;
            if (m.z < -0.5) { if (q.y > 0.27) { if (q.y < 0.46) { col = neonOf(fract(h * 29.0)) * (0.5 + 0.5 * step(0.35, fract(q.x * 7.0 + h * 9.0))); glow = 0.8; } } else if (abs(q.x) < 0.30 && q.y > -0.36 && q.y < 0.20) { vec2 g = floor(vec2(q.x, q.y + (h > 0.5 ? t_ * 0.10 : 0.0)) / 0.045); float b = hash21(g + floor(t_ * 1.5) * (h > 0.7 ? 1.0 : 0.0) + h * 50.0); col = b > 0.80 ? neonOf(fract(b * 23.0)) * 1.2 : q.y < -0.22 ? neonOf(fract(h * 7.0)) * 0.5 : vec3(0.03, 0.05, 0.16) + neonOf(fract(h * 41.0)) * 0.06; glow = 0.8; } else col = vec3(0.02); }
            put(l, t, m, col, glow); float who = hash21(vec2(k, float(row) + id * 3.0)); if (who < 0.42 * busy) turned(l, ro, rd, vec3(at + 0.03 * sin(t_ * 1.7 + who * 50.0), 0.0, z - 0.72), who * 130.0);
        }
        float at = ROW(1.2, 4.3), h = hash21(vec2(floor(at / 4.3), id + 2.0)); if (h < 0.45 * busy) body(l, ro, rd, vec3(at + 2.0 * (h - 0.2), 0.0, 1.0 + h), 0.86, false, h * 50.0);
    } else if (sort == 2) {
        // Running machines along the glass, and weights behind.
        for (int i = 0; i < 2; ++i) {
            float at = ROW(1.3, 1.30) + side * 1.30 * float(i), h = hash21(vec2(floor(at / 1.30), id));
            t = hitBox(ro, inv, vec3(at, 0.10, 1.75), vec3(0.42, 0.10, 0.95), m); put(l, t, m, m.y > 0.5 && abs((ro + rd * t).x - at) < 0.28 ? vec3(0.02) : vec3(0.16), 0.0);
            for (float e = -1.0; e < 2.0; e += 2.0) { t = hitRod(ro, rd, vec3(at + e * 0.38, 0.15, 0.95), vec3(at + e * 0.36, 1.22, 1.05), 0.03, m); put(l, t, m, vec3(0.35), 0.0); t = hitRod(ro, rd, vec3(at + e * 0.36, 1.02, 1.05), vec3(at + e * 0.36, 1.00, 1.65), 0.022, m); put(l, t, m, vec3(0.05), 0.0); }
            t = hitBox(ro, inv, vec3(at, 1.24, 1.03), vec3(0.34, 0.14, 0.03), m); put(l, t, m, vec3(0.045), 0.0);
            if (h < 0.72 * busy) { float beat = t_ * 8.5 + h * 30.0; body(l, ro, rd, vec3(at + 0.02 * sin(beat), 0.20 + 0.055 * abs(sin(beat)), 1.72), 0.86, false, h * 110.0); }
        }
        float at = ROW(5.5, 2.3); t = hitBox(ro, inv, vec3(at, 0.46, 5.7), vec3(0.24, 0.05, 0.62), m); put(l, t, m, vec3(0.35, 0.03, 0.03), 0.0); t = hitBox(ro, inv, vec3(at, 0.20, 5.7), vec3(0.05, 0.20, 0.5), m); put(l, t, m, vec3(0.2), 0.0); t = hitRod(ro, rd, vec3(at - 0.85, 1.05, 6.2), vec3(at + 0.85, 1.05, 6.2), 0.018, m); put(l, t, m, vec3(0.6), 0.0); for (float e = -1.0; e < 2.0; e += 2.0) { t = hitEgg(ro, rd, vec3(at + e * 0.72, 1.05, 6.2), vec3(0.09, 0.23, 0.23), m); put(l, t, m, vec3(0.03), 0.0); t = hitRod(ro, rd, vec3(at + e * 0.45, 0.0, 6.3), vec3(at + e * 0.45, 1.1, 6.3), 0.03, m); put(l, t, m, vec3(0.55, 0.18, 0.04), 0.0); }
        float h = hash21(vec2(floor(at / 2.3), id + 6.0)); if (h < 0.5 * busy) turned(l, ro, rd, vec3(at + 0.7, 0.0, 4.6 + h), h * 60.0);
        t = hitBox(ro, inv, vec3(ro.x, 0.55, D - 0.3), vec3(90.0, 0.35, 0.22), m); vec3 q = ro + rd * t; put(l, t, m, fract(q.y / 0.34) < 0.14 ? vec3(0.30) : length(vec2(fract(q.x / 0.24) - 0.5, (fract(q.y / 0.34) - 0.5) * 1.4)) < 0.36 ? vec3(0.03) : vec3(0.12), 0.0);
    } else {
        // The counter, with the popcorn, and a queue between ropes.
        t = hitBox(ro, inv, vec3(ro.x, 0.52, 5.6), vec3(90.0, 0.52, 0.35), m); vec3 q = ro + rd * t; bool strip = m.z < -0.5 && abs(q.y - 0.86) < 0.03; put(l, t, m, strip ? vec3(1.0, 0.72, 0.30) : m.y > 0.5 ? vec3(0.70, 0.66, 0.58) : abs(fract(q.x / 0.9) - 0.5) > 0.47 ? vec3(0.45, 0.30, 0.10) : vec3(0.36, 0.03, 0.04), strip ? 0.8 : 0.0);
        float at = ROW(5.4, 2.6); t = hitBox(ro, inv, vec3(at, 1.42, 5.6), vec3(0.32, 0.38, 0.25), m); q = ro + rd * t - vec3(at, 1.42, 5.6); put(l, t, m, q.y > 0.24 || max(abs(q.x), abs(q.z)) > 0.29 && abs(q.x) > 0.29 ? vec3(0.60, 0.04, 0.04) : q.y < 0.06 ? vec3(1.0, 0.86, 0.50) * (0.75 + 0.35 * hash21(floor((q.xy + q.z) * 28.0))) : vec3(0.75, 0.50, 0.20), q.y > 0.24 ? 0.0 : 0.8);
        float h = hash21(vec2(floor(at / 2.6), id)); if (busy > 0.3) body(l, ro, rd, vec3(at + 0.8, 0.0, 6.4), 0.86, false, h * 40.0 + 1.0); for (int i = 0; i < 2; ++i) { float k = ROW(3.8, 1.3) + side * 1.3 * float(i), w = hash21(vec2(floor(k / 1.3), id + 3.0)); if (w < 0.55 * busy) turned(l, ro, rd, vec3(k + 0.3 * w, 0.0, 3.4 + 1.6 * w), w * 90.0); k = ROW(2.2, 1.6) + side * 1.6 * float(i); t = hitRod(ro, rd, vec3(k, 0.05, 2.2), vec3(k, 0.95, 2.2), 0.03, m); put(l, t, m, vec3(0.62, 0.42, 0.12), 0.0); t = hitEgg(ro, rd, vec3(k, 0.03, 2.2), vec3(0.17, 0.04, 0.17), m); put(l, t, m, vec3(0.62, 0.42, 0.12), 0.0); }
        t = hitRod(ro, rd, vec3(ro.x - 40.0, 0.82, 2.2), vec3(ro.x + 40.0, 0.82, 2.2), 0.022, m); put(l, t, m, vec3(0.45, 0.02, 0.04), 0.0);
    }
    #undef ROW
    p = ro + rd * tBest; n = nBest; return l;
}
)GLSL"

#define CITYSCAPE_SKY_GLSL R"GLSL(
uniform vec3  uTrueSun;      // towards the sun, up or down
uniform vec3  uMoon;         // towards the moon
uniform float uDay;          // 1 day, 0 night
uniform float uGlow;         // orange at sunrise and sunset
uniform float uOvercast;     // 0 clear, 1 solid cloud
uniform float uSpace;        // 1 on the Moon, 2 on Mars

float hash21(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1, 0)), f.x),
               mix(hash21(i + vec2(0, 1)), hash21(i + vec2(1, 1)), f.x), f.y);
}
float fbm(vec2 p) {
    float s = 0.0, a = 0.5;
    for (int i = 0; i < 4; ++i) { s += a * vnoise(p); p = p * 2.03 + 17.1; a *= 0.5; }
    return s / 0.9375;
}
// The surface of skin at the size of a millimetre: little flat plates with
// grooves between them, and a pore where grooves meet. Height, 0 to 1.
float plates(vec2 p) {
    vec2 c = floor(p), f = p - c; float a = 9.0, b = 9.0;
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) { vec2 g = vec2(x, y), q = g + vec2(hash21(c + g), hash21(c + g + 57.3)) * 0.85 - f; float d = dot(q, q); if (d < a) { b = a; a = d; } else if (d < b) b = d; }
    return clamp((sqrt(b) - sqrt(a)) * 1.9, 0.0, 1.0);
}
float pit(vec2 p, float much) { vec2 c = floor(p), f = p - c; vec2 q = f - 0.25 - 0.5 * vec2(hash21(c + 3.1), hash21(c + 8.7)); return smoothstep(0.24, 0.05, length(q)) * step(1.0 - much, hash21(c + 21.7)); }
float skinHeight(vec2 p, float pores) { return plates(p) * 0.55 + plates(p * 2.3 + 5.0) * 0.22 + vnoise(p * 0.45) * 0.35 - pit(p * 0.62, pores) * 0.75; }
vec3 toLinear(vec3 c) { return pow(c, vec3(2.2)); }
vec3 toGamma(vec3 c)  { return pow(c, vec3(1.0 / 2.2)); }
// Filmic curve, so bright surfaces roll off into white instead of clipping.
vec3 tonemap(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

// Out to the picture. A buffer with room to spare also keeps how much brighter
// than white something is, for the glow round it.
uniform float uSpill;
uniform vec4 uDress[64];    // the main colour of what each of them wears on top; then 1, 2 for a footballer, 3 in a suit or 4 for nothing to be changed, plus how light their hair is
uniform vec4 uCast;         // whole photographed people: where their pictures start, and the lie of their clothes
uniform vec4 uLamps;        // indoors: half the width, the depth and the height of the room, in metres, and how bright its lamps are
uniform float uLampFloor;   // how high the floor is, in the world
vec3 finish(vec3 c) { return toGamma(tonemap(c)) + uSpill * max(c - vec3(1.15), vec3(0.0)) * 0.45; }

// Clear air in a direction, without clouds. Distance fades to this.
vec3 airAt(vec3 d) {
    float up = clamp(d.y, 0.0, 1.0);
    if (uSpace > 1.5) return mix(vec3(0.62, 0.37, 0.24), vec3(0.34, 0.21, 0.16), pow(up, 0.6)) + vec3(0.10, 0.16, 0.24) * pow(max(dot(d, uTrueSun), 0.0), 14.0);
    if (uSpace > 0.5) return vec3(0.0);
    vec3 dayAir   = mix(vec3(0.50, 0.62, 0.74), vec3(0.10, 0.24, 0.55), pow(up, 0.5));
    vec3 nightAir = mix(vec3(0.022, 0.032, 0.062), vec3(0.004, 0.007, 0.020), pow(up, 0.5));
    dayAir = mix(dayAir, vec3(0.44, 0.47, 0.50), uOvercast * 0.85) * (1.0 - 0.3 * uOvercast);
    vec3 air = mix(nightAir, dayAir, uDay);
    float towards = 0.5 + 0.5 * dot(normalize(vec3(d.x, 0.001, d.z)), normalize(vec3(uTrueSun.x, 0.001, uTrueSun.z)));
    float band = uGlow * (1.0 - 0.75 * uOvercast) * exp(-up * 4.5);
    air = mix(air, mix(vec3(0.42, 0.26, 0.30), vec3(1.05, 0.42, 0.12), towards * towards), band * (0.35 + 0.6 * towards * towards));
    return air;
}
// The sky as a mirror or an empty pixel sees it.
vec3 skyAt(vec3 d) {
    vec3 sky = airAt(d);
    if (uSpace > 0.5) return sky;
    float cloud = smoothstep(0.62 - 0.35 * uOvercast, 0.86, fbm(d.xz / max(d.y + 0.22, 0.1) * 1.5));
    vec3 lit = mix(vec3(0.018, 0.024, 0.04), mix(vec3(0.9), vec3(0.42), uOvercast), uDay);
    lit = mix(lit, vec3(0.95, 0.48, 0.28), uGlow * 0.5 * (1.0 - uOvercast));
    sky = mix(sky, lit, cloud * 0.75 * clamp(d.y * 4.0, 0.0, 1.0));
    return sky;
}
)GLSL"

// In two halves: Visual C++ takes no text longer than 65535 bytes in one piece.
inline const std::string kVertexColorLitFSText = std::string(R"GLSL(
#version 330 core
)GLSL" CITYSCAPE_SKY_GLSL CITYSCAPE_OPPOSITE_GLSL CITYSCAPE_ROOM_GLSL CITYSCAPE_HALL_GLSL R"GLSL(

in vec3 vNormal;
in vec4 vColor;
in vec4 vSurface;
flat in vec4 vWhole;
in vec3 vWorldPos;

uniform vec3  uSunDirection;   // points from the surface towards the sun
uniform vec3  uSunColor;
uniform vec3  uSkyColor;       // ambient from above
uniform vec3  uGroundColor;    // bounce from below
uniform float uFogDensity;
uniform vec3  uCameraPos;
// Multiplied over the final colour. Used to draw the placement ghost tinted
// and translucent through the same pipeline as everything else.
uniform vec4  uTint;
uniform vec4  uSkies;            // lying snow, ice, wet, all 0 to 1

uniform mat4      uLightViewProjection;
uniform sampler2DArray uPeople;
uniform sampler2D uDyes;
uniform sampler2DArray uSharp;       // faces, eyes and hair for close up
uniform sampler2DArray uClothLight;  // how light the cloth is, against its surroundings
uniform sampler2DArray uClothFolds;  // which way its creases face
uniform sampler2DArray uStrands;     // hair: how light, and how thick
uniform float     uFine;
uniform vec4      uHeadBox;     // where on a skin the head is
in vec2 vTex;
uniform sampler2D uShadowMap;
uniform sampler2D uNearMap;
uniform mat4      uNearViewProjection;
uniform float     uNearTexel, uNearRange, uNearWidth;     // 0 for no near map
uniform float     uShadowTexel;     // 1 / resolution; 0 disables shadowing
uniform float     uShadowStrength;
uniform float     uExposure;

uniform mat4      uTopViewProjection;   // straight down, for sky occlusion
uniform sampler2D uTopMap;
uniform float     uTopTexel;
uniform float     uTopDepthRange;       // world units covered by 0..1
// The power grid as light: r supplied, g lamplight, b a workplace,
// a height of the ground.
uniform sampler2D uLightMap;
uniform float     uPowered;             // with no map: whether the houses have electricity
uniform vec2      uLightScale;          // world to texture; 0 switches it off
uniform sampler2D uFieldMap;            // r how good, g whether to show it
uniform vec2      uFieldScale;
uniform float     uFieldStrength;       // 0 no map
uniform float     uFieldColoured;       // the map is colours already
uniform float     uFieldSafe;           // orange to blue instead of red to green
uniform float     uGhost;               // 1 fades the town to look underneath
uniform float     uAge;                 // 0 dirt tracks, 1 cobbles, 2 and on tarmac
uniform int       uRoomRays;            // 1 plain, 4 with shadows from the lamps and the sun
uniform float     uRoomTime;            // so people in rooms are not quite still
uniform vec2      uWindowsLit;          // share of rooms with a light on: homes, work

out vec4 FragColor;

// Courses of blocks laid in running bond. Returns x: 1 in the joint, y: a
// random number per block. Fades out before it can shimmer in the distance.
vec2 courses(vec2 uv, vec2 size, float joint, float bond) {
    float row = floor(uv.y / size.y);
    uv.x += row * size.x * bond;
    vec2 cell = floor(uv / size);
    vec2 e = abs(fract(uv / size) - 0.5) * size;      // distance from centre
    vec2 d = size * 0.5 - e;                          // distance to the joint
    float w = max(fwidth(uv.x), fwidth(uv.y));
    float line = 1.0 - smoothstep(joint, joint + w * 1.2, min(d.x, d.y));
    float fade = 1.0 - smoothstep(size.y * 0.16, size.y * 0.42, w);
    return vec2(line * fade, mix(0.5, hash21(cell), fade));
}

// Every surface texture in the game, worked out from world position. Buildings
// only ever turn by right angles, so projecting along the dominant axis works.
vec3 surfaceTexture(int m, vec3 albedo, vec3 p, vec3 n, inout float roughness) {
    if (m == 27) {                                  // a poured concrete sidewalk, scored into squares
        float w = fwidth(p.x) + fwidth(p.z), near = 1.0 - smoothstep(0.02, 0.09, w);
        vec2 g = abs(n.y) > 0.75 ? p.xz / 0.1786 : vec2((p.x + p.z) / 0.1786, 0.5), cell = floor(g), f = abs(fract(g) - 0.5);
        float joint = smoothstep(0.462, 0.482, max(f.x, f.y)) * near;
        vec3 c = albedo * vec3(0.50, 0.485, 0.455) * (0.80 + 0.12 * hash21(cell) + 0.30 * fbm(p.xz * 2.3 + 5.0)) * (0.96 + 0.08 * mix(0.5, vnoise(p.xz * 160.0), near));
        c *= 1.0 - 0.10 * smoothstep(0.80, 0.86, vnoise(p.xz * 19.0));
        return c * (1.0 - 0.42 * joint) * (abs(n.y) > 0.75 ? 1.0 : 0.80);
    }
    if (m == 0 || m == 4 || m == 9 || m >= 18) return albedo;
    // Bricks, blocks, tiles and slabs were laid out for a coarser scale than the city's.
    vec3 an = abs(n), was = p * 1.9;
    // Courses of brick, stone and tile are the size they are in life, or a shade over.
    if (m == 2) p *= uLamps.w > 0.0 ? 4.94 : 4.2; else if (m == 1) p *= 3.7; else if (m == 3) p *= 5.2; else if (m == 13 || m == 17) p *= 1.9; else if (m == 11) p *= 1.8;
    vec2 uv = an.y > 0.75 ? p.xz : (an.x > an.z ? p.zy : p.xy);
    vec2 big = an.y > 0.75 ? was.xz : (an.x > an.z ? was.zy : was.xy); if (m > 3) big = uv; float grime = 0.86 + 0.28 * fbm(big * 1.7);

    if (m == 2) {                                   // brick
        vec2 b = courses(uv, vec2(0.13, 0.044), 0.0035, 0.5);
        // Each firing came out a little different, and rain has run down from the sills.
        float batch = vnoise(big * vec2(2.3, 5.1)), wet = smoothstep(0.52, 0.80, fbm(vec2(big.x * 5.0, big.y * 0.7 + 4.0)));
        vec3 c = albedo * 0.90 * (0.70 + 0.60 * b.y) * grime * (0.90 + 0.20 * batch) * (0.94 + 0.12 * vnoise(uv * 70.0));
        c = mix(c, c * vec3(0.62, 0.58, 0.62), step(0.88, b.y)); c = mix(c, c * vec3(1.15, 0.98, 0.84), step(b.y, 0.16)); c *= 1.0 - 0.18 * wet;
        // From far off there is only the average of brick and mortar.
        return mix(mix(c, vec3(0.42, 0.39, 0.34) * grime, 0.07), vec3(0.42, 0.39, 0.34) * grime, b.x * 0.62);
    }
    if (m == 1) {                                   // dressed stone, concrete
        vec2 b = courses(uv, vec2(0.30, 0.131), 0.004, 0.5);
        vec3 c = albedo * 1.14 * (0.90 + 0.20 * b.y) * grime * (0.93 + 0.14 * vnoise(uv * 60.0)) * (1.0 - 0.16 * smoothstep(0.50, 0.80, fbm(vec2(big.x * 6.0, big.y * 0.6))));
        return c * (1.0 - 0.26 * b.x);
    }
    if (m == 3) {                                   // roof tiles, following the slope
        vec2 r = an.y > 0.98 ? p.xz : (an.x > an.z ? p.zy : p.xy);
        r.y /= max(sqrt(1.0 - n.y * n.y), 0.25);
        vec2 size = vec2(0.11, 0.105);
        vec2 b = courses(r, size, 0.004, 0.5);
        float lap = fract(r.y / size.y);
        float w = fwidth(r.y) / size.y;
        float lapShade = mix(1.0, 0.72 + 0.42 * lap, 1.0 - smoothstep(0.3, 0.9, w));
        vec3 c = albedo * (0.74 + 0.52 * b.y) * lapShade * grime * (1.0 - 0.45 * b.x) * (0.88 + 0.24 * vnoise(big * vec2(1.4, 2.6)));
        // Lichen and moss, thickest where it stays damp.
        c = mix(c, vec3(0.135, 0.140, 0.085), smoothstep(0.66, 0.82, fbm(big * 2.6 + 11.0)) * 0.34); return mix(c, c * vec3(1.35, 1.3, 1.15), step(0.94, b.y) * 0.5);
    }
    if (m == 5 || m == 12) {                        // tarmac, and the paint on it
        float w = fwidth(p.x) + fwidth(p.z);
        if (uAge < 0.5) {                           // trodden earth, wheel ruts and stones
            float n1 = fbm(p.xz * 1.3), n2 = fbm(p.xz * 5.0 + 9.0);
            vec3 earth = mix(vec3(0.185, 0.125, 0.070), vec3(0.290, 0.215, 0.130), n1) * (0.72 + 0.5 * n2);
            vec2 pc = floor(p.xz * 30.0); float pebble = step(0.88, hash21(pc)) * (1.0 - smoothstep(0.16, 0.30, length(fract(p.xz * 30.0) - 0.5 - 0.3 * (vec2(hash21(pc + 2.0), hash21(pc + 6.0)) - 0.5)))) * (1.0 - smoothstep(0.02, 0.09, w));
            earth = mix(earth, vec3(0.27, 0.24, 0.19), pebble * 0.6);
            roughness = 0.97;
            return mix(earth, vec3(0.075, 0.120, 0.030), smoothstep(0.60, 0.74, vnoise(p.xz * 2.7 + 40.0)) * 0.55);
        }
        if (uAge < 1.5) {                           // cobbles, each a little different
            vec2 q = p.xz * 9.0, cell = floor(q); float d1 = 9.0, d2 = 9.0; vec2 who = cell;
            for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) { vec2 g = cell + vec2(i, j); vec2 o = g + 0.5 + 0.36 * (vec2(hash21(g), hash21(g + 19.0)) - 0.5) - q; float d = dot(o, o); if (d < d1) { d2 = d1; d1 = d; who = g; } else if (d < d2) d2 = d; }
            float gap = smoothstep(0.02, 0.16, sqrt(d2) - sqrt(d1)), far = smoothstep(0.03, 0.12, w);
            vec3 cob = mix(vec3(0.150, 0.140, 0.125), vec3(0.265, 0.245, 0.215), mix(hash21(who + 3.0), 0.5, far)) * (0.8 + 0.35 * fbm(p.xz * 1.7));
            return mix(vec3(0.070, 0.058, 0.042), cob * (1.0 - 0.25 * d1), mix(gap, 0.8, far));
        }
        float near = 1.0 - smoothstep(0.02, 0.10, w);
        float close = 1.0 - smoothstep(0.004, 0.016, w);
        float grain = mix(1.0, 0.90 + 0.20 * vnoise(p.xz * 74.0), near) * mix(1.0, 0.82 + 0.36 * hash21(floor(p.xz * 260.0)), close);
        float age = fbm(p.xz * 0.23 + 31.0);
        // Most streets are in good repair. Only the odd stretch is overdue.
        float old = smoothstep(0.66, 0.74, vnoise(p.xz * 0.055 + 7.0));
        vec3 road = albedo;
        if (m == 12) road = vec3(0.050, 0.053, 0.058);
        road *= grain * mix(0.93 + 0.14 * fbm(p.xz * 0.9), 0.80 + 0.42 * fbm(p.xz * 2.7), old);
        // Bleached and polished where the wheels run, dark with oil between.
        road = mix(road, road * 1.45 + 0.010, smoothstep(0.45, 0.75, age) * mix(0.18, 0.6, old));
        // Squares dug up for pipes and filled with newer tar.
        vec2 cell = floor(p.xz / vec2(1.7, 1.3)), in_ = fract(p.xz / vec2(1.7, 1.3));
        float dug = step(mix(0.975, 0.82, old), hash21(cell + 5.0));
        vec2 lo = vec2(0.14 + 0.2 * hash21(cell), 0.16 + 0.2 * hash21(cell + 9.0)), hi = lo + vec2(0.22 + 0.25 * hash21(cell + 3.0), 0.18 + 0.2 * hash21(cell + 7.0));
        vec2 q = in_ + (vnoise(p.xz * 14.0) - 0.5) * 0.025;
        float inside = step(lo.x, q.x) * step(q.x, hi.x) * step(lo.y, q.y) * step(q.y, hi.y);
        vec2 b = min(abs(q - lo), abs(q - hi));
        float seam = inside * (1.0 - smoothstep(0.004, 0.020, min(b.x, b.y)));
        road = mix(road, vec3(0.026, 0.027, 0.030) * grain, dug * inside * mix(0.35, 0.7, old));
        road = mix(road, vec3(0.010), dug * seam * mix(0.35, 0.8, old));
        // Cracks: the lines where two noises agree, only in old tarmac.
        float c1 = abs(vnoise(p.xz * 3.1 + vnoise(p.xz * 9.0) * 0.8) - 0.5);
        float c2 = abs(vnoise(p.xz * 6.7 + 13.0 + vnoise(p.xz * 17.0) * 0.6) - 0.5);
        float crack = (1.0 - smoothstep(0.006, 0.020 + w, c1)) + 0.7 * (1.0 - smoothstep(0.005, 0.016 + w, c2)) * smoothstep(0.55, 0.7, age);
        crack *= smoothstep(0.42, 0.62, age + 0.25 * vnoise(p.xz * 1.1)) * (1.0 - smoothstep(0.03, 0.12, w)) * old;
        road = mix(road, vec3(0.009, 0.009, 0.010), clamp(crack, 0.0, 1.0) * 0.8);
        // Oil and drips.
        float oil = smoothstep(0.70, 0.80, vnoise(p.xz * 2.3 + 71.0)) * smoothstep(0.35, 0.6, vnoise(p.xz * 11.0));
        oil *= mix(0.12, 1.0, old);
        road = mix(road, vec3(0.014, 0.014, 0.017), oil * 0.55);
        roughness = mix(roughness, 0.45, oil * 0.6);
        if (m == 5) return road;
        // Paint, flaked and rubbed through to the tarmac.
        float worn = fbm(p.xz * 9.0) * 0.6 + vnoise(p.xz * 41.0) * 0.4;
        float left = smoothstep(0.30, 0.46, worn + mix(0.40, 0.22, old) - smoothstep(0.4, 0.75, age) * 0.30 * old) * (1.0 - clamp(crack, 0.0, 1.0));
        return mix(road, albedo * (0.62 + 0.25 * fbm(p.xz * 5.0)), left * 0.92);
    }
    if (m == 11 && uAge < 0.5) {                    // the grassy edge of a track
        vec3 verge = mix(vec3(0.225, 0.165, 0.095), vec3(0.095, 0.140, 0.040), smoothstep(0.38, 0.58, fbm(p.xz * 2.1)));
        return verge * (0.75 + 0.45 * fbm(p.xz * 6.0));
    }
    if (m == 11) {                                  // flagstones and kerbs
        vec2 g = an.y > 0.75 ? p.xz : vec2(p.x + p.z, p.y * 0.0);
        vec2 b = courses(g, an.y > 0.75 ? vec2(0.20, 0.13) : vec2(0.33, 9.0), 0.004, 0.5);
        float dirt = fbm(p.xz * 1.9 + 3.0);
        vec3 c = albedo * (0.60 + 0.34 * b.y) * (0.72 + 0.50 * dirt);
        // Broken slabs, moss in the joints, gum and grime.
        float broken = 1.0 - smoothstep(0.006, 0.022, abs(vnoise(p.xz * 5.3 + b.y * 9.0) - 0.5));
        c *= 1.0 - 0.40 * broken * step(0.95, b.y);
        vec3 joint = mix(vec3(0.060, 0.055, 0.045), vec3(0.045, 0.070, 0.022), smoothstep(0.45, 0.65, dirt));
        c = mix(c, joint, b.x * 0.85);
        c *= 1.0 - 0.35 * smoothstep(0.72, 0.80, vnoise(p.xz * 23.0)) * step(0.75, an.y);
        if (an.y <= 0.75) c *= 0.72;                 // kerb faces catch the splash
        return c;
    }
    if (m == 17) {                                  // thatch: straw combed down the slope, in thick courses
        float across = an.x > an.z ? p.z : p.x, down = p.y; float w = fwidth(across) + fwidth(down), near = 1.0 - smoothstep(0.01, 0.06, w);
        float strand = vnoise(vec2(across * 95.0 + vnoise(p.xy * 6.0) * 3.0, down * 7.0)), clump = vnoise(vec2(across * 17.0, down * 3.0 + 4.0));
        float course = fract(down / 0.24 + 0.10 * vnoise(vec2(across * 9.0, 2.0)));
        vec3 c = albedo * (0.70 + 0.42 * mix(0.5, strand, near) + 0.26 * clump) * (0.80 + 0.28 * smoothstep(0.0, 0.30, course)) * grime;
        return mix(c, c * vec3(0.72, 0.86, 0.55), smoothstep(0.60, 0.78, fbm(p.xz * 1.6 + 5.0)) * 0.55);
    }
    if (m == 16) {                                  // dust that has never been swept
        float w = fwidth(p.x) + fwidth(p.z), near = 1.0 - smoothstep(0.03, 0.25, w);
        vec3 c = albedo * (0.78 + 0.40 * fbm(p.xz * 0.8)) * (0.86 + 0.28 * mix(0.5, vnoise(p.xz * 23.0), near));
        for (int k = 0; k < 2; ++k) {               // pits too small to model
            float s = k == 0 ? 1.7 : 5.3; vec2 q = p.xz * s + float(k) * 7.0, cell = floor(q); vec2 o = fract(q) - 0.5 - 0.4 * (vec2(hash21(cell), hash21(cell + 4.0)) - 0.5); float r = 0.10 + 0.22 * hash21(cell + 2.0), d = length(o) / r;
            float side = dot(o / r, normalize(uTrueSun.xz)); if (hash21(cell + 6.0) > 0.45) c *= 1.0 + near * 0.55 * (d < 1.0 ? side * d : -side * max(0.0, 1.0 - (d - 1.0) * 2.5) * 0.45);
        }
        return c * mix(1.0, 0.75 + 0.5 * hash21(floor(p.xz * 90.0)), near * 0.35);
    }
    if (m == 13) {                                  // concrete that has stood in the rain
        float along = an.x > an.z ? p.z : p.x;
        float streak = smoothstep(0.42, 0.78, fbm(vec2(along * 7.0, p.y * 0.8 + 3.0)));
        float broad = fbm(uv * 1.3 + 8.0);
        vec3 c = albedo * (0.60 + 0.40 * broad) * (0.92 + 0.16 * vnoise(uv * 55.0));
        if (uAge < 1.5) c *= mix(vec3(0.80, 0.70, 0.56), vec3(0.50, 0.55, 0.34), smoothstep(0.45, 0.65, fbm(uv * 2.6)));      // dry stone and moss, before concrete
        c = mix(c, vec3(0.045, 0.043, 0.036), streak * 0.55 * step(an.y, 0.75));      // black runs
        c = mix(c, vec3(0.19, 0.095, 0.040), smoothstep(0.74, 0.84, fbm(vec2(along * 3.1 + 40.0, p.y * 0.5))) * 0.45 * step(an.y, 0.75));   // rust
        c = mix(c, vec3(0.060, 0.080, 0.030), smoothstep(0.55, 0.75, fbm(uv * 2.6 + 21.0)) * 0.40);   // moss
        float crack = 1.0 - smoothstep(0.005, 0.02 + fwidth(uv.x), abs(vnoise(uv * 2.4 + vnoise(uv * 8.0)) - 0.5));
        c *= 1.0 - 0.5 * crack * smoothstep(0.5, 0.65, broad);
        float shutter = 1.0 - smoothstep(0.004, 0.012 + fwidth(along), abs(fract(along) - 0.5) - 0.488);
        return c * (1.0 - 0.0 * shutter);
    }
    if (m == 6) {                                   // turf, soil, sand, snow
        float w     = fwidth(p.x) + fwidth(p.z);
        float broad = fbm(p.xz * 0.11 + 3.0);        // fields' width: lush to dry
        float mid   = fbm(p.xz * 0.8 + 9.0);
        float tuft  = mix(fbm(p.xz * 6.5), 0.5, smoothstep(0.06, 0.3, w));
        float blade = mix(vnoise(p.xz * vec2(58.0, 37.0)) * 0.6 + vnoise(p.zx * vec2(83.0, 49.0)) * 0.4,
                          0.5, smoothstep(0.015, 0.07, w));
        float isGreen = smoothstep(0.0, 0.05, albedo.g - max(albedo.r, albedo.b) * 0.96);
        // Tufts shade their own roots, which is most of what makes turf look
        // deep instead of painted.
        vec3 c = albedo * (0.62 + 0.42 * tuft + 0.36 * (blade - 0.2));
        vec3 dry  = vec3(0.150, 0.128, 0.052), lush = vec3(0.036, 0.066, 0.018), bare = vec3(0.105, 0.080, 0.050);
        float dryness = smoothstep(0.40, 0.72, broad * 0.65 + mid * 0.35);
        vec3 turf = mix(lush, dry, dryness * 0.8) * (0.55 + 0.6 * tuft + 0.45 * (blade - 0.2));
        turf = mix(turf, bare * (0.7 + 0.5 * tuft), smoothstep(0.66, 0.80, mid) * 0.6);
        c = mix(c, turf, isGreen * 0.85);
        // Steep ground sheds its soil and shows the rock.
        float cliff = smoothstep(0.66, 0.46, n.y);
        float strata = 0.75 + 0.5 * vnoise(vec2(p.y * 5.0, (p.x + p.z) * 0.7));
        return mix(c, vec3(0.17, 0.15, 0.13) * strata * (0.7 + 0.6 * mid), cliff);
    }
    if (m == 7) {                                   // render: stains run downward
        float streak = fbm(vec2(uv.x * 9.0, uv.y * 0.9));
        return albedo * (0.86 + 0.2 * streak) * (0.97 + 0.06 * vnoise(uv * 80.0));
    }
    if (m == 10) {                                  // leaves: clumps with dark between
        float w = fwidth(p.x) + fwidth(p.y) + fwidth(p.z);
        float clump = fbm(uv * 3.4 + p.y);
        float leaf  = mix(vnoise(uv * 19.0) * 0.6 + vnoise(uv.yx * 34.0) * 0.4, 0.5, smoothstep(0.03, 0.16, w));
        return albedo * (0.40 + 0.75 * clump + 0.55 * (leaf - 0.3)) * mix(vec3(1.0), vec3(1.25, 1.08, 0.7), clump * clump * 0.5);
    }
    // roofing felt: strips, patches and standing damp
    float seam = 1.0 - smoothstep(0.01, 0.02 + fwidth(p.x), abs(fract(p.x / 0.6) - 0.5) * 0.6);
    return albedo * (0.72 + 0.5 * fbm(p.xz * 2.2)) * (1.0 - 0.25 * seam);
}

// How much open sky this point has above it, from a height map taken looking
// straight down. This is what sits buildings on the ground.
float skyVisibility(vec3 worldPos, vec3 n) {
    if (uTopTexel <= 0.0) return 1.0;
    vec3 start = worldPos + n * 0.06;
    vec4 clip = uTopViewProjection * vec4(start, 1.0);
    vec3 q = clip.xyz * 0.5 + 0.5;
    if (any(lessThan(q.xy, vec2(0.02))) || any(greaterThan(q.xy, vec2(0.98)))) return 1.0;
    float spin = hash21(gl_FragCoord.xy) * 6.2831853;
    float occluded = 0.0;
    for (int i = 0; i < 16; ++i) {
        float t = (float(i) + 0.5) / 16.0;
        float r = 1.5 * t;                           // world units
        float a = spin + float(i) * 2.399963;
        vec2 dir = vec2(cos(a), sin(a));
        vec4 c2 = uTopViewProjection * vec4(start + vec3(dir.x, 0.0, dir.y) * r, 1.0);
        float top = texture(uTopMap, c2.xy * 0.5 + 0.5).r;
        float rise = (q.z - top) * uTopDepthRange;   // how far it stands above us
        occluded += clamp(rise / (r + 0.12) - 0.08, 0.0, 1.0);
    }
    return clamp(1.0 - occluded / 16.0 * 0.95, 0.12, 1.0);
}

// How much sun reaches this point: 1 full, 0 fully shadowed.
float sunVisibility(vec3 worldPos, float ndl) {
    if (uShadowTexel <= 0.0) return 1.0;

    vec4 lightClip = uLightViewProjection * vec4(worldPos, 1.0);
    vec3 proj = lightClip.xyz / lightClip.w * 0.5 + 0.5;

    // Outside the fitted box, or behind the light, there is nothing to test
    // against, so treat it as lit rather than as a hard dark edge.
    if (proj.z > 1.0 ||
        proj.x < 0.0 || proj.x > 1.0 ||
        proj.y < 0.0 || proj.y > 1.0) return 1.0;

    // Slope scaled: a surface nearly edge-on to the sun needs more room
    // before it stops shadowing itself.
    float bias = clamp(0.0016 * tan(acos(clamp(ndl, 0.0, 1.0))), 0.0005, 0.006);

    if (uNearTexel > 0.0) {
        // Close by there is a second, much finer map, and shadows that are crisp
        // where something touches the ground and soften with distance from it.
        vec3 q = (uNearViewProjection * vec4(worldPos, 1.0)).xyz * 0.5 + 0.5; vec2 edge = min(q.xy, 1.0 - q.xy); float inside = smoothstep(0.0, 0.05, min(edge.x, edge.y));
        if (inside > 0.0 && q.z < 1.0) {
            float slope = clamp(tan(acos(clamp(ndl, 0.0, 1.0))), 0.0, 6.0), fine = clamp(uNearWidth / 9.0, 0.06, 1.0), hold = (0.004 * max(fine, 0.10) + 0.010 * slope * max(fine, 0.5)) / uNearRange, spin = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2831853, sum = 0.0, count = 0.0, perWorld = 1.0 / uNearWidth;
            for (int i = 0; i < 8; ++i) { float a = spin + float(i) * 2.399963, r = sqrt((float(i) + 0.5) / 8.0) * max(0.12 * mix(0.30, 1.0, fine) * perWorld, uNearTexel * 2.0), d = texture(uNearMap, q.xy + vec2(cos(a), sin(a)) * r).r; if (d < q.z - hold) { sum += d; count += 1.0; } }
            float sunHere = 1.0;
            if (count > 0.0) {
                float wide = clamp((q.z - sum / count) * uNearRange * 0.045, 0.004 * mix(0.35, 1.0, fine), 0.13) * perWorld; wide = max(wide, uNearTexel * 1.3); sunHere = 0.0;
                for (int i = 0; i < 24; ++i) { float a = spin + float(i) * 2.399963; sunHere += (q.z - hold * (1.0 + wide * uNearWidth * 12.0 / max(fine, 0.25))) <= texture(uNearMap, q.xy + vec2(cos(a), sin(a)) * sqrt((float(i) + 0.5) / 24.0) * wide).r ? 1.0 : 0.0; }
                sunHere /= 24.0;
            }
            if (inside >= 1.0) return sunHere;
            float far = 0.0; for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) far += (proj.z - bias) <= texture(uShadowMap, proj.xy + vec2(float(x), float(y)) * uShadowTexel).r ? 1.0 : 0.0;
            return mix(far / 9.0, sunHere, inside);
        }
    }

    // Three by three, which is enough to take the stair-stepping off an edge
    // at this scale.
    float lit = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            float closest = texture(uShadowMap,
                                    proj.xy + vec2(float(x), float(y)) * uShadowTexel).r;
            lit += (proj.z - bias) <= closest ? 1.0 : 0.0;
        }
    }
    return lit / 9.0;
}

)GLSL") + R"GLSL(
float distributionGGX(float ndh, float roughness) {
    float a  = roughness * roughness;
    float a2 = a * a;
    float d  = ndh * ndh * (a2 - 1.0) + 1.0;
    return a2 / max(3.14159265 * d * d, 1e-5);
}

float geometrySmith(float ndv, float ndl, float roughness) {
    float k = (roughness + 1.0) * (roughness + 1.0) / 8.0;
    float gv = ndv / (ndv * (1.0 - k) + k);
    float gl = ndl / (ndl * (1.0 - k) + k);
    return gv * gl;
}

void main() {
    vec3 n = normalize(vNormal);
    vec3 v = normalize(uCameraPos - vWorldPos);
    vec3 l = normalize(uSunDirection);

    float roughness = max(vSurface.x, 0.045);
    float metalness = vSurface.y;
    float specular  = vSurface.z;
    int person = int(vSurface.w * 255.0 + 0.5); if (person == 27 || person > 30) person = 0;      // that one is a sidewalk
    // Glass with a room behind it says where on the pane this is in place of how rough and how metal.
    bool pane = person == 28; vec2 onPane = vSurface.xy; float paneUp = 0.0, paneWide = 0.0, pixel = 0.0;
    { vec2 du = vec2(dFdx(onPane.x), dFdy(onPane.x)), dv = vec2(dFdx(onPane.y), dFdy(onPane.y)); vec3 px = dFdx(vWorldPos), py = dFdy(vWorldPos);
      float det = du.x * dv.y - du.y * dv.x; paneWide = length(px * dv.y - py * dv.x) / max(abs(det), 1e-12); paneUp = length(py * du.x - px * du.y) / max(abs(det), 1e-12); pixel = length(px) + length(py); }
    if (int(vSurface.w * 255.0 + 0.5) == 37) { roughness = 0.11; metalness = 0.0; specular = 0.59; }
    if (pane) { person = 0; roughness = 0.11; metalness = 0.0; specular = 0.59; }
    vec3 worn = vec3(0.0), strand = vec3(0.0); float thin = 0.0, shut = 1.0, shine = 0.0; vec3 under = n;
    int hairs = person == 25 ? 1 : person == 26 ? 2 : person == 29 ? 3 : 0; if (hairs > 0) person = 23;      // thin layers over the hair, and loose locks
    float wet = 0.0;
    if (person == 30) {
        // Somebody photographed whole. Their pictures are as they are; all that is left to say is how each part shines.
        int which = int(vWhole.x * 255.0 + 0.5), dress = which / 64, dyed = int(vWhole.y * 255.0 + 0.5) % 10; which -= dress * 64; int kind = 1, first = int(uCast.x) + which * 4; vec2 at = vTex, dx = dFdx(vTex), dy = dFdy(vTex); vec4 photo;
        // 0 hair and hats, 10 the head, 20 cloth, 30 bare arms and legs: a corner can be part way between the last two.
        // Those last two are 40 and 50 below the waist, and the units say which colour the hair is.
        float part = vSurface.y * 255.0 - 200.0 - float(dyed); bool below = part > 35.0; float bare = clamp((part - (below ? 40.0 : 20.0)) * 0.1, 0.0, 1.0); if (part < 5.0) kind = 2; else if (part < 15.0) kind = 0;
        // The middle of the face has a sharper picture of its own.
        if (kind == 0 && at.x > 0.254 && at.x < 0.746 && at.y > 0.054 && at.y < 0.546) photo = textureGrad(uSharp, vec3((at - vec2(0.25, 0.05)) * 2.0, float(first + 3)), dx * 2.0, dy * 2.0);
        else photo = textureGrad(uSharp, vec3(at, float(first + kind)), dx, dy);
        if (kind == 2) { float grain = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); if (photo.a < 0.25 + 0.4 * grain) discard; photo.rgb /= max(photo.a, 0.2); if (!(dot(n, n) > 0.5)) n = v; n = normalize(n + v * max(0.0, 0.35 - dot(n, v))); }
        worn = toLinear(photo.rgb); shut = max(vSurface.z, 0.12); under = n; metalness = 0.0;
        // Skin is redder than it is anything else, and never very dark or grey: this tells it from hair and eyebrows.
        float bright = max(worn.r, 0.001), warm = (worn.r - worn.b) / bright, flesh = kind == 1 ? bare : kind == 0 ? smoothstep(0.42, 0.60, warm) * smoothstep(0.05, 0.14, worn.r) : 0.0;
        const vec3 kGrey = vec3(0.30, 0.59, 0.11); float light = dot(worn, kGrey); vec4 key = uDress[which];
        if (kind == 1 && dress > 0) {
            vec3 usually = worn / max(worn.r + worn.g + worn.b, 0.01); bare = max(bare, below ? 1.0 - smoothstep(0.07, 0.13, length(usually - vec3(0.57, 0.27, 0.16))) : 0.0);
            if (key.w >= 4.0) {
            } else if (key.w >= 3.0) {
                vec3 to = dress == 1 ? vec3(0.030, 0.040, 0.072) : dress == 2 ? vec3(0.125, 0.128, 0.135) : vec3(0.062, 0.048, 0.038); float usual = max(dot(key.rgb, kGrey), 0.008);
                worn = mix(worn, to * clamp(light / usual, 0.3, 1.6), (1.0 - smoothstep(0.05, 0.13, light)) * (1.0 - bare));
            } else if (key.w >= 2.0) {
                // The black of the kit is the colour of the team.
                vec3 team = dress == 1 ? vec3(0.018, 0.135, 0.44) : dress == 2 ? vec3(0.52, 0.030, 0.022) : vec3(0.70, 0.42, 0.02); float plain = 1.0 - smoothstep(0.25, 0.55, (max(worn.r, max(worn.g, worn.b)) - min(worn.r, min(worn.g, worn.b))) / max(max(worn.r, worn.b), 0.02));
                worn = mix(worn, team * (0.65 + 9.0 * light), (1.0 - smoothstep(0.05, 0.22, light)) * plain * (1.0 - bare));
            } else if (key.w >= 1.0 && !below) {
                // Everything of the main colour becomes another; what is printed on it, and what is under it, stays.
                const vec3 kCloth[12] = vec3[12](vec3(0.022, 0.035, 0.085), vec3(0.52, 0.50, 0.46), vec3(0.120, 0.018, 0.026), vec3(0.032, 0.070, 0.048), vec3(0.130, 0.137, 0.145), vec3(0.230, 0.320, 0.430), vec3(0.020, 0.020, 0.023), vec3(0.290, 0.180, 0.055), vec3(0.030, 0.110, 0.125), vec3(0.440, 0.350, 0.260), vec3(0.085, 0.042, 0.095), vec3(0.200, 0.066, 0.034));
                // Judged by the cloth round about, not by each thread, or a pale dye comes out covered in specks.
                vec3 round2 = toLinear(textureGrad(uSharp, vec3(at, float(first + kind)), max(abs(dx), vec2(0.007, 0.0)), max(abs(dy), vec2(0.0, 0.007))).rgb); float usual = max(dot(key.rgb, kGrey), 0.012); vec3 a = (mix(round2, worn, 0.25) + 0.01) / (dot(mix(round2, worn, 0.25), vec3(1.0)) + 0.03), b = (key.rgb + 0.01) / (key.r + key.g + key.b + 0.03);
                // A bare throat over a brown jacket: the jacket's colour, but far lighter.
                bare = max(bare, (1.0 - smoothstep(0.10, 0.17, length(usually - vec3(0.55, 0.28, 0.17)))) * smoothstep(1.9, 2.7, light / usual) * smoothstep(0.08, 0.14, light));
                float same = (1.0 - smoothstep(0.07, 0.16, length(a - b))) * (1.0 - bare) * smoothstep(0.02, 0.10, dot(round2, kGrey) / usual); same = max(same, (1.0 - bare) * smoothstep(0.55, 0.30, light / usual) * smoothstep(0.35, 0.6, dot(round2, kGrey) / usual)); vec3 to = kCloth[(which * 5 + dress * 4 + dress / 3) % 12];
                worn = mix(worn, to * clamp(light / usual, 0.42, 1.45), same);
            } else if (key.w >= 1.0) worn = mix(worn, dress == 1 ? worn * 0.42 : dress == 2 ? mix(vec3(light), worn, 0.35) * 0.80 : min(mix(vec3(light), worn, 0.8) * vec3(1.55, 1.48, 1.40), vec3(0.75)), 1.0 - bare);
        }
        // What was never painted under the top layer of hair is dark, but it is hair.
        if (kind == 2 && key.w >= 1.0) { float least = 0.40 * max(fract(key.w), 0.008); if (light < least) { worn = light > 0.0015 ? worn * least / light : vec3(1.35, 0.92, 0.62) * least; light = least; } }
        if (dyed > 0 && key.w >= 1.0 && (kind == 2 || (kind == 0 && !(at.x > 0.19 && at.x < 0.36 && at.y > 0.84)))) {
            vec3 to = dyed == 1 ? vec3(0.032, 0.020, 0.013) : dyed == 2 ? vec3(0.105, 0.046, 0.021) : vec3(0.250, 0.140, 0.062); float usual = max(fract(key.w), 0.008);
            float hair = kind == 2 ? 1.0 : (1.0 - flesh) * (1.0 - smoothstep(0.10, 0.20, light)); worn = mix(worn, to * clamp(light / usual, 0.15, 2.2), hair);       // but not teeth
        }
        if (uCast.y >= 0.0 && kind != 2) {
            vec3 pu = dFdx(vWorldPos), pv = dFdy(vWorldPos), cv = cross(pv, n), cu = cross(n, pu), tu = cv * dx.x + cu * dy.x, tv = cv * dx.y + cu * dy.y; float even = inversesqrt(max(max(dot(tu, tu), dot(tv, tv)), 1e-20));
            vec2 f = textureGrad(uClothFolds, vec3(at.x * 0.5 + (kind == 0 ? 0.0 : 0.5), at.y, uCast.y + float(which)), dx * vec2(0.5, 1.0), dy * vec2(0.5, 1.0)).rg * 2.0 - 1.0; n = normalize(n * sqrt(max(0.05, 1.0 - dot(f, f))) + (tu * f.x - tv * f.y) * even);
        }
        roughness = kind == 2 ? 0.46 : mix(kind == 0 ? 0.55 : 0.88, 0.47, flesh); specular = kind == 2 ? 0.16 : mix(0.10, 0.27, flesh);
        // Skin: a little paler and less orange than the camera saw it, never one even colour, and pitted close to.
        worn = mix(worn, mix(vec3(dot(worn, kGrey)), worn, 0.74) * vec3(0.93, 0.94, 0.96), flesh);
        if (flesh > 0.3) { float own = float(which) * 3.7; worn *= mix(vec3(1.0), mix(vec3(1.0), vec3(1.06, 0.90, 0.87), clamp(fbm(vTex * 21.0 + own) * 1.7 - 0.5, 0.0, 1.0)) * (1.0 + (fbm(vTex * 9.0 + own) - 0.5) * 0.14), flesh); }
        {
            float fine = flesh > 0.3 ? 520.0 : 1150.0, foot = max(length(dx), length(dy)) * fine, near = flesh > 0.3 ? 1.0 - smoothstep(0.35, 1.2, foot) : 1.0 - smoothstep(0.22, 0.60, foot);
            if (near > 0.0 && kind != 2) {
                vec3 sx = dFdx(vWorldPos), sy = dFdy(vWorldPos), c2 = cross(sy, n), c1 = cross(n, sx); float det = dot(sx, c2); vec3 along = c2 * dx.x + c1 * dy.x, up2 = c2 * dx.y + c1 * dy.y; float even2 = inversesqrt(max(max(dot(along, along), dot(up2, up2)), 1e-20)) * sign(det); vec2 q = vTex * fine;
                if (flesh > 0.3) { float e = max(0.12, foot * 0.5), h0 = skinHeight(q, 0.45), gu = (skinHeight(q + vec2(e, 0.0), 0.45) - h0) / e, gv = (skinHeight(q + vec2(0.0, e), 0.45) - h0) / e; n = normalize(n - (along * gu + up2 * gv) * even2 * 0.10 * near * flesh); worn *= 1.0 + (h0 - 0.45) * 0.13 * near * flesh; roughness += (0.45 - h0) * 0.14 * near * flesh; }
                else { vec2 yarn = fract(q) - 0.5; bool over = fract((floor(q.x) + floor(q.y)) * 0.5) > 0.25; float lie = over ? yarn.x : yarn.y; n = normalize(n + (over ? along : up2) * even2 * lie * 0.13 * near); worn *= 1.0 + near * (0.05 - 0.22 * abs(over ? yarn.x : yarn.y)); }
            }
        }
        // The eyes are in the corner of the picture of the head, and are wet.
        if (kind == 0 && at.x > 0.19 && at.x < 0.36 && at.y > 0.84) { roughness = 0.08; specular = 0.5; worn *= mix(vec3(0.72, 0.68, 0.66), vec3(0.90), smoothstep(0.30, 0.10, dot(worn, kGrey))); flesh = 0.0; wet = 1.0; }
        person = kind == 2 || (kind == 0 && flesh < 0.35) ? 23 : flesh > 0.35 ? 21 : 22;
    } else if (person >= 21) {
        // Skin, cloth, hair or an eye, from the photographs, dyed if a dye is given.
        int layer = int(vSurface.x * 255.0 + 0.5), dye = int(vSurface.y * 255.0 + 0.5);
        int beard = 0; if (person == 21) { beard = layer / 64; layer -= beard * 64; }
        vec2 dx = dFdx(vTex), dy = dFdy(vTex), at = vTex, wide = vec2(1.0); int sharp = -1;
        if (person == 21 && all(greaterThan(vTex, uHeadBox.xy)) && all(lessThan(vTex, uHeadBox.zw))) { wide = 1.0 / (uHeadBox.zw - uHeadBox.xy); at = (vTex - uHeadBox.xy) * wide; sharp = layer; }
        else if (person == 24) sharp = 14; else if (person == 23 && layer >= 34) sharp = layer - 19;
        dx *= wide; dy *= wide;
        vec4 photo = sharp >= 0 ? textureGrad(uSharp, vec3(at, float(sharp)), dx, dy) : textureGrad(uPeople, vec3(vTex, float(layer)), dx, dy);
        worn = toLinear(photo.rgb);
        vec3 usual = texelFetch(uDyes, ivec2(layer, 1), 0).rgb; usual *= usual;
        vec3 wanted = toLinear(texelFetch(uDyes, ivec2(dye, 0), 0).rgb);
        const vec3 kLum = vec3(0.30, 0.59, 0.11);
        shut = max(vSurface.z, 0.12); float ratio = dot(worn, kLum) / max(dot(usual, kLum), 0.01); vec3 pu = dFdx(vWorldPos), pv = dFdy(vWorldPos), cv = cross(pv, n), cu = cross(n, pu), tu = cv * dx.x + cu * dy.x, tv = cv * dx.y + cu * dy.y; float even = inversesqrt(max(max(dot(tu, tu), dot(tv, tv)), 1e-20));
        if (uFine > 0.5 && person == 22 && layer >= 16 && layer <= 32) {
            float r = textureGrad(uClothLight, vec3(vTex, float(layer - 16)), dx, dy).r; r = pow(r, 2.2) * 2.5; if (dye > 0) ratio = r; else worn *= clamp(mix(1.0, r / max(ratio, 0.05), 0.35), 0.6, 1.5);
            if (layer < 28) { vec2 f = textureGrad(uClothFolds, vec3(vTex, float(layer - 16)), dx, dy).rg * 2.0 - 1.0; n = normalize(n * sqrt(max(0.05, 1.0 - dot(f, f))) + (tu * f.x - tv * f.y) * even * 1.05); }
            // The weave, once near enough to see it.
            vec2 w = vTex * vec2(620.0, 620.0); float near = 1.0 - smoothstep(0.22, 0.60, max(length(dx), length(dy)) * 620.0); if (near > 0.0) { vec2 c = abs(fract(w) - 0.5); float over = step(0.5, fract((floor(w.x) + floor(w.y)) * 0.5)); float yarn = mix(c.x, c.y, over); ratio *= 1.0 + near * (0.10 - 0.44 * yarn); worn *= 1.0 + near * (0.08 - 0.34 * yarn); }
        }
        if (uFine > 0.5 && person == 23 && layer >= 34) { vec2 h = textureGrad(uStrands, vec3(vTex, float(layer - 34)), dx, dy).rg; photo.a = h.g; ratio = pow(h.r, 2.2) * 2.5; strand = normalize(tv * even + n * 0.02); shine = ratio; }
        if (hairs == 1 || hairs == 2) {
            // Only some of the strands, fewer the further out; none at all once they are too fine to see.
            float lane = vTex.x * 420.0, fine = max(length(dx), length(dy)) * 420.0; if (fine > 1.6 || photo.a < 0.5) discard; float id = floor(lane), run = vnoise(vec2(id * 7.31, vTex.y * 26.0 + hash21(vec2(id, 3.0)) * 40.0));
            if (run < (hairs == 1 ? 0.52 : 0.70) || abs(fract(lane) - 0.5) > 0.42) discard; ratio *= 1.10;
        } else if (hairs == 0 && person == 23) {
            // Eyebrows thin out at the edges; the rest is cut out more sharply.
            if (layer < 34) { float grain = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); if (photo.a < 0.06 + 0.72 * grain) discard; } else if (photo.a < 0.42) discard;
        }
        if (dye > 0) {
            if (person == 21) worn = clamp(worn * mix(vec3(1.0), wanted / max(usual, vec3(0.02)), 0.85), 0.0, 1.0);
            else if (person == 23) worn = mix(vec3(dot(wanted, kLum)), wanted, 0.70) * (shine > 0.0 ? 0.16 + 0.84 * ratio : clamp(0.25 + 0.75 * ratio, 0.35, 2.2));
            else worn = wanted * clamp(0.15 + 0.85 * ratio, 0.20, 1.35);
        }
        if (person == 21) {
            worn *= 0.92 / (1.0 + 0.42 * dot(worn, kLum));                                   // the palest skin still has to show its shape
            worn = mix(vec3(dot(worn, kLum)), worn, 0.82);                                    // the photographs run to orange
            // The fuzz under and round an eyebrow.
            if (sharp >= 0) { float side0 = abs(at.y - 0.5), arch = 0.526 - 0.010 * smoothstep(0.03, 0.085, side0) + 0.020 * smoothstep(0.085, 0.13, side0); float d = (at.x - arch) / 0.0125, stroke = 0.55 + 0.9 * vnoise(vec2(at.x * 260.0 + at.y * 420.0, at.y * 760.0)); worn *= mix(vec3(1.0), vec3(0.36, 0.29, 0.25), clamp(exp(-d * d) * smoothstep(0.024, 0.040, side0) * (1.0 - smoothstep(0.105, 0.135, side0)) * stroke * 0.62, 0.0, 0.8)); }
            // Blood near the surface, and none of it even: nose, cheeks, ears, chin, knuckles, and blotches everywhere.
            float own = hash21(vec2(float(dye) * 1.7, float(layer) + 2.0)), side = abs(at.y - 0.5), flush = 0.0; float pale = smoothstep(0.10, 0.45, dot(worn, kLum));
            if (sharp >= 0) {
                vec2 q = (at - vec2(0.655, 0.5)) / vec2(0.055, 0.045); flush += 0.75 * exp(-dot(q, q));
                q = vec2(at.x - 0.655, side - 0.115) / vec2(0.060, 0.055); flush += (0.45 + 0.75 * own) * exp(-dot(q, q));
                q = vec2(at.x - 0.59, side - 0.21) / vec2(0.06, 0.035); flush += 0.9 * exp(-dot(q, q)); q = (at - vec2(0.835, 0.5)) / vec2(0.035, 0.05); flush += 0.45 * exp(-dot(q, q));
                // Thinner, darker skin round the eyes.
                q = vec2(at.x - 0.585, side - 0.075) / vec2(0.030, 0.045); worn *= mix(vec3(1.0), vec3(0.86, 0.79, 0.82), exp(-dot(q, q)) * (0.45 + 0.5 * fract(own * 7.0)));
            }
            float blotch = fbm(vTex * 46.0 + own * 9.0) - 0.5, speck = vnoise(vTex * 330.0) - 0.5; flush = flush * (0.75 + blotch * 1.1) + blotch * 0.75;
            worn *= mix(vec3(1.0), vec3(1.07, 0.80, 0.76), clamp(flush * mix(0.45, 0.85, pale), -0.5, 1.2)); worn *= 1.0 + speck * 0.07 + (fbm(vTex * 17.0 + 3.0) - 0.5) * 0.14;
            // Freckles on some of the fair, over the nose and cheeks.
            float dots = max(length(dx), length(dy)) / wide.x * 300.0; if (sharp >= 0 && pale > 0.3 && fract(own * 13.0) > 0.62 && dots < 1.2) { vec2 q = vec2(at.x - 0.645, side - 0.05) / vec2(0.070, 0.13); float f = pit(vTex * 300.0, 0.42) * 0.8 + pit(vTex * 190.0 + 4.0, 0.30); worn *= mix(vec3(1.0), vec3(0.72, 0.55, 0.42), clamp(f * exp(-dot(q, q)) * 0.85 * (1.0 - dots * 0.6), 0.0, 0.8)); }
        }
        if (person == 21) worn *= 0.10 + 0.90 * smoothstep(0.015, 0.115, vSurface.z);      // the inside of the mouth
        if (beard > 0 && sharp >= 0) {
            // Over the jaw, the chin and the lip, thicker the longer it has been left.
            float side = abs(at.y - 0.5), cheek = side < 0.09 ? mix(0.692, 0.752, smoothstep(0.030, 0.075, side)) : mix(0.752, 0.600, (side - 0.09) / 0.09);
            float grown = smoothstep(cheek - 0.022, cheek + 0.050, at.x) * (1.0 - smoothstep(0.835, 0.895, at.x + side * 0.25)) * (1.0 - smoothstep(0.180, 0.205, side)) * smoothstep(0.75, 1.15, length((at - vec2(0.752, 0.5)) / vec2(0.036, 0.046)));
            float near = 1.0 - smoothstep(0.3, 1.0, max(length(dx), length(dy)) * 260.0), hairs = mix(0.75, 0.45 + 0.75 * vnoise(vec2(at.x * 170.0 + side * 60.0, at.y * 620.0)), near);
            worn *= mix(vec3(1.0), vec3(0.19, 0.155, 0.145), clamp(grown * hairs * (beard == 1 ? 0.34 : beard == 2 ? 0.66 : 1.02), 0.0, 0.93));
        }
        if (person == 24) worn *= 0.72;
        metalness = 0.0;
        roughness = person == 21 ? 0.52 : person == 22 ? 0.93 : person == 23 ? 0.46 : 0.12;
        specular = person == 21 ? 0.20 : person == 22 ? 0.10 : person == 23 ? 0.26 : 0.55;
        if (person == 23 && dot(n, v) < 0.0) n = -n;
        if (sharp >= 0 && person != 24) {
            // Pores, wrinkles and strands stand up from the photograph: light
            // parts are high, dark parts low.
            float here = dot(photo.rgb, kLum), scale = 1.0 / max(dot(sqrt(usual), kLum), 0.30);
            float hx = (dot(textureGrad(uSharp, vec3(at + dx, float(sharp)), dx, dy).rgb, kLum) - here) * scale;
            float hy = (dot(textureGrad(uSharp, vec3(at + dy, float(sharp)), dx, dy).rgb, kLum) - here) * scale;
            vec3 sx = dFdx(vWorldPos), sy = dFdy(vWorldPos), r1 = cross(sy, n), r2 = cross(n, sx); float det = dot(sx, r1);
            vec3 slope = sign(det) * (hx * r1 + hy * r2) * (person == 21 ? 0.0007 : 0.0004); float steep = length(slope) / max(abs(det), 1e-12); slope *= min(1.0, 0.45 / max(steep, 1e-4));
            n = normalize(n * abs(det) - slope * smoothstep(0.012, 0.002, length(dx) + length(dy)));
            if (person == 21) {
                roughness = 0.46; specular = 0.24;
                // Ears are thin enough for the sun to shine through.
                vec2 ear = min(abs(at - vec2(0.59, 0.29)), abs(at - vec2(0.59, 0.71))); thin = (1.0 - smoothstep(0.06, 0.10, ear.x)) * (1.0 - smoothstep(0.03, 0.06, ear.y));
            } else { roughness = 0.40; n = normalize(n + vec3(0.0, 0.55, 0.0) + v * 0.25); }
        }
        if (person == 21) {
            under = n; vec2 ds = dFdx(vTex), dt = dFdy(vTex); float side = abs(at.y - 0.5), oil = 0.35;
            // Forehead, nose and chin are oily, cheeks are dry.
            if (sharp >= 0) oil = mix(0.30, 1.0, smoothstep(0.13, 0.03, side) * smoothstep(0.44, 0.50, at.x) * (1.0 - smoothstep(0.86, 0.92, at.x)));
            const float kFine = 560.0; float foot = max(length(ds), length(dt)) * kFine, near = 1.0 - smoothstep(0.35, 1.3, foot);
            if (near > 0.0) {
                vec2 q = vTex * kFine; float pores = sharp >= 0 ? mix(0.25, 0.75, smoothstep(0.16, 0.06, side)) : 0.12, h0 = skinHeight(q, pores), e = max(0.12, foot * 0.5); float gu = (skinHeight(q + vec2(e, 0.0), pores) - h0) / e, gv = (skinHeight(q + vec2(0.0, e), pores) - h0) / e;
                vec3 sx = dFdx(vWorldPos), sy = dFdy(vWorldPos), c2 = cross(sy, n), c1 = cross(n, sx); float det = dot(sx, c2); vec3 along = c2 * ds.x + c1 * dt.x, up2 = c2 * ds.y + c1 * dt.y; float even2 = inversesqrt(max(max(dot(along, along), dot(up2, up2)), 1e-20)) * sign(det);
                n = normalize(n - (along * gu + up2 * gv) * even2 * 0.25 * near); worn *= 1.0 + (h0 - 0.45) * 0.20 * near; roughness += (0.45 - h0) * 0.16 * near;
            }
            roughness = clamp(roughness + mix(0.10, -0.08, oil), 0.30, 0.80); specular *= mix(0.75, 1.35, oil);
        }
    }

    // Surface colours are authored in gamma and have to be decoded. Light
    // colours are intensities, not pictures of anything, so they are already
    // linear: decoding them as well darkened the whole scene twice over.
    int  material = pane ? 4 : int(vSurface.w * 255.0 + 0.5);
    vec3 albedo = person >= 21 ? worn : surfaceTexture(material, toLinear(vColor.rgb), vWorldPos, n, roughness);
    float puddle = 0.0, glaze = 0.0;
    if (uSkies.x + uSkies.y + uSkies.z > 0.001 && person < 21 && material != 4 && material != 37 && material != 9) {
        // What the weather leaves on things: wet roads with puddles, black ice and frost, and snow on whatever faces up.
        float flat2 = smoothstep(0.55, 0.85, n.y), grain = vnoise(vWorldPos.xz * 9.0) * 0.6 + vnoise(vWorldPos.xz * 31.0) * 0.4, broad = vnoise(vWorldPos.xz * 1.7) * 0.65 + vnoise(vWorldPos.xz * 5.3) * 0.35; bool road = material == 5 || material == 11 || material == 12 || material == 13;
        albedo *= 1.0 - uSkies.z * (road ? 0.42 : material == 6 ? 0.18 : 0.22) * flat2; if (road) { puddle = uSkies.z * flat2 * smoothstep(0.52, 0.66, broad); roughness = mix(roughness, 0.42, uSkies.z * 0.6); }
        if (road) { glaze = uSkies.y * flat2 * smoothstep(0.40, 0.62, broad); albedo = mix(albedo, vec3(0.42, 0.50, 0.56), glaze * 0.45); roughness = mix(roughness, 0.10, glaze); }
        float rime = uSkies.y * flat2 * (road ? 0.10 : material == 14 || material == 15 ? 0.22 : 0.34) * smoothstep(0.35, 0.85, grain + 0.2 * broad); albedo = mix(albedo, vec3(0.74, 0.80, 0.86), rime);
        float drift = road ? 0.55 + 0.35 * smoothstep(0.3, 0.7, broad) : 1.0, lying = smoothstep(1.0 - uSkies.x * 1.25, 1.25 - uSkies.x * 1.25, grain) * flat2 * drift; if (uSkies.x > 0.02) { albedo = mix(albedo, vec3(0.82, 0.86, 0.92), lying * min(1.0, uSkies.x * 2.0)); roughness = mix(roughness, 0.92, lying); metalness *= 1.0 - lying; }
    }
    if (person == 21) material = 18; else if (person == 22) material = 19; else if (person >= 23) material = 20;
    if (material == 14 || material == 15) {
        // Leaves on their twigs, or a bough of needles, cut out of a flat card.
        // The card's own coordinates ride in the metal and specular bytes, and what
        // it is cut to in the roughness one: how many leaves from the middle to the edge.
        vec2 p = vSurface.yz * 2.0 - 1.0; float tell = floor(vSurface.x * 255.0 + 0.5); metalness = 0.0; specular = 0.12;
        float blur = max(fwidth(p.x), fwidth(p.y)), shade = 1.0;
        if (material == 14) {
            // Those right in front of you thin out, so as not to fill the view.
            if (distance(uCameraPos, vWorldPos) < 0.25 + 0.75 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))))) discard;
            // A card seen from its edge would be nothing but spikes.
            if (abs(dot(normalize(cross(dFdx(vWorldPos), dFdy(vWorldPos))), v)) < 0.20) discard;
            // No leaf is drawn smaller than can be seen: far off there are fewer, and larger.
            float many = clamp(tell, 3.0, 64.0), most = 0.42 / max(blur, 0.0001); if (many > most) many = max(2.5, min(many, exp2(floor(log2(max(most, 1.0)) * 2.0) * 0.5)));
            vec3 own = floor(vColor.rgb * 255.0 + 0.5); vec2 seed = vec2(own.r * 3.0 + own.b, own.g * 5.0 + own.r); vec2 g = p * many, cell = floor(g); float best = -1.0; vec2 turned = vec2(0.0);
            for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
                vec2 c = cell + vec2(x, y), h = fract(sin(vec2(dot(c + seed, vec2(127.1, 311.7)), dot(c + seed, vec2(269.5, 183.3)))) * 43758.5), centre = c + 0.12 + 0.76 * h, q = centre / many;
                // They grow in tufts along the twigs, with sky between.
                float tuft = vnoise(q * 3.1 + seed * 0.37); if (length(q) > 0.50 + 0.52 * tuft || tuft + 0.25 * h.y < 0.20) continue;
                vec2 dir = normalize(q * 0.9 + (h.yx - 0.5) * 1.7 + 0.001), d = g - centre; float along = dot(d, dir), across = abs(dot(d, vec2(-dir.y, dir.x))), w = 0.40 * (1.0 - along * along * 1.55) * (1.0 - along * 0.35);
                if (abs(along) < 0.80 && across < w && h.x > best) { best = h.x; turned = dir * (h.y - 0.35) * 1.3; shade = (0.74 + 0.46 * h.y) * (0.82 + 0.26 * length(q)) * (0.95 + 0.12 * along) * (across < 0.035 ? 1.10 : 1.0); }
            }
            if (best < 0.0) discard;
            n = normalize(n + (vec3(turned.x, 0.35 * turned.y, turned.y) + vec3(turned.y, 0.0, -turned.x) * 0.4) * 0.55);
            albedo = mix(albedo, albedo * vec3(1.30, 1.14, 0.62), 0.35 * best * best);
        } else {
            float u = vSurface.y, a = p.y, w = abs(a);
            if (tell > 1.5 && tell < 2.5) {
                // A palm leaf: long narrow leaflets off a rib.
                float reach = 1.0 - pow(abs(u * 2.0 - 0.9), 3.0) * 0.6, c = abs(fract(u * 24.0 - w * 1.6) - 0.5), room = blur < 0.09 ? 0.40 * (1.0 - 0.85 * w / max(reach, 0.1)) : 0.36; if (w > reach || (w > 0.05 && c > room)) discard; shade = 0.72 + 0.35 * w + 0.35 * (0.5 - c);
            } else if (tell > 0.5 && tell < 1.5) {
                // Willow: strings of small leaves hanging side by side.
                float lanes = a * 4.5 + 0.35 * sin(u * 5.0 + a * 3.0), id = floor(lanes), h = fract(sin(id * 91.7 + floor(vColor.g * 255.0 + 0.5)) * 4375.85), d = fract(lanes) - 0.5; if (u > 0.55 + 0.45 * h) discard;
                float k = u * 30.0 + h * 7.0, side = fract(floor(k) * 0.5) > 0.25 ? 1.0 : -1.0, f = fract(k); bool on = blur > 0.05 ? abs(d) < 0.30 : abs(d) < 0.03 || abs(d - side * f * 0.34) < 0.105 * (1.0 - f * f); if (!on) discard; shade = 0.80 + 0.35 * h + 0.10 * f;
            } else {
                // A bough: side twigs swept forward, each a brush of needles.
                float edge = (1.0 - u) * (0.35 + 0.65 * smoothstep(0.0, 0.16, u)); if (w > edge) discard; float twigs = u * 11.0 - w * 4.2, c = abs(fract(twigs) - 0.5), out_ = w / max(edge, 0.02), brush = 0.43 * (1.0 - 0.55 * out_);
                if (blur < 0.10) { float needle = abs(fract(w * 46.0 + c * 9.0) - 0.5) * 2.0; brush *= blur < 0.03 ? 0.62 + 0.52 * needle : 0.86; if (w > 0.035 && c > brush) discard; }
                shade = (0.62 + 0.42 * u + 0.22 * out_) * (1.12 - 0.55 * c) * (w < 0.03 ? 0.7 : 1.0);
            }
        }
        // Leaves let light through, and glow against the sun.
        albedo = mix(vec3(dot(albedo, vec3(0.30, 0.59, 0.11))), albedo, 0.80); shade *= 1.0 + 0.9 * max(0.0, dot(-v, l)) * max(0.0, 0.55 - dot(n, l) * 0.5) + 0.40 * max(0.0, -dot(n, l));
        albedo *= shade;
        roughness = 0.9;
    }
    if (material == 31) {
        // A leaf, or a strip of standing stalks. y runs from the root to the tip, z across.
        int cut = int(vSurface.x * 255.0 + 0.5) / 16; float u = vSurface.y, a = vSurface.z * 2.0 - 1.0, w = abs(a), foot = max(fwidth(vSurface.y), fwidth(vSurface.z)), shade = 1.0; bool strip = cut == 3 || cut == 7;
        if (dot(n, v) < 0.0 && !strip) n = -n * vec3(1.0, 0.35, 1.0) + vec3(0.0, 0.25, 0.0);
        n = normalize(n); metalness = 0.0; specular = 0.10; roughness = cut == 0 ? 0.62 : 0.80;
        if (strip) {
            // u goes along the row here, and the height is z.
            float high = vSurface.z, lanes = 14.0, wide = fwidth(u) * lanes, x = u * lanes, id = floor(x); vec3 h = fract(sin(vec3(id, id + 41.0, id + 83.0) * 12.9898 + floor(vWorldPos.y * 0.5)) * 43758.5453); float top = 0.80 + 0.20 * h.x; bool ears = cut == 3;
            if (wide > 0.55) {
                // Too far off to tell one stalk from the next.
                if (high > 0.72 + 0.28 * vnoise(vec2(x * 0.7, vWorldPos.z * 9.0 + vWorldPos.x * 7.0))) discard; shade = 0.42 + 0.62 * high;
            } else {
                float bend = (h.y - 0.5) * 0.55 * high * high, d = fract(x) - 0.5 - bend, t = high / top; if (t > 1.0) discard;
                float half_ = 0.055 + wide * 0.25; bool on = abs(d) < half_ && t < 0.98; shade = 0.45 + 0.55 * high;
                // Long thin leaves come off either side of the stalk.
                float k = fract(high * 2.6 + h.z), sidew = (h.y > 0.5 ? 1.0 : -1.0) * (fract(floor(high * 2.6 + h.z) * 0.5) > 0.25 ? 1.0 : -1.0), blade = abs(d - sidew * (0.04 + 0.40 * k - 0.16 * k * k)); if (blade < (ears ? 0.055 : 0.085) * (1.1 - k) + wide * 0.18 && high < (ears ? 0.72 : 1.0)) { on = true; shade = 0.55 + 0.50 * high + 0.12 * k; }
                if (ears && t > 0.70) {
                    float e = (t - 0.70) / 0.30, body = 0.17 * sqrt(max(0.0, sin(3.1416 * clamp(e * 1.02 + 0.04, 0.0, 1.0)))), grainy = abs(fract(e * 7.0 + (d > 0.0 ? 0.5 : 0.0)) - 0.5);
                    if (abs(d) < body * (0.80 + 0.45 * grainy)) { on = true; shade = 0.72 + 0.55 * grainy + 0.22 * (0.5 - abs(d) / max(body, 0.01)); }
                    else if (e > 0.25 && abs(d) < 0.30 && abs(fract(d * 11.0 + e * sign(d) * 1.2) - 0.5) < 0.09 + wide) { on = true; shade = 1.12; }      // whiskers
                }
                if (!on) discard;
            }
        } else {
            float edge = 1.0, vein = 1.0, rib = smoothstep(0.075, 0.03, w) * (1.0 - 0.6 * u);
            if (cut == 0) { edge = pow(max(0.0, sin(3.1416 * pow(clamp(u * 0.94 + 0.03, 0.0, 1.0), 0.62))), 0.45); edge *= 0.93 + 0.07 * sin(u * 34.0 + a * 5.0); vein = fract(u * 5.0 - w * 1.9); }
            else if (cut == 1) { edge = pow(max(0.0, sin(3.1416 * pow(u, 0.72))), 0.78); edge *= foot < 0.12 ? 0.92 + 0.08 * abs(fract(u * 11.0) * 2.0 - 1.0) : 0.95; vein = fract(u * 7.0 - w * 1.8); }
            else if (cut == 2) { edge = min(1.0, 0.55 + u * 3.0) * (1.0 - u * u * u); vein = fract(w * 5.0); }
            else if (cut == 4) {
                // Leaflets either side of a stalk, each of them cut again.
                float k = u * 7.0, c = fract(k - w * 0.55) - 0.5, reach = (1.0 - u) * 1.15 + 0.12; reach *= smoothstep(0.0, 0.18, u);
                float leaflet = 0.46 * (1.0 - pow(w / max(reach, 0.02), 2.0)) * (foot < 0.10 ? 0.72 + 0.28 * abs(fract(w * 9.0) * 2.0 - 1.0) : 0.9); if (w > 0.045 + foot * 0.3 && (w > reach || abs(c) > leaflet)) discard; edge = 2.0; shade = 0.86 + 0.28 * (0.5 - abs(c));
            }
            else if (cut == 5) { vec2 q = vec2(u - 0.34, a * 0.5); float r = length(q), t = atan(q.y, q.x), lobe = 0.43 + 0.065 * cos(t * 5.0) + 0.018 * cos(t * 35.0); if (abs(t) > 2.75) lobe *= 0.55; if (r > lobe * (0.86 + 0.34 * max(0.0, cos(t)))) discard; edge = 2.0; vein = abs(fract(t * 0.7958 + 0.5) - 0.5) * 2.0 * r * 5.0; rib = 0.0; if (vein > 1.0) vein = 1.0; }
            else { edge = pow(max(0.0, sin(3.1416 * pow(u * 0.96 + 0.04, 0.85))), 0.7); vein = fract(w * 4.0); }
            if (w > edge) discard;
            float seen = 1.0 - smoothstep(0.05, 0.22, foot), line = smoothstep(0.16, 0.03, min(vein, 1.0 - vein));
            shade *= 0.90 + 0.16 * u + seen * (0.10 * vein - 0.05); albedo = mix(albedo, albedo * 1.35 + vec3(0.022, 0.028, 0.012), seen * (cut == 6 ? 0.0 : cut == 0 ? 0.75 : 0.42) * max(line * 0.6, rib));
            shade *= 0.94 + 0.12 * vnoise(vWorldPos.xz * 220.0 + vWorldPos.y * 90.0);
        }
        // Light comes through a leaf from behind, and little of it gets down between the plants.
        float through = max(0.0, -dot(n, l)) * max(0.0, dot(-v, l)); if (cut != 6) albedo = mix(vec3(dot(albedo, vec3(0.30, 0.59, 0.11))), albedo, 0.80) * vec3(0.80, 0.76, 0.86); albedo *= shade * (1.0 + 0.5 * through);
    }
    if (material == 3 && n.y < 0.98) {
        // Every course stands on the one below, so it catches the light along its foot.
        vec3 an = abs(n); float slope = max(sqrt(1.0 - n.y * n.y), 0.25), rows = vWorldPos.y * 5.2 / slope / 0.105, w = fwidth(rows), close = 1.0 - smoothstep(0.25, 0.8, w); vec3 down = normalize(vec3(n.x, -(n.x * n.x + n.z * n.z) / max(n.y, 0.2), n.z));
        float side = (an.x > an.z ? vWorldPos.z : vWorldPos.x) * 5.2 / 0.11 + floor(rows) * 0.5; n = normalize(n + down * (0.35 * exp(-fract(rows) * 7.0) - 0.05) * close + vec3(an.x > an.z ? 0.0 : 1.0, 0.0, an.x > an.z ? 1.0 : 0.0) * (hash21(vec2(floor(side), floor(rows))) - 0.5) * 0.16 * close);
    }
    if (material == 36) {
        // Mown grass: stripes on a fairway, a finer check on a green, tufts in the rough.
        float kind = vSurface.x * 255.0, w = fwidth(vWorldPos.x) + fwidth(vWorldPos.z), close = 1.0 - smoothstep(0.004, 0.02, w), mid = 1.0 - smoothstep(0.03, 0.2, w); vec2 p = vWorldPos.xz, q = vec2(p.x + p.y, p.x - p.y) * 0.7071;
        float blade = vnoise(p * vec2(330.0, 210.0)) * 0.6 + vnoise(p.yx * vec2(410.0, 260.0)) * 0.4 - 0.5, band = kind < 80.0 ? 0.0 : kind < 150.0 ? sign(sin(q.x * 17.0)) : sign(sin(q.x * 40.0)) * 0.6 + sign(sin(q.y * 40.0)) * 0.6;
        albedo = mix(vec3(dot(albedo, vec3(0.30, 0.59, 0.11))), albedo, 0.84) * vec3(0.70, 0.62, 0.66) * (0.90 + 0.20 * fbm(p * 1.4)) * (1.0 + (kind < 80.0 ? 0.55 : 0.28) * blade * close) * (1.0 + 0.085 * band); if (kind < 80.0) albedo *= 0.80 + 0.42 * mix(0.5, fbm(p * 9.0), mid);
        roughness = 0.92; specular = 0.06; metalness = 0.0;
    }
    if (material == 35) {
        // Weathered stone: beds and cracks across it, grit, and lichen on what faces the sky.
        vec3 p = vWorldPos * 34.0; vec3 an = abs(n); vec2 uv = an.y > 0.6 ? p.xz : (an.x > an.z ? p.zy : p.xy); float close = 1.0 - smoothstep(0.3, 1.5, max(fwidth(uv.x), fwidth(uv.y)));
        float bed = vnoise(vec2(p.y * 1.1 + 0.6 * vnoise(p.xz * 0.6), (p.x + p.z) * 0.10)), grit = vnoise(uv * 7.0) - 0.5, crack = 1.0 - smoothstep(0.0, 0.05, abs(vnoise(uv * 0.55 + 0.5 * vnoise(uv * 1.9)) - 0.5)), broad = fbm(uv * 0.30);
        vec2 lean = vec2(vnoise(uv * 2.6 + vec2(0.4, 0.0)) - vnoise(uv * 2.6 - vec2(0.4, 0.0)), vnoise(uv * 2.6 + vec2(0.0, 0.4)) - vnoise(uv * 2.6 - vec2(0.0, 0.4))) * close; n = normalize(n - (an.y > 0.6 ? vec3(lean.x, 0.0, lean.y) : an.x > an.z ? vec3(0.0, lean.y, lean.x) : vec3(lean.x, lean.y, 0.0)) * 0.9);
        albedo *= (0.66 + 0.34 * bed + 0.40 * broad) * (1.0 + 0.35 * grit * close) * (1.0 - 0.45 * crack * close);
        float grows = smoothstep(0.52, 0.70, vnoise(uv * 0.75 + 7.0)) * smoothstep(0.05, 0.6, n.y); albedo = mix(albedo, vec3(0.31, 0.31, 0.20), grows * 0.55); albedo = mix(albedo, vec3(0.42, 0.29, 0.08), smoothstep(0.76, 0.86, vnoise(uv * 1.3 + 31.0)) * 0.30 * close);
        roughness = 0.93; specular = 0.08; metalness = 0.0;
    }
    if (material == 34) {
        // Bark: long plates with dark cracks between, or a birch's pale skin with its marks.
        bool pale = vSurface.x > 0.97; vec3 round_ = normalize(vec3(n.x, 0.0, n.z) + 0.0001); float across = dot(vWorldPos, vec3(-round_.z, 0.0, round_.x)) * 120.0 + atan(round_.z, round_.x) * 3.0, up = vWorldPos.y * 120.0, close = 1.0 - smoothstep(0.5, 2.0, max(fwidth(across), fwidth(up)));
        if (pale) { float mark = smoothstep(0.66, 0.76, vnoise(vec2(across * 0.35, up * 1.9))); albedo *= mix(1.0, 0.22, mark * close) * (0.90 + 0.18 * fbm(vec2(across, up) * 0.4)); }
        else { float crack = abs(vnoise(vec2(across * 1.1, up * 0.22)) - 0.5) * 2.0, plate = smoothstep(0.05, 0.42, crack); albedo = mix(vec3(dot(albedo, vec3(0.30, 0.59, 0.11))), albedo, 0.42) * mix(1.0, 0.42 + 0.75 * plate, close) * (0.80 + 0.40 * fbm(vec2(across * 0.6, up * 0.3))); n = normalize(n + vec3(-round_.z, 0.0, round_.x) * (vnoise(vec2(across * 1.1 + 0.4, up * 0.22)) - vnoise(vec2(across * 1.1 - 0.4, up * 0.22))) * 1.2 * close); }
        roughness = 0.92; specular = 0.08; metalness = 0.0;
    }
    if (material == 33) {
        // Ploughed earth: ridges along x, clods, and damper down in the furrows.
        float at = vWorldPos.z * 10.0 + 0.5 + 0.10 * (vnoise(vWorldPos.xz * vec2(3.0, 9.0)) - 0.5), wide = fwidth(at), near = 1.0 - smoothstep(0.25, 0.7, wide), wave = cos(at * 6.2832); float foot = max(fwidth(vWorldPos.x), fwidth(vWorldPos.z)) * 60.0, close = 1.0 - smoothstep(0.4, 1.6, foot);
        float clod = fbm(vWorldPos.xz * 60.0) - 0.5, crumb = vnoise(vWorldPos.xz * 190.0) - 0.5; vec2 lean = vec2(vnoise(vWorldPos.xz * 60.0 + vec2(0.35, 0.0)) - vnoise(vWorldPos.xz * 60.0 - vec2(0.35, 0.0)), vnoise(vWorldPos.xz * 60.0 + vec2(0.0, 0.35)) - vnoise(vWorldPos.xz * 60.0 - vec2(0.0, 0.35)));
        n = normalize(n + vec3(0.0, 0.0, 0.42 * sin(at * 6.2832) * near) - vec3(lean.x, 0.0, lean.y) * 0.9 * close);
        albedo *= (0.92 + 0.16 * wave * near) * (1.0 + (0.55 * clod + 0.35 * crumb) * close) * (0.86 + 0.28 * fbm(vWorldPos.xz * 0.9)); albedo = mix(vec3(dot(albedo, vec3(0.30, 0.59, 0.11))), albedo, 0.72) * 0.74; roughness = 0.95; specular = 0.06; metalness = 0.0;
    }
    if (material == 32) {
        // A clipped hedge: thousands of small leaves, dark in the gaps between them.
        vec3 an = abs(n); vec2 q = (an.y > 0.72 ? vWorldPos.xz : an.x > an.z ? vWorldPos.zy : vWorldPos.xy) * 175.0; float foot = max(fwidth(q.x), fwidth(q.y)), near = 1.0 - smoothstep(0.35, 1.5, foot), clump = fbm(q * 0.055 + 3.0); vec3 leafy = vec3(0.86);
        if (near > 0.0) {
            vec2 cell = floor(q); float best = 9.0, tone = 0.5; vec2 lie = vec2(0.0); float dark = 1.0;
            for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) { vec2 c = cell + vec2(x, y); vec2 h = fract(sin(vec2(dot(c, vec2(127.1, 311.7)), dot(c, vec2(269.5, 183.3)))) * 43758.5); float t = h.x * 6.2832; vec2 d = q - c - 0.15 - 0.7 * h, e = vec2(dot(d, vec2(cos(t), sin(t))) * 0.95, dot(d, vec2(-sin(t), cos(t))) * 1.75); float r = dot(e, e) + h.y * 0.10; if (r < best) { best = r; tone = fract(h.x * 7.3 + h.y * 3.1); lie = vec2(cos(t), sin(t)) * (h.y - 0.5) + d * 0.5; dark = abs(dot(d, vec2(-sin(t), cos(t)))); } }
            leafy = mix(leafy, vec3(0.55 + 0.75 * tone) * smoothstep(0.85, 0.20, best) * (0.90 + 0.10 * smoothstep(0.0, 0.05, dark)) + 0.14, near);
            vec3 su = an.x > max(an.y, an.z) ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0), sv = an.y > 0.72 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0); n = normalize(n + (su * lie.x + sv * lie.y) * 1.3 * near);
        }
        if (abs(dot(n, v)) < 0.22 * vnoise(q * 0.8) * near) discard;
        albedo *= leafy * (0.62 + 0.62 * clump); albedo = mix(albedo, albedo * vec3(1.25, 1.12, 0.65), clump * clump * 0.45); roughness = 0.78; specular = 0.14; metalness = 0.0;
    }
    if (material == 10) {
        // Break the outline up: thin foliage at the edge lets the sky through.
        vec2 q = (abs(n.x) > abs(n.z) ? vWorldPos.zy : vWorldPos.xy) + vWorldPos.y * 0.3;
        float edge = abs(dot(n, v));
        if (edge < 0.42 * vnoise(q * 11.0)) discard;
        vec3 bump = vec3(vnoise(q * 8.0), vnoise(q * 8.0 + 31.0), vnoise(q * 8.0 + 67.0)) - 0.5;
        n = normalize(n + bump * 1.1);
    }
    vec3 sunCol = uSunColor;
    vec3 skyCol = uSkyColor;
    vec3 grdCol = uGroundColor;

    // Hemisphere ambient: sky from above, warm bounce from below. Cheap, and
    // it keeps shadowed faces readable instead of crushing them to black.
    float hemi = n.y * 0.5 + 0.5;
    vec3 ambient = mix(grdCol, skyCol, hemi);

    float ndl = max(dot(n, l), 0.0);
    // Wrapped diffuse softens the terminator, which suits the stylised look.
    float wrapped = ndl;
    float open = skyVisibility(vWorldPos, n);
    ambient *= mix(vec3(shut), vec3(1.0), person == 21 ? vec3(0.20, 0.09, 0.06) : vec3(0.0));      // light that has been through skin comes out red
    ambient *= open;
    // Sunlit ground lights the walls that face it.
    ambient += sunCol * vec3(0.30, 0.28, 0.22) * 0.16 * (1.0 - hemi * 0.8) * open;

    // Cast shadows take out the direct sun only. The ambient term stays, so
    // what is in shadow is still readable rather than black.
    float visible = mix(1.0, sunVisibility(vWorldPos, person >= 21 ? max(dot(under, l), 0.0) : ndl), uShadowStrength);
    vec3 scatter = vec3(0.0);
    if (material == 18) {
        // Skin: light bleeds past the edge of the shadow, reddest furthest in.
        // Red goes deepest, so it hardly sees the pores; blue stays near the top.
        float w = dot(under, l), top = dot(n, l); const vec3 kDeep = vec3(0.20, 0.135, 0.108); vec3 each = mix(vec3(top), vec3(w), vec3(0.75, 0.50, 0.35));
        scatter = (max(vec3(0.0), (each + kDeep) / ((1.0 + kDeep) * (1.0 + kDeep * 0.35))) - vec3(ndl)) * visible;
        scatter += vec3(1.0, 0.22, 0.10) * thin * max(0.0, -w) * 0.45;
    }
    wrapped *= visible;

    // Metal has no diffuse of its own: its colour comes out of the
    // reflection instead, which is what makes it look like metal.
    vec3 diffuse = albedo * (1.0 - metalness) * (ambient + sunCol * (vec3(wrapped) + scatter));

    // Specular. A dielectric reflects a few per cent of what hits it; a
    // metal reflects its own colour. Either way the highlight is what tells
    // the eye whether it is looking at glass, steel or stone.
    vec3 f0 = mix(vec3(specular * 0.16), albedo, metalness);
    vec3 h  = normalize(v + l);
    float ndv = max(dot(n, v), 1e-4);
    float ndh = max(dot(n, h), 0.0);
    float vdh = max(dot(v, h), 0.0);

    vec3  fresnel = f0 + (1.0 - f0) * pow(1.0 - vdh, 5.0);
    float dterm   = distributionGGX(ndh, roughness);
    float gterm   = geometrySmith(ndv, ndl, roughness);
    vec3  direct  = fresnel * (dterm * gterm / max(4.0 * ndv * ndl, 1e-4)) * ndl;
    direct *= sunCol * visible;

    // A cheap stand-in for a reflected environment: the sky, strongest at a
    // glancing angle, which is where a window picks up the most of it.
    vec3 envFresnel = f0 + (max(vec3(1.0 - roughness), f0) - f0) * pow(1.0 - ndv, 5.0);
    // Squared, so a matt wall picks up almost nothing and only the smooth
    // things, glass and metal, carry a reflection. Linear falloff put a
    // sheen on every surface and washed the shadows out.
    float gloss = (1.0 - roughness) * (1.0 - roughness);
    vec3 reflected  = skyCol * envFresnel * gloss;

    vec3 lit = diffuse + direct + reflected;
    if (uLamps.w > 0.0) {
        // The lamps in the ceiling, the nearest few of them: light that comes from
        // somewhere, so that a brow shades an eye and a chin shades a neck.
        const float kM = 0.1163; vec3 p = (vWorldPos - vec3(0.0, uLampFloor, 0.0)) / kM; vec2 cell = vec2(3.0, 2.7), base = floor(p.xz / cell); vec3 soft = vec3(0.0), glint = vec3(0.0); vec3 deep = person == 21 ? vec3(0.45, 0.22, 0.14) : person == 22 ? vec3(0.12) : vec3(0.03);
        for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
            vec2 c = (base + vec2(i, j) + 0.5) * cell; c.x = clamp(c.x, -uLamps.x + 0.8, uLamps.x - 0.8); c.y = clamp(c.y, 0.8, uLamps.y - 0.8); vec3 to = vec3(c.x, uLamps.z - 0.05, c.y) - p; float d2 = dot(to, to); vec3 dir = to * inversesqrt(max(d2, 0.01)); float fall = max(dir.y, 0.0) / (1.0 + d2 * 0.42);
            float w = dot(under, dir), t2 = dot(n, dir); vec3 each = mix(vec3(t2), vec3(w), person == 21 ? vec3(0.85, 0.55, 0.35) : vec3(0.0)); soft += fall * max(vec3(0.0), (each + deep) / ((1.0 + deep) * (1.0 + deep)));
            vec3 hh = normalize(dir + v); float nh = max(dot(n, hh), 0.0), r2 = max(roughness, 0.16); glint += fall * distributionGGX(nh, r2) * max(t2, 0.0) * (0.04 + 0.96 * pow(1.0 - max(dot(v, hh), 0.0), 5.0));
        }
        float hold = person >= 21 ? mix(0.35, 1.0, shut) : 1.0, seen2 = mix(0.38, 1.0, visible); lit += (albedo * (1.0 - metalness) * soft * hold + glint * (person == 21 ? 0.55 : person == 24 ? 2.2 : 0.22) * specular * 1.6) * sunCol * uLamps.w * seen2;
    }
    if (shine > 0.0) {
        // Hair shines in two bands across the strands: one the colour of the light, one its own.
        vec3 up = vec3(0.0, 1.0, 0.0); vec3 t1 = normalize(strand + n * (0.10 + (shine - 1.0) * 0.16)), t2 = normalize(strand - n * (0.14 - (shine - 1.0) * 0.16)), hs = normalize(l + v), ha = normalize(up + v);
        float a1 = sqrt(max(0.0, 1.0 - pow(dot(t1, hs), 2.0))), a2 = sqrt(max(0.0, 1.0 - pow(dot(t2, hs), 2.0))), b1 = sqrt(max(0.0, 1.0 - pow(dot(t1, ha), 2.0)));
        lit = lit - direct * 0.8 + sunCol * visible * smoothstep(-0.2, 0.5, dot(n, l)) * shut * (vec3(0.034) * pow(a1, 90.0) + albedo * 0.36 * pow(a2, 22.0)) * shine + skyCol * open * shut * pow(b1, 40.0) * (vec3(0.016) + albedo * 0.18) * shine;
    }
    if (person == 23 && shine <= 0.0) { float through = pow(max(dot(-v, l), 0.0), 3.0) * 0.8 + 0.30; vec3 tint = pow(albedo, vec3(0.80)); lit += tint * sunCol * mix(0.25, 1.0, visible) * through * 0.30 * max(0.25, shut) + tint * skyCol * 0.16; }
    if (material == 19) lit += albedo * (ambient * 0.5 + sunCol * visible * 0.12) * pow(1.0 - ndv, 3.0) * 0.8;
    if (material == 18) {
        lit += vec3(0.30, 0.15, 0.10) * albedo * ambient * pow(1.0 - ndv, 2.0);
        // A thin film of oil over it all: a tighter second shine, from the sun and from the sky overhead.
        float film = distributionGGX(ndh, max(0.22, roughness * 0.62)) * geometrySmith(ndv, ndl, roughness) / max(4.0 * ndv * ndl, 1e-4) * ndl; lit += sunCol * visible * film * 0.028 * specular * 2.2;
        vec3 bounce = reflect(-v, n); lit += skyCol * open * shut * smoothstep(0.10, 0.95, bounce.y) * (0.020 + 0.30 * pow(1.0 - ndv, 5.0)) * specular * 3.2;
    }
    if (wet > 0.0) { vec3 back = reflect(-v, n); lit = lit * mix(0.60, 1.0, smoothstep(0.45, -0.10, n.y)) + skyCol * smoothstep(0.25, 0.60, back.y) * (0.05 + 0.4 * pow(1.0 - ndv, 5.0)) + sunCol * visible * pow(max(dot(back, l), 0.0), 220.0) * 5.0; }
    if (person == 24) {
        // An eye is a wet ball: the sky and the sun shine back off it, and the
        // lid throws a soft shadow over the top.
        vec3 back = reflect(-v, n); float sky = smoothstep(-0.15, 0.55, back.y), edge = 0.03 + 0.97 * pow(1.0 - ndv, 5.0);
        lit = lit * mix(0.62, 1.0, smoothstep(0.55, -0.15, n.y)) + skyCol * sky * (0.030 + edge * 0.5) + sunCol * visible * pow(max(dot(back, l), 0.0), 260.0) * 6.0;
    }
    if (material == 0 && vSurface.x < 0.30) {
        // Lacquer and chrome: a clear coat with the sky in it, and the road below.
        vec3 d = reflect(-v, n); vec3 env = mix(uGroundColor * 0.35 + vec3(0.012), skyAt(normalize(vec3(d.x, max(d.y, 0.02), d.z))), smoothstep(-0.10, 0.16, d.y));
        lit += mix(env * (0.045 + 0.50 * pow(1.0 - ndv, 5.0)), env * albedo * 0.95, metalness) * (0.35 + 0.65 * open);
    }
    if (material == 37) {
        // A car's window. The seats, the wheel and whoever is driving are found by following the line of sight
        // into a cabin of the usual shape; it comes out through the far window if nothing is in the way.
        // The surface says where on the glass this is, and which way the car points is told by the glass itself.
        int code = int(vWhole.z * 255.0 + 0.5), which = code / 32; bool bus = (code & 16) != 0, crew = (code & 8) != 0, dark2 = (code & 4) != 0, rhd = (code & 2) != 0, cab = (code & 1) != 0;
        vec3 outward = normalize(vec3(n.x, 0.0, n.z) + vec3(1e-5, 0.0, 0.0)), right = which == 0 ? -outward : outward, ahead = cross(right, vec3(0.0, 1.0, 0.0)); if (which >= 2) { ahead = which == 2 ? outward : -outward; right = cross(vec3(0.0, 1.0, 0.0), ahead); }
        float tilt = pow(1.0 - ndv, 4.0), f = 0.09 + 0.84 * tilt; vec3 fill = ambient * 1.1 + sunCol * 0.30, mirror = opposite(normalize(reflect(-v, n)), vWorldPos, fill); vec3 seen = vec3(0.02);
        if (which < 4) {
            float wide = bus ? 1.18 : 0.70, top = bus ? 2.52 : 1.40, base = bus ? 0.95 : 0.40, sill = bus ? 1.34 : 0.94, fore = bus ? 5.4 : 1.05, rear = bus ? -5.4 : cab ? -0.42 : -1.38; float a = vSurface.x * 2.0 - 1.0, up = vSurface.y;
            vec3 ro = which < 2 ? vec3(which == 0 ? -wide : wide, mix(sill, top - 0.06, up), a * (bus ? 6.0 : 1.4)) : vec3(a * wide * 1.2, mix(sill, top - 0.04, up), which == 2 ? (bus ? fore : mix(0.98, 0.30, up)) : (bus ? rear : mix(-1.36, -0.86, up)));
            vec3 rd = normalize(vec3(dot(-v, right), -v.y, dot(-v, ahead))); if (which < 2) rd.x = (which == 0 ? 1.0 : -1.0) * max(abs(rd.x), 0.03); vec3 inv = 1.0 / (rd + vec3(1e-5)); vec3 nn; Look k; k.col = vec3(0.1); k.glow = 0.0; tBest = 1e5; nBest = vec3(0.0, 1.0, 0.0);
            vec3 cloth = vec3(0.075, 0.075, 0.08), hard = vec3(0.045); float side = rhd ? 0.36 : -0.36;
            #define BLOCK(cx, cy, cz, hx, hy, hz, c) { float t = hitBox(ro, inv, vec3(cx, cy, cz), vec3(hx, hy, hz), nn); put(k, t, nn, c, 0.0); }
            if (bus) {
                // Rows of seats either side of a gangway, some of them taken.
                float z0 = floor(ro.z / 0.85); for (int i = -2; i <= 2; ++i) for (int e = 0; e < 2; ++e) { float row = z0 + float(i), z = (row + 0.5) * 0.85, x = e == 0 ? -0.72 : 0.72; if (abs(z) > 4.3) continue; BLOCK(x, 1.42, z - 0.18, 0.42, 0.40, 0.05, vec3(0.05, 0.10, 0.24)) BLOCK(x, 1.12, z + 0.06, 0.42, 0.06, 0.22, vec3(0.05, 0.10, 0.24))
                    if (crew && hash21(vec2(row, float(e) + 3.0)) > 0.55) { float t = hitEgg(ro, rd, vec3(x * 1.12, 1.86, z - 0.02), vec3(0.09, 0.13, 0.11), nn); put(k, t, nn, faceOf(ro + rd * t - vec3(x * 1.12, 1.86, z - 0.02), skinOf(hash21(vec2(row, 5.0)))), 0.0); t = hitEgg(ro, rd, vec3(x * 1.12, 1.92, z - 0.05), vec3(0.10, 0.10, 0.11), nn); put(k, t, nn, hairOf(hash21(vec2(row, 7.0))), 0.0); t = hitEgg(ro, rd, vec3(x * 1.12, 1.48, z - 0.02), vec3(0.22, 0.30, 0.15), nn); put(k, t, nn, dye(hash21(vec2(row, 9.0))), 0.0); } }
                if (abs(ro.z) > 4.0) BLOCK(side * 1.9, 1.55, 4.5, 0.26, 0.45, 0.06, cloth)
            } else {
                for (int e = 0; e < 2; ++e) { float x = e == 0 ? -0.36 : 0.36; BLOCK(x, 0.80, -0.24, 0.23, 0.30, 0.055, cloth) BLOCK(x, 0.50, 0.04, 0.23, 0.07, 0.25, cloth) BLOCK(x, 1.19, -0.27, 0.12, 0.085, 0.04, cloth) if (!cab) BLOCK(x, 1.12, -1.06, 0.11, 0.07, 0.035, cloth) }
                if (!cab) { BLOCK(0.0, 0.78, -1.05, 0.62, 0.28, 0.06, cloth) BLOCK(0.0, 0.50, -0.80, 0.62, 0.08, 0.24, cloth) }
                BLOCK(0.0, 0.80, 0.86, 0.69, 0.13, 0.20, hard) BLOCK(side, 0.96, 0.74, 0.15, 0.04, 0.05, hard)
                // The wheel: a hoop, leaning back.
                { vec3 wn = normalize(vec3(0.0, 0.42, -0.90)), wc = vec3(side, 0.92, 0.50); float t = dot(wc - ro, wn) / dot(rd, wn); vec3 q = ro + rd * t - wc; float d = length(q); if (t > 0.0 && (abs(d - 0.165) < 0.016 || (abs(q.y) < 0.014 && d < 0.165) || d < 0.045)) put(k, t, wn, vec3(0.02), 0.0); }
                if (crew) {
                    float who = hash21(floor(vWorldPos.xz * 0.0) + float(int(vWhole.w * 0.0)) + float(code)); float t = hitEgg(ro, rd, vec3(side, 1.155, -0.10), vec3(0.078, 0.115, 0.098), nn); put(k, t, nn, faceOf(ro + rd * t - vec3(side, 1.155, -0.10), vec3(0.50, 0.30, 0.21)), 0.0); t = hitEgg(ro, rd, vec3(side, 1.200, -0.125), vec3(0.088, 0.095, 0.098), nn); put(k, t, nn, hairOf(who), 0.0);
                    t = hitEgg(ro, rd, vec3(side, 0.80, -0.08), vec3(0.215, 0.285, 0.125), nn); put(k, t, nn, vec3(0.09, 0.14, 0.24), 0.0); for (int e = 0; e < 2; ++e) { float x = e == 0 ? -1.0 : 1.0; t = hitRod(ro, rd, vec3(side + x * 0.19, 0.93, -0.04), vec3(side + x * 0.13, 0.94, 0.46), 0.042, nn); put(k, t, nn, vec3(0.09, 0.14, 0.24), 0.0); }
                }
            }
            // Where it leaves again: the lining, the trim below the glass, or out through the other side.
            vec3 far3 = (vec3(sign(rd.x) * wide, rd.y > 0.0 ? top : base, rd.z > 0.0 ? fore : rear) - ro) * inv; float gone = min(min(max(far3.x, 0.0), max(far3.y, 0.0)), max(far3.z, 0.0)); vec3 q = ro + rd * gone; vec3 through = opposite(normalize(-v), vWorldPos + vec3(3.0), fill);
            bool openAir = q.y > sill && q.y < top - 0.05 && !(cab && rd.z < 0.0 && gone == max(far3.z, 0.0)) && (bus ? fract(q.z / 1.55) > 0.05 : abs(q.z + 0.22) > 0.05 || gone != max(far3.x, 0.0));
            if (tBest < gone) { float facing = 0.45 + 0.35 * max(nBest.y, 0.0) + 0.30 * abs(nBest.x); seen = k.col * (ambient * 2.1 + sunCol * visible * 0.36) * facing; }
            else if (openAir) seen = through * 0.78; else seen = (q.y > sill ? vec3(0.20, 0.20, 0.19) : hard * 1.4) * (ambient * 1.2 + sunCol * visible * 0.12) * 0.6;
            if (bus) seen += (tBest < gone ? k.col * 2.2 : vec3(0.35)) * vec3(1.0, 0.92, 0.76) * smoothstep(0.35, 0.7, 1.0 - uDay) * 0.9;
        }
        seen *= dark2 && which != 2 ? 0.16 : which == 4 ? 1.0 : 0.80; if (dark2) f += 0.05;
        lit = seen * (1.0 - f) + mirror * f + direct;
    }
    if (puddle + glaze > 0.01) { vec3 d = reflect(-v, normalize(mix(n, vec3(0.0, 1.0, 0.0), 0.8))); lit = mix(lit, skyAt(normalize(vec3(d.x, max(d.y, 0.03), d.z))), (0.05 + 0.85 * pow(1.0 - ndv, 4.0)) * max(puddle, glaze * 0.8) * (0.4 + 0.6 * open)); }
    vec3 mirrorAdd = vec3(0.0);

    if (material == 4) {
        // A window by day is a dark room behind a mirror. The room varies from
        // pane to pane; the mirror shows the sky, more so at a glance.
        vec3 room = albedo * 0.16;
        vec3 wobble = (vec3(hash21(floor(vWorldPos.xz * 7.0) + floor(vWorldPos.y * 3.5)),
                            hash21(floor(vWorldPos.zx * 7.0) + 7.0), 0.5) - 0.5) * 0.10;
        vec3 bounced = normalize(reflect(-v, normalize(n + wobble * (pane ? 0.35 : 1.0)))), mirror = opposite(bounced, vWorldPos, ambient * 1.1 + sunCol * 0.30);
        // Dark glass is tinted: it shows more of the street and less of the room.
        float tinted = pane ? 1.0 - smoothstep(0.03, 0.16, dot(albedo, vec3(0.3, 0.6, 0.1))) : 0.0;
        float f = (pane ? 0.13 + 0.16 * tinted : 0.16) + (pane ? 0.80 : 0.84) * pow(1.0 - ndv, pane ? 4.0 : 4.0);
        lit = room * (0.5 + 0.5 * open) + mirror * f + direct;
        mirrorAdd = mirror * f * 0.5;
    }

    // What the grid lights. Lamplight falls from above, so the ground takes it
    // in full and walls only up to about the height of the lamp.
    float dark = 1.0 - uDay;
    vec4 grid = uLightScale.x > 0.0 ? texture(uLightMap, vWorldPos.xz * uLightScale) : vec4(uPowered, 0.5 * uPowered, 0.0, 0.0);
    float above = vWorldPos.y - (grid.a * 40.0 - 6.0);         // over the ground here
    grid.g *= 1.0 - smoothstep(0.45, 1.05, above);
    float supplied = step(0.5, grid.r);
    float lampOn = smoothstep(0.35, 0.7, dark);
    vec3 lampGlow = mix(vec3(1.0, 0.66, 0.34) * (0.30 + 0.70 * max(n.y, 0.0)), vec3(1.0, 0.93, 0.80) * (0.58 + 0.50 * max(n.y, 0.0)), 1.0 - smoothstep(0.06, 0.30, abs(grid.r - 0.647))) * grid.g * lampOn * open;      // street lamps are orange; floodlights are white, and come from all sides
    lit += albedo * (1.0 - metalness) * lampGlow * 1.5;

    // Emissive mask: alpha below 1 marks lamps and signs, which keep their
    // colour at night rather than going dark with the rest. On glass it is the
    // room's number instead.
)GLSL" R"GLSL(    if (material == 4 && pane) {
        const float metre = 0.1163; vec3 along = normalize(vec3(n.z, 0.0, -n.x)); float a = floor(vColor.a * 255.0 + 0.5) / 255.0;      // whole steps, or every pixel would pick its own
        float tall = clamp(paneUp, 0.05, 40.0), floors = max(1.0, floor(tall / 0.47 + 0.4)), storey = tall / floors, up = onPane.y * floors, level = floor(up); up = fract(up);
        float high = storey / metre, wide = clamp(paneWide / metre, 0.3, 200.0);
        int code = int(vSurface.z * 255.0 + 0.5), kind = code / 32; float pick = float(code - kind * 32) / 32.0;
        // A window in a wall belongs to a room of its own; a wall of glass is cut into bays.
        bool sheet = high > 2.35 || wide > 5.0; float H = sheet ? max(high, 2.6) : 2.8, big = sheet ? H / 3.0 : 1.0, W = kind > 3 ? max(6.4, wide + 0.9) : sheet ? 5.0 : max(wide + 0.9, 3.3), D = (kind == 2 ? 4.2 : kind == 4 ? 5.0 : kind == 5 ? 4.6 : 6.2) * big;
        float s = dot(vWorldPos, along) / metre, cell = floor(s / W), sill = sheet ? 0.0 : clamp(2.45 - high, 0.0, 1.0) * (kind > 3 ? 0.78 : 1.0);
        bool hall = kind == 6; if (hall) { sheet = true; big = 1.0; H = max(3.5, high + 0.6); D = int(pick * 4.0) == 0 ? 17.0 : int(pick * 4.0) == 1 ? 8.5 : 8.0; W = 1e4; cell = 0.0; sill = 0.22; }
        vec3 ro = vec3(hall ? s : sheet ? s - (cell + 0.5) * W : (onPane.x - 0.5) * wide, up * high + sill, 0.0) / big;
        float id = hall ? 3.0 : hash21(vec2((sheet ? cell : 0.0) + level * 17.0, pick * 91.0 + (sheet ? 0.0 : a * 40.0))) * 60.0;
        vec3 rd = vec3(dot(-v, along), -v.y, max(dot(v, n), 0.02)); rd = normalize(rd);
        float number = a <= 0.09 ? 0.02 : hash21(vec2(id, 4.4)), share = kind == 5 ? 0.78 : mix(uWindowsLit.x, uWindowsLit.y, kind == 2 ? 0.0 : 1.0);
        float on = step(number, share) * supplied * (kind == 2 ? smoothstep(0.25, 0.75, dark) : 1.0), busy = kind == 2 || kind == 5 ? 1.0 : smoothstep(0.18, 0.55, uWindowsLit.y); if (hall) { on = supplied; busy = 1.0; } if (kind != 2) busy *= supplied;
        float tone = hash21(vec2(id, 3.0)); vec3 bulb = kind == 2 ? mix(vec3(1.0, 0.60, 0.27), vec3(1.0, 0.76, 0.46), tone) : mix(vec3(1.0, 0.86, 0.68), vec3(0.92, 0.96, 1.0), step(0.4, tone));
        // Too far off to make anything out: just the usual brightness of a room.
        float near = 1.0 - smoothstep(0.022, 0.055, pixel); vec3 inside = vec3(0.24, 0.23, 0.21); float glow = kind == 2 ? 0.0 : 0.10, depth = 2.4; vec3 face = vec3(0.0, 0.0, -1.0);
        float shade = 1.0, lampDirect = 0.75, sunIn = 0.0, shine = 0.0; vec2 open2 = vec2(wide * 0.5, high) / big; float low = sill / big;
        bool jamb = false;
        if (near > 0.0) {
            // How thick the wall is: looking in at a slant, its cut edge comes first.
            vec3 deep = ro + rd * (0.20 / rd.z);
            if (!sheet && (abs(deep.x) > open2.x || deep.y < low || deep.y > low + open2.y)) {
                jamb = true; inside = vec3(0.60, 0.58, 0.54); glow = 0.0; depth = 0.1; float over = max(abs(deep.x) - open2.x, 0.0), under = max(low - deep.y, 0.0), top = max(deep.y - low - open2.y, 0.0);
                face = over > max(under, top) ? vec3(-sign(deep.x), 0.0, 0.0) : under > top ? vec3(0.0, 1.0, 0.0) : vec3(0.0, -1.0, 0.0); lampDirect = 0.15; shade = under > max(over, top) ? 1.25 : 0.75;
            } else {
                // Once to see what is there, then back towards the lamps and the sun to see what is in the way.
                vec3 box = vec3(W, H, D) / big, from = ro, dir = rd, at = vec3(0.0), m = vec3(0.0); vec3 sunDir = vec3(dot(l, along), l.y, -dot(l, n)); float far = 1e5; Look seenAt; float lampLit = 0.0;
                int rays = pixel < 0.030 ? clamp(uRoomRays, 1, 4) : 1;
                for (int i = 0; i < rays; ++i) {
                    vec3 hit, hn; Look k; if (hall) k = hallAt(from, dir, box.y, box.z, int(pick * 4.0), id, busy, uRoomTime, hit, hn); else k = roomAt(from, dir, box.x, box.y, box.z, kind, id, busy, uRoomTime, hit, hn);
                    if (i == 0) { seenAt = k; at = hit; m = hn; }
                    else if (i < 3) lampLit += step(far, tBest + 0.03) * max(dot(m, dir), 0.0) * 1.9 / (1.0 + far * far * 0.10);
                    else sunIn *= step(far, tBest + 0.03);
                    from = at + m * 0.012;
                    if (i < 2) { vec3 lamp = vec3(i == 0 ? -0.9 : 0.9, box.y - 0.06, box.z * (i == 0 ? 0.36 : 0.62)); if (hall) lamp = vec3(at.x + (i == 0 ? -1.1 : 0.9), box.y - 0.06, max(0.4, at.z - 0.7)); if (kind == 2) lamp = vec3(i == 0 ? -0.12 : 0.12, box.y - 0.25, box.z * 0.5); dir = lamp - from; far = length(dir); dir /= far; }
                    else { // Does the sun reach here, in through the pane?
                        if (sunDir.z > -0.02) break; far = from.z / -sunDir.z; vec3 q = from + sunDir * far; dir = sunDir; sunIn = max(dot(m, sunDir), 0.0) * (sheet ? step(q.y, box.y) : step(abs(q.x), open2.x) * step(low, q.y) * step(q.y, low + open2.y)); if (sunIn <= 0.0) break; }
                }
                if (rays > 1) lampDirect = mix(lampDirect, lampLit * 0.5, near);
                // Corners, and where things stand on the floor, gather dark.
                vec3 lo = vec3(at.x + box.x * 0.5, at.y, at.z), hi = vec3(box.x * 0.5 - at.x, box.y - at.y, box.z - at.z), off = 1.0 - abs(m);
                vec3 dim = 1.0 - 0.42 * exp(-max(min(lo, hi), 0.0) * 4.2) * off; dim.z = 1.0 - 0.42 * exp(-max(hi.z, 0.0) * 4.2) * off.z; shade = dim.x * dim.y * dim.z;
                if (abs(m.y) < 0.5) shade *= 0.72 + 0.28 * smoothstep(0.0, 0.9, at.y);
                // A polished floor or a table top catches the window.
                vec3 back = reflect(rd, m); float hitZ = back.z < -0.05 ? at.z / -back.z : 1e5; vec3 g = at + back * hitZ; shine = m.y > 0.8 && hitZ < 50.0 ? smoothstep(0.35, -0.10, abs(g.x) - (sheet ? 50.0 : open2.x)) * smoothstep(0.0, 0.3, g.y - low) * smoothstep(0.4, 0.0, g.y - (sheet ? box.y : low + open2.y)) * (0.10 + 0.5 * pow(1.0 - clamp(dot(-rd, m), 0.0, 1.0), 3.0)) : 0.0;
                inside = mix(inside, seenAt.col, near); glow = mix(glow, seenAt.glow, near); depth = mix(depth, at.z, near); face = mix(face, m, near); shade = mix(1.0, shade, near);
            }
        }
        // Daylight comes in at the glass and dies away; the lamps are overhead.
        vec3 day = (ambient * 0.75 + sunCol * visible * 0.10) * (0.10 + 0.62 * exp(-depth * 0.42)) * (0.42 + 0.62 * max(-face.z, 0.0) + 0.22 * max(face.y, 0.0) + 0.10 * abs(face.x)) * shade;
        vec3 lamps = bulb * on * mix(0.70, 0.85, dark) * (0.32 * shade + 0.95 * lampDirect);
        vec3 seen = inside * (day * 3.4 + lamps * 1.35) + inside * glow * mix(on, 1.0, step(0.75, glow) * step(glow, 0.85) * busy) * mix(1.1, 1.9, dark) * bulb;
        seen += (inside * 0.9 * sunIn + shine * 0.12) * sunCol * visible * near + shine * skyCol * 0.45 * near;
        // Blinds part way down on some, curtains drawn back in homes.
        float drawn = kind == 1 || kind == 4 || kind == 5 ? max(0.0, hash21(vec2(id, 6.6)) - 0.62) * 1.5 : 0.0, soft = pixel / storey;
        if (kind == 2) { float x = abs(onPane.x - 0.5) * 2.0, edge = 0.66 + 0.30 * hash21(vec2(id, 9.1)); if (!sheet && !jamb && x > edge) seen = (0.5 + 0.35 * dye(fract(pick * 7.3)) ) * (day * 0.9 + lamps * 0.42) * (0.75 + 0.25 * sin(x * 60.0)); }
        else if (!jamb && up > 1.0 - drawn) seen = vec3(0.60, 0.59, 0.55) * (day * 0.9 + lamps * 0.35) * mix(0.88, 0.70 + 0.36 * step(0.25, fract(up * high / 0.07)), 1.0 - smoothstep(0.1, 0.4, pixel / metre / 0.07));
        seen *= 1.0 - 0.78 * (1.0 - smoothstep(0.03, 0.16, dot(albedo, vec3(0.3, 0.6, 0.1))));
        if (sheet && kind != 3) seen *= mix(1.0, 0.25, smoothstep(0.90, 0.96, up) * near);                             // the floor above
        lit = seen * mix(vec3(1.0), albedo / max(max(albedo.r, max(albedo.g, albedo.b)), 0.05), 0.42) * 0.92 + mirrorAdd * 2.0 * mix(0.8, 0.6, on * dark) + direct;
    } else if (material == 4) {
        float a = vColor.a;
        if (a < 0.999 && dark > 0.02) {
            vec3 inward = vWorldPos - n * 0.2;
            float number = a > 0.03 ? a - 0.1 * step(0.09, a)
                                    : hash21(floor(vec2(inward.x + inward.z * 7.0, inward.y) / vec2(0.36, 0.45)) +
                                             floor(inward.xz * 1.3) * 3.7);
            float share = mix(uWindowsLit.x, uWindowsLit.y, step(0.5, grid.b));
            float on = step(number, share) * supplied * smoothstep(0.25, 0.75, dark);
            float tone = hash21(vec2(number * 57.0, 3.0));
            vec3 bulb = mix(mix(vec3(1.0, 0.62, 0.28), vec3(1.0, 0.80, 0.52), tone),
                            vec3(0.92, 0.95, 1.0), step(0.5, grid.b) * step(0.4, tone));
            lit = mix(lit, bulb * (0.55 + 0.75 * tone) + mirrorAdd, on);
        }
    } else if (material == 9) {                      // a street lamp's lens
        lit = mix(lit, vec3(3.2, 2.3, 1.35), lampOn * supplied);
    } else {
        // Painted lamps are bulbs, not beacons, until it gets dark.
        lit = mix(lit, albedo * mix(0.9, 1.9, max(dark, uLamps.w > 0.0 ? 0.6 : 0.0)), 1.0 - vColor.a);
    }

    if (uFieldStrength > 0.0) {
        // A map laid over the town: the town goes grey, the ground takes colour.
        vec4 whole = texture(uFieldMap, vWorldPos.xz * uFieldScale);
        vec2 f = whole.rg;
        vec3 bad = mix(vec3(0.62, 0.05, 0.04), vec3(0.80, 0.26, 0.01), uFieldSafe);
        vec3 mid = mix(vec3(0.78, 0.50, 0.04), vec3(0.62, 0.60, 0.55), uFieldSafe);
        vec3 fine = mix(vec3(0.05, 0.42, 0.10), vec3(0.02, 0.17, 0.62), uFieldSafe);
        vec3 ramp = f.r < 0.5 ? mix(bad, mid, f.r * 2.0) : mix(mid, fine, f.r * 2.0 - 1.0);
        if (uFieldColoured > 0.5) { ramp = whole.rgb / max(whole.a, 0.05) * whole.a; f.g = whole.a; }
        float grey = dot(lit, vec3(0.3, 0.55, 0.15));
        float flatness = n.y > 0.75 && (material == 6 || material == 5 || material == 11 || material == 12) ? 1.0 : 0.42;
        lit = mix(lit, vec3(grey) * 0.85 + 0.03, uFieldStrength);
        lit = mix(lit, ramp * (0.35 + grey * 1.1), uFieldStrength * f.g * flatness);
    }
    if (uGhost > 0.0) {
        float grey = dot(lit, vec3(0.3, 0.55, 0.15));
        lit = mix(lit, vec3(0.020, 0.028, 0.040) + vec3(grey) * vec3(0.10, 0.12, 0.15), uGhost);
    }

    // Distance fades to the sky behind it. Done before the tone curve so the
    // two match exactly at the horizon.
    float dist = length(vWorldPos - uCameraPos);
    float fog  = 1.0 - exp(-dist * uFogDensity);
    lit = mix(lit, airAt(vec3(-v.x, 0.02, -v.z)), clamp(fog, 0.0, 1.0));
    lit = finish(lit * uExposure);

    FragColor = vec4(lit * uTint.rgb, uTint.a);
}
)GLSL";
inline const char* const kVertexColorLitFS = kVertexColorLitFSText.c_str();

// Water gets its own pass: a moving surface, depth-tinted and translucent.
inline constexpr const char* kWaterVS = R"GLSL(
#version 330 core

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColor;

uniform mat4  uViewProjection;
)GLSL" CITYSCAPE_BEND_GLSL R"GLSL(uniform mat4  uModel;
uniform float uTime;

out vec4 vColor;
out vec3 vWorldPos;
out vec3 vNormal;

void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);

    // Two crossing waves so the surface never looks like it is sliding in one
    // direction. Amplitude is small: this is a readable city view, not a sea.
    float wave = sin(world.x * 0.55 + uTime * 1.6) * 0.045
               + sin(world.z * 0.41 - uTime * 1.1) * 0.038;
    world.y += wave * 0.35 * aColor.a;

    // Perturb the normal to match the displacement so highlights travel with
    // the waves instead of sitting still on a flat plane.
    vec3 n = normalize(vec3(
        -cos(world.x * 0.55 + uTime * 1.6) * 0.55 * 0.045,
        1.0,
        -cos(world.z * 0.41 - uTime * 1.1) * 0.41 * 0.038));

    vWorldPos   = world.xyz;
    vNormal     = n;
    vColor      = aColor;
    gl_Position = uViewProjection * bend(world);
}
)GLSL";

inline constexpr const char* kWaterFS = R"GLSL(
#version 330 core
)GLSL" CITYSCAPE_SKY_GLSL R"GLSL(

in vec4 vColor;
in vec3 vWorldPos;
in vec3 vNormal;

uniform vec3  uSunDirection;
uniform vec3  uSunColor;
uniform vec3  uSkyColor;
uniform float uFogDensity;
uniform vec3  uCameraPos;
uniform float uExposure;
uniform float uTime;
uniform sampler2D uLightMap;
uniform vec2      uLightScale;

out vec4 FragColor;

uniform mat4      uViewProjection;
)GLSL" CITYSCAPE_BEND_GLSL R"GLSL(uniform sampler2D uScene;           // the solid world, half size
uniform sampler2D uSceneDepth;
uniform float     uHasScene;
uniform float     uFar;             // the far plane
uniform float     uNearPlane;
uniform vec2      uWind;
uniform float     uFrozen;

float alongView(float depth) {
    float z = depth * 2.0 - 1.0;
    return 2.0 * uNearPlane * uFar / (uFar + uNearPlane - z * (uFar - uNearPlane));
}

// The surface as a spread of wind-driven waves: long ones first, each next one
// shorter, lower and turned a little further off the wind. Crests are pinched
// and troughs broad. Returns slope in xy and height in z. Waves too short for
// the pixel are left out, and their share of roughness reported in `lost`.
vec3 waves(vec2 p, float strength, float footprint, out float lost) {
    vec2 slope = vec2(0.0);
    float height = 0.0, freq = 0.9, amp = 0.050, total = 0.0;
    lost = 0.0;
    float heading = atan(uWind.y, uWind.x + 1e-4);
    for (int i = 0; i < 14; ++i) {
        float turn = heading + (hash21(vec2(float(i), 3.7)) - 0.5) * 2.6;
        vec2 d = vec2(cos(turn), sin(turn));
        float phase = dot(p, d) * freq + uTime * sqrt(9.8 * freq) * 0.42 + float(i) * 1.7;
        float w = exp(sin(phase) - 1.0);
        float keep = 1.0 - smoothstep(0.25, 0.9, footprint * freq * 0.32);
        slope  += d * (w * cos(phase)) * amp * freq * keep;
        height += (w - 0.45) * amp * keep;
        lost   += amp * freq * (1.0 - keep);
        // Each wave is carried a little by the ones under it.
        p += d * (w * cos(phase)) * amp * 0.35;
        freq *= 1.36; amp *= 0.735;
    }
    return vec3(slope, height) * strength;
}

void main() {
    vec3 toEye = uCameraPos - vWorldPos;
    float dist = length(toEye);
    vec3 viewDir = toEye / dist;
    float chart = vColor.a;                          // 0 at the shore, 1 over 2.2 deep
    vec2 p = vWorldPos.xz;
    float footprint = max(length(dFdx(p)), length(dFdy(p)));

    // The open sea has the whole wind to build on; a river has a few metres.
    float sea = smoothstep(0.25, 0.02, abs(vWorldPos.y)) * smoothstep(0.25, 1.0, chart);
    float breeze = clamp(length(uWind), 0.15, 2.0);
    float gust = 0.55 + 0.9 * fbm(p * 0.05 + uTime * 0.015);
    float strength = mix(0.36, 0.9, sea) * (0.45 + 0.55 * breeze) * gust * (0.25 + 0.75 * smoothstep(0.0, 0.3, chart));
    float lost;
    vec3 w = waves(p, strength, footprint, lost);
    vec3 n = normalize(vec3(-w.x, 1.0, -w.y));
    float rough = clamp(lost * strength * 0.9, 0.0, 0.6);

    // What lies under the surface along this line of sight, bent a little by
    // the waves. Anything standing in front of the water is not under it.
    vec4 clip = uViewProjection * bend(vec4(vWorldPos, 1.0));
    vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
    float here = clip.w;
    float metres = chart * 2.2 / max(viewDir.y, 0.25);
    vec3 bed = vec3(0.170, 0.145, 0.095);
    if (uHasScene > 0.5) {
        vec2 bent = uv + n.xz * 0.05 * clamp(chart * 3.0, 0.0, 1.0) / (1.0 + here * 0.06);
        float under = alongView(texture(uSceneDepth, bent).r);
        if (under < here) { bent = uv; under = alongView(texture(uSceneDepth, uv).r); }
        metres = max(under - here, 0.0);
        bed = toLinear(texture(uScene, bent).rgb) * 0.8;
    }
    // Red is swallowed first, then blue with the silt, then green.
    vec3 through = exp(-metres * mix(vec3(1.9, 1.15, 0.95), vec3(1.7, 0.66, 0.50), sea));
    vec3 deep = mix(mix(vec3(0.026, 0.037, 0.040), vec3(0.012, 0.024, 0.033), chart),
                    vec3(0.004, 0.020, 0.033), sea);
    float light = 0.30 + 0.95 * max(uSunDirection.y, 0.0);
    vec3 fill = uSunColor * light + uSkyColor * 0.9;
    // Sun coming through the thin top of a wave towards the eye.
    float against = pow(max(dot(viewDir, -normalize(vec3(uSunDirection.x, 0.0, uSunDirection.z) + 1e-4)), 0.0), 3.0);
    vec3 crest = vec3(0.02, 0.10, 0.085) * max(w.z, 0.0) * 14.0 * (0.25 + against) * sea;
    vec3 body = bed * through + (deep + crest) * fill * (1.0 - through);

    // Mirror. Ripples too fine to see spread the reflection and dim it.
    vec3 r = reflect(-viewDir, normalize(mix(n, vec3(0.0, 1.0, 0.0), 0.35)));
    r.y = max(abs(r.y), 0.01);
    r = normalize(r);
    vec3 mirror = skyAt(r);
    if (uHasScene > 0.5) {
        // Walk along the reflected ray until it goes behind something drawn.
        float step = 0.10 + dist * 0.006, t = step * (0.5 + hash21(gl_FragCoord.xy) * 0.5);
        for (int i = 0; i < 30; ++i) {
            vec4 c = uViewProjection * bend(vec4(vWorldPos + r * t, 1.0));
            vec2 at = c.xy / c.w * 0.5 + 0.5;
            if (c.w < 0.5 || at.x < 0.0 || at.x > 1.0 || at.y < 0.0 || at.y > 1.0) break;
            float seen = alongView(texture(uSceneDepth, at).r);
            float behind = c.w - seen;
            if (behind > 0.0 && behind < step * 2.5 + 0.4) {
                // Halve back to the edge.
                float lo = t - step, hi = t;
                for (int k = 0; k < 4; ++k) {
                    float m = (lo + hi) * 0.5;
                    vec4 q = uViewProjection * bend(vec4(vWorldPos + r * m, 1.0));
                    vec2 a = q.xy / q.w * 0.5 + 0.5;
                    if (q.w > alongView(texture(uSceneDepth, a).r)) { hi = m; at = a; } else lo = m;
                }
                vec2 edge = smoothstep(vec2(0.0), vec2(0.08), at) * smoothstep(vec2(0.0), vec2(0.08), 1.0 - at);
                mirror = mix(mirror, toLinear(texture(uScene, at).rgb) * 0.95, edge.x * edge.y);
                break;
            }
            step *= 1.13;
            t += step;
        }
    }
    float ndv = max(dot(n, viewDir), 0.0);
    float fresnel = 0.02 + 0.98 * pow(1.0 - ndv, 5.0 / (1.0 + rough * 1.5));
    fresnel *= 1.0 - rough * 0.55;
    vec3 lit = mix(body, mirror, clamp(fresnel, 0.0, 0.95));

    // The sun's road across the water: a tight glint on calm water, a broad
    // field of sparkle where there are waves.
    vec3 h = normalize(viewDir + normalize(uSunDirection));
    float wide = mix(900.0, 90.0, clamp(rough * 2.0 + footprint, 0.0, 1.0));
    lit += uSunColor * pow(max(dot(n, h), 0.0), wide) * mix(0.3, wide * 0.004 + 0.5, uDay) * (0.3 + fresnel);

    // Lamps on the bank, smeared across the surface.
    if (uLightScale.x > 0.0) {
        float lamp = texture(uLightMap, (p + n.xz * 1.6) * uLightScale).g;
        lit += vec3(1.0, 0.62, 0.30) * lamp * 0.05 * smoothstep(0.35, 0.7, 1.0 - uDay);
    }

    // Foam: a broken line that runs up the shore and back, and white caps
    // where the wind is strong enough to tip the crests over.
    float lap  = 0.10 + 0.07 * sin(uTime * 0.9 + fbm(p * 0.4) * 9.0);
    float lace = smoothstep(0.42, 0.64, fbm(p * 5.0 + uTime * 0.12));
    float foam = smoothstep(lap, lap * 0.2, metres) * lace * mix(0.35, 0.9, sea);
    foam += sea * smoothstep(1.0, 2.0, breeze) * smoothstep(0.045, 0.10, w.z) * lace;
    lit = mix(lit, vec3(0.80, 0.83, 0.84) * (uSunColor * light * 0.6 + uSkyColor), clamp(foam, 0.0, 0.85));

    if (uFrozen > 0.0) {
        // Lakes and slow rivers ice over from the edges in. The sea never does.
        float still = (1.0 - sea) * smoothstep(1.15 - uFrozen * 1.3, 1.35 - uFrozen * 1.3, 0.35 + 0.65 * smoothstep(1.0, 0.0, chart) + 0.2 * fbm(p * 0.6)); vec2 g = p * 0.9 + 0.35 * vec2(fbm(p * 0.8), fbm(p * 0.8 + 9.0)); float crack = min(abs(fract(g.x + 0.3 * sin(g.y * 1.7)) - 0.5), abs(fract(g.y * 0.8 + 0.3 * sin(g.x * 1.3)) - 0.5));
        vec3 sheet = mix(vec3(0.44, 0.56, 0.62), vec3(0.78, 0.84, 0.88), smoothstep(0.35, 0.7, fbm(p * 1.6))); sheet = mix(vec3(0.90, 0.94, 0.96), sheet, smoothstep(0.0, 0.018 + footprint * 0.5, crack)); float plain = 0.04 + 0.6 * pow(1.0 - max(viewDir.y, 0.0), 5.0);
        lit = mix(lit, mix(sheet * (uSunColor * max(uSunDirection.y, 0.0) * 0.55 + uSkyColor * 0.75), skyAt(normalize(vec3(-viewDir.x, max(viewDir.y, 0.02), -viewDir.z))), plain), still);
    }
    float fog  = 1.0 - exp(-dist * uFogDensity);
    lit = mix(lit, airAt(vec3(-viewDir.x, 0.02, -viewDir.z)), clamp(fog, 0.0, 1.0));
    lit = finish(lit * uExposure);
    // The bed is already in the colour, so only the very edge needs to fade.
    FragColor = vec4(lit, uHasScene > 0.5 ? smoothstep(0.0, 0.05, metres) : smoothstep(0.0, 0.10, chart));
}
)GLSL";

// Everything behind the world: one triangle over the whole screen.
// The finished picture again, sharp at one distance and soft either side.
inline constexpr const char* kLensVS = R"GLSL(
#version 330 core
out vec2 vNdc;
void main() { vNdc = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0); gl_Position = vec4(vNdc, 0.0, 1.0); }
)GLSL";
inline constexpr const char* kLensFS = R"GLSL(
#version 330 core
in vec2 vNdc;
uniform sampler2D uPicture;
uniform sampler2D uDepth;
uniform vec2  uTexel;
uniform float uNear, uFar, uFocus, uBlur;
out vec4 FragColor;
float away(vec2 uv) { float z = texture(uDepth, uv).r * 2.0 - 1.0; return 2.0 * uNear * uFar / (uFar + uNear - z * (uFar - uNear)); }
float soft(vec2 uv) { float d = away(uv); return clamp((abs(d - uFocus) / d - 0.10) * 2.2, 0.0, 1.0); }
void main() {
    vec2 uv = vNdc * 0.5 + 0.5;
    float here = soft(uv);
    vec3 sum = texture(uPicture, uv).rgb; float n = 1.0;
    for (int i = 1; i < 44; ++i) {
        float a = float(i) * 2.39996, r = sqrt(float(i) / 44.0);
        vec2 at = uv + vec2(cos(a), sin(a)) * r * uBlur * max(here, 0.12) * uTexel;
        // Something sharp does not smear into the blur behind it.
        float w = max(0.02, min(here, 1.0)) * mix(0.15, 1.0, soft(at)) ;
        vec3 c = texture(uPicture, at).rgb; w *= 1.0 + 2.0 * pow(dot(c, vec3(0.33)), 4.0);
        sum += c * w; n += w;
    }
    FragColor = vec4(sum / n, 1.0);
}
)GLSL";

inline constexpr const char* kSkyVS = R"GLSL(
#version 330 core
uniform mat4 uInverse;
out vec3 vNear;
out vec3 vFar;
void main() {
    vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    vec4 a = uInverse * vec4(p, -1.0, 1.0), b = uInverse * vec4(p, 1.0, 1.0);
    vNear = a.xyz / a.w;
    vFar  = b.xyz / b.w;
    gl_Position = vec4(p, 0.0, 1.0);
}
)GLSL";

inline constexpr const char* kSkyFS = R"GLSL(
#version 330 core
)GLSL" CITYSCAPE_SKY_GLSL R"GLSL(
in vec3 vNear;
in vec3 vFar;
uniform float uExposure;
out vec4 FragColor;
void main() {
    vec3 d = normalize(vFar - vNear);
    vec3 c = skyAt(vec3(d.x, max(d.y, 0.02), d.z));
    if (uSpace > 0.5) {
        c += vec3(1.0, 0.96, 0.90) * smoothstep(0.99955, 0.99975, dot(d, uTrueSun)) * 9.0 + vec3(1.0, 0.93, 0.85) * pow(max(dot(d, uTrueSun), 0.0), 900.0) * 1.1;
        if (uSpace < 1.5) {
            // Stars by the thousand, and the Earth, blue and white, half lit.
            vec3 a = abs(d); vec2 q = a.y > max(a.x, a.z) ? d.xz / a.y : a.x > a.z ? d.yz / a.x + 5.0 : d.xy / a.z + 11.0;
            vec2 g = q * 90.0, cell = floor(g); float who = hash21(cell); vec2 o = fract(g) - 0.5 - 0.6 * (vec2(hash21(cell + 3.0), hash21(cell + 8.0)) - 0.5);
            float star = step(0.90, who) * (1.0 - smoothstep(0.0, 0.10 + 0.10 * hash21(cell + 5.0), length(o))) * (0.25 + 1.6 * pow(hash21(cell + 13.0), 5.0));
            float cosr = dot(d, uMoon); const float R = 0.075;
            vec3 ex = normalize(cross(vec3(0, 1, 0), uMoon)), ey = cross(uMoon, ex); vec2 e = vec2(dot(d, ex), dot(d, ey)) / R; float rr = dot(e, e);
            if (cosr > 0.0 && rr < 1.0) {
                vec3 n = normalize(ex * e.x + ey * e.y - uMoon * sqrt(1.0 - rr)); vec2 m = e * 2.1 + 4.0;
                vec3 globe = mix(vec3(0.03, 0.12, 0.36), vec3(0.13, 0.22, 0.07), smoothstep(0.50, 0.56, fbm(m)));
                globe = mix(globe, vec3(0.92), smoothstep(0.46, 0.70, fbm(m * vec2(1.3, 2.4) + 9.0)) * 0.9); globe = mix(globe, vec3(0.95), smoothstep(0.80, 0.92, abs(e.y)));
                float lightOn = smoothstep(-0.08, 0.35, dot(n, uTrueSun)); c = globe * lightOn * 1.15 + vec3(0.20, 0.42, 0.9) * pow(rr, 5.0) * 0.5 * lightOn;
            } else c += vec3(0.85, 0.90, 1.0) * star + vec3(0.16, 0.34, 0.8) * exp(-max(rr - 1.0, 0.0) * 9.0) * 0.35 * step(0.0, cosr);
        }
        FragColor = vec4(finish(c * uExposure), 1.0);
        return;
    }
    float clear = 1.0 - uOvercast * 0.9;
    c += vec3(1.0, 0.85, 0.6) * smoothstep(0.9993, 0.9997, dot(d, uTrueSun)) * 6.0 * clear * uDay;
    float moon = smoothstep(0.9990, 0.9993, dot(d, uMoon));
    c += vec3(0.75, 0.80, 0.9) * moon * 1.2 * clear * (1.0 - uDay);
    vec2 cell = floor(d.xz / (d.y + 0.4) * 160.0);
    float star = step(0.9965, hash21(cell)) * smoothstep(0.02, 0.25, d.y) * (1.0 - moon);
    c += vec3(0.8) * star * hash21(cell + 7.0) * pow(1.0 - uDay, 3.0) * clear;
    FragColor = vec4(finish(c * uExposure), 1.0);
}
)GLSL";

// Smoke, flame and flashing lights. The normal carries where on the sprite
// this is, and the roughness byte whether it adds light or covers.
inline constexpr const char* kParticleVS = R"GLSL(
#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec4 aSurface;
uniform mat4 uViewProjection;
)GLSL" CITYSCAPE_BEND_GLSL R"GLSL(out vec3 vAt;
out vec4 vColor;
out float vGlow;
void main() {
    vAt = aNormal; vColor = aColor; vGlow = aSurface.x;
    gl_Position = uViewProjection * bend(vec4(aPosition, 1.0));
}
)GLSL";

inline constexpr const char* kParticleFS = R"GLSL(
#version 330 core
)GLSL" CITYSCAPE_SKY_GLSL R"GLSL(
in vec3 vAt;
in vec4 vColor;
in float vGlow;
out vec4 FragColor;
void main() {
    float r = length(vAt.xy);
    float soft = smoothstep(1.0, 0.0, r);
    float a = vColor.a * soft * (vAt.z < 0.0 ? soft : smoothstep(0.15, 0.75, soft * 0.9 + 0.7 * (fbm(vAt.xy * 1.7 + vAt.z) - 0.35)));
    vec3 c = vColor.rgb * mix(mix(0.22, 1.0, uDay), 1.0, vGlow);
    FragColor = vec4(c * a, a * (1.0 - vGlow));
}
)GLSL";

// Pools of light from headlamps, added on top of the road.
inline constexpr const char* kBeamFS = R"GLSL(
#version 330 core
in vec3 vNormal;
in vec4 vColor;
in vec4 vSurface;
in vec3 vWorldPos;
uniform float uStrength;
out vec4 FragColor;
void main() { FragColor = vec4(vColor.rgb * vColor.a * vColor.a * uStrength, 1.0); }
)GLSL";


// --- the picture buffer ------------------------------------------------------------
// How shut in each point is, from the depth of everything round it, and whether
// something small stands between it and the sun.
inline constexpr const char* kCornerFS = R"GLSL(
#version 330 core
in vec2 vNdc;
uniform sampler2D uDepth;
uniform mat4 uInverse, uViewProjection;
uniform vec3 uEye, uSun;
uniform vec2 uTexel;
uniform float uSunny;
uniform int uSamples;
out vec4 FragColor;
vec3 place(vec2 uv) { vec4 p = uInverse * vec4(vec3(uv, texture(uDepth, uv).r) * 2.0 - 1.0, 1.0); return p.xyz / p.w; }
float noise(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
void main() {
    vec2 uv = vNdc * 0.5 + 0.5; float z = texture(uDepth, uv).r; if (z >= 0.99999) { FragColor = vec4(1.0); return; }
    vec3 p = place(uv), r = place(uv + vec2(uTexel.x, 0)), l = place(uv - vec2(uTexel.x, 0)), t = place(uv + vec2(0, uTexel.y)), b = place(uv - vec2(0, uTexel.y));
    vec3 dx = distance(r, p) < distance(l, p) ? r - p : p - l, dy = distance(t, p) < distance(b, p) ? t - p : p - b, n = normalize(cross(dx, dy)), away = uEye - p; float dist = length(away); if (dot(n, away) < 0.0) n = -n;
    // Near enough and it is the crease of a sleeve; from the air, the gap between two houses.
    float reach = clamp(dist * 0.045, 0.05, 0.85); vec4 c = uViewProjection * vec4(p, 1.0); vec4 q = uViewProjection * vec4(p + normalize(cross(away, vec3(0.0, 1.0, 0.001))) * reach, 1.0);
    float across = clamp(length((q.xy / q.w - c.xy / c.w) * 0.5 / uTexel), 6.0, 110.0), spin = noise(gl_FragCoord.xy) * 6.2831853, shut = 0.0;
    for (int i = 0; i < uSamples; ++i) {
        float u = (float(i) + 0.5) / float(uSamples), a = spin + float(i) * 2.399963; vec2 at = uv + vec2(cos(a), sin(a)) * u * across * uTexel; if (any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) continue;
        vec3 v = place(at) - p; float d = length(v); shut += max(0.0, dot(n, v) / max(d, 1e-4) - 0.09) * smoothstep(reach * 1.6, reach * 0.3, d);
    }
    float open = clamp(1.0 - shut / float(uSamples) * 2.3, 0.0, 1.0);
    float sun = 1.0;
    if (uSunny > 0.0 && dist < 26.0 && dot(n, uSun) > 0.02) {
        float far = clamp(dist * 0.02, 0.012, 0.12), start = noise(gl_FragCoord.xy + 7.0);
        for (int i = 0; i < 10; ++i) { vec3 w = p + n * dist * 0.0012 + uSun * far * (float(i) + start) / 10.0; vec4 s = uViewProjection * vec4(w, 1.0); vec2 at = s.xy / s.w * 0.5 + 0.5; float gap = distance(w, uEye) - distance(place(at), uEye); if (gap > dist * 0.0012 && gap < far * 0.7) { sun = 0.0; break; } }
        sun = mix(1.0, sun, uSunny * smoothstep(26.0, 16.0, dist));
    }
    float fade = smoothstep(220.0, 90.0, dist);
    FragColor = vec4(mix(1.0, open, fade), mix(1.0, sun, fade), 0.0, 1.0);
}
)GLSL";
inline constexpr const char* kSoftenFS = R"GLSL(
#version 330 core
in vec2 vNdc;
uniform sampler2D uPicture, uDepth;
uniform vec2 uStep;
uniform float uNear, uFar;
out vec4 FragColor;
float away(vec2 uv) { float z = texture(uDepth, uv).r * 2.0 - 1.0; return 2.0 * uNear * uFar / (uFar + uNear - z * (uFar - uNear)); }
void main() {
    vec2 uv = vNdc * 0.5 + 0.5; float here = away(uv), n = 0.0; vec2 sum = vec2(0.0);
    for (int i = -4; i <= 4; ++i) { vec2 at = uv + uStep * float(i); float w = exp(-float(i * i) * 0.10) * max(0.0, 1.0 - abs(away(at) - here) / (here * 0.02)); sum += texture(uPicture, at).rg * w; n += w; }
    FragColor = vec4(n > 0.0 ? sum / n : texture(uPicture, uv).rg, 0.0, 1.0);
}
)GLSL";
inline constexpr const char* kApplyFS = R"GLSL(
#version 330 core
in vec2 vNdc;
uniform sampler2D uPicture;
out vec4 FragColor;
void main() { vec2 s = texture(uPicture, vNdc * 0.5 + 0.5).rg; float open = pow(s.r, 0.9); FragColor = vec4(mix(vec3(0.30, 0.32, 0.37), vec3(1.0), open) * mix(vec3(0.70, 0.73, 0.80), vec3(1.0), s.g), 1.0); }
)GLSL";
inline constexpr const char* kGlowFS = R"GLSL(
#version 330 core
in vec2 vNdc;
uniform sampler2D uPicture;
uniform vec2 uTexel;
uniform float uFirst;
out vec4 FragColor;
vec3 take(vec2 uv) { vec3 c = texture(uPicture, uv).rgb; if (uFirst > 0.5) { float b = max(c.r, max(c.g, c.b)); c = min(c * smoothstep(1.01, 1.8, b), vec3(5.0)); } return c; }
void main() {
    vec2 uv = vNdc * 0.5 + 0.5; vec3 c = take(uv) * 4.0;
    for (int i = 0; i < 4; ++i) c += take(uv + vec2(i % 2 == 0 ? -1.0 : 1.0, i < 2 ? -1.0 : 1.0) * uTexel);
    FragColor = vec4(c / 8.0, 1.0);
}
)GLSL";
inline constexpr const char* kFinalFS = R"GLSL(
#version 330 core
in vec2 vNdc;
uniform sampler2D uPicture, uGlow;
uniform vec2 uTexel;
uniform float uAmount;
uniform sampler2D uDepth; uniform vec4 uLens;      // near, far, how far off it is sharp, and how soft the rest goes (0 for all sharp)
out vec4 FragColor;
float off(vec2 uv) { float z = texture(uDepth, uv).r * 2.0 - 1.0; return 2.0 * uLens.x * uLens.y / (uLens.y + uLens.x - z * (uLens.y - uLens.x)); }
float blurOf(float d) { return clamp((1.0 - uLens.z / max(d, 0.01)) * 1.35 - 0.12, 0.0, 1.0) * uLens.w; }
vec3 at(vec2 uv) { return min(texture(uPicture, uv).rgb, vec3(1.0)); }
float bright(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
void main() {
    vec2 uv = vNdc * 0.5 + 0.5; vec3 m = at(uv), nw = at(uv + vec2(-1, -1) * uTexel), ne = at(uv + vec2(1, -1) * uTexel), sw = at(uv + vec2(-1, 1) * uTexel), se = at(uv + vec2(1, 1) * uTexel);
    // Take the jaggies off what the extra samples do not reach: thin highlights and cut-out leaves.
    float a = bright(nw), b = bright(ne), c = bright(sw), d = bright(se), e = bright(m), lo = min(e, min(min(a, b), min(c, d))), hi = max(e, max(max(a, b), max(c, d)));
    vec3 col = m;
    if (hi - lo > max(0.05, hi * 0.14)) {
        vec2 dir = vec2(-((a + b) - (c + d)), (a + c) - (b + d)); dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + max((a + b + c + d) * 0.03, 0.008)), vec2(-6.0), vec2(6.0)) * uTexel;
        vec3 x = 0.5 * (at(uv + dir * (1.0 / 3.0 - 0.5)) + at(uv + dir * (2.0 / 3.0 - 0.5))), y = x * 0.5 + 0.25 * (at(uv - dir * 0.5) + at(uv + dir * 0.5)); float k = bright(y); col = k < lo || k > hi ? x : y;
    } else col = clamp(m + (m - 0.25 * (nw + ne + sw + se)) * 0.18, min(m, min(min(nw, ne), min(sw, se))) * 0.94, max(m, max(max(nw, ne), max(sw, se))) * 1.04);
    if (uLens.w > 0.0) {
        // Face to face, the street behind goes soft, as it would through a camera.
        float mine = blurOf(off(uv)), spin = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2831853; if (mine > 0.02) { vec3 sum = col; float all = 1.0; for (int i = 0; i < 40; ++i) { float a = spin + float(i) * 2.399963, r = sqrt((float(i) + 0.5) / 40.0) * mine * 0.013; vec2 q = uv + vec2(cos(a), sin(a) * uTexel.y / uTexel.x) * r; float his = blurOf(off(q)); float w = step(r * 0.8, his * 0.013 + 1e-4); vec3 c = at(q); w *= 1.0 + 1.5 * smoothstep(0.7, 1.0, bright(c)); sum += c * w; all += w; } col = mix(col, sum / all, smoothstep(0.02, 0.12, mine)); }
    }
    vec3 glow = texture(uGlow, uv).rgb * uAmount * 0.32; col = 1.0 - (1.0 - col) * exp(-glow);
    col = mix(vec3(bright(col)), col, 1.07); col = mix(col, col * col * (3.0 - 2.0 * col), 0.16);
    vec2 v = vNdc * 0.62; col *= 1.0 - 0.16 * smoothstep(0.25, 0.85, dot(v, v));
    col += (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0;
    FragColor = vec4(col, 1.0);
}
)GLSL";

// One blade of grass for every three triangles, wherever the map says it grows.
inline constexpr const char* kTurfVS = R"GLSL(
#version 330 core
uniform sampler2D uHeights, uTiles;
uniform mat4 uViewProjection;
)GLSL" CITYSCAPE_BEND_GLSL R"GLSL(uniform vec2 uCentre, uWind, uSize;
uniform float uRadius, uTime;
uniform int uAcross;
out vec3 vNormal;
out vec4 vColor;
out vec4 vSurface;
out vec3 vWorldPos;
out vec2 vTex;
float hash(vec2 p) { p = fract(p * vec2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x * 7.13); }
float high(ivec2 c) { return texelFetch(uHeights, clamp(c, ivec2(0), ivec2(uSize)), 0).r; }
void main() {
    int blade = gl_VertexID / 9, corner = gl_VertexID % 9; float gap = 2.0 * uRadius / float(uAcross);
    vec2 cell = floor(uCentre / gap) + vec2(float(blade % uAcross), float(blade / uAcross)) - float(uAcross / 2); vec2 who = mod(cell, 4096.0);
    float h1 = hash(who), h2 = hash(who + 71.7), h3 = hash(who + 19.3), h4 = hash(who + 113.1); vec2 at = (cell + vec2(h1, h2)) * gap;
    vNormal = vec3(0, 1, 0); vColor = vec4(1); vSurface = vec4(0.92, 0.0, 0.10, 6.0 / 255.0); vWorldPos = vec3(0); vTex = vec2(0); gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    if (any(lessThan(at, vec2(0.02))) || any(greaterThan(at, uSize - 0.02))) return;
    vec4 tile = texelFetch(uTiles, ivec2(at), 0); float far = length(at - uCentre) / uRadius, clump = hash(floor(at * 2.6) + 5.0);
    if (h3 > tile.a * (0.55 + 0.75 * clump) || far > 0.99) return;
    ivec2 k = ivec2(at); vec2 f = at - vec2(k); float y = mix(mix(high(k), high(k + ivec2(1, 0)), f.x), mix(high(k + ivec2(0, 1)), high(k + ivec2(1, 1)), f.x), f.y);
    float tall = (0.018 + 0.022 * h4 * h4 + 0.018 * clump * h2) * smoothstep(1.0, 0.65, far) * (0.5 + 0.5 * tile.a), wide = max(gap * 0.17, 0.0016) * (0.8 + 0.6 * h1), turn = h2 * 6.2831853;
    const float up[9] = float[9](0.0, 0.0, 0.55, 0.0, 0.55, 0.55, 0.55, 0.55, 1.0); const float side[9] = float[9](-1.0, 1.0, -0.75, 1.0, 0.75, -0.75, -0.75, 0.75, 0.0);
    float u = up[corner]; vec2 along = vec2(cos(turn), sin(turn)), lean = vec2(cos(turn + 1.7), sin(turn + 1.7)) * (0.25 + 0.6 * h1);
    float gust = sin(uTime * 1.7 + at.x * 0.9 + at.y * 0.6) * 0.5 + sin(uTime * 3.1 + at.x * 2.3 + h3 * 3.0) * 0.25 + 0.6; lean += uWind * 0.10 * gust;
    vec3 p = vec3(at.x, y - 0.002, at.y) + vec3(along.x, 0.0, along.y) * side[corner] * wide + vec3(lean.x, 0.0, lean.y) * tall * u * u + vec3(0.0, tall * u * (1.0 - 0.18 * u * dot(lean, lean)), 0.0);
    vWorldPos = p; vNormal = normalize(vec3(lean.x * 0.35 * u, 1.0, lean.y * 0.35 * u) + vec3(along.y, 0.0, -along.x) * 0.25 * (h4 - 0.5));
    // Dark down among the stems, paler and yellower at the tips.
    vec3 c = tile.rgb * mix(0.86, 1.22, u) * (0.86 + 0.30 * h3); c = mix(c, c * vec3(1.10, 1.04, 0.80), u * 0.5 * h1); vColor = vec4(c, 1.0);
    gl_Position = uViewProjection * bend(vec4(p, 1.0));
}
)GLSL";

} // namespace cityscape::shaders
