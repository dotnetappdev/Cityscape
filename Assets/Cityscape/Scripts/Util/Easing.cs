using UnityEngine;

namespace Cityscape.Util
{
    /// <summary>
    /// Easing curves used by the radial picker, panel slides and camera moves.
    /// Kept here rather than as AnimationCurves so the UI can be built entirely from code.
    /// </summary>
    public static class Easing
    {
        public static float Linear(float t) { return Mathf.Clamp01(t); }

        public static float SmoothStep(float t)
        {
            t = Mathf.Clamp01(t);
            return t * t * (3f - 2f * t);
        }

        public static float OutCubic(float t)
        {
            t = Mathf.Clamp01(t) - 1f;
            return t * t * t + 1f;
        }

        public static float InCubic(float t)
        {
            t = Mathf.Clamp01(t);
            return t * t * t;
        }

        public static float OutQuart(float t)
        {
            t = 1f - Mathf.Clamp01(t);
            return 1f - t * t * t * t;
        }

        public static float OutBack(float t, float overshoot = 1.70158f)
        {
            t = Mathf.Clamp01(t) - 1f;
            return t * t * ((overshoot + 1f) * t + overshoot) + 1f;
        }

        public static float OutElastic(float t)
        {
            t = Mathf.Clamp01(t);
            if (t <= 0f) return 0f;
            if (t >= 1f) return 1f;
            const float p = 0.3f;
            return Mathf.Pow(2f, -10f * t) * Mathf.Sin((t - p * 0.25f) * (2f * Mathf.PI) / p) + 1f;
        }

        public static float InOutSine(float t)
        {
            return -(Mathf.Cos(Mathf.PI * Mathf.Clamp01(t)) - 1f) * 0.5f;
        }

        /// <summary>Frame-rate independent exponential approach - use instead of Lerp(a,b,0.1f).</summary>
        public static float Approach(float current, float target, float sharpness, float deltaTime)
        {
            return Mathf.Lerp(current, target, 1f - Mathf.Exp(-sharpness * deltaTime));
        }

        public static Vector3 Approach(Vector3 current, Vector3 target, float sharpness, float deltaTime)
        {
            return Vector3.Lerp(current, target, 1f - Mathf.Exp(-sharpness * deltaTime));
        }

        public static Color Approach(Color current, Color target, float sharpness, float deltaTime)
        {
            return Color.Lerp(current, target, 1f - Mathf.Exp(-sharpness * deltaTime));
        }
    }
}
