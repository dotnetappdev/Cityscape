// Cityscape - translucent placement ghost used by the build tools.
// Green = valid, red = blocked; pulses gently so it reads at a glance.
Shader "Cityscape/GhostPreview"
{
    Properties
    {
        _Color ("Colour", Color) = (0.35, 1.0, 0.45, 0.45)
        _Pulse ("Pulse Speed", Range(0, 8)) = 2.6
        _RimPower ("Rim Power", Range(0.5, 8)) = 2.4
    }
    SubShader
    {
        Tags { "RenderType"="Transparent" "Queue"="Transparent+10" }
        LOD 100
        ZWrite Off
        Cull Back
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
                float3 normal : NORMAL;
            };

            struct v2f
            {
                float4 pos : SV_POSITION;
                float3 worldNormal : TEXCOORD0;
                float3 viewDir : TEXCOORD1;
            };

            fixed4 _Color;
            half _Pulse;
            half _RimPower;

            v2f vert (appdata v)
            {
                v2f o;
                o.pos = UnityObjectToClipPos(v.vertex);
                float3 wp = mul(unity_ObjectToWorld, v.vertex).xyz;
                o.worldNormal = UnityObjectToWorldNormal(v.normal);
                o.viewDir = normalize(_WorldSpaceCameraPos - wp);
                return o;
            }

            fixed4 frag (v2f i) : SV_Target
            {
                float rim = 1.0 - saturate(dot(normalize(i.worldNormal), normalize(i.viewDir)));
                rim = pow(rim, _RimPower);
                float pulse = 0.78 + 0.22 * sin(_Time.y * _Pulse);
                fixed4 c = _Color;
                c.rgb += rim * 0.6;
                c.a = saturate((c.a + rim * 0.45) * pulse);
                return c;
            }
            ENDCG
        }
    }
    FallBack Off
}
