using UnityEngine;
using Cityscape.Accessibility;
using Cityscape.Core;
using Cityscape.Meshes;
using Cityscape.Util;

namespace Cityscape.Weather
{
    /// <summary>
    /// The sun, the sky and the fog.
    ///
    /// The whole look of the game changes across a day and a year from this one script: a long
    /// golden evening in autumn, a flat grey winter noon, a hard blue summer midday. It also
    /// turns the city's windows on at dusk, which is the single cheapest thing that makes a city
    /// feel alive.
    /// </summary>
    public sealed class SkyController : MonoBehaviour
    {
        private GameClock _clock;
        private Light _sun;
        private Light _moon;
        private Camera _camera;

        private Material _skyboxMaterial;
        private float _lightningFlash;
        private float _cloudCover;
        private float _fogginess;
        private float _rain;
        private bool _snowing;

        // Key colours, blended across the day.
        private static readonly Color DawnColor = Palette.Hex("F2A268");
        private static readonly Color NoonColor = Palette.Hex("FFF6E2");
        private static readonly Color DuskColor = Palette.Hex("E8794A");
        private static readonly Color NightColor = Palette.Hex("3A4A72");

        private static readonly Color SkyDawn = Palette.Hex("6E86B5");
        private static readonly Color SkyNoon = Palette.Hex("7FAFD9");
        private static readonly Color SkyDusk = Palette.Hex("6B5A7A");
        private static readonly Color SkyNight = Palette.Hex("131C33");

        public void Initialise(GameClock clock, Camera camera)
        {
            _clock = clock;
            _camera = camera;

            var sunGo = new GameObject("Sun");
            sunGo.transform.SetParent(transform, false);
            _sun = sunGo.AddComponent<Light>();
            _sun.type = LightType.Directional;
            _sun.shadows = LightShadows.Soft;
            _sun.shadowStrength = 0.62f;
            _sun.intensity = 1.1f;
            RenderSettings.sun = _sun;

            // A dim fill from the opposite side, so night is navigable and shadowed faces are
            // not solid black.
            var moonGo = new GameObject("Moon fill");
            moonGo.transform.SetParent(transform, false);
            _moon = moonGo.AddComponent<Light>();
            _moon.type = LightType.Directional;
            _moon.shadows = LightShadows.None;
            _moon.intensity = 0.16f;
            _moon.color = Palette.Hex("8FA8D4");

            SetupSkybox();

            RenderSettings.fog = true;
            RenderSettings.fogMode = FogMode.ExponentialSquared;
            RenderSettings.ambientMode = UnityEngine.Rendering.AmbientMode.Trilight;
        }

        private void SetupSkybox()
        {
            Shader shader = Shader.Find("Skybox/Procedural");
            if (shader == null) return;

            _skyboxMaterial = new Material(shader) { name = "Cityscape Sky", hideFlags = HideFlags.DontSave };
            _skyboxMaterial.SetFloat("_SunSize", 0.04f);
            _skyboxMaterial.SetFloat("_AtmosphereThickness", 1.0f);
            _skyboxMaterial.SetFloat("_Exposure", 1.15f);
            RenderSettings.skybox = _skyboxMaterial;
        }

        public void ApplyWeather(float cloudCover, float fogginess, float rain, bool snowing)
        {
            _cloudCover = cloudCover;
            _fogginess = fogginess;
            _rain = rain;
            _snowing = snowing;
        }

        /// <summary>Called by the weather system when lightning strikes.</summary>
        public void FlashLightning(float strength)
        {
            _lightningFlash = Mathf.Max(_lightningFlash, strength);
        }

        private void Update()
        {
            if (_clock == null) return;

            float timeOfDay = _clock.TimeOfDay;
            float darkness = _clock.Darkness;

            UpdateSunAngle(timeOfDay);
            UpdateLightColours(timeOfDay, darkness);
            UpdateFogAndAmbient(darkness);
            UpdateWindowGlow(darkness);
            UpdateLightningFlash();
        }

        /// <summary>
        /// Sun elevation over the day, tilted by the season so winter days are short and the sun
        /// stays low - which is what gives the long shadows.
        /// </summary>
        private void UpdateSunAngle(float timeOfDay)
        {
            // Map 0-1 onto -90..270 so the sun rises in the east at 0.25 and sets at 0.75.
            float elevation = (timeOfDay - 0.25f) * 360f;

            // Seasonal tilt: +18 degrees at midsummer, -18 at midwinter.
            float seasonTilt = Mathf.Sin(_clock.YearProgress * Mathf.PI * 2f - Mathf.PI * 0.5f) * -18f;

            _sun.transform.rotation = Quaternion.Euler(elevation, 150f + seasonTilt * 0.6f, 0f);
            _moon.transform.rotation = Quaternion.Euler(elevation + 180f, 330f, 0f);
        }

        private void UpdateLightColours(float timeOfDay, float darkness)
        {
            Color sunColor;
            Color skyColor;

            if (timeOfDay < 0.25f)
            {
                float t = Mathf.InverseLerp(0.1f, 0.3f, timeOfDay);
                sunColor = Color.Lerp(NightColor, DawnColor, t);
                skyColor = Color.Lerp(SkyNight, SkyDawn, t);
            }
            else if (timeOfDay < 0.5f)
            {
                float t = Mathf.InverseLerp(0.25f, 0.5f, timeOfDay);
                sunColor = Color.Lerp(DawnColor, NoonColor, t);
                skyColor = Color.Lerp(SkyDawn, SkyNoon, t);
            }
            else if (timeOfDay < 0.78f)
            {
                float t = Mathf.InverseLerp(0.5f, 0.78f, timeOfDay);
                sunColor = Color.Lerp(NoonColor, DuskColor, t);
                skyColor = Color.Lerp(SkyNoon, SkyDusk, t);
            }
            else
            {
                float t = Mathf.InverseLerp(0.78f, 0.95f, timeOfDay);
                sunColor = Color.Lerp(DuskColor, NightColor, t);
                skyColor = Color.Lerp(SkyDusk, SkyNight, t);
            }

            // Cloud drains the colour and the strength out of the light.
            sunColor = Color.Lerp(sunColor, Palette.Hex("C8CCD2"), _cloudCover * 0.65f);

            float elevationFactor = Mathf.Clamp01(1f - darkness);
            _sun.color = sunColor;
            _sun.intensity = Mathf.Lerp(0.03f, 1.25f, elevationFactor) * Mathf.Lerp(1f, 0.45f, _cloudCover);
            _sun.shadowStrength = Mathf.Lerp(0.62f, 0.2f, _cloudCover);

            _moon.intensity = Mathf.Lerp(0.02f, 0.2f, darkness);

            if (_camera != null)
                _camera.backgroundColor = skyColor;

            if (_skyboxMaterial != null)
            {
                _skyboxMaterial.SetColor("_SkyTint", Color.Lerp(skyColor, Palette.Hex("9AA4AE"), _cloudCover * 0.7f));
                _skyboxMaterial.SetColor("_GroundColor", Palette.Shade(skyColor, 0.5f));
                _skyboxMaterial.SetFloat("_AtmosphereThickness", Mathf.Lerp(0.85f, 1.9f, _cloudCover));
                _skyboxMaterial.SetFloat("_Exposure", Mathf.Lerp(1.25f, 0.42f, darkness));
            }

            RenderSettings.fogColor = Color.Lerp(skyColor, Palette.Hex("B8BEC4"), _cloudCover * 0.5f);
        }

        private void UpdateFogAndAmbient(float darkness)
        {
            // Base haze plus weather fog. Rain adds a little, snow adds a lot.
            float density = 0.0025f
                          + _fogginess * 0.035f
                          + _rain * 0.006f
                          + (_snowing ? 0.012f : 0f);

            RenderSettings.fogDensity = density;

            Color sky = RenderSettings.fogColor;
            RenderSettings.ambientSkyColor = Color.Lerp(sky, Palette.Hex("1A2033"), darkness) * 0.9f;
            RenderSettings.ambientEquatorColor = Color.Lerp(Palette.Hex("8C9AA8"), Palette.Hex("1E2436"), darkness);
            RenderSettings.ambientGroundColor = Color.Lerp(Palette.Hex("4A5244"), Palette.Hex("141821"), darkness);
            RenderSettings.ambientIntensity = Mathf.Lerp(1f, 0.35f, darkness);
        }

        /// <summary>Windows come on at dusk and go off at dawn.</summary>
        private void UpdateWindowGlow(float darkness)
        {
            float glow = Mathf.SmoothStep(0f, 1f, Mathf.InverseLerp(0.25f, 0.8f, darkness));
            MaterialLibrary.SetWindowGlow(glow);
        }

        private void UpdateLightningFlash()
        {
            if (_lightningFlash <= 0.001f) return;

            if (AccessibilitySettings.Instance.NoFlashing)
            {
                _lightningFlash = 0f;
                return;
            }

            // A short, sharp lift in ambient and sun intensity.
            float boost = _lightningFlash;
            RenderSettings.ambientIntensity += boost * 1.6f;
            _sun.intensity += boost * 1.2f;

            _lightningFlash = Mathf.MoveTowards(_lightningFlash, 0f, Time.deltaTime * 4.5f);
        }
    }
}
