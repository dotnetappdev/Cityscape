using UnityEngine;
using Cityscape.Accessibility;
using Cityscape.Buildings;
using Cityscape.Core;
using Cityscape.Farming;
using Cityscape.Meshes;
using Cityscape.Util;

namespace Cityscape.Weather
{
    public enum WeatherKind
    {
        Clear = 0,
        FairCloud,
        Overcast,
        Drizzle,
        Rain,
        Storm,
        Snow,
        Fog,
        Heatwave
    }

    /// <summary>
    /// Weather, and the things it touches.
    ///
    /// It is not decoration: rainfall waters crops so a wet summer means a good harvest, drought
    /// raises fire risk, frost kills tender crops, wind drives the turbines and the windmills,
    /// and storms cut solar output. The player feels the weather through the city's numbers as
    /// much as through the screen.
    /// </summary>
    public sealed class WeatherSystem : MonoBehaviour
    {
        private GameClock _clock;
        private Rng _rng;

        public WeatherKind Current { get; private set; } = WeatherKind.FairCloud;
        public WeatherKind Next { get; private set; } = WeatherKind.FairCloud;

        /// <summary>0-1 blend between <see cref="Current"/> and <see cref="Next"/>.</summary>
        public float Transition { get; private set; }

        // ---- Continuous values every other system reads -----------------------------
        /// <summary>0-1. Feeds crop growth and puts out fires.</summary>
        public float Rainfall { get; private set; }

        /// <summary>0-1. Drives turbines, windmills, tree sway and rain slant.</summary>
        public float Wind { get; private set; } = 0.35f;

        /// <summary>Compass direction the wind is blowing towards, in degrees.</summary>
        public float WindDirection { get; private set; } = 220f;

        /// <summary>0-1 fog thickness.</summary>
        public float Fogginess { get; private set; }

        /// <summary>0-1. Rises in drought, used for fire risk.</summary>
        public float Dryness { get; private set; } = 0.3f;

        /// <summary>0-1 cloud cover, which is what cuts solar output.</summary>
        public float CloudCover { get; private set; } = 0.3f;

        /// <summary>How wet surfaces look, lagging behind the rain so streets dry slowly.</summary>
        public float Wetness { get; private set; }

        public bool IsSnowing { get { return Current == WeatherKind.Snow || (Next == WeatherKind.Snow && Transition > 0.5f); } }
        public bool IsRaining { get { return Rainfall > 0.08f && !IsSnowing; } }

        public event System.Action<WeatherKind> WeatherChanged;
        public event System.Action LightningStruck;

        private float _daysUntilChange = 2f;
        private Precipitation _precipitation;
        private SkyController _sky;
        private float _lightningCooldown;

        public void Initialise(GameClock clock, SkyController sky, int seed)
        {
            _clock = clock;
            _sky = sky;
            _rng = new Rng(seed + 6611);

            var go = new GameObject("Precipitation");
            go.transform.SetParent(transform, false);
            _precipitation = go.AddComponent<Precipitation>();
            _precipitation.Initialise();

            Current = WeatherKind.FairCloud;
            Next = WeatherKind.FairCloud;
            Transition = 1f;
        }

        private void Update()
        {
            if (_clock == null) return;

            float days = _clock.DeltaDays;
            if (days > 0f) AdvanceWeather(days);

            ApplyToWorld();
        }

        private void AdvanceWeather(float days)
        {
            _daysUntilChange -= days;

            // Smooth the crossfade between one pattern and the next.
            if (Transition < 1f)
                Transition = Mathf.Min(1f, Transition + days * 3.5f);

            if (_daysUntilChange <= 0f)
            {
                Current = Next;
                Next = PickNextWeather();
                Transition = 0f;
                _daysUntilChange = _rng.Range(1.2f, 4.5f);

                if (WeatherChanged != null) WeatherChanged(Next);
                AnnounceWeather(Next);
            }

            // Blend the two patterns' parameters.
            WeatherProfile a = ProfileFor(Current);
            WeatherProfile b = ProfileFor(Next);
            float t = Easing.SmoothStep(Transition);

            Rainfall = Mathf.Lerp(a.Rain, b.Rain, t);
            CloudCover = Mathf.Lerp(a.Cloud, b.Cloud, t);
            Fogginess = Mathf.Lerp(a.Fog, b.Fog, t);

            float targetWind = Mathf.Lerp(a.Wind, b.Wind, t);
            Wind = Mathf.Lerp(Wind, targetWind, 1f - Mathf.Exp(-days * 2.5f));

            // The wind wanders rather than snapping about.
            WindDirection = Mathf.Repeat(WindDirection + _rng.Bell() * days * 22f, 360f);

            // Dryness is the running balance of rain against evaporation.
            float evaporation = Mathf.Lerp(0.02f, 0.14f, 1f - CloudCover) * (_clock.Season == Season.Summer ? 1.7f : 1f);
            Dryness = Mathf.Clamp01(Dryness + (evaporation - Rainfall * 0.22f) * days);

            // Surfaces wet quickly and dry slowly.
            float targetWetness = Mathf.Clamp01(Rainfall * 1.3f);
            float wetRate = targetWetness > Wetness ? 2.5f : 0.35f;
            Wetness = Mathf.Lerp(Wetness, targetWetness, 1f - Mathf.Exp(-days * wetRate * 24f));

            UpdateLightning(days);
        }

        /// <summary>
        /// Markov-ish selection weighted by season. Winters are wet and snowy, summers are dry
        /// and occasionally stormy, and a clear day is more likely to be followed by another one.
        /// </summary>
        private WeatherKind PickNextWeather()
        {
            Season season = _clock.Season;
            float cold = _clock.Coldness();

            // Base weights per season.
            float clear = 1f, fair = 2f, overcast = 1.2f, drizzle = 0.8f, rain = 0.8f, storm = 0.25f, snow = 0f, fog = 0.4f, heat = 0f;

            switch (season)
            {
                case Season.Spring:
                    clear = 1.2f; fair = 2.2f; drizzle = 1.4f; rain = 1.1f; fog = 0.8f;
                    break;
                case Season.Summer:
                    clear = 2.4f; fair = 2.0f; overcast = 0.8f; drizzle = 0.5f; rain = 0.6f; storm = 0.7f; heat = 0.8f;
                    break;
                case Season.Autumn:
                    clear = 0.9f; fair = 1.6f; overcast = 1.8f; drizzle = 1.6f; rain = 1.4f; storm = 0.5f; fog = 1.3f;
                    break;
                case Season.Winter:
                    clear = 0.7f; fair = 1.0f; overcast = 2.0f; drizzle = 0.7f; rain = 0.6f; fog = 1.1f;
                    snow = cold > 0.65f ? 2.6f : 0.4f;
                    break;
            }

            // Persistence: the current pattern is more likely to continue.
            switch (Current)
            {
                case WeatherKind.Clear: clear *= 2.2f; break;
                case WeatherKind.FairCloud: fair *= 2.0f; break;
                case WeatherKind.Overcast: overcast *= 1.8f; rain *= 1.5f; break;
                case WeatherKind.Rain: rain *= 1.6f; overcast *= 1.6f; break;
                case WeatherKind.Storm: rain *= 2f; overcast *= 1.5f; break;
                case WeatherKind.Snow: snow *= 2f; overcast *= 1.4f; break;
            }

            float total = clear + fair + overcast + drizzle + rain + storm + snow + fog + heat;
            float roll = _rng.Range(0f, total);

            if ((roll -= clear) < 0f) return WeatherKind.Clear;
            if ((roll -= fair) < 0f) return WeatherKind.FairCloud;
            if ((roll -= overcast) < 0f) return WeatherKind.Overcast;
            if ((roll -= drizzle) < 0f) return WeatherKind.Drizzle;
            if ((roll -= rain) < 0f) return WeatherKind.Rain;
            if ((roll -= storm) < 0f) return WeatherKind.Storm;
            if ((roll -= snow) < 0f) return WeatherKind.Snow;
            if ((roll -= fog) < 0f) return WeatherKind.Fog;
            return WeatherKind.Heatwave;
        }

        private struct WeatherProfile
        {
            public float Rain, Cloud, Fog, Wind;
        }

        private static WeatherProfile ProfileFor(WeatherKind kind)
        {
            switch (kind)
            {
                case WeatherKind.Clear: return new WeatherProfile { Rain = 0f, Cloud = 0.06f, Fog = 0.02f, Wind = 0.22f };
                case WeatherKind.FairCloud: return new WeatherProfile { Rain = 0f, Cloud = 0.32f, Fog = 0.04f, Wind = 0.34f };
                case WeatherKind.Overcast: return new WeatherProfile { Rain = 0.04f, Cloud = 0.78f, Fog = 0.12f, Wind = 0.4f };
                case WeatherKind.Drizzle: return new WeatherProfile { Rain = 0.28f, Cloud = 0.7f, Fog = 0.22f, Wind = 0.3f };
                case WeatherKind.Rain: return new WeatherProfile { Rain = 0.68f, Cloud = 0.88f, Fog = 0.18f, Wind = 0.52f };
                case WeatherKind.Storm: return new WeatherProfile { Rain = 1f, Cloud = 0.96f, Fog = 0.12f, Wind = 0.95f };
                case WeatherKind.Snow: return new WeatherProfile { Rain = 0.42f, Cloud = 0.85f, Fog = 0.3f, Wind = 0.38f };
                case WeatherKind.Fog: return new WeatherProfile { Rain = 0.02f, Cloud = 0.5f, Fog = 0.88f, Wind = 0.08f };
                default: return new WeatherProfile { Rain = 0f, Cloud = 0.04f, Fog = 0.01f, Wind = 0.12f };
            }
        }

        /// <summary>Pushes the current weather into the renderer, the shaders and the sim.</summary>
        private void ApplyToWorld()
        {
            MaterialLibrary.SetWetness(Wetness);
            SpinningPart.WindStrength = Wind;

            if (_precipitation != null)
                _precipitation.Apply(IsSnowing ? Precipitation.Mode.Snow : (Rainfall > 0.04f ? Precipitation.Mode.Rain : Precipitation.Mode.None),
                                     Rainfall, Wind, WindDirection);

            if (_sky != null)
                _sky.ApplyWeather(CloudCover, Fogginess, Rainfall, IsSnowing);
        }

        private void UpdateLightning(float days)
        {
            if (Current != WeatherKind.Storm && Next != WeatherKind.Storm) return;

            _lightningCooldown -= days;
            if (_lightningCooldown > 0f) return;

            _lightningCooldown = _rng.Range(0.02f, 0.14f);

            if (LightningStruck != null) LightningStruck();

            if (_sky != null && !AccessibilitySettings.Instance.NoFlashing)
                _sky.FlashLightning(AccessibilitySettings.Instance.ReduceMotion ? 0.35f : 1f);

            SoundCaptions.Show("Thunder", Palette.UiAccent, 2.5f);
        }

        private static void AnnounceWeather(WeatherKind kind)
        {
            string text;
            switch (kind)
            {
                case WeatherKind.Clear: text = "The sky is clearing."; break;
                case WeatherKind.FairCloud: text = "Fair weather, light cloud."; break;
                case WeatherKind.Overcast: text = "Clouding over."; break;
                case WeatherKind.Drizzle: text = "Drizzle setting in."; break;
                case WeatherKind.Rain: text = "Rain has started."; break;
                case WeatherKind.Storm: text = "A storm is rolling in."; break;
                case WeatherKind.Snow: text = "It has begun to snow."; break;
                case WeatherKind.Fog: text = "Fog is settling over the valley."; break;
                default: text = "A heatwave has set in."; break;
            }
            Announcer.Say(text, AnnouncePriority.Polite);
        }

        /// <summary>Restores the weather from a save, so loading does not reset a storm to a clear day.</summary>
        public void RestoreFrom(WeatherKind current, WeatherKind next, float transition,
                                float wind, float windDirection, float dryness, float wetness)
        {
            Current = current;
            Next = next;
            Transition = Mathf.Clamp01(transition);
            Wind = Mathf.Clamp01(wind);
            WindDirection = Mathf.Repeat(windDirection, 360f);
            Dryness = Mathf.Clamp01(dryness);
            Wetness = Mathf.Clamp01(wetness);
            _daysUntilChange = 1.5f;

            // Push the restored values straight into the shaders and the sky rather than waiting
            // for the next frame, so there is no flash of clear weather on load.
            WeatherProfile a = ProfileFor(Current);
            WeatherProfile b = ProfileFor(Next);
            float t = Easing.SmoothStep(Transition);
            Rainfall = Mathf.Lerp(a.Rain, b.Rain, t);
            CloudCover = Mathf.Lerp(a.Cloud, b.Cloud, t);
            Fogginess = Mathf.Lerp(a.Fog, b.Fog, t);

            ApplyToWorld();
        }

        /// <summary>Human-readable summary for the HUD.</summary>
        public string Describe()
        {
            switch (Current)
            {
                case WeatherKind.Clear: return "Clear";
                case WeatherKind.FairCloud: return "Fair";
                case WeatherKind.Overcast: return "Overcast";
                case WeatherKind.Drizzle: return "Drizzle";
                case WeatherKind.Rain: return "Rain";
                case WeatherKind.Storm: return "Storm";
                case WeatherKind.Snow: return "Snow";
                case WeatherKind.Fog: return "Fog";
                default: return "Heatwave";
            }
        }

        /// <summary>Multiplier applied to solar panel output.</summary>
        public float SolarEfficiency()
        {
            float daylight = 1f - _clock.Darkness;
            return Mathf.Clamp01(daylight * Mathf.Lerp(1f, 0.25f, CloudCover));
        }

        /// <summary>Multiplier applied to wind turbine output. Too little wind and too much both fail.</summary>
        public float WindEfficiency()
        {
            if (Wind < 0.12f) return 0f;
            if (Wind > 0.92f) return 0.35f;   // feathered in a gale
            return Mathf.Clamp01(Mathf.InverseLerp(0.12f, 0.7f, Wind));
        }
    }
}
