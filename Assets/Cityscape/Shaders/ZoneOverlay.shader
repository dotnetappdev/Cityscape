// Cityscape - the SimCity-style zone / data-overlay wash drawn over the terrain.
// Colour-blind palettes are supplied by the C# side as vertex colours, so the shader
// stays palette-agnostic and only handles the animated grid and edge glow.
Shader "Cityscape/ZoneOverlay"
{
    Properties
    {
        _Opacity ("Opacity", Range(0,1)) = 0.5
        _GridScale ("Grid Scale", Float) = 1.0
        _GridWidth ("Grid Line Width", Range(0, 0.45)) = 0.06
        _GridColor ("Grid Colour", Color) = (1,1,1,0.5)
        _Scroll ("Scroll Speed", Range(0,2)) = 0.0
    }
    SubShader
    {
        Tags { "RenderType"="Transparent" "Queue"="Transparent+5" }
        ZWrite Off
        Offset -1, -1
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
                float4 color : COLOR;
            };

            struct v2f
            {
                float4 pos : SV_POSITION;
                float4 color : COLOR;
                float3 worldPos : TEXCOORD0;
            };

            half _Opacity;
            float _GridScale;
            half _GridWidth;
            fixed4 _GridColor;
            half _Scroll;

            v2f vert (appdata v)
            {
                v2f o;
                o.pos = UnityObjectToClipPos(v.vertex);
                o.color = v.color;
                o.worldPos = mul(unity_ObjectToWorld, v.vertex).xyz;
                return o;
            }

            fixed4 frag (v2f i) : SV_Target
            {
                float2 uv = i.worldPos.xz * _GridScale + _Time.y * _Scroll;
                float2 g = abs(frac(uv) - 0.5);
                float line1 = 1.0 - smoothstep(0.5 - _GridWidth - 0.02, 0.5 - _GridWidth, max(g.x, g.y));
                float grid = 1.0 - line1;

                fixed4 c = i.color;
                c.rgb = lerp(c.rgb, _GridColor.rgb, grid * _GridColor.a);
                c.a *= _Opacity;
                return c;
            }
            ENDCG
        }
    }
    FallBack Off
}
