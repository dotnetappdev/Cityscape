using System.Collections.Generic;
using UnityEngine;
using Cityscape.Meshes;
using Cityscape.Util;
using Cityscape.World;

namespace Cityscape.Agents
{
    /// <summary>
    /// A boat. Water has no road graph, so boats navigate by picking a distant water tile and
    /// steering towards it, turning away when they run out of depth. Crude, but on open water it
    /// looks like purposeful navigation and costs almost nothing.
    /// </summary>
    public sealed class BoatAgent : MonoBehaviour
    {
        public BoatKind Kind = BoatKind.FishingBoat;

        private WorldGrid _grid;
        private Vector3 _target;
        private float _speed = 1.4f;
        private float _bobPhase;
        private Transform _hull;
        private float _retargetTimer;

        public void Bind(WorldGrid grid)
        {
            _grid = grid;
        }

        public void Setup(Transform hull, BoatKind kind, int seed)
        {
            _hull = hull;
            Kind = kind;

            var rng = new Rng(seed);
            switch (kind)
            {
                case BoatKind.Barge: _speed = rng.Range(0.6f, 0.9f); break;
                case BoatKind.Ferry: _speed = rng.Range(1.2f, 1.7f); break;
                case BoatKind.Sailboat: _speed = rng.Range(0.9f, 1.5f); break;
                default: _speed = rng.Range(0.8f, 1.3f); break;
            }
            _bobPhase = rng.Range(0f, Mathf.PI * 2f);
            PickTarget();
        }

        private void Update()
        {
            float dt = Time.deltaTime;
            if (dt <= 0f || _grid == null) return;

            _retargetTimer -= dt;

            Vector3 toTarget = _target - transform.position;
            toTarget.y = 0f;

            if (toTarget.magnitude < 2f || _retargetTimer <= 0f)
            {
                PickTarget();
                toTarget = _target - transform.position;
                toTarget.y = 0f;
            }

            if (toTarget.sqrMagnitude > 0.01f)
            {
                Vector3 direction = toTarget.normalized;

                // Look ahead; if the water runs out, steer away rather than beaching.
                Vector3 ahead = transform.position + direction * 3f;
                if (!IsNavigable(ahead))
                {
                    PickTarget();
                    direction = (_target - transform.position).normalized;
                }

                transform.position += direction * _speed * dt;

                Quaternion look = Quaternion.LookRotation(direction, Vector3.up);
                transform.rotation = Quaternion.RotateTowards(transform.rotation, look, 45f * dt);
            }

            // Sit on the water surface and rock with the swell.
            Coord c = GridMath.WorldToTile(transform.position);
            float surface = _grid.InBounds(c) && _grid.Get(c).IsWater
                ? _grid.GetWaterLevel(c.X, c.Z)
                : WorldGrid.SeaLevel;

            Vector3 p = transform.position;
            p.y = surface;
            transform.position = p;

            if (_hull != null && !Accessibility.AccessibilitySettings.Instance.ReduceMotion)
            {
                _bobPhase += dt * 1.6f;
                _hull.localPosition = new Vector3(0f, Mathf.Sin(_bobPhase) * 0.045f, 0f);
                _hull.localRotation = Quaternion.Euler(
                    Mathf.Sin(_bobPhase * 0.8f) * 2.4f, 0f, Mathf.Sin(_bobPhase * 1.3f) * 3.2f);
            }
        }

        private bool IsNavigable(Vector3 world)
        {
            Coord c = GridMath.WorldToTile(world);
            if (!_grid.InBounds(c)) return false;
            Tile t = _grid.Get(c);
            if (!t.IsWater) return false;
            // Avoid the shallows, so boats do not scrape along the shoreline.
            return _grid.WaterDepthAt(c.X, c.Z) > 0.6f;
        }

        /// <summary>Finds a reachable stretch of open water to head for.</summary>
        private void PickTarget()
        {
            _retargetTimer = Random.Range(12f, 30f);

            for (int attempt = 0; attempt < 24; attempt++)
            {
                float angle = Random.Range(0f, Mathf.PI * 2f);
                float distance = Random.Range(18f, 55f);
                Vector3 candidate = transform.position + new Vector3(Mathf.Cos(angle), 0f, Mathf.Sin(angle)) * distance;

                if (!IsNavigable(candidate)) continue;

                // Check a couple of points along the way so it does not aim across a headland.
                bool clear = true;
                for (float t = 0.25f; t < 1f; t += 0.25f)
                {
                    if (!IsNavigable(Vector3.Lerp(transform.position, candidate, t))) { clear = false; break; }
                }
                if (!clear) continue;

                _target = candidate;
                return;
            }

            // Nowhere to go: drift gently on the spot.
            _target = transform.position + transform.forward * 4f;
        }
    }
}
