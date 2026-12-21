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

out vec4 FragColor;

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
    vec3 albedo = toLinear(vColor.rgb);
    vec3 sunCol = uSunColor;
    vec3 skyCol = uSkyColor;
    vec3 grdCol = uGroundColor;

    // Hemisphere ambient: sky from above, warm bounce from below. Cheap, and
    // it keeps shadowed faces readable instead of crushing them to black.
    float hemi = n.y * 0.5 + 0.5;
    vec3 ambient = mix(grdCol, skyCol, hemi);

    float ndl = max(dot(n, l), 0.0);
    // Wrapped diffuse softens the terminator, which suits the stylised look.
    float wrapped = ndl * 0.82 + 0.18;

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

    // Emissive mask: alpha below 1 marks lit windows and signs, which should
    // keep their colour at night rather than going dark with the rest.
    float emissive = 1.0 - vColor.a;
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

out vec4 FragColor;

void main() {
    vec3 n = normalize(vNormal);
    vec3 viewDir = normalize(uCameraPos - vWorldPos);

    // Vertex alpha carries depth: shallow water is clearer and lighter.
    float depth = vColor.a;

    vec3 shallow = vec3(0.38, 0.68, 0.70);
    vec3 deep    = vec3(0.07, 0.21, 0.38);
    vec3 base    = mix(shallow, deep, depth);

    float ndl = max(dot(n, normalize(uSunDirection)), 0.0);
    vec3 lit = base * (uSkyColor * 0.55 + uSunColor * (ndl * 0.5 + 0.5));

    // Specular glint, and a Fresnel rim so grazing angles turn sky-coloured.
    vec3 halfway = normalize(normalize(uSunDirection) + viewDir);
    float spec = pow(max(dot(n, halfway), 0.0), 64.0);
    lit += uSunColor * spec * 0.6;

    float fresnel = pow(1.0 - max(dot(n, viewDir), 0.0), 3.0);
    lit = mix(lit, uSkyColor, fresnel * 0.45);

    float dist = length(vWorldPos - uCameraPos);
    float fog  = 1.0 - exp(-dist * uFogDensity);
    lit = mix(lit, uFogColor, clamp(fog, 0.0, 1.0));

    // Shallow edges fade out so the shoreline is a soft meeting rather than a
    // hard polygon seam against the sand.
    float alpha = mix(0.72, 0.95, depth);
    FragColor = vec4(lit, alpha);
}
)GLSL";

} // namespace cityscape::shaders
