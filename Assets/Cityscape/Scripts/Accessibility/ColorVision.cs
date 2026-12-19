using UnityEngine;
using Cityscape.Util;

namespace Cityscape.Accessibility
{
    /// <summary>
    /// Remaps colours that carry meaning so they stay distinguishable with colour vision
    /// deficiency.
    ///
    /// The approach is deliberately not a simulation filter over the whole screen. Instead,
    /// meaningful colours are pushed apart along axes the player can still see: for red/green
    /// deficiency the palette is rotated towards blue/orange, and in high-contrast mode colours
    /// are driven to maximum separation in lightness as well as hue, so they differ even in
    /// greyscale. Scenery is never touched.
    /// </summary>
    public static class ColorVision
    {
        /// <summary>
        /// Adapts a meaningful colour for the given mode. Call this for zone washes, data
        /// overlays, valid/blocked feedback and chart series - not for buildings or terrain.
        /// </summary>
        public static Color Adapt(Color source, ColorVisionMode mode)
        {
            if (mode == ColorVisionMode.Standard) return source;

            Color.RGBToHSV(source, out float h, out float s, out float v);

            switch (mode)
            {
                case ColorVisionMode.Deuteranopia:
                case ColorVisionMode.Protanopia:
                {
                    // Collapse the red-green span onto a blue-orange span, which both common
                    // red/green deficiencies can still separate.
                    float hueDegrees = h * 360f;
                    float remapped = RemapRedGreen(hueDegrees);
                    h = remapped / 360f;
                    s = Mathf.Clamp01(s * 1.12f);

                    // Push lightness apart too, so the two ends differ without any hue at all.
                    bool wasGreenish = hueDegrees > 70f && hueDegrees < 170f;
                    v = Mathf.Clamp01(wasGreenish ? v * 1.14f : v * 0.88f);
                    break;
                }

                case ColorVisionMode.Tritanopia:
                {
                    // Blue-yellow deficiency: move blues towards cyan-green and yellows to red.
                    float hueDegrees = h * 360f;
                    float remapped = RemapBlueYellow(hueDegrees);
                    h = remapped / 360f;
                    s = Mathf.Clamp01(s * 1.1f);
                    break;
                }

                case ColorVisionMode.HighContrast:
                {
                    // Snap to one of six maximally separated hues and alternate lightness, so
                    // adjacent categories differ in both hue and value.
                    int bucket = Mathf.RoundToInt(h * 6f) % 6;
                    h = bucket / 6f;
                    s = Mathf.Clamp01(Mathf.Max(s, 0.78f));
                    v = bucket % 2 == 0 ? 0.96f : 0.62f;
                    break;
                }
            }

            Color result = Color.HSVToRGB(h, s, v);
            result.a = source.a;
            return result;
        }

        /// <summary>Red (0) through green (120) becomes orange (35) through blue (225).</summary>
        private static float RemapRedGreen(float hueDegrees)
        {
            if (hueDegrees <= 120f)
                return Mathf.Lerp(28f, 225f, hueDegrees / 120f);

            // Everything above green keeps its relative order in the remaining arc.
            return Mathf.Lerp(225f, 300f, (hueDegrees - 120f) / 240f);
        }

        /// <summary>Yellow (60) through blue (240) becomes red (0) through cyan (180).</summary>
        private static float RemapBlueYellow(float hueDegrees)
        {
            if (hueDegrees >= 40f && hueDegrees <= 260f)
                return Mathf.Lerp(350f, 180f, (hueDegrees - 40f) / 220f);
            return hueDegrees;
        }

        /// <summary>
        /// Adapts a whole series so neighbouring entries stay apart. Used for the data overlays
        /// and any chart in the statistics panel.
        /// </summary>
        public static Color[] AdaptSeries(Color[] source, ColorVisionMode mode)
        {
            if (source == null) return null;
            var result = new Color[source.Length];

            if (mode == ColorVisionMode.Standard)
            {
                System.Array.Copy(source, result, source.Length);
                return result;
            }

            for (int i = 0; i < source.Length; i++)
            {
                Color c = Adapt(source[i], mode);

                // Alternate lightness along the series as a second channel of difference.
                if (mode != ColorVisionMode.HighContrast)
                {
                    Color.RGBToHSV(c, out float h, out float s, out float v);
                    v = Mathf.Clamp01(i % 2 == 0 ? v * 1.08f : v * 0.84f);
                    Color adjusted = Color.HSVToRGB(h, s, v);
                    adjusted.a = c.a;
                    c = adjusted;
                }
                result[i] = c;
            }
            return result;
        }

        /// <summary>
        /// Ensures text will be readable on a background, darkening or lightening the text
        /// colour until it clears the WCAG AA ratio of 4.5:1.
        /// </summary>
        public static Color EnsureReadable(Color text, Color background, float minimumRatio = 4.5f)
        {
            if (Palette.ContrastRatio(text, background) >= minimumRatio) return text;

            bool darkBackground = Palette.Luminance(background) < 0.5f;
            Color candidate = text;

            for (int i = 0; i < 12; i++)
            {
                candidate = darkBackground ? Palette.Tint(candidate, 0.12f) : Palette.Shade(candidate, 0.12f);
                if (Palette.ContrastRatio(candidate, background) >= minimumRatio) return candidate;
            }

            // Give up gracefully with pure black or white rather than something unreadable.
            return darkBackground ? Color.white : Color.black;
        }

        /// <summary>
        /// A distinct fill pattern index for a category, so overlays can be told apart by
        /// texture as well as colour. Returned as a stripe angle in degrees.
        /// </summary>
        public static float PatternAngleFor(int categoryIndex)
        {
            float[] angles = { 0f, 45f, 90f, 135f, 22.5f, 67.5f, 112.5f, 157.5f };
            return angles[Mathf.Abs(categoryIndex) % angles.Length];
        }
    }
}
