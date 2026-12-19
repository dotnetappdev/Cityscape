using System.Collections.Generic;
using UnityEngine;
using Cityscape.Accessibility;
using Cityscape.Buildings;
using Cityscape.Util;
using Cityscape.Weather;
using Cityscape.World;

namespace Cityscape.Audio
{
    /// <summary>
    /// Mixes the soundscape.
    ///
    /// Four ambience beds run continuously - wind, countryside, traffic and surf - and their
    /// levels are driven by what is actually under the camera. Fly over open fields and you hear
    /// birds and breeze; drop into the centre and traffic swells; follow the coast and the surf
    /// comes up. Rain and thunder layer on top from the weather system.
    ///
    /// Everything respects the accessibility settings: mono downmix, and captions fired
    /// alongside the notable one-shots.
    /// </summary>
    public sealed class AudioDirector : MonoBehaviour
    {
        private sealed class Bed
        {
            public AudioSource Source;
            public float Target;
            public float Current;
        }

        private readonly Dictionary<string, Bed> _beds = new Dictionary<string, Bed>();
        private AudioSource _uiSource;
        private readonly List<AudioSource> _oneShotPool = new List<AudioSource>();
        private int _oneShotCursor;

        private Camera _camera;
        private WorldGrid _grid;
        private RoadNetwork _roads;
        private BuildingRegistry _buildings;
        private WeatherSystem _weather;

        // ---- Volumes, 0-1 ------------------------------------------------------------
        public float MasterVolume = 0.8f;
        public float AmbienceVolume = 0.7f;
        public float EffectsVolume = 0.85f;
        public float UiVolume = 0.6f;

        private const int OneShotVoices = 10;

        public void Initialise(Camera camera, WorldGrid grid, RoadNetwork roads, BuildingRegistry buildings, WeatherSystem weather)
        {
            _camera = camera;
            _grid = grid;
            _roads = roads;
            _buildings = buildings;
            _weather = weather;

            LoadVolumes();

            CreateBed(SoundId.AmbientWind);
            CreateBed(SoundId.AmbientCountryside);
            CreateBed(SoundId.AmbientTraffic);
            CreateBed(SoundId.AmbientWaves);
            CreateBed(SoundId.AmbientRain);

            var uiGo = new GameObject("UI Audio");
            uiGo.transform.SetParent(transform, false);
            _uiSource = uiGo.AddComponent<AudioSource>();
            _uiSource.playOnAwake = false;
            _uiSource.spatialBlend = 0f;

            for (int i = 0; i < OneShotVoices; i++)
            {
                var go = new GameObject("Voice " + i);
                go.transform.SetParent(transform, false);
                var source = go.AddComponent<AudioSource>();
                source.playOnAwake = false;
                source.spatialBlend = 1f;
                source.rolloffMode = AudioRolloffMode.Linear;
                source.minDistance = 6f;
                source.maxDistance = 90f;
                _oneShotPool.Add(source);
            }

            if (_weather != null) _weather.LightningStruck += OnLightning;
            AccessibilitySettings.Instance.Changed += ApplyAccessibility;
            ApplyAccessibility();
        }

        private void OnDestroy()
        {
            if (_weather != null) _weather.LightningStruck -= OnLightning;
            AccessibilitySettings.Instance.Changed -= ApplyAccessibility;
        }

        /// <summary>
        /// Minimal setup for the front end, where there is no world to sample. Creates the UI
        /// voice only, so menu clicks work before a city exists; the ambience beds and the
        /// positional voices are left for <see cref="Initialise"/>.
        /// </summary>
        public void InitialiseForMenu()
        {
            LoadVolumes();

            if (_uiSource == null)
            {
                var uiGo = new GameObject("UI Audio");
                uiGo.transform.SetParent(transform, false);
                _uiSource = uiGo.AddComponent<AudioSource>();
                _uiSource.playOnAwake = false;
                _uiSource.spatialBlend = 0f;
            }
        }

        private void CreateBed(string soundId)
        {
            var go = new GameObject("Bed " + soundId);
            go.transform.SetParent(transform, false);

            var source = go.AddComponent<AudioSource>();
            source.clip = ProceduralAudio.Get(soundId);
            source.loop = true;
            source.playOnAwake = false;
            source.spatialBlend = 0f;
            source.volume = 0f;
            source.Play();

            _beds[soundId] = new Bed { Source = source };
        }

        private void ApplyAccessibility()
        {
            // Mono downmix: 2D sources are already centred, so this is about the 3D voices.
            bool mono = AccessibilitySettings.Instance.MonoAudio;
            for (int i = 0; i < _oneShotPool.Count; i++)
                _oneShotPool[i].panStereo = 0f;

            if (mono)
            {
                for (int i = 0; i < _oneShotPool.Count; i++)
                    _oneShotPool[i].spatialBlend = 0.25f;   // keep distance falloff, drop the stereo image
            }
            else
            {
                for (int i = 0; i < _oneShotPool.Count; i++)
                    _oneShotPool[i].spatialBlend = 1f;
            }
        }

        private void Update()
        {
            UpdateAmbienceTargets();

            float dt = Time.unscaledDeltaTime;
            foreach (var kv in _beds)
            {
                Bed bed = kv.Value;
                bed.Current = Easing.Approach(bed.Current, bed.Target, 1.4f, dt);
                bed.Source.volume = bed.Current * AmbienceVolume * MasterVolume;
            }
        }

        /// <summary>
        /// Samples the map under the camera and decides what the player should be hearing.
        /// Sampling a disc rather than a single tile stops the mix jittering as the camera moves.
        /// </summary>
        private void UpdateAmbienceTargets()
        {
            if (_camera == null || _grid == null) return;

            Vector3 focus = CameraFocusPoint();
            Coord centre = GridMath.WorldToTile(focus);

            int sampled = 0;
            int roadTiles = 0;
            int waterTiles = 0;
            int greenTiles = 0;
            float congestion = 0f;
            int buildingTiles = 0;

            const float radius = 18f;
            foreach (Coord c in GridMath.Disc(centre, radius))
            {
                if (!_grid.InBounds(c)) continue;
                sampled++;

                Tile t = _grid.Get(c);
                if (t.IsWater) waterTiles++;
                if (t.Terrain == TerrainType.Forest || t.Terrain == TerrainType.Meadow || t.Zone == ZoneType.Farmland) greenTiles++;
                if (t.BuildingId >= 0) buildingTiles++;

                if (_roads != null && _roads.HasRoad(c))
                {
                    roadTiles++;
                    congestion += _roads.CongestionAt(c);
                }
            }

            if (sampled == 0) return;

            float roadShare = roadTiles / (float)sampled;
            float waterShare = waterTiles / (float)sampled;
            float greenShare = greenTiles / (float)sampled;
            float builtShare = buildingTiles / (float)sampled;
            float averageCongestion = roadTiles > 0 ? congestion / roadTiles : 0f;

            // Height matters: high up you hear wind, down at street level you hear the street.
            float altitude = Mathf.Clamp01((_camera.transform.position.y - _grid.SampleHeight(focus)) / 90f);

            float wind = _weather != null ? _weather.Wind : 0.35f;
            float rain = _weather != null ? _weather.Rainfall : 0f;

            SetTarget(SoundId.AmbientWind, Mathf.Clamp01(0.18f + wind * 0.55f + altitude * 0.35f));
            SetTarget(SoundId.AmbientCountryside, Mathf.Clamp01(greenShare * 1.3f * (1f - builtShare) * (1f - rain) * (1f - altitude * 0.6f)));
            SetTarget(SoundId.AmbientTraffic, Mathf.Clamp01((roadShare * 1.6f + averageCongestion * 0.8f) * (1f - altitude * 0.5f)));
            SetTarget(SoundId.AmbientWaves, Mathf.Clamp01(waterShare * 1.8f));
            SetTarget(SoundId.AmbientRain, Mathf.Clamp01(rain * 1.1f));
        }

        /// <summary>Where the camera is looking at ground level.</summary>
        private Vector3 CameraFocusPoint()
        {
            Transform t = _camera.transform;
            Plane ground = new Plane(Vector3.up, Vector3.zero);
            Ray ray = new Ray(t.position, t.forward);
            float distance;
            if (ground.Raycast(ray, out distance) && distance < 400f)
                return ray.GetPoint(distance);
            return t.position;
        }

        private void SetTarget(string bed, float value)
        {
            Bed b;
            if (_beds.TryGetValue(bed, out b)) b.Target = Mathf.Clamp01(value);
        }

        // ---- One-shots ---------------------------------------------------------------

        /// <summary>A flat UI sound, unaffected by position.</summary>
        public void PlayUi(string soundId)
        {
            if (_uiSource == null) return;
            _uiSource.PlayOneShot(ProceduralAudio.Get(soundId), UiVolume * MasterVolume);
        }

        /// <summary>A positioned sound, with an optional caption for players who need one.</summary>
        public void PlayAt(string soundId, Vector3 position, float volume = 1f, string caption = null, Color captionTint = default(Color))
        {
            AudioSource source = NextVoice();
            if (source == null) return;

            source.transform.position = position;
            source.clip = ProceduralAudio.Get(soundId);
            source.volume = volume * EffectsVolume * MasterVolume;
            source.pitch = Random.Range(0.94f, 1.07f);
            source.Play();

            if (!string.IsNullOrEmpty(caption))
            {
                Color tint = captionTint.a > 0f ? captionTint : Palette.UiAccent;
                SoundCaptions.ShowAt(caption, position, tint);
            }
        }

        private AudioSource NextVoice()
        {
            if (_oneShotPool.Count == 0) return null;

            // Prefer a free voice; otherwise steal the oldest, which is what round-robin gives.
            for (int i = 0; i < _oneShotPool.Count; i++)
            {
                int index = (_oneShotCursor + i) % _oneShotPool.Count;
                if (!_oneShotPool[index].isPlaying)
                {
                    _oneShotCursor = (index + 1) % _oneShotPool.Count;
                    return _oneShotPool[index];
                }
            }

            AudioSource stolen = _oneShotPool[_oneShotCursor];
            _oneShotCursor = (_oneShotCursor + 1) % _oneShotPool.Count;
            return stolen;
        }

        private void OnLightning()
        {
            // Thunder arrives a moment after the flash, which is most of why it reads as distant.
            StartCoroutine(ThunderAfterDelay(Random.Range(0.4f, 2.2f)));
        }

        private System.Collections.IEnumerator ThunderAfterDelay(float delay)
        {
            yield return new WaitForSecondsRealtime(delay);
            if (_uiSource != null)
                _uiSource.PlayOneShot(ProceduralAudio.Get(SoundId.Thunder), EffectsVolume * MasterVolume * 0.9f);
        }

        // ---- Settings persistence ---------------------------------------------------------

        private const string Prefix = "cityscape.audio.";

        public void SaveVolumes()
        {
            PlayerPrefs.SetFloat(Prefix + "master", MasterVolume);
            PlayerPrefs.SetFloat(Prefix + "ambience", AmbienceVolume);
            PlayerPrefs.SetFloat(Prefix + "effects", EffectsVolume);
            PlayerPrefs.SetFloat(Prefix + "ui", UiVolume);
            PlayerPrefs.Save();
        }

        private void LoadVolumes()
        {
            MasterVolume = PlayerPrefs.GetFloat(Prefix + "master", 0.8f);
            AmbienceVolume = PlayerPrefs.GetFloat(Prefix + "ambience", 0.7f);
            EffectsVolume = PlayerPrefs.GetFloat(Prefix + "effects", 0.85f);
            UiVolume = PlayerPrefs.GetFloat(Prefix + "ui", 0.6f);
        }
    }
}
