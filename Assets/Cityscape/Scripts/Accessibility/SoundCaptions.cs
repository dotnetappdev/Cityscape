using System.Collections.Generic;
using UnityEngine;

namespace Cityscape.Accessibility
{
    /// <summary>
    /// Captions for the sounds that carry information. A hearing player learns that a fire has
    /// started from a siren and that a storm is coming from distant thunder; with captions on,
    /// those arrive as text with a direction, so the information is not lost.
    /// </summary>
    public sealed class SoundCaptions : MonoBehaviour
    {
        public struct Caption
        {
            public string Text;
            /// <summary>Compass hint relative to the camera - "to the north", or empty if not positional.</summary>
            public string Direction;
            public float Expiry;
            public Color Tint;
        }

        private static SoundCaptions _instance;
        public static SoundCaptions Instance { get { return _instance; } }

        private readonly List<Caption> _active = new List<Caption>(6);
        public IReadOnlyList<Caption> Active { get { return _active; } }

        public int MaxVisible = 3;
        public float DefaultDuration = 3.2f;

        private Camera _camera;

        private void Awake()
        {
            _instance = this;
        }

        private void OnDestroy()
        {
            if (_instance == this) _instance = null;
        }

        public void SetCamera(Camera camera)
        {
            _camera = camera;
        }

        /// <summary>Caption with no position - music stings, UI confirmations.</summary>
        public static void Show(string text, Color tint, float duration = 0f)
        {
            if (_instance != null) _instance.Add(text, string.Empty, tint, duration);
        }

        /// <summary>
        /// Caption for a sound coming from somewhere in the world. The direction is worked out
        /// relative to the camera, so "sirens, to your left" stays correct as the player rotates.
        /// </summary>
        public static void ShowAt(string text, Vector3 worldPosition, Color tint, float duration = 0f)
        {
            if (_instance == null) return;
            _instance.Add(text, _instance.DirectionTo(worldPosition), tint, duration);
        }

        private void Add(string text, string direction, Color tint, float duration)
        {
            if (!AccessibilitySettings.Instance.SoundCaptions) return;
            if (string.IsNullOrEmpty(text)) return;

            // Collapse a repeat of the same caption into the one already showing.
            for (int i = 0; i < _active.Count; i++)
            {
                if (_active[i].Text == text)
                {
                    Caption existing = _active[i];
                    existing.Expiry = Time.unscaledTime + (duration > 0f ? duration : DefaultDuration);
                    existing.Direction = direction;
                    _active[i] = existing;
                    return;
                }
            }

            _active.Add(new Caption
            {
                Text = text,
                Direction = direction,
                Tint = tint,
                Expiry = Time.unscaledTime + (duration > 0f ? duration : DefaultDuration)
            });

            while (_active.Count > MaxVisible) _active.RemoveAt(0);
        }

        private string DirectionTo(Vector3 world)
        {
            if (_camera == null) return string.Empty;

            Vector3 toTarget = world - _camera.transform.position;
            toTarget.y = 0f;
            if (toTarget.sqrMagnitude < 0.01f) return string.Empty;

            Vector3 forward = _camera.transform.forward;
            forward.y = 0f;
            forward.Normalize();
            toTarget.Normalize();

            float angle = Vector3.SignedAngle(forward, toTarget, Vector3.up);
            float distance = Vector3.Distance(_camera.transform.position, world);
            string range = distance > 60f ? "far " : (distance > 25f ? "" : "close ");

            if (angle > -30f && angle <= 30f) return range + "ahead";
            if (angle > 30f && angle <= 150f) return range + "to your right";
            if (angle < -30f && angle >= -150f) return range + "to your left";
            return range + "behind you";
        }

        private void Update()
        {
            float now = Time.unscaledTime;
            for (int i = _active.Count - 1; i >= 0; i--)
                if (_active[i].Expiry <= now) _active.RemoveAt(i);
        }
    }
}
