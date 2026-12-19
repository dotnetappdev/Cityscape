using UnityEngine;
using Cityscape.Accessibility;

namespace Cityscape.Weather
{
    /// <summary>
    /// Rain and snow. A single particle system parented to the camera, so precipitation always
    /// falls where the player is looking without simulating it across a 192x192 map.
    ///
    /// Rain is slanted by the wind and scaled by intensity; snow is slower, larger and drifts.
    /// </summary>
    public sealed class Precipitation : MonoBehaviour
    {
        public enum Mode
        {
            None = 0,
            Rain,
            Snow
        }

        private ParticleSystem _system;
        private ParticleSystemRenderer _renderer;
        private Mode _mode = Mode.None;
        private Transform _followTarget;

        /// <summary>Height above the camera that particles spawn.</summary>
        public float SpawnHeight = 14f;
        public float AreaSize = 34f;

        public void Initialise()
        {
            _system = gameObject.AddComponent<ParticleSystem>();
            _renderer = GetComponent<ParticleSystemRenderer>();

            var main = _system.main;
            main.simulationSpace = ParticleSystemSimulationSpace.World;
            main.maxParticles = 2600;
            main.playOnAwake = false;
            main.startLifetime = 2.2f;
            main.gravityModifier = 0f;

            var shape = _system.shape;
            shape.shapeType = ParticleSystemShapeType.Box;
            shape.scale = new Vector3(AreaSize, 0.1f, AreaSize);

            var emission = _system.emission;
            emission.rateOverTime = 0f;

            _renderer.renderMode = ParticleSystemRenderMode.Stretch;
            _renderer.velocityScale = 0.08f;
            _renderer.lengthScale = 2.2f;
            _renderer.material = ParticleMaterial();
            _renderer.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;
            _renderer.receiveShadows = false;

            _system.Stop();
        }

        private static Material _material;
        private static Material ParticleMaterial()
        {
            if (_material != null) return _material;
            Shader shader = Shader.Find("Particles/Standard Unlit");
            if (shader == null) shader = Shader.Find("Sprites/Default");
            _material = new Material(shader) { name = "Cityscape Precipitation", hideFlags = HideFlags.DontSave };
            return _material;
        }

        /// <summary>Keeps the emitter above the camera.</summary>
        public void Follow(Transform target)
        {
            _followTarget = target;
        }

        private void LateUpdate()
        {
            if (_followTarget == null) return;
            Vector3 p = _followTarget.position;
            transform.position = new Vector3(p.x, p.y + SpawnHeight, p.z);
        }

        /// <summary>Called by the weather system every frame.</summary>
        public void Apply(Mode mode, float intensity, float wind, float windDirectionDegrees)
        {
            if (_system == null) return;

            // Reduced-motion players get a much lighter effect rather than none, so they still
            // know it is raining.
            if (AccessibilitySettings.Instance.ReduceMotion) intensity *= 0.35f;

            if (mode == Mode.None || intensity <= 0.02f)
            {
                if (_system.isPlaying) _system.Stop(true, ParticleSystemStopBehavior.StopEmitting);
                _mode = Mode.None;
                return;
            }

            if (mode != _mode)
            {
                _mode = mode;
                ConfigureFor(mode);
            }

            var main = _system.main;
            var emission = _system.emission;
            var velocity = _system.velocityOverLifetime;

            if (mode == Mode.Rain)
            {
                emission.rateOverTime = Mathf.Lerp(120f, 1700f, intensity);
                main.startSpeed = new ParticleSystem.MinMaxCurve(Mathf.Lerp(9f, 20f, intensity));
                main.startSize = new ParticleSystem.MinMaxCurve(0.035f, 0.07f);
                _renderer.lengthScale = Mathf.Lerp(1.6f, 3.4f, intensity);
            }
            else
            {
                emission.rateOverTime = Mathf.Lerp(60f, 620f, intensity);
                main.startSpeed = new ParticleSystem.MinMaxCurve(Mathf.Lerp(1.1f, 2.6f, intensity));
                main.startSize = new ParticleSystem.MinMaxCurve(0.07f, 0.16f);
                _renderer.lengthScale = 1f;
            }

            // Wind slant: convert the compass direction into a horizontal drift.
            float radians = windDirectionDegrees * Mathf.Deg2Rad;
            float strength = wind * (mode == Mode.Rain ? 9f : 3.2f);
            velocity.enabled = true;
            velocity.space = ParticleSystemSimulationSpace.World;
            velocity.x = new ParticleSystem.MinMaxCurve(Mathf.Sin(radians) * strength);
            velocity.z = new ParticleSystem.MinMaxCurve(Mathf.Cos(radians) * strength);

            if (!_system.isPlaying) _system.Play();
        }

        private void ConfigureFor(Mode mode)
        {
            var main = _system.main;
            var shape = _system.shape;

            if (mode == Mode.Rain)
            {
                main.startColor = new ParticleSystem.MinMaxGradient(
                    new Color(0.68f, 0.78f, 0.88f, 0.55f),
                    new Color(0.80f, 0.88f, 0.95f, 0.32f));
                main.startLifetime = 1.8f;
                _renderer.renderMode = ParticleSystemRenderMode.Stretch;
                shape.scale = new Vector3(AreaSize, 0.1f, AreaSize);
            }
            else
            {
                main.startColor = new ParticleSystem.MinMaxGradient(
                    new Color(1f, 1f, 1f, 0.9f),
                    new Color(0.92f, 0.95f, 1f, 0.7f));
                main.startLifetime = 7f;
                _renderer.renderMode = ParticleSystemRenderMode.Billboard;
                shape.scale = new Vector3(AreaSize * 1.2f, 0.1f, AreaSize * 1.2f);

                // Snow wanders on its way down.
                var noise = _system.noise;
                noise.enabled = true;
                noise.strength = 0.6f;
                noise.frequency = 0.25f;
                noise.scrollSpeed = 0.3f;
            }

            if (mode == Mode.Rain)
            {
                var noise = _system.noise;
                noise.enabled = false;
            }
        }
    }
}
