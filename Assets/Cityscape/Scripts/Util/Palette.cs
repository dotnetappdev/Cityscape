using UnityEngine;

namespace Cityscape.Util
{
    /// <summary>
    /// How colour is remapped for players with colour vision deficiency. This only affects
    /// colours that *carry meaning* (zones, data overlays, valid/blocked feedback); scenery
    /// keeps its natural colours in every mode.
    /// </summary>
    public enum ColorVisionMode
    {
        Standard = 0,
        Deuteranopia = 1,   // red/green, most common
        Protanopia = 2,     // red-weak
        Tritanopia = 3,     // blue/yellow
        HighContrast = 4    // maximum separation, for low vision
    }

    /// <summary>
    /// Every colour in the game lives here. Because all meshes are generated in code and
    /// carry their palette in vertex colours, this file is effectively the art direction:
    /// change a value here and the whole city re-skins.
    /// </summary>
    public static class Palette
    {
        // ---- Terrain -------------------------------------------------------------------
        public static readonly Color GrassLow = Hex("5E8C4A");
        public static readonly Color GrassHigh = Hex("76A157");
        public static readonly Color GrassDry = Hex("A3A357");
        public static readonly Color Soil = Hex("6B4F3A");
        public static readonly Color SoilRich = Hex("4F3A2A");
        public static readonly Color Sand = Hex("D8C9A3");
        public static readonly Color Rock = Hex("8A8A93");
        public static readonly Color RockDark = Hex("64646E");
        public static readonly Color Snow = Hex("EEF2F6");
        public static readonly Color RiverBed = Hex("5A6B5A");
        public static readonly Color WaterShallow = Hex("5CAFB8");
        public static readonly Color WaterDeep = Hex("123A5C");

        // ---- Nature --------------------------------------------------------------------
        public static readonly Color TrunkBrown = Hex("5A3F2B");
        public static readonly Color TrunkPale = Hex("7C6244");
        public static readonly Color LeafSpring = Hex("4F9A3A");
        public static readonly Color LeafSummer = Hex("3F7F2E");
        public static readonly Color LeafAutumn = Hex("C8712A");
        public static readonly Color LeafPine = Hex("2C5B38");
        public static readonly Color BushGreen = Hex("57853F");
        public static readonly Color FlowerPink = Hex("D9789B");
        public static readonly Color FlowerYellow = Hex("E8C54A");

        // ---- Built environment ---------------------------------------------------------
        public static readonly Color Asphalt = Hex("3E4044");
        public static readonly Color AsphaltWorn = Hex("4A4D52");
        public static readonly Color RoadMarking = Hex("E4E2D6");
        public static readonly Color Pavement = Hex("9A9A94");
        public static readonly Color Concrete = Hex("B6B4AC");
        public static readonly Color ConcreteDark = Hex("8C8A82");
        public static readonly Color BrickRed = Hex("9E5240");
        public static readonly Color BrickPale = Hex("C08A6E");
        public static readonly Color Plaster = Hex("E0D7C4");
        public static readonly Color Timber = Hex("8B6A45");
        public static readonly Color RoofSlate = Hex("474B55");
        public static readonly Color RoofTile = Hex("9B4F3C");
        public static readonly Color RoofThatch = Hex("C2A765");
        public static readonly Color GlassDay = Hex("7FA9C4");
        public static readonly Color GlassNight = Hex("F2D98A");
        public static readonly Color MetalSteel = Hex("A7ADB5");
        public static readonly Color MetalRust = Hex("8A5A3C");

        // ---- Vehicles / people ---------------------------------------------------------
        public static readonly Color[] CarBodies =
        {
            Hex("C23B3B"), Hex("2F6FB5"), Hex("E0E0E0"), Hex("2E2E33"),
            Hex("6FA83F"), Hex("E8B23A"), Hex("7A4FA8"), Hex("3FA89B"),
            Hex("B5B8BE"), Hex("8C3F5A")
        };
        public static readonly Color[] ClothingTops =
        {
            Hex("C2452F"), Hex("2F5FA8"), Hex("4F8C3F"), Hex("D9A23A"),
            Hex("7A4F9E"), Hex("3F9E96"), Hex("B5604F"), Hex("40455C")
        };
        public static readonly Color[] ClothingLegs =
        {
            Hex("3A4252"), Hex("2E3038"), Hex("5A4A3A"), Hex("46506B"), Hex("6B6256")
        };
        public static readonly Color[] SkinTones =
        {
            Hex("F0C8A0"), Hex("D9A87C"), Hex("B07B4F"), Hex("8A5A36"),
            Hex("5E3A22"), Hex("3E2617"), Hex("FAD9BC")
        };
        public static readonly Color[] HairTones =
        {
            Hex("2B2119"), Hex("4A3524"), Hex("7A5230"), Hex("B8893F"),
            Hex("D9C48A"), Hex("8C8C8C"), Hex("E2E2E2"), Hex("7A3B2B")
        };

        // ---- UI chrome -----------------------------------------------------------------
        public static readonly Color UiPanel = Hex("12161C");
        public static readonly Color UiPanelRaised = Hex("1B212A");
        public static readonly Color UiPanelEdge = Hex("2E3742");
        public static readonly Color UiText = Hex("E8EEF4");
        public static readonly Color UiTextDim = Hex("9AA7B4");
        public static readonly Color UiAccent = Hex("46B0E0");
        public static readonly Color UiAccentWarm = Hex("E0A046");
        public static readonly Color UiPositive = Hex("5BC27A");
        public static readonly Color UiWarning = Hex("E0B33A");
        public static readonly Color UiDanger = Hex("E05A4A");
        public static readonly Color UiFocusRing = Hex("FFD24A");

        // ---- Parsing / tweaking --------------------------------------------------------

        /// <summary>"RRGGBB" or "RRGGBBAA" to a linear-ish Color. Keeps the palette readable above.</summary>
        public static Color Hex(string hex)
        {
            if (string.IsNullOrEmpty(hex)) return Color.magenta;
            if (hex[0] == '#') hex = hex.Substring(1);
            if (hex.Length < 6) return Color.magenta;

            int r = System.Convert.ToInt32(hex.Substring(0, 2), 16);
            int g = System.Convert.ToInt32(hex.Substring(2, 2), 16);
            int b = System.Convert.ToInt32(hex.Substring(4, 2), 16);
            int a = hex.Length >= 8 ? System.Convert.ToInt32(hex.Substring(6, 2), 16) : 255;
            return new Color(r / 255f, g / 255f, b / 255f, a / 255f);
        }

        /// <summary>Darken towards black, keeping alpha. Used for the shaded faces of low-poly meshes.</summary>
        public static Color Shade(Color c, float amount)
        {
            float k = 1f - Mathf.Clamp01(amount);
            return new Color(c.r * k, c.g * k, c.b * k, c.a);
        }

        /// <summary>Lighten towards white, keeping alpha.</summary>
        public static Color Tint(Color c, float amount)
        {
            float k = Mathf.Clamp01(amount);
            return new Color(
                c.r + (1f - c.r) * k,
                c.g + (1f - c.g) * k,
                c.b + (1f - c.b) * k,
                c.a);
        }

        public static Color WithAlpha(Color c, float a)
        {
            c.a = a;
            return c;
        }

        /// <summary>
        /// Small per-instance colour variation. Without this every house of a given type is
        /// identical and a city of 400 of them looks like a spreadsheet.
        /// </summary>
        public static Color Jitter(Color c, Rng rng, float amount = 0.06f)
        {
            float d = rng.Bell() * amount;
            Color.RGBToHSV(c, out float h, out float s, out float v);
            h = Mathf.Repeat(h + d * 0.35f, 1f);
            s = Mathf.Clamp01(s + d * 0.5f);
            v = Mathf.Clamp01(v + d);
            Color outc = Color.HSVToRGB(h, s, v);
            outc.a = c.a;
            return outc;
        }

        /// <summary>Shift hue only - for crop variants and clothing runs.</summary>
        public static Color ShiftHue(Color c, float degrees)
        {
            Color.RGBToHSV(c, out float h, out float s, out float v);
            Color outc = Color.HSVToRGB(Mathf.Repeat(h + degrees / 360f, 1f), s, v);
            outc.a = c.a;
            return outc;
        }

        /// <summary>Relative luminance, for the contrast checks the accessibility layer runs.</summary>
        public static float Luminance(Color c)
        {
            return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b;
        }

        /// <summary>WCAG-style contrast ratio between two colours (1.0 to 21.0).</summary>
        public static float ContrastRatio(Color a, Color b)
        {
            float la = Luminance(a) + 0.05f;
            float lb = Luminance(b) + 0.05f;
            return la > lb ? la / lb : lb / la;
        }

        /// <summary>Black or white, whichever is readable on the given background.</summary>
        public static Color ReadableTextOn(Color background)
        {
            return Luminance(background) > 0.42f ? Hex("0C1014") : Hex("F4F8FC");
        }
    }
}
