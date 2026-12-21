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

uniform mat4 uViewProjection;
uniform mat4 uModel;

out vec3 vNormal;
out vec4 vColor;
out vec3 vWorldPos;

void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    vWorldPos  = world.xyz;
    // Model transforms are rigid (rotation and uniform scale only), so the
    // normal can ride the same matrix without an inverse-transpose.
    vNormal    = normalize(mat3(uModel) * aNormal);
    vColor     = aColor;
    gl_Position = uViewProjection * world;
}
)GLSL";

inline constexpr const char* kVertexColorLitFS = R"GLSL(
#version 330 core

in vec3 vNormal;
in vec4 vColor;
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

void main() {
    vec3 n = normalize(vNormal);

    // Hemisphere ambient: sky from above, warm bounce from below. Cheap, and
    // it keeps shadowed faces readable instead of crushing them to black.
    float hemi = n.y * 0.5 + 0.5;
    vec3 ambient = mix(uGroundColor, uSkyColor, hemi);

    float ndl = max(dot(n, normalize(uSunDirection)), 0.0);
    // Wrapped diffuse softens the terminator, which suits the stylised look.
    float wrapped = ndl * 0.82 + 0.18;

    // Cast shadows take out the direct sun only. The ambient term stays, so
    // what is in shadow is still readable rather than black.
    float visible = mix(1.0, sunVisibility(vWorldPos, ndl), uShadowStrength);
    wrapped *= visible;

    vec3 lit = vColor.rgb * (ambient + uSunColor * wrapped);

    // Emissive mask: alpha below 1 marks lit windows and signs, which should
    // keep their colour at night rather than going dark with the rest.
    float emissive = 1.0 - vColor.a;
    lit = mix(lit, vColor.rgb, emissive);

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
