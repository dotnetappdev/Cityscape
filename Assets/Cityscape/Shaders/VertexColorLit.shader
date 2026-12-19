// Cityscape - vertex-coloured, fog-aware surface shader for all procedural meshes.
// Built-in Render Pipeline. No textures: every mesh carries its palette in vertex colours.
Shader "Cityscape/VertexColorLit"
{
    Properties
    {
        _Tint ("Tint", Color) = (1,1,1,1)
        _Glossiness ("Smoothness", Range(0,1)) = 0.08
        _Metallic ("Metallic", Range(0,1)) = 0.0
        _Emission ("Emission Strength", Range(0,4)) = 0.0
        _WetFactor ("Wetness", Range(0,1)) = 0.0
    }
    SubShader
    {
        Tags { "RenderType"="Opaque" "Queue"="Geometry" }
        LOD 200

        CGPROGRAM
        #pragma surface surf Standard fullforwardshadows vertex:vert addshadow
        #pragma target 3.0
        #pragma multi_compile_fog

        struct Input
        {
            float4 vcolor : COLOR;
            float3 worldNormal;
        };

        fixed4 _Tint;
        half _Glossiness;
        half _Metallic;
        half _Emission;
        half _WetFactor;

        void vert (inout appdata_full v, out Input o)
        {
            UNITY_INITIALIZE_OUTPUT(Input, o);
            o.vcolor = v.color;
        }

        void surf (Input IN, inout SurfaceOutputStandard o)
        {
            fixed3 albedo = IN.vcolor.rgb * _Tint.rgb;

            // Wet surfaces darken and sharpen up during rain.
            albedo *= lerp(1.0, 0.72, _WetFactor);

            o.Albedo = albedo;
            o.Metallic = _Metallic;
            o.Smoothness = lerp(_Glossiness, 0.78, _WetFactor);
            o.Emission = albedo * _Emission * IN.vcolor.a;
            o.Alpha = 1.0;
        }
        ENDCG
    }
    FallBack "Diffuse"
}
