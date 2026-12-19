using System.Collections.Generic;
using UnityEngine;
using Cityscape.Buildings;
using Cityscape.Meshes;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Simulation
{
    /// <summary>
    /// Fires and crime: the things that go wrong, and the reason emergency services exist.
    ///
    /// A fire spreads to neighbouring buildings if it is not dealt with, so an unprotected
    /// industrial district can lose a whole block. Crime does not destroy anything - it drains
    /// happiness and land value, which is slower and nastier.
    /// </summary>
    public sealed class IncidentSystem
    {
        public sealed class Fire
        {
            public BuildingInstance Building;
            public float Intensity;      // 0-1
            public float Age;
            public GameObject Effect;
            public bool Responding;
        }

        private readonly WorldGrid _grid;
        private readonly BuildingRegistry _buildings;
        private readonly CoverageFields _fields;
        private readonly Rng _rng;
        private readonly Transform _effectRoot;

        private readonly List<Fire> _fires = new List<Fire>();
        private readonly List<Coord> _crimeHotspots = new List<Coord>();

        public IReadOnlyList<Fire> ActiveFires { get { return _fires; } }
        public IReadOnlyList<Coord> CrimeHotspots { get { return _crimeHotspots; } }

        /// <summary>Raised when something happens worth telling the player about.</summary>
        public event System.Action<CityAlert> Alert;

        /// <summary>Scales how often anything goes wrong. 0 disables incidents entirely.</summary>
        public float DisasterFrequency = 1f;

        public IncidentSystem(WorldGrid grid, BuildingRegistry buildings, CoverageFields fields, Transform effectRoot, int seed)
        {
            _grid = grid;
            _buildings = buildings;
            _fields = fields;
            _effectRoot = effectRoot;
            _rng = new Rng(seed + 3301);
        }

        public void TickDay(float days, float dryness01)
        {
            UpdateFires(days);
            MaybeStartFire(days, dryness01);
            UpdateCrime(days);
        }

        // ---- Fire ---------------------------------------------------------------------

        private void MaybeStartFire(float days, float dryness01)
        {
            if (DisasterFrequency <= 0.001f) return;

            IReadOnlyList<BuildingInstance> all = _buildings.Buildings;
            if (all.Count == 0) return;

            // Sample a handful of buildings rather than rolling for every one.
            int samples = Mathf.Clamp(all.Count / 8, 2, 24);
            for (int s = 0; s < samples; s++)
            {
                BuildingInstance b = all[_rng.Range(0, all.Count)];
                if (b == null || !b.IsComplete || b.OnFire) continue;

                Coord centre = new Coord(b.Origin.X + b.SizeX / 2, b.Origin.Z + b.SizeZ / 2);
                float risk = _fields.FireRisk(centre);

                // Drought makes everything more flammable; a downpour nearly stops fires.
                risk *= Mathf.Lerp(0.35f, 1.8f, dryness01);
                risk *= DisasterFrequency;

                float chance = risk * days * 0.004f;
                if (_rng.Chance(chance)) StartFire(b);
            }
        }

        public void StartFire(BuildingInstance b)
        {
            if (b == null || b.OnFire) return;

            b.OnFire = true;
            b.FireIntensity = 0.25f;

            var fire = new Fire { Building = b, Intensity = 0.25f };
            fire.Effect = CreateFireEffect(b);
            _fires.Add(fire);

            Raise(new CityAlert
            {
                Title = "Fire!",
                Detail = b.Def.DisplayName + " is alight.",
                Level = AlertLevel.Critical,
                Location = b.Origin,
                HasLocation = true
            });

            Accessibility.SoundCaptions.ShowAt("Fire alarm", b.WorldCenter, Palette.UiDanger, 4f);
        }

        private void UpdateFires(float days)
        {
            for (int i = _fires.Count - 1; i >= 0; i--)
            {
                Fire fire = _fires[i];
                BuildingInstance b = fire.Building;

                if (b == null || _buildings.GetById(b.Id) != b)
                {
                    DestroyFire(fire, i);
                    continue;
                }

                Coord centre = new Coord(b.Origin.X + b.SizeX / 2, b.Origin.Z + b.SizeZ / 2);
                float response = _fields.Fire(centre);
                bool hasWater = b.HasWater;

                // Coverage plus a working water main puts a fire out; neither lets it grow.
                float suppression = response * (hasWater ? 1.3f : 0.45f);
                fire.Intensity += (suppression > 0.55f ? -1f : 1f) * days * 0.35f * Mathf.Abs(suppression - 0.55f) * 2f;
                fire.Intensity = Mathf.Clamp01(fire.Intensity);
                fire.Age += days;
                fire.Responding = suppression > 0.55f;
                b.FireIntensity = fire.Intensity;

                UpdateFireEffect(fire);

                if (fire.Intensity <= 0.02f)
                {
                    b.OnFire = false;
                    b.FireIntensity = 0f;
                    b.Condition = Mathf.Max(0.25f, b.Condition - 0.15f);

                    Raise(new CityAlert
                    {
                        Title = "Fire out",
                        Detail = b.Def.DisplayName + " was saved.",
                        Level = AlertLevel.Good,
                        Location = b.Origin,
                        HasLocation = true
                    });

                    DestroyFire(fire, i);
                    continue;
                }

                // Burnt out: the building is destroyed and the fire can jump.
                if (fire.Intensity >= 0.99f && fire.Age > 1.5f)
                {
                    SpreadToNeighbours(b);

                    Raise(new CityAlert
                    {
                        Title = "Building lost",
                        Detail = b.Def.DisplayName + " burnt down.",
                        Level = AlertLevel.Critical,
                        Location = b.Origin,
                        HasLocation = true
                    });

                    _buildings.Demolish(b, 0f);
                    DestroyFire(fire, i);
                }
            }
        }

        private void SpreadToNeighbours(BuildingInstance source)
        {
            // Look one tile out from the footprint for anything else to catch.
            var seen = new HashSet<int>();
            for (int x = source.Origin.X - 1; x <= source.Origin.X + source.SizeX; x++)
            {
                for (int z = source.Origin.Z - 1; z <= source.Origin.Z + source.SizeZ; z++)
                {
                    Coord c = new Coord(x, z);
                    if (!_grid.InBounds(c)) continue;

                    BuildingInstance other = _buildings.GetAt(c);
                    if (other == null || other == source || other.OnFire) continue;
                    if (!seen.Add(other.Id)) continue;

                    // Not guaranteed - a gap or a road often stops it.
                    if (_rng.Chance(0.4f)) StartFire(other);
                }
            }
        }

        /// <summary>
        /// Fire is drawn as a cluster of emissive cones plus a smoke particle system, both built
        /// in code like everything else.
        /// </summary>
        private GameObject CreateFireEffect(BuildingInstance b)
        {
            var go = new GameObject("Fire " + b.Id);
            go.transform.SetParent(_effectRoot, false);
            go.transform.position = b.WorldCenter + new Vector3(0f, 0.4f, 0f);

            var flames = new GameObject("Flames");
            flames.transform.SetParent(go.transform, false);
            var mf = flames.AddComponent<MeshFilter>();
            var mr = flames.AddComponent<MeshRenderer>();
            mf.sharedMesh = FlameMesh();
            mr.sharedMaterial = MaterialLibrary.Emissive;
            mr.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;

            var flicker = flames.AddComponent<FlameFlicker>();
            flicker.Amplitude = 0.18f;

            // Smoke.
            var smokeGo = new GameObject("Smoke");
            smokeGo.transform.SetParent(go.transform, false);
            smokeGo.transform.localPosition = new Vector3(0f, 0.8f, 0f);
            var ps = smokeGo.AddComponent<ParticleSystem>();
            ConfigureSmoke(ps, b.Def.FootprintArea);

            return go;
        }

        private static Mesh _flameMesh;
        private static Mesh FlameMesh()
        {
            if (_flameMesh != null) return _flameMesh;
            var mb = new MeshBuilder();
            var rng = new Rng(991);
            for (int i = 0; i < 5; i++)
            {
                Vector3 p = new Vector3(rng.Bell() * 0.35f, 0f, rng.Bell() * 0.35f);
                float h = rng.Range(0.5f, 1.1f);
                Color c = i % 2 == 0 ? Palette.Hex("E8A02E") : Palette.Hex("D44A24");
                mb.AddCone(p, rng.Range(0.14f, 0.26f), h, 6, Palette.WithAlpha(c, 1f));
            }
            _flameMesh = mb.ToMesh("Flames");
            return _flameMesh;
        }

        private static void ConfigureSmoke(ParticleSystem ps, int footprintArea)
        {
            var main = ps.main;
            main.startLifetime = 4.5f;
            main.startSpeed = 1.6f;
            main.startSize = new ParticleSystem.MinMaxCurve(0.6f, 1.6f);
            main.startColor = new ParticleSystem.MinMaxGradient(
                new Color(0.16f, 0.15f, 0.15f, 0.75f),
                new Color(0.3f, 0.29f, 0.28f, 0.5f));
            main.simulationSpace = ParticleSystemSimulationSpace.World;
            main.maxParticles = 120;

            var emission = ps.emission;
            emission.rateOverTime = Mathf.Clamp(6f + footprintArea * 1.2f, 6f, 40f);

            var shape = ps.shape;
            shape.shapeType = ParticleSystemShapeType.Cone;
            shape.angle = 14f;
            shape.radius = 0.35f;

            var sizeOverLifetime = ps.sizeOverLifetime;
            sizeOverLifetime.enabled = true;
            sizeOverLifetime.size = new ParticleSystem.MinMaxCurve(1f, AnimationCurve.EaseInOut(0f, 0.4f, 1f, 2.2f));

            var colorOverLifetime = ps.colorOverLifetime;
            colorOverLifetime.enabled = true;
            var gradient = new Gradient();
            gradient.SetKeys(
                new[] { new GradientColorKey(Color.white, 0f), new GradientColorKey(new Color(0.5f, 0.5f, 0.5f), 1f) },
                new[] { new GradientAlphaKey(0.8f, 0f), new GradientAlphaKey(0f, 1f) });
            colorOverLifetime.color = new ParticleSystem.MinMaxGradient(gradient);

            var renderer = ps.GetComponent<ParticleSystemRenderer>();
            renderer.material = SmokeMaterial();
            renderer.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;
        }

        private static Material _smokeMaterial;
        private static Material SmokeMaterial()
        {
            if (_smokeMaterial != null) return _smokeMaterial;
            Shader shader = Shader.Find("Particles/Standard Unlit");
            if (shader == null) shader = Shader.Find("Sprites/Default");
            _smokeMaterial = new Material(shader) { name = "Cityscape Smoke", hideFlags = HideFlags.DontSave };
            return _smokeMaterial;
        }

        private void UpdateFireEffect(Fire fire)
        {
            if (fire.Effect == null) return;
            float scale = Mathf.Lerp(0.5f, 1.6f, fire.Intensity);
            fire.Effect.transform.localScale = Vector3.one * scale;
        }

        private void DestroyFire(Fire fire, int index)
        {
            if (fire.Effect != null) Object.Destroy(fire.Effect);
            _fires.RemoveAt(index);
        }

        /// <summary>Puts out everything and clears the effects. Used before loading a save.</summary>
        public void ClearAll()
        {
            for (int i = _fires.Count - 1; i >= 0; i--)
            {
                Fire fire = _fires[i];
                if (fire.Building != null)
                {
                    fire.Building.OnFire = false;
                    fire.Building.FireIntensity = 0f;
                }
                if (fire.Effect != null) Object.Destroy(fire.Effect);
            }
            _fires.Clear();
            _crimeHotspots.Clear();
        }

        /// <summary>Douses a fire, used by the fire-engine agents when they arrive.</summary>
        public void AssistFire(BuildingInstance b, float amount)
        {
            for (int i = 0; i < _fires.Count; i++)
            {
                if (_fires[i].Building != b) continue;
                _fires[i].Intensity = Mathf.Clamp01(_fires[i].Intensity - amount);
                return;
            }
        }

        // ---- Crime --------------------------------------------------------------------

        private float _crimeTimer;

        private void UpdateCrime(float days)
        {
            _crimeTimer += days;
            if (_crimeTimer < 2f) return;
            _crimeTimer = 0f;

            _crimeHotspots.Clear();

            // Find the worst few tiles and report them, so the player has somewhere to look.
            float worst = 0.45f;
            for (int attempt = 0; attempt < 160; attempt++)
            {
                int x = _rng.Range(0, _grid.Width);
                int z = _rng.Range(0, _grid.Depth);
                Coord c = new Coord(x, z);

                float risk = _fields.CrimeRisk(c);
                if (risk < worst) continue;

                _crimeHotspots.Add(c);
                if (_crimeHotspots.Count >= 6) break;
            }

            if (_crimeHotspots.Count >= 3 && DisasterFrequency > 0.001f)
            {
                Raise(new CityAlert
                {
                    Title = "Crime rising",
                    Detail = "Several districts are going unpoliced.",
                    Level = AlertLevel.Warning,
                    Location = _crimeHotspots[0],
                    HasLocation = true
                });
            }
        }

        private void Raise(CityAlert alert)
        {
            alert.GameTime = Time.time;
            if (Alert != null) Alert(alert);
        }
    }

    /// <summary>Makes a flame mesh dance. Respects the reduce-motion accessibility setting.</summary>
    public sealed class FlameFlicker : MonoBehaviour
    {
        public float Amplitude = 0.2f;
        public float Speed = 9f;

        private Vector3 _baseScale;
        private float _phase;

        private void Awake()
        {
            _baseScale = transform.localScale;
            _phase = Random.value * 10f;
        }

        private void Update()
        {
            if (Accessibility.AccessibilitySettings.Instance.ReduceMotion)
            {
                transform.localScale = _baseScale;
                return;
            }

            float t = Time.time * Speed + _phase;
            float wobble = 1f + Mathf.Sin(t) * Amplitude * 0.5f + Mathf.Sin(t * 1.7f) * Amplitude * 0.5f;
            transform.localScale = new Vector3(_baseScale.x, _baseScale.y * wobble, _baseScale.z);
        }
    }
}
