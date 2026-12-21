using System.Collections.Generic;
using UnityEngine;
using Cityscape.Buildings;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Simulation
{
    /// <summary>
    /// The continuous fields laid over the map: service coverage, pollution, noise, land value,
    /// desirability and crime risk.
    ///
    /// These are what make placement matter. A factory is not just jobs, it is a pollution
    /// source that drags down land value for twenty tiles, which stops apartments growing
    /// nearby, which starves the shops that needed the footfall. The player never sees these
    /// numbers directly - they see the overlays, and the city refusing to grow.
    /// </summary>
    public sealed class CoverageFields
    {
        private readonly WorldGrid _grid;
        private readonly BuildingRegistry _buildings;
        private readonly RoadNetwork _roads;
        private readonly int _width, _depth;

        // All stored 0-1 unless noted.
        private readonly float[] _police;
        private readonly float[] _fire;
        private readonly float[] _health;
        private readonly float[] _education;
        private readonly float[] _leisure;
        private readonly float[] _transit;
        private readonly float[] _pollution;
        private readonly float[] _noise;
        private readonly float[] _landValue;
        private readonly float[] _scratch;

        public CoverageFields(WorldGrid grid, BuildingRegistry buildings, RoadNetwork roads)
        {
            _grid = grid;
            _buildings = buildings;
            _roads = roads;
            _width = grid.Width;
            _depth = grid.Depth;

            int n = _width * _depth;
            _police = new float[n];
            _fire = new float[n];
            _health = new float[n];
            _education = new float[n];
            _leisure = new float[n];
            _transit = new float[n];
            _pollution = new float[n];
            _noise = new float[n];
            _landValue = new float[n];
            _scratch = new float[n];
        }

        public float Police(Coord c) { return Sample(_police, c); }
        public float Fire(Coord c) { return Sample(_fire, c); }
        public float Health(Coord c) { return Sample(_health, c); }
        public float Education(Coord c) { return Sample(_education, c); }
        public float Leisure(Coord c) { return Sample(_leisure, c); }
        public float Transit(Coord c) { return Sample(_transit, c); }
        public float Pollution(Coord c) { return Sample(_pollution, c); }
        public float Noise(Coord c) { return Sample(_noise, c); }
        public float LandValue(Coord c) { return Sample(_landValue, c); }

        private float Sample(float[] field, Coord c)
        {
            return _grid.InBounds(c) ? field[_grid.Index(c.X, c.Z)] : 0f;
        }

        /// <summary>Crime risk: high where there are people, low where there is policing.</summary>
        public float CrimeRisk(Coord c)
        {
            if (!_grid.InBounds(c)) return 0f;
            Tile t = _grid.Get(c);
            if (t.Zone == ZoneType.None && t.BuildingId < 0) return 0f;

            float density = t.Zone == ZoneType.ResidentialHigh || t.Zone == ZoneType.CommercialHigh ? 0.9f : 0.5f;
            float deprivation = 1f - LandValue(c);
            return Mathf.Clamp01((density * 0.5f + deprivation * 0.5f) - Police(c) * 0.85f);
        }

        /// <summary>Fire risk: industry and dense, unserved blocks burn.</summary>
        public float FireRisk(Coord c)
        {
            if (!_grid.InBounds(c)) return 0f;
            BuildingInstance b = _buildings.GetAt(c);
            if (b == null || !b.IsComplete) return 0f;

            float basis = 0.25f;
            if (b.Def.Category == BuildCategory.Industry) basis = 0.75f;
            else if (b.Def.GrowsIn == ZoneType.Industrial) basis = 0.7f;
            else if (b.Def.Floors >= 8) basis = 0.45f;

            if (!b.HasWater) basis += 0.2f;
            basis *= Mathf.Lerp(1.4f, 0.15f, Fire(c));
            return Mathf.Clamp01(basis);
        }

        /// <summary>
        /// How much a household or business wants to be on this tile. The composite that land
        /// value chases and that zone growth is gated on.
        /// </summary>
        public float Desirability(Coord c)
        {
            if (!_grid.InBounds(c)) return 0f;
            Tile t = _grid.Get(c);

            float score = 0.32f;

            score += Leisure(c) * 0.16f;
            score += Education(c) * 0.12f;
            score += Health(c) * 0.10f;
            score += Police(c) * 0.08f;
            score += Fire(c) * 0.05f;
            score += Transit(c) * 0.09f;

            score -= Pollution(c) * 0.34f;
            score -= Noise(c) * 0.16f;

            // Natural amenity: water views and greenery are worth real money.
            if ((t.Flags & TileFlags.Coast) != 0) score += 0.1f;
            if ((t.Flags & TileFlags.River) != 0) score += 0.04f;
            if (t.Terrain == TerrainType.Forest || t.Terrain == TerrainType.Meadow) score += 0.05f;
            if (t.Terrain == TerrainType.Rock || t.Terrain == TerrainType.Snow) score -= 0.08f;

            // Being right on a busy road is noisy; being near one is convenient.
            float congestion = _roads.CongestionAt(c);
            score -= congestion * 0.12f;

            return Mathf.Clamp01(score);
        }

        /// <summary>
        /// Rebuilds every field. Runs on the slow tick: stamping a few hundred radial sources
        /// over a 192x192 grid is cheap, but it is not frame work.
        /// </summary>
        public void Recalculate(float deltaDays)
        {
            System.Array.Clear(_police, 0, _police.Length);
            System.Array.Clear(_fire, 0, _fire.Length);
            System.Array.Clear(_health, 0, _health.Length);
            System.Array.Clear(_education, 0, _education.Length);
            System.Array.Clear(_leisure, 0, _leisure.Length);
            System.Array.Clear(_transit, 0, _transit.Length);
            System.Array.Clear(_scratch, 0, _scratch.Length);

            IReadOnlyList<BuildingInstance> all = _buildings.Buildings;

            // Service coverage and pollution sources.
            for (int i = 0; i < all.Count; i++)
            {
                BuildingInstance b = all[i];
                if (b == null || !b.IsComplete) continue;
                BuildingDef def = b.Def;

                // An unstaffed or unpowered station covers nothing.
                float effectiveness = 1f;
                if (def.PowerDemand > 0.01f && !b.HasPower) effectiveness *= 0.25f;
                if (def.Jobs > 0) effectiveness *= Mathf.Clamp01(0.35f + 0.65f * (b.StaffedJobs / (float)Mathf.Max(1, def.Jobs)));

                if (def.Service != ServiceKind.None && def.ServiceRadius > 0.5f && effectiveness > 0.01f)
                {
                    float[] target = FieldFor(def.Service);
                    if (target != null)
                        Stamp(target, b.WorldCenter, def.ServiceRadius, def.ServiceStrength * effectiveness);
                }

                if (def.PollutionPerDay != 0f)
                {
                    // Pollution spreads further than service coverage and does not fall off as fast.
                    float radius = 6f + Mathf.Abs(def.PollutionPerDay) * 0.9f;
                    Stamp(_scratch, b.WorldCenter, radius, def.PollutionPerDay * 0.03f, 1.6f);
                }

                if (def.NoisePerDay > 0f)
                    Stamp(_noise, b.WorldCenter, 5f + def.NoisePerDay * 0.6f, def.NoisePerDay * 0.04f, 2.2f);
            }

            // Traffic noise, which is why nobody wants to live on the ring road.
            for (int z = 0; z < _depth; z++)
            {
                for (int x = 0; x < _width; x++)
                {
                    Coord c = new Coord(x, z);
                    if (!_roads.HasRoad(c)) continue;
                    float congestion = _roads.CongestionAt(c);
                    if (congestion < 0.08f) continue;
                    Stamp(_noise, GridMath.TileCenter(c), 3.5f, congestion * 0.2f, 2.4f);
                }
            }

            ApplyPollutionDiffusion(deltaDays);
            NormaliseServiceFields();
            UpdateLandValue(deltaDays);
        }

        private float[] FieldFor(ServiceKind kind)
        {
            switch (kind)
            {
                case ServiceKind.Police: return _police;
                case ServiceKind.Fire: return _fire;
                case ServiceKind.Health: return _health;
                case ServiceKind.Education: return _education;
                case ServiceKind.Leisure: return _leisure;
                case ServiceKind.Transit: return _transit;
                case ServiceKind.Faith: return _leisure;   // faith contributes to community wellbeing
                default: return null;
            }
        }

        /// <summary>
        /// Adds a radial contribution. <paramref name="falloff"/> above 1 concentrates the
        /// effect near the source, which is right for pollution and noise.
        /// </summary>
        private void Stamp(float[] field, Vector3 worldCenter, float radius, float strength, float falloff = 1f)
        {
            Coord centre = GridMath.WorldToTile(worldCenter);
            int r = Mathf.CeilToInt(radius);

            for (int dz = -r; dz <= r; dz++)
            {
                int z = centre.Z + dz;
                if (z < 0 || z >= _depth) continue;

                for (int dx = -r; dx <= r; dx++)
                {
                    int x = centre.X + dx;
                    if (x < 0 || x >= _width) continue;

                    float dist = Mathf.Sqrt(dx * dx + dz * dz);
                    if (dist > radius) continue;

                    float t = 1f - dist / radius;
                    if (falloff != 1f) t = Mathf.Pow(t, falloff);
                    field[z * _width + x] += strength * t;
                }
            }
        }

        /// <summary>
        /// Pollution persists and drifts. Trees and parks absorb it, so replanting actually
        /// cleans a district up over several seasons rather than instantly.
        /// </summary>
        private void ApplyPollutionDiffusion(float deltaDays)
        {
            float decay = Mathf.Exp(-deltaDays * 0.12f);

            for (int z = 0; z < _depth; z++)
            {
                for (int x = 0; x < _width; x++)
                {
                    int i = z * _width + x;
                    float value = _pollution[i] * decay + _scratch[i] * deltaDays;

                    Tile t = _grid.Get(x, z);
                    // Vegetation and water scrub the air.
                    if (t.Terrain == TerrainType.Forest) value -= deltaDays * 0.035f * (t.TreeDensity / 255f + 0.4f);
                    else if (t.TreeDensity > 40) value -= deltaDays * 0.012f;
                    if (t.Zone == ZoneType.Park) value -= deltaDays * 0.03f;
                    if (t.IsWater) value -= deltaDays * 0.02f;

                    _pollution[i] = Mathf.Clamp01(value);
                }
            }

            // One blur pass so pollution bleeds across the map instead of sitting in discs.
            Blur(_pollution, 0.22f);
            Blur(_noise, 0.3f);
        }

        /// <summary>Cheap separable-ish blur using the scratch buffer.</summary>
        private void Blur(float[] field, float amount)
        {
            System.Array.Copy(field, _scratch, field.Length);

            for (int z = 1; z < _depth - 1; z++)
            {
                for (int x = 1; x < _width - 1; x++)
                {
                    int i = z * _width + x;
                    float neighbours =
                        _scratch[i - 1] + _scratch[i + 1] +
                        _scratch[i - _width] + _scratch[i + _width];
                    field[i] = Mathf.Lerp(_scratch[i], neighbours * 0.25f, amount);
                }
            }
        }

        /// <summary>Service fields are sums of overlapping stations, so clamp them to 0-1.</summary>
        private void NormaliseServiceFields()
        {
            Clamp(_police); Clamp(_fire); Clamp(_health);
            Clamp(_education); Clamp(_leisure); Clamp(_transit);
        }

        private static void Clamp(float[] field)
        {
            for (int i = 0; i < field.Length; i++)
                if (field[i] > 1f) field[i] = 1f;
        }

        /// <summary>
        /// Land value chases desirability rather than snapping to it, so a new park lifts a
        /// neighbourhood over a season and a new refinery sinks it over a season.
        /// </summary>
        private void UpdateLandValue(float deltaDays)
        {
            float rate = 1f - Mathf.Exp(-deltaDays * 0.18f);

            for (int z = 0; z < _depth; z++)
            {
                for (int x = 0; x < _width; x++)
                {
                    int i = z * _width + x;
                    Coord c = new Coord(x, z);

                    float target = Desirability(c);

                    // Explicit bonuses from landmarks that are meant to be felt.
                    BuildingInstance b = _buildings.GetAt(c);
                    if (b != null && b.IsComplete) target += b.Def.LandValueBonus * 0.004f;

                    _landValue[i] = Mathf.Clamp01(Mathf.Lerp(_landValue[i], target, rate));
                }
            }

            Blur(_landValue, 0.18f);
        }

        /// <summary>Average of a field across tiles that are actually part of the city.</summary>
        public float CityAverage(float[] field)
        {
            float sum = 0f;
            int count = 0;
            for (int z = 0; z < _depth; z++)
            {
                for (int x = 0; x < _width; x++)
                {
                    Tile t = _grid.Get(x, z);
                    if (t.Zone == ZoneType.None && t.BuildingId < 0) continue;
                    sum += field[z * _width + x];
                    count++;
                }
            }
            return count > 0 ? sum / count : 0f;
        }

        public float AveragePollution { get { return CityAverage(_pollution); } }
        public float AverageLandValue { get { return CityAverage(_landValue); } }
        public float AverageEducation { get { return CityAverage(_education); } }
        public float AverageHealth { get { return CityAverage(_health); } }
        public float AverageLeisure { get { return CityAverage(_leisure); } }

        public float[] PoliceField { get { return _police; } }
        public float[] FireField { get { return _fire; } }
        public float[] HealthField { get { return _health; } }
        public float[] EducationField { get { return _education; } }
        public float[] PollutionFieldRaw { get { return _pollution; } }
        public float[] LandValueField { get { return _landValue; } }
    }
}
