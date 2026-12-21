// ---------------------------------------------------------------------------
//  GLSL 3.30 core shader sources.
//
//  Kept as string literals so a built game is a single executable with no
//  loose data files beside it.
// ---------------------------------------------------------------------------
#pragma once

namespace cityscape::shaders {

// Common vertex stage: everything in the world is flat-shaded vertex-coloured
// geometry, so one vertex shader serves the whole scene.

// Depth-only, for filling the shadow map. Position is all that matters, so
// the vertex format is shared with the lit pass and the rest is ignored.
inline constexpr const char* kShadowDepthVS = R"GLSL(
#version 330 core

layout(location = 0) in vec3 aPosition;

uniform mat4 uLightViewProjection;
uniform mat4 uModel;

void main() {
    gl_Position = uLightViewProjection * uModel * vec4(aPosition, 1.0);
}
)GLSL";

inline constexpr const char* kShadowDepthFS = R"GLSL(
#version 330 core
void main() {}
)GLSL";

inline constexpr const char* kVertexColorLitVS = R"GLSL(
#version 330 core

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec4 aSurface;   // roughness, metalness, specular, spare

uniform mat4 uViewProjection;
uniform mat4 uModel;

out vec3 vNormal;
out vec4 vColor;
out vec4 vSurface;
out vec3 vWorldPos;

void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    vWorldPos  = world.xyz;
    // Model transforms are rigid (rotation and uniform scale only), so the
    // normal can ride the same matrix without an inverse-transpose.
    vNormal    = normalize(mat3(uModel) * aNormal);
    vColor     = aColor;
    vSurface   = aSurface;
    gl_Position = uViewProjection * world;
}
)GLSL";

inline constexpr const char* kVertexColorLitFS = R"GLSL(
#version 330 core

in vec3 vNormal;
in vec4 vColor;
in vec4 vSurface;
in vec3 vWorldPos;

uniform vec3  uSunDirection;   // points from the surface towards the sun
uniform vec3  uSunColor;
uniform vec3  uSkyColor;       // ambient from above
uniform vec3  uGroundColor;    // bounce from below
uniform vec3  uFogColor;
uniform float uFogDensity;
uniform vec3  uCameraPos;
// Multiplied over the final colour. Used to draw the placement ghost tinted
// and translucent through the same pipeline as everything else.
uniform vec4  uTint;

uniform mat4      uLightViewProjection;
uniform sampler2D uShadowMap;
uniform float     uShadowTexel;     // 1 / resolution; 0 disables shadowing
uniform float     uShadowStrength;
uniform float     uExposure;

uniform mat4      uTopViewProjection;   // straight down, for sky occlusion
uniform sampler2D uTopMap;
uniform float     uTopTexel;
uniform float     uTopDepthRange;       // world units covered by 0..1
uniform float     uNight;               // 0 day, 1 dark: how lit the windows are

out vec4 FragColor;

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
    float fade = 1.0 - smoothstep(size.y * 0.25, size.y * 0.7, w);
    return vec2(line * fade, mix(0.5, hash21(cell), fade));
}

// Every surface texture in the game, worked out from world position. Buildings
// only ever turn by right angles, so projecting along the dominant axis works.
vec3 surfaceTexture(int m, vec3 albedo, vec3 p, vec3 n, inout float roughness) {
    if (m == 0 || m == 4) return albedo;
    vec3 an = abs(n);
    vec2 uv = an.y > 0.75 ? p.xz : (an.x > an.z ? p.zy : p.xy);
    float grime = 0.86 + 0.28 * fbm(uv * 1.7);

    if (m == 2) {                                   // brick
        vec2 b = courses(uv, vec2(0.13, 0.044), 0.0035, 0.5);
        vec3 c = albedo * (0.74 + 0.52 * b.y) * grime;
        c = mix(c, c * vec3(1.12, 0.92, 0.84), step(0.8, b.y));
        return mix(c, vec3(0.42, 0.39, 0.34) * grime, b.x * 0.75);
    }
    if (m == 1) {                                   // dressed stone, concrete
        vec2 b = courses(uv, vec2(0.30, 0.131), 0.004, 0.5);
        vec3 c = albedo * 1.18 * (0.9 + 0.2 * b.y) * grime * (0.95 + 0.1 * vnoise(uv * 60.0));
        return c * (1.0 - 0.28 * b.x);
    }
    if (m == 3) {                                   // roof tiles, following the slope
        vec2 r = an.y > 0.98 ? p.xz : (an.x > an.z ? p.zy : p.xy);
        r.y /= max(sqrt(1.0 - n.y * n.y), 0.25);
        vec2 size = vec2(0.11, 0.105);
        vec2 b = courses(r, size, 0.004, 0.5);
        float lap = fract(r.y / size.y);
        float w = fwidth(r.y) / size.y;
        float lapShade = mix(1.0, 0.72 + 0.42 * lap, 1.0 - smoothstep(0.3, 0.9, w));
        return albedo * (0.76 + 0.48 * b.y) * lapShade * grime * (1.0 - 0.45 * b.x);
    }
    if (m == 5) {                                   // asphalt
        float patches = smoothstep(0.55, 0.62, fbm(p.xz * 0.9 + 40.0));
        float grain = 0.84 + 0.32 * hash21(floor(p.xz * 70.0));
        return albedo * mix(1.0, 0.8, patches) * grain * (0.85 + 0.3 * fbm(p.xz * 3.0));
    }
    if (m == 6) {                                   // turf, soil, sand, snow
        float broad = fbm(p.xz * 0.45);
        float mid   = fbm(p.xz * 2.6 + 9.0);
        float w     = fwidth(p.x) + fwidth(p.z);
        float blade = mix(vnoise(p.xz * vec2(46.0, 30.0)), 0.5, smoothstep(0.02, 0.09, w));
        vec3 c = albedo * (0.66 + 0.34 * broad + 0.24 * mid + 0.26 * blade);
        return mix(c, c * vec3(1.18, 1.02, 0.72), smoothstep(0.52, 0.8, mid) * 0.5);
    }
    if (m == 7) {                                   // render: stains run downward
        float streak = fbm(vec2(uv.x * 9.0, uv.y * 0.9));
        return albedo * (0.86 + 0.2 * streak) * (0.97 + 0.06 * vnoise(uv * 80.0));
    }
    // roofing felt: strips, patches and standing damp
    float seam = 1.0 - smoothstep(0.01, 0.02 + fwidth(p.x), abs(fract(p.x / 0.6) - 0.5) * 0.6);
    return albedo * (0.72 + 0.5 * fbm(p.xz * 2.2)) * (1.0 - 0.25 * seam);
}

// What a reflection or a miss sees: horizon haze up to a deeper blue.
vec3 skyAt(vec3 d) {
    vec3 zenith = vec3(0.10, 0.23, 0.50), horizon = vec3(0.55, 0.66, 0.76);
    vec3 sky = mix(horizon, zenith, pow(clamp(d.y, 0.0, 1.0), 0.55));
    float cloud = smoothstep(0.52, 0.78, fbm(d.xz / max(d.y + 0.25, 0.1) * 1.6));
    sky = mix(sky, vec3(0.85), cloud * 0.7 * clamp(d.y * 3.0, 0.0, 1.0));
    vec3 city = vec3(0.10, 0.10, 0.11);             // below the horizon
    return mix(city, sky, smoothstep(-0.06, 0.05, d.y)) * dot(uSunColor, vec3(0.33));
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

// Colours are authored the way a painter picks them, which is in gamma
// space. Lighting maths only behaves if it is done on linear values, so
// everything is converted on the way in and back again at the end. Skipping
// this is what makes a scene look like flat coloured plastic.
vec3 toLinear(vec3 c) { return pow(c, vec3(2.2)); }
vec3 toGamma(vec3 c)  { return pow(c, vec3(1.0 / 2.2)); }

// Filmic curve, so bright surfaces roll off into white instead of clipping
// flat and losing all their shape.
vec3 tonemap(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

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

    // Surface colours are authored in gamma and have to be decoded. Light
    // colours are intensities, not pictures of anything, so they are already
    // linear: decoding them as well darkened the whole scene twice over.
    int  material = int(vSurface.w * 255.0 + 0.5);
    vec3 albedo = surfaceTexture(material, toLinear(vColor.rgb), vWorldPos, n, roughness);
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
    ambient *= open;
    // Sunlit ground lights the walls that face it.
    ambient += sunCol * vec3(0.30, 0.28, 0.22) * 0.16 * (1.0 - hemi * 0.8) * open;

    // Cast shadows take out the direct sun only. The ambient term stays, so
    // what is in shadow is still readable rather than black.
    float visible = mix(1.0, sunVisibility(vWorldPos, ndl), uShadowStrength);
    wrapped *= visible;

    // Metal has no diffuse of its own: its colour comes out of the
    // reflection instead, which is what makes it look like metal.
    vec3 diffuse = albedo * (1.0 - metalness) * (ambient + sunCol * wrapped);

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

    if (material == 4) {
        // A window by day is a dark room behind a mirror. The room varies from
        // pane to pane; the mirror shows the sky, more so at a glance.
        vec3 room = albedo * 0.16;
        vec3 wobble = (vec3(hash21(floor(vWorldPos.xz * 3.0) + floor(vWorldPos.y * 1.5)),
                            hash21(floor(vWorldPos.zx * 3.0) + 7.0), 0.5) - 0.5) * 0.10;
        vec3 mirror = skyAt(normalize(reflect(-v, normalize(n + wobble))));
        float f = 0.16 + 0.84 * pow(1.0 - ndv, 4.0);
        lit = room * (0.5 + 0.5 * open) + mirror * f + direct;
    }

    // Emissive mask: alpha below 1 marks lit windows and signs, which should
    // keep their colour at night rather than going dark with the rest.
    float emissive = 1.0 - vColor.a;
    if (material == 4) emissive *= uNight;            // windows light up after dark
    lit = mix(lit, albedo * 1.15, emissive);

    // Tone map in linear, then fog in display space: fog is what the air
    // between here and there looks like, not another light source.
    lit = toGamma(tonemap(lit * uExposure));

    float dist = length(vWorldPos - uCameraPos);
    float fog  = 1.0 - exp(-dist * uFogDensity);
    lit = mix(lit, uFogColor, clamp(fog, 0.0, 1.0));

    FragColor = vec4(lit * uTint.rgb, uTint.a);
}
)GLSL";

// Water gets its own pass: a moving surface, depth-tinted and translucent.
inline constexpr const char* kWaterVS = R"GLSL(
#version 330 core

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColor;

uniform mat4  uViewProjection;
uniform mat4  uModel;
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
    world.y += wave;

    // Perturb the normal to match the displacement so highlights travel with
    // the waves instead of sitting still on a flat plane.
    vec3 n = normalize(vec3(
        -cos(world.x * 0.55 + uTime * 1.6) * 0.55 * 0.045,
        1.0,
        -cos(world.z * 0.41 - uTime * 1.1) * 0.41 * 0.038));

    vWorldPos   = world.xyz;
    vNormal     = n;
    vColor      = aColor;
    gl_Position = uViewProjection * world;
}
)GLSL";

inline constexpr const char* kWaterFS = R"GLSL(
#version 330 core

in vec4 vColor;
in vec3 vWorldPos;
in vec3 vNormal;

uniform vec3  uSunDirection;
uniform vec3  uSunColor;
uniform vec3  uSkyColor;
uniform vec3  uFogColor;
uniform float uFogDensity;
uniform vec3  uCameraPos;

uniform float uTime;

out vec4 FragColor;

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
float ripple(vec2 p) {
    return vnoise(p * 3.1 + vec2(uTime * 0.5, uTime * 0.2)) * 0.6 +
           vnoise(p * 7.3 - vec2(uTime * 0.3, uTime * 0.6)) * 0.3;
}

void main() {
    vec3 n = normalize(vNormal);
    vec3 viewDir = normalize(uCameraPos - vWorldPos);

    // Vertex alpha carries depth: shallow water is clearer and lighter.
    float depth = vColor.a;

    vec3 shallow = vec3(0.16, 0.34, 0.33);
    vec3 deep    = vec3(0.03, 0.12, 0.19);
    vec3 base    = mix(shallow, deep, depth);

    // Ripples: two drifting noise fields, tilting the normal. The big waves
    // are in the vertices; these are what catch the light.
    vec2 p = vWorldPos.xz;
    float e = 0.05;
    float h0 = ripple(p), hx = ripple(p + vec2(e, 0.0)), hz = ripple(p + vec2(0.0, e));
    float calm = 1.0 / (1.0 + length(vWorldPos - uCameraPos) * 0.035);
    n = normalize(n + vec3(h0 - hx, 0.0, h0 - hz) * 1.5 * calm);

    vec3 sunDir = normalize(uSunDirection);
    vec3 lit = base * (0.55 + 0.6 * max(dot(n, sunDir), 0.0)) * dot(uSunColor, vec3(0.28));

    vec3 r = reflect(-viewDir, n);
    vec3 sky = mix(vec3(0.68, 0.76, 0.83), vec3(0.22, 0.38, 0.60), pow(clamp(r.y, 0.0, 1.0), 0.6));
    float fresnel = 0.04 + 0.96 * pow(1.0 - max(dot(n, viewDir), 0.0), 4.0);
    lit = mix(lit, sky * dot(uSunColor, vec3(0.28)), clamp(fresnel, 0.0, 0.9));
    lit += uSunColor * pow(max(dot(r, sunDir), 0.0), 220.0) * 1.1;

    float dist = length(vWorldPos - uCameraPos);
    float fog  = 1.0 - exp(-dist * uFogDensity);
    lit = mix(lit, uFogColor, clamp(fog, 0.0, 1.0));

    // Shallow edges fade out so the shoreline is a soft meeting rather than a
    // hard polygon seam against the sand.
    float alpha = mix(0.35, 0.94, smoothstep(0.0, 0.45, depth));
    FragColor = vec4(lit, alpha);
}
)GLSL";

} // namespace cityscape::shaders
