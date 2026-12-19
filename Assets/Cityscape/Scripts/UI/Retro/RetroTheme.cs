using System.Collections.Generic;
using UnityEngine;
using UnityEngine.UI;
using Cityscape.Accessibility;
using Cityscape.Util;

namespace Cityscape.UI.Retro
{
    /// <summary>
    /// The look of the front end: a 1980s arcade attract screen.
    ///
    /// Synthwave palette, chrome pixel type, neon panels and a CRT pass. Everything is generated
    /// - the type from <see cref="PixelFont"/>, the backdrop and the CRT from two hand-written
    /// shaders - so the menu, like the rest of the game, ships as source.
    ///
    /// The retro treatment is held at arm's length from legibility: the CRT effects all have
    /// strengths that the accessibility settings drive to zero, and the type is laid out with
    /// the same scale multiplier as the in-game interface.
    /// </summary>
    public static class RetroTheme
    {
        // ---- Palette ---------------------------------------------------------------
        public static readonly Color DeepSpace = Palette.Hex("0A0018");
        public static readonly Color SkyTop = Palette.Hex("0C0226");
        public static readonly Color SkyHorizon = Palette.Hex("46085C");
        public static readonly Color Ground = Palette.Hex("0E0018");

        public static readonly Color NeonPink = Palette.Hex("FF2E88");
        public static readonly Color NeonCyan = Palette.Hex("00F0FF");
        public static readonly Color NeonPurple = Palette.Hex("B14AED");
        public static readonly Color SunYellow = Palette.Hex("FFE25A");
        public static readonly Color SunOrange = Palette.Hex("FF8A1E");
        public static readonly Color Amber = Palette.Hex("FFD23F");

        public static readonly Color TextBright = Palette.Hex("E8F6FF");
        public static readonly Color TextDim = Palette.Hex("9A8FC4");
        public static readonly Color PanelFill = new Color(0.04f, 0f, 0.10f, 0.84f);
        public static readonly Color Ink = Palette.Hex("0E0024");

        /// <summary>Scale applied to every pixel-font size, so the menu honours the UI scale setting.</summary>
        public static float Scale
        {
            get { return AccessibilitySettings.Instance.UiScale; }
        }

        // ---- Text styles -------------------------------------------------------------

        public static PixelFont.Style TitleStyle()
        {
            return new PixelFont.Style
            {
                Scale = Px(7),
                FillTop = Palette.Hex("8CE6FF"),
                FillMid = Color.white,
                MidPoint = 0.45f,
                FillBottom = NeonPink,
                Outline = Ink,
                OutlineWidth = 1,
                Shadow = new Color(0f, 0f, 0f, 0f),
                ShadowOffset = Vector2Int.zero,
                ExtraTracking = 2,
                Glow = HighContrast ? new Color(0f, 0f, 0f, 0f) : Palette.WithAlpha(NeonPink, 0.9f),
                GlowRadius = HighContrast ? 0 : 3
            };
        }

        public static PixelFont.Style SubtitleStyle()
        {
            var style = PixelFont.Style.Plain(NeonCyan, Px(3));
            style.Outline = Ink;
            style.OutlineWidth = 1;
            style.ExtraTracking = 3;
            return style;
        }

        public static PixelFont.Style MenuStyle(bool selected)
        {
            if (selected)
            {
                return new PixelFont.Style
                {
                    Scale = Px(5),
                    FillTop = Palette.Hex("FFEB78"),
                    FillMid = Amber,
                    MidPoint = 0.5f,
                    FillBottom = SunOrange,
                    Outline = Ink,
                    OutlineWidth = 1,
                    Shadow = new Color(0f, 0f, 0f, 0f),
                    ShadowOffset = Vector2Int.zero,
                    ExtraTracking = 1,
                    Glow = HighContrast ? new Color(0f, 0f, 0f, 0f) : Palette.WithAlpha(Amber, 0.85f),
                    GlowRadius = HighContrast ? 0 : 2
                };
            }

            var plain = new PixelFont.Style
            {
                Scale = Px(5),
                FillTop = Palette.Hex("BEEBFF"),
                FillMid = Color.white,
                MidPoint = -1f,
                FillBottom = Palette.Hex("78B4E6"),
                Outline = Ink,
                OutlineWidth = 1,
                Shadow = new Color(0f, 0f, 0f, 0f),
                ShadowOffset = Vector2Int.zero,
                ExtraTracking = 1,
                Glow = new Color(0f, 0f, 0f, 0f),
                GlowRadius = 0
            };
            return plain;
        }

        public static PixelFont.Style BodyStyle()
        {
            var style = PixelFont.Style.Plain(TextBright, Px(3));
            style.Outline = Ink;
            style.OutlineWidth = 1;
            style.ExtraTracking = 1;
            return style;
        }

        public static PixelFont.Style FooterStyle()
        {
            var style = PixelFont.Style.Plain(TextDim, Px(3));
            style.Outline = Ink;
            style.OutlineWidth = 1;
            style.ExtraTracking = 2;
            return style;
        }

        public static PixelFont.Style ValueStyle(Color colour)
        {
            var style = PixelFont.Style.Plain(colour, Px(3));
            style.Outline = Ink;
            style.OutlineWidth = 1;
            style.ExtraTracking = 1;
            return style;
        }

        private static bool HighContrast
        {
            get { return AccessibilitySettings.Instance.HighContrastUi; }
        }

        /// <summary>Scales a font size by the accessibility multiplier, never below one.</summary>
        private static int Px(int basePixels)
        {
            return Mathf.Max(1, Mathf.RoundToInt(basePixels * Scale));
        }

        // ---- Sprite cache ------------------------------------------------------------
        // Rasterising type allocates a texture, so identical strings share one. Cleared when the
        // UI scale changes, since every sprite is then the wrong size.

        private static readonly Dictionary<string, Sprite> _textCache = new Dictionary<string, Sprite>();

        public static Sprite TextSprite(string text, PixelFont.Style style)
        {
            string key = text + "|" + style.Scale + "|" + style.FillTop + style.FillBottom + style.FillMid
                       + "|" + style.MidPoint + "|" + style.Outline + style.OutlineWidth
                       + "|" + style.Glow + style.GlowRadius + "|" + style.ExtraTracking
                       + "|" + style.Shadow + style.ShadowOffset;

            Sprite sprite;
            if (_textCache.TryGetValue(key, out sprite) && sprite != null) return sprite;

            sprite = PixelFont.Render(text, style);
            _textCache[key] = sprite;
            return sprite;
        }

        public static void ClearTextCache()
        {
            _textCache.Clear();
        }

        // ---- Element construction ---------------------------------------------------------

        /// <summary>
        /// A line of pixel type as a UI element, sized to its own texture so layout code can
        /// treat it like any other rect.
        /// </summary>
        public static Image CreateLabel(Transform parent, string name, string text, PixelFont.Style style)
        {
            RectTransform rect = UiTheme.CreateRect(name, parent);
            var image = rect.gameObject.AddComponent<Image>();
            image.raycastTarget = false;
            SetLabel(image, text, style);
            return image;
        }

        /// <summary>Re-rasterises an existing label, resizing it to match.</summary>
        public static void SetLabel(Image image, string text, PixelFont.Style style)
        {
            if (image == null) return;

            Sprite sprite = TextSprite(text, style);
            image.sprite = sprite;
            image.color = Color.white;
            image.rectTransform.sizeDelta = new Vector2(sprite.rect.width, sprite.rect.height);
        }

        /// <summary>
        /// A neon-bordered panel: dark fill, bright one-pixel frame and a corner notch, which is
        /// the arcade dialogue box of the era.
        /// </summary>
        public static Image CreateNeonPanel(Transform parent, string name, Color border)
        {
            Image panel = UiTheme.CreatePanel(name, parent, PanelFill);

            float thickness = Mathf.Max(2f, 2f * Scale);
            AddFrameEdge(panel.rectTransform, "Top", border, new Vector2(0f, 1f), new Vector2(1f, 1f), thickness, true);
            AddFrameEdge(panel.rectTransform, "Bottom", border, new Vector2(0f, 0f), new Vector2(1f, 0f), thickness, true);
            AddFrameEdge(panel.rectTransform, "Left", border, new Vector2(0f, 0f), new Vector2(0f, 1f), thickness, false);
            AddFrameEdge(panel.rectTransform, "Right", border, new Vector2(1f, 0f), new Vector2(1f, 1f), thickness, false);

            return panel;
        }

        private static void AddFrameEdge(RectTransform parent, string name, Color colour,
                                         Vector2 anchorMin, Vector2 anchorMax, float thickness, bool horizontal)
        {
            RectTransform rect = UiTheme.CreateRect(name, parent);
            var image = rect.gameObject.AddComponent<Image>();
            image.color = colour;
            image.raycastTarget = false;

            rect.anchorMin = anchorMin;
            rect.anchorMax = anchorMax;
            rect.pivot = new Vector2(0.5f, 0.5f);
            rect.anchoredPosition = Vector2.zero;
            rect.sizeDelta = horizontal ? new Vector2(0f, thickness) : new Vector2(thickness, 0f);
        }

        // ---- Materials ------------------------------------------------------------------

        private static Material _backdrop;
        private static Material _crt;

        public static Material BackdropMaterial
        {
            get
            {
                if (_backdrop == null)
                {
                    Shader shader = Shader.Find("Cityscape/RetroBackdrop");
                    if (shader == null) return null;

                    _backdrop = new Material(shader) { name = "Retro Backdrop", hideFlags = HideFlags.DontSave };
                    _backdrop.SetColor("_SkyTop", SkyTop);
                    _backdrop.SetColor("_SkyHorizon", SkyHorizon);
                    _backdrop.SetColor("_GroundColor", Ground);
                    _backdrop.SetColor("_SunTop", SunYellow);
                    _backdrop.SetColor("_SunBottom", NeonPink);
                    _backdrop.SetColor("_GridNear", NeonCyan);
                    _backdrop.SetColor("_GridFar", NeonPink);
                }
                return _backdrop;
            }
        }

        public static Material CrtMaterial
        {
            get
            {
                if (_crt == null)
                {
                    Shader shader = Shader.Find("Cityscape/CrtOverlay");
                    if (shader == null) return null;
                    _crt = new Material(shader) { name = "Retro CRT", hideFlags = HideFlags.DontSave };
                }
                return _crt;
            }
        }

        /// <summary>
        /// Pushes the accessibility settings into both shaders.
        ///
        /// Reduce-motion stops the grid scrolling, the stars twinkling and the roll bar moving;
        /// no-flashing additionally zeroes the flicker. High contrast drops the scanlines and
        /// vignette almost to nothing, since both reduce the contrast of everything behind them.
        /// </summary>
        public static void ApplyAccessibility()
        {
            var settings = AccessibilitySettings.Instance;

            Material backdrop = BackdropMaterial;
            if (backdrop != null)
                backdrop.SetFloat("_Motion", settings.ReduceMotion ? 0f : 1f);

            Material crt = CrtMaterial;
            if (crt != null)
            {
                bool quiet = settings.HighContrastUi;

                crt.SetFloat("_ScanlineStrength", quiet ? 0.06f : 0.30f);
                crt.SetFloat("_VignetteStrength", quiet ? 0.25f : 0.80f);
                crt.SetFloat("_FringeStrength", quiet ? 0f : 0.0018f);
                crt.SetFloat("_FlickerStrength", (settings.NoFlashing || settings.ReduceMotion) ? 0f : 0.022f);
                crt.SetFloat("_RollStrength", (settings.NoFlashing || settings.ReduceMotion) ? 0f : 0.045f);
            }
        }
    }
}
