// Cityscape - stylised low-poly water for oceans, lakes and rivers.
// Animated gerstner-ish ripples in the vertex stage, depth-faded shoreline, rain ripples.
Shader "Cityscape/WaterSurface"
{
    Properties
    {
        _ShallowColor ("Shallow Colour", Color) = (0.36, 0.69, 0.72, 1)
        _DeepColor ("Deep Colour", Color) = (0.07, 0.22, 0.36, 1)
        _FoamColor ("Foam Colour", Color) = (0.92, 0.97, 1.0, 1)
        _WaveAmplitude ("Wave Amplitude", Range(0, 0.6)) = 0.07
        _WaveFrequency ("Wave Frequency", Range(0.05, 3)) = 0.45
        _WaveSpeed ("Wave Speed", Range(0, 4)) = 0.9
        _DepthFade ("Depth Fade", Range(0.1, 12)) = 3.0
        _FoamWidth ("Foam Width", Range(0, 3)) = 0.7
        _Glossiness ("Smoothness", Range(0,1)) = 0.86
        _RainIntensity ("Rain Intensity", Range(0,1)) = 0.0
    }
    SubShader
    {
        Tags { "RenderType"="Transparent" "Queue"="Transparent" }
        LOD 200

        CGPROGRAM
        #pragma surface surf Standard alpha:fade vertex:vert fullforwardshadows
        #pragma target 3.0

        sampler2D _CameraDepthTexture;

        struct Input
        {
            float3 worldPos;
            float4 screenPos;
            float waveHeight;
        };

        fixed4 _ShallowColor;
        fixed4 _DeepColor;
        fixed4 _FoamColor;
        half _WaveAmplitude;
        half _WaveFrequency;
        half _WaveSpeed;
        half _DepthFade;
        half _FoamWidth;
        half _Glossiness;
        half _RainIntensity;

        void vert (inout appdata_full v, out Input o)
        {
            UNITY_INITIALIZE_OUTPUT(Input, o);
            float3 wp = mul(unity_ObjectToWorld, v.vertex).xyz;
            float t = _Time.y * _WaveSpeed;

            float wave =
                sin(wp.x * _WaveFrequency + t) * 0.55 +
                sin(wp.z * _WaveFrequency * 1.37 + t * 1.21) * 0.3 +
                sin((wp.x + wp.z) * _WaveFrequency * 0.61 - t * 0.77) * 0.15;

            v.vertex.y += wave * _WaveAmplitude;
            o.waveHeight = wave;

            // Re-derive a cheap normal from the analytic wave slope.
            float dx = cos(wp.x * _WaveFrequency + t) * _WaveFrequency * 0.55;
            float dz = cos(wp.z * _WaveFrequency * 1.37 + t * 1.21) * _WaveFrequency * 1.37 * 0.3;
            v.normal = normalize(float3(-dx * _WaveAmplitude, 1.0, -dz * _WaveAmplitude));
        }

        void surf (Input IN, inout SurfaceOutputStandard o)
        {
            // Water depth from the scene depth buffer: shallow near shorelines.
            float sceneZ = LinearEyeDepth(
                SAMPLE_DEPTH_TEXTURE_PROJ(_CameraDepthTexture, UNITY_PROJ_COORD(IN.screenPos)));
            float surfZ = IN.screenPos.w;
            float depth = saturate((sceneZ - surfZ) / _DepthFade);

            fixed3 body = lerp(_ShallowColor.rgb, _DeepColor.rgb, depth);

            // Shoreline foam where the water is very shallow.
            float foam = 1.0 - saturate((sceneZ - surfZ) / max(_FoamWidth, 0.001));
            foam = smoothstep(0.35, 1.0, foam);

            // Rain stipples the surface and kills the gloss a little.
            float ripple = 0.0;
            if (_RainIntensity > 0.001)
            {
                float2 c = IN.worldPos.xz * 2.3;
                ripple = frac(sin(dot(floor(c), float2(12.9898, 78.233))) * 43758.5453);
                ripple = step(0.985 - _RainIntensity * 0.02, ripple) * _RainIntensity;
            }

            o.Albedo = body + foam * _FoamColor.rgb * 0.85 + ripple * 0.35;
            o.Smoothness = lerp(_Glossiness, 0.45, _RainIntensity);
            o.Metallic = 0.0;
            o.Alpha = lerp(0.74, 0.97, depth) + foam * 0.2;
        }
        ENDCG
    }
    FallBack "Transparent/Diffuse"
}
