using UnityEngine;
using UnityEngine.UI;
using Cityscape.Accessibility;
using Cityscape.Util;

namespace Cityscape.UI
{
    /// <summary>
    /// Builds uGUI by hand.
    ///
    /// There are no prefabs in this project, so every panel, button and label is assembled from
    /// these helpers. That is a deliberate trade: it is more code, but the entire interface
    /// responds to <see cref="AccessibilitySettings.UiScale"/> and <see cref="AccessibilitySettings.FontScale"/>
    /// because every single element is sized through this one place.
    /// </summary>
    public static class UiTheme
    {
        private static Font _font;

        /// <summary>
        /// Unity renamed the built-in font between versions, so try both rather than failing
        /// silently and rendering a UI with no text at all.
        /// </summary>
        public static Font Font
        {
            get
            {
                if (_font != null) return _font;
                _font = Resources.GetBuiltinResource<Font>("LegacyRuntime.ttf");
                if (_font == null) _font = Resources.GetBuiltinResource<Font>("Arial.ttf");
                if (_font == null)
                {
                    // Last resort: build a dynamic font from whatever the OS has installed.
                    string[] installed = Font.GetOSInstalledFontNames();
                    if (installed != null && installed.Length > 0)
                        _font = Font.CreateDynamicFontFromOSFont(installed[0], 16);
                }
                return _font;
            }
        }

        public static float Scale { get { return AccessibilitySettings.Instance.UiScale; } }
        public static float TextScale { get { return AccessibilitySettings.Instance.UiScale * AccessibilitySettings.Instance.FontScale; } }
        public static bool HighContrast { get { return AccessibilitySettings.Instance.HighContrastUi; } }

        // ---- Sizes, all pre-scaled ------------------------------------------------
        public static int FontSmall { get { return Mathf.RoundToInt(12f * TextScale); } }
        public static int FontBody { get { return Mathf.RoundToInt(14f * TextScale); } }
        public static int FontLarge { get { return Mathf.RoundToInt(18f * TextScale); } }
        public static int FontTitle { get { return Mathf.RoundToInt(24f * TextScale); } }
        public static float Pad { get { return 8f * Scale; } }
        public static float ButtonHeight { get { return 34f * Scale; } }
        public static float IconSize { get { return 44f * Scale; } }

        // ---- Colours, which shift in high-contrast mode ---------------------------------
        public static Color PanelColor
        {
            get { return HighContrast ? new Color(0f, 0f, 0f, 0.96f) : Palette.WithAlpha(Palette.UiPanel, 0.88f); }
        }

        public static Color PanelRaisedColor
        {
            get { return HighContrast ? new Color(0.07f, 0.07f, 0.07f, 0.98f) : Palette.WithAlpha(Palette.UiPanelRaised, 0.94f); }
        }

        public static Color EdgeColor
        {
            get { return HighContrast ? Color.white : Palette.UiPanelEdge; }
        }

        public static Color TextColor
        {
            get { return HighContrast ? Color.white : Palette.UiText; }
        }

        public static Color DimTextColor
        {
            get { return HighContrast ? new Color(0.85f, 0.85f, 0.85f) : Palette.UiTextDim; }
        }

        public static Color AccentColor
        {
            get { return ColorVision.Adapt(Palette.UiAccent, AccessibilitySettings.Instance.ColorMode); }
        }

        public static Color PositiveColor
        {
            get { return ColorVision.Adapt(Palette.UiPositive, AccessibilitySettings.Instance.ColorMode); }
        }

        public static Color WarningColor
        {
            get { return ColorVision.Adapt(Palette.UiWarning, AccessibilitySettings.Instance.ColorMode); }
        }

        public static Color DangerColor
        {
            get { return ColorVision.Adapt(Palette.UiDanger, AccessibilitySettings.Instance.ColorMode); }
        }

        public static Color FocusRingColor { get { return Palette.UiFocusRing; } }

        // ---- Element construction ------------------------------------------------------

        public static RectTransform CreateRect(string name, Transform parent)
        {
            var go = new GameObject(name, typeof(RectTransform));
            go.transform.SetParent(parent, false);
            return (RectTransform)go.transform;
        }

        /// <summary>A flat filled rectangle - the basis of every panel and button background.</summary>
        public static Image CreatePanel(string name, Transform parent, Color color)
        {
            RectTransform rect = CreateRect(name, parent);
            var image = rect.gameObject.AddComponent<Image>();
            image.color = color;
            image.raycastTarget = true;
            return image;
        }

        /// <summary>
        /// A panel with a one-pixel border. Borders are drawn as four thin child images rather
        /// than a sprite, so they stay crisp at any UI scale.
        /// </summary>
        public static Image CreateBorderedPanel(string name, Transform parent, Color fill, Color border, float thickness = 1f)
        {
            Image panel = CreatePanel(name, parent, fill);
            float t = thickness * Scale * (HighContrast ? 2f : 1f);

            AddEdge(panel.rectTransform, "Top", border, new Vector2(0f, 1f), new Vector2(1f, 1f), new Vector2(0f, -t), t, true);
            AddEdge(panel.rectTransform, "Bottom", border, new Vector2(0f, 0f), new Vector2(1f, 0f), new Vector2(0f, t), t, true);
            AddEdge(panel.rectTransform, "Left", border, new Vector2(0f, 0f), new Vector2(0f, 1f), new Vector2(t, 0f), t, false);
            AddEdge(panel.rectTransform, "Right", border, new Vector2(1f, 0f), new Vector2(1f, 1f), new Vector2(-t, 0f), t, false);

            return panel;
        }

        private static void AddEdge(RectTransform parent, string name, Color color, Vector2 anchorMin, Vector2 anchorMax, Vector2 size, float thickness, bool horizontal)
        {
            RectTransform rect = CreateRect(name, parent);
            var image = rect.gameObject.AddComponent<Image>();
            image.color = color;
            image.raycastTarget = false;

            rect.anchorMin = anchorMin;
            rect.anchorMax = anchorMax;
            rect.pivot = new Vector2(0.5f, 0.5f);
            rect.sizeDelta = horizontal ? new Vector2(0f, thickness) : new Vector2(thickness, 0f);
            rect.anchoredPosition = size * 0.5f;
        }

        public static Text CreateText(string name, Transform parent, string content, int fontSize, Color color, TextAnchor anchor = TextAnchor.MiddleLeft)
        {
            RectTransform rect = CreateRect(name, parent);
            var text = rect.gameObject.AddComponent<Text>();
            text.font = Font;
            text.text = content;
            text.fontSize = fontSize;
            text.color = color;
            text.alignment = anchor;
            text.horizontalOverflow = HorizontalWrapMode.Wrap;
            text.verticalOverflow = VerticalWrapMode.Overflow;
            text.raycastTarget = false;

            // In high-contrast mode text gets an outline so it survives any background.
            if (HighContrast)
            {
                var outline = rect.gameObject.AddComponent<Outline>();
                outline.effectColor = new Color(0f, 0f, 0f, 0.95f);
                outline.effectDistance = new Vector2(1.6f, -1.6f);
            }

            return text;
        }

        /// <summary>
        /// A button with a label, hover and focus states, a tooltip and a screen-reader
        /// announcement. Every interactive element in the game goes through this.
        /// </summary>
        public static UiButton CreateButton(string name, Transform parent, string label, string tooltip, System.Action onClick)
        {
            Image background = CreateBorderedPanel(name, parent, PanelRaisedColor, EdgeColor);

            Text text = CreateText("Label", background.transform, label, FontBody, TextColor, TextAnchor.MiddleCenter);
            Stretch(text.rectTransform, Pad * 0.5f);

            var button = background.gameObject.AddComponent<UiButton>();
            button.Initialise(background, text, tooltip, onClick);
            return button;
        }

        /// <summary>Fills the parent, inset by a margin.</summary>
        public static void Stretch(RectTransform rect, float margin = 0f)
        {
            rect.anchorMin = Vector2.zero;
            rect.anchorMax = Vector2.one;
            rect.offsetMin = new Vector2(margin, margin);
            rect.offsetMax = new Vector2(-margin, -margin);
        }

        public static void Anchor(RectTransform rect, Vector2 anchorMin, Vector2 anchorMax, Vector2 pivot, Vector2 anchoredPosition, Vector2 size)
        {
            rect.anchorMin = anchorMin;
            rect.anchorMax = anchorMax;
            rect.pivot = pivot;
            rect.anchoredPosition = anchoredPosition;
            rect.sizeDelta = size;
        }

        /// <summary>A labelled horizontal bar, used for RCI demand and all the meters.</summary>
        public static Image CreateBar(string name, Transform parent, Color fill)
        {
            Image track = CreatePanel(name, parent, new Color(0f, 0f, 0f, 0.45f));
            Image bar = CreatePanel("Fill", track.transform, fill);
            bar.raycastTarget = false;

            RectTransform rect = bar.rectTransform;
            rect.anchorMin = new Vector2(0f, 0f);
            rect.anchorMax = new Vector2(0f, 1f);
            rect.pivot = new Vector2(0f, 0.5f);
            rect.anchoredPosition = Vector2.zero;
            rect.sizeDelta = new Vector2(0f, 0f);

            return bar;
        }

        /// <summary>Sets a bar built by <see cref="CreateBar"/> to a 0-1 value.</summary>
        public static void SetBar(Image bar, float value01)
        {
            if (bar == null) return;
            RectTransform parent = bar.rectTransform.parent as RectTransform;
            if (parent == null) return;

            float width = parent.rect.width * Mathf.Clamp01(value01);
            bar.rectTransform.sizeDelta = new Vector2(width, 0f);
        }

        // ---- Generated sprites ---------------------------------------------------------
        // uGUI needs a sprite for radial fills and rounded shapes. Rather than ship PNGs, the
        // handful of shapes the UI needs are rasterised once at startup.

        private static Sprite _circleSprite;
        private static Sprite _ringSprite;
        private static Sprite _softSprite;

        /// <summary>A filled white circle. Radial-filled wedges of the picker are cut from this.</summary>
        public static Sprite CircleSprite
        {
            get
            {
                if (_circleSprite == null) _circleSprite = BuildDisc(256, 0f);
                return _circleSprite;
            }
        }

        /// <summary>A white annulus, used for the picker's hub outline and meters.</summary>
        public static Sprite RingSprite
        {
            get
            {
                if (_ringSprite == null) _ringSprite = BuildDisc(256, 0.62f);
                return _ringSprite;
            }
        }

        /// <summary>A soft-edged blob for glows and drop shadows.</summary>
        public static Sprite SoftSprite
        {
            get
            {
                if (_softSprite == null) _softSprite = BuildSoftBlob(128);
                return _softSprite;
            }
        }

        /// <summary>
        /// Rasterises a disc (or annulus when innerFraction is above zero) with an antialiased
        /// edge, so the wheel's wedges have clean curves at any UI scale.
        /// </summary>
        private static Sprite BuildDisc(int size, float innerFraction)
        {
            var texture = new Texture2D(size, size, TextureFormat.RGBA32, false)
            {
                name = "Cityscape Disc",
                filterMode = FilterMode.Bilinear,
                wrapMode = TextureWrapMode.Clamp,
                hideFlags = HideFlags.DontSave
            };

            var pixels = new Color32[size * size];
            float centre = (size - 1) * 0.5f;
            float outer = centre - 1f;
            float inner = outer * innerFraction;

            for (int y = 0; y < size; y++)
            {
                for (int x = 0; x < size; x++)
                {
                    float dx = x - centre;
                    float dy = y - centre;
                    float distance = Mathf.Sqrt(dx * dx + dy * dy);

                    // One pixel of feathering on each edge is enough to kill the jaggies.
                    float alpha = Mathf.Clamp01(outer - distance);
                    if (innerFraction > 0f) alpha = Mathf.Min(alpha, Mathf.Clamp01(distance - inner));

                    byte a = (byte)Mathf.RoundToInt(Mathf.Clamp01(alpha) * 255f);
                    pixels[y * size + x] = new Color32(255, 255, 255, a);
                }
            }

            texture.SetPixels32(pixels);
            texture.Apply(false, false);

            return Sprite.Create(texture, new Rect(0f, 0f, size, size), new Vector2(0.5f, 0.5f), 100f);
        }

        private static Sprite BuildSoftBlob(int size)
        {
            var texture = new Texture2D(size, size, TextureFormat.RGBA32, false)
            {
                name = "Cityscape Soft",
                filterMode = FilterMode.Bilinear,
                wrapMode = TextureWrapMode.Clamp,
                hideFlags = HideFlags.DontSave
            };

            var pixels = new Color32[size * size];
            float centre = (size - 1) * 0.5f;

            for (int y = 0; y < size; y++)
            {
                for (int x = 0; x < size; x++)
                {
                    float dx = (x - centre) / centre;
                    float dy = (y - centre) / centre;
                    float distance = Mathf.Sqrt(dx * dx + dy * dy);
                    float alpha = Mathf.Clamp01(1f - distance);
                    alpha *= alpha;   // squared falloff reads as a soft glow rather than a cone
                    pixels[y * size + x] = new Color32(255, 255, 255, (byte)Mathf.RoundToInt(alpha * 255f));
                }
            }

            texture.SetPixels32(pixels);
            texture.Apply(false, false);

            return Sprite.Create(texture, new Rect(0f, 0f, size, size), new Vector2(0.5f, 0.5f), 100f);
        }

        /// <summary>
        /// A thin separator line. Used instead of relying on colour alone to divide sections,
        /// which matters in high-contrast and colour-blind modes.
        /// </summary>
        public static Image CreateDivider(string name, Transform parent)
        {
            Image line = CreatePanel(name, parent, EdgeColor);
            line.raycastTarget = false;
            line.rectTransform.sizeDelta = new Vector2(0f, Mathf.Max(1f, Scale));
            return line;
        }
    }
}
