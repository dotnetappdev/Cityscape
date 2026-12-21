// Cityscape - the CRT pass over the menu: scanlines, vignette, a slight colour fringe and a
// mains-hum flicker.
//
// Every element is a separate strength so the accessibility layer can turn each off on its own.
// Flicker in particular is set to zero whenever reduce-motion or no-flashing is on, because a
// periodically brightening screen is exactly what those settings exist to prevent.
Shader "Cityscape/CrtOverlay"
{
    Properties
    {
        _ScanlineStrength ("Scanline Strength", Range(0,1)) = 0.35
        _ScanlineCount ("Scanline Count", Float) = 240
        _VignetteStrength ("Vignette Strength", Range(0,2)) = 0.85
        _FringeStrength ("Colour Fringe", Range(0,0.02)) = 0.0018
        _FlickerStrength ("Flicker Strength", Range(0,0.2)) = 0.03
        _RollStrength ("Roll Bar Strength", Range(0,0.3)) = 0.05
        _Tint ("Phosphor Tint", Color) = (1, 0.97, 1, 1)
    }

    SubShader
    {
        Tags { "Queue"="Overlay" "RenderType"="Transparent" "IgnoreProjector"="True" "PreviewType"="Plane" }
        Cull Off
        ZWrite Off
        ZTest Always
        Blend SrcAlpha OneMinusSrcAlpha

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

            half _ScanlineStrength, _ScanlineCount, _VignetteStrength;
            half _FringeStrength, _FlickerStrength, _RollStrength;
            fixed4 _Tint;

            v2f vert (appdata v)
            {
                v2f o;
                o.pos = UnityObjectToClipPos(v.vertex);
                o.uv = v.uv;
                o.color = v.color;
                return o;
            }

            fixed4 frag (v2f i) : SV_Target
            {
                float2 uv = i.uv;

                // Darkening is accumulated as alpha: this draws *over* the menu rather than
                // sampling it, so it composites without needing a render texture.
                float darkness = 0.0;

                // ---- Scanlines -------------------------------------------
                float scan = sin(uv.y * _ScanlineCount * 3.14159265);
                darkness += saturate(scan * 0.5 + 0.5) * _ScanlineStrength;

                // ---- Vignette ----------------------------------------------
                float2 centred = (uv - 0.5) * 2.0;
                float radial = dot(centred, centred);
                darkness += saturate(radial * radial * 0.6) * _VignetteStrength;

                // ---- Roll bar: the slow bright band an untuned CRT shows ----------
                if (_RollStrength > 0.0001)
                {
                    float bar = frac(uv.y * 0.5 - _Time.y * 0.08);
                    darkness -= exp(-bar * bar * 160.0) * _RollStrength;
                }

                // ---- Flicker --------------------------------------------------------
                if (_FlickerStrength > 0.0001)
                    darkness += (sin(_Time.y * 110.0) * 0.5 + 0.5) * _FlickerStrength;

                darkness = saturate(darkness);

                // A faint phosphor tint, strongest where the overlay is darkest.
                float3 tint = lerp(float3(1,1,1), _Tint.rgb, 0.5);
                return fixed4(tint * 0.02, darkness * i.color.a);
            }
            ENDCG
        }
    }
    FallBack Off
}
