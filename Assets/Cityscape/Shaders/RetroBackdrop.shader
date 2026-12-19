// Cityscape - the main menu's synthwave backdrop, drawn entirely in the fragment shader.
//
// Sky gradient, starfield, slitted sun, mountain ridges, horizon glow and a perspective grid
// that scrolls towards the viewer. Doing it in a shader rather than as generated textures means
// the grid animates for free and the whole thing costs one full-screen quad.
Shader "Cityscape/RetroBackdrop"
{
    Properties
    {
        _SkyTop ("Sky Top", Color) = (0.05, 0.01, 0.15, 1)
        _SkyHorizon ("Sky Horizon", Color) = (0.28, 0.03, 0.36, 1)
        _GroundColor ("Ground", Color) = (0.06, 0.0, 0.12, 1)

        _SunTop ("Sun Top", Color) = (1.0, 0.89, 0.38, 1)
        _SunBottom ("Sun Bottom", Color) = (1.0, 0.21, 0.56, 1)
        _SunRadius ("Sun Radius", Range(0.05, 0.6)) = 0.21
        _SunHeight ("Sun Height", Range(0, 1)) = 0.60

        _GridNear ("Grid Near", Color) = (0.0, 0.95, 1.0, 1)
        _GridFar ("Grid Far", Color) = (0.75, 0.12, 0.47, 1)
        _GridScroll ("Grid Scroll Speed", Range(0, 2)) = 0.35
        _GridDensity ("Grid Density", Range(2, 40)) = 14

        _Horizon ("Horizon Line", Range(0, 1)) = 0.44
        _StarAmount ("Star Amount", Range(0, 1)) = 0.6
        _MountainHeight ("Mountain Height", Range(0, 0.3)) = 0.09

        /// Set to 0 by the accessibility layer to stop all movement.
        _Motion ("Motion", Range(0, 1)) = 1

        /// Screen width over height, supplied each frame. Without it the sun is an ellipse.
        _Aspect ("Aspect", Float) = 1.777
    }

    SubShader
    {
        Tags { "Queue"="Background" "RenderType"="Opaque" "IgnoreProjector"="True" "PreviewType"="Plane" }
        Cull Off
        ZWrite Off
        ZTest Always
        Blend Off

        Pass
        {
            CGPROGRAM
            #pragma vertex vert
            #pragma fragment frag
            #include "UnityCG.cginc"

            struct appdata
            {
                float4 vertex : POSITION;
                float2 uv : TEXCOORD0;
                float4 color : COLOR;
            };

            struct v2f
            {
                float4 pos : SV_POSITION;
                float2 uv : TEXCOORD0;
                float4 color : COLOR;
            };

            fixed4 _SkyTop, _SkyHorizon, _GroundColor;
            fixed4 _SunTop, _SunBottom;
            fixed4 _GridNear, _GridFar;
            half _SunRadius, _SunHeight;
            half _GridScroll, _GridDensity;
            half _Horizon, _StarAmount, _MountainHeight, _Motion;
            half _Aspect;

            v2f vert (appdata v)
            {
                v2f o;
                o.pos = UnityObjectToClipPos(v.vertex);
                o.uv = v.uv;
                o.color = v.color;
                return o;
            }

            float hash21(float2 p)
            {
                p = frac(p * float2(123.34, 456.21));
                p += dot(p, p + 45.32);
                return frac(p.x * p.y);
            }

            // Value noise, used only for the mountain silhouettes.
            float valueNoise(float x)
            {
                float i = floor(x);
                float f = frac(x);
                float a = hash21(float2(i, 0.0));
                float b = hash21(float2(i + 1.0, 0.0));
                f = f * f * (3.0 - 2.0 * f);
                return lerp(a, b, f);
            }

            float ridgeHeight(float x, float seed, float octaves)
            {
                float h = 0.0;
                float amp = 0.5;
                float freq = 3.0;
                for (int i = 0; i < 3; i++)
                {
                    h += valueNoise(x * freq + seed) * amp;
                    amp *= 0.5;
                    freq *= 2.3;
                }
                return h;
            }

            fixed4 frag (v2f i) : SV_Target
            {
                float2 uv = i.uv;
                float horizon = _Horizon;
                float t = _Time.y * _Motion;

                float3 col;

                // ---- Sky or ground base -------------------------------------
                if (uv.y > horizon)
                {
                    float k = saturate((uv.y - horizon) / max(0.0001, 1.0 - horizon));
                    col = lerp(_SkyHorizon.rgb, _SkyTop.rgb, k);

                    // Stars thin out towards the horizon.
                    float2 cell = floor(uv * float2(180.0, 110.0));
                    float star = hash21(cell);
                    float threshold = lerp(0.9995, 0.986, _StarAmount * k);
                    if (star > threshold)
                    {
                        float twinkle = 0.65 + 0.35 * sin(t * 2.0 + star * 60.0);
                        col += twinkle * (0.9 - 0.4 * hash21(cell + 7.0));
                    }
                }
                else
                {
                    float k = saturate((horizon - uv.y) / max(0.0001, horizon));
                    col = lerp(_SkyHorizon.rgb * 0.55, _GroundColor.rgb, k);
                }

                // ---- Sun -----------------------------------------------------------
                // Drawn before the mountains and the grid so both occlude it.
                float2 sunCentre = float2(0.5, horizon + _SunHeight * 0.18);
                // Measure the sun in a square space, or a widescreen display stretches it into
                // an ellipse.
                float2 toSun = (uv - sunCentre);
                toSun.x *= _Aspect;
                float sunDistance = length(toSun);

                if (sunDistance < _SunRadius)
                {
                    float v = saturate((sunCentre.y + _SunRadius - uv.y) / (2.0 * _SunRadius));
                    float3 sun = lerp(_SunTop.rgb, _SunBottom.rgb, v);

                    // Slits open up below the midline and widen towards the bottom.
                    float below = saturate((v - 0.42) / 0.58);
                    float period = lerp(0.016, 0.040, below);
                    float gap = lerp(0.0, 0.62, below);
                    float band = frac((sunCentre.y - uv.y) / period);

                    if (!(below > 0.0 && band < gap))
                        col = sun;
                }

                // ---- Mountains ------------------------------------------------------
                if (uv.y < horizon + _MountainHeight)
                {
                    float farRidge = horizon + ridgeHeight(uv.x, 3.7, 3.0) * _MountainHeight;
                    float nearRidge = horizon + ridgeHeight(uv.x, 11.3, 3.0) * _MountainHeight * 0.66;

                    if (uv.y < farRidge) col = lerp(col, float3(0.16, 0.03, 0.27), 0.95);
                    if (uv.y < nearRidge) col = lerp(col, float3(0.09, 0.01, 0.18), 0.97);
                }

                // ---- Horizon glow ------------------------------------------------------
                float glow = exp(-abs(uv.y - horizon) * 90.0);
                col += float3(1.0, 0.22, 0.6) * glow * 0.55;

                // ---- Perspective grid -----------------------------------------------------
                if (uv.y < horizon)
                {
                    // Project the screen row onto a ground plane receding to the horizon.
                    float depth = (horizon - uv.y);
                    float z = 1.0 / max(depth, 0.0008);

                    float scroll = t * _GridScroll * 6.0;
                    float lines = frac(z * 0.6 - scroll);
                    float lineWidth = saturate(depth * 14.0);
                    float horizontal = smoothstep(0.0, 0.06 * lineWidth + 0.004, lines) *
                                       smoothstep(1.0, 1.0 - (0.06 * lineWidth + 0.004), lines);
                    horizontal = 1.0 - horizontal;

                    // Verticals converge on the vanishing point.
                    float xProjected = (uv.x - 0.5) * z;
                    float verticals = abs(frac(xProjected * _GridDensity * 0.08) - 0.5) * 2.0;
                    float vertical = 1.0 - smoothstep(0.0, 0.08 + depth * 0.9, verticals);

                    float fade = saturate(depth * 4.0);
                    float3 gridColour = lerp(_GridFar.rgb, _GridNear.rgb, fade);

                    float strength = saturate(horizontal + vertical) * fade;
                    col = lerp(col, gridColour, saturate(strength * 0.9));
                }

                return fixed4(col * i.color.rgb, 1.0);
            }
            ENDCG
        }
    }
    FallBack Off
}
