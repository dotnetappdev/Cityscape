using System.Collections.Generic;
using UnityEngine;

namespace Cityscape.UI.Retro
{
    /// <summary>
    /// A 5x7 bitmap font, drawn by hand.
    ///
    /// Unity's built-in font is a smooth vector face, which is exactly wrong for a 1980s
    /// front end - the whole character of that era's type comes from visible pixels. Rather
    /// than ship a font file (this project has no asset files at all), the glyphs are written
    /// out below as pixel maps and rasterised into a texture at whatever scale the menu needs.
    ///
    /// Five by seven is the classic arcade cell: wide enough for readable letterforms, small
    /// enough that a whole alphabet fits in a few dozen lines.
    /// </summary>
    public static class PixelFont
    {
        public const int GlyphWidth = 5;
        public const int GlyphHeight = 7;

        /// <summary>Columns of blank space between glyphs.</summary>
        public const int Tracking = 1;

        private static Dictionary<char, string[]> _glyphs;

        // ---- Glyph data ---------------------------------------------------------------
        // Row 0 is the top of the character. '#' is ink, anything else is paper.

        private static void BuildGlyphs()
        {
            _glyphs = new Dictionary<char, string[]>(96);

            Add(' ', ".....", ".....", ".....", ".....", ".....", ".....", ".....");

            Add('A', ".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#");
            Add('B', "####.", "#...#", "#...#", "####.", "#...#", "#...#", "####.");
            Add('C', ".###.", "#...#", "#....", "#....", "#....", "#...#", ".###.");
            Add('D', "####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####.");
            Add('E', "#####", "#....", "#....", "####.", "#....", "#....", "#####");
            Add('F', "#####", "#....", "#....", "####.", "#....", "#....", "#....");
            Add('G', ".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".###.");
            Add('H', "#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#");
            Add('I', "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "#####");
            Add('J', "..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##..");
            Add('K', "#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#");
            Add('L', "#....", "#....", "#....", "#....", "#....", "#....", "#####");
            Add('M', "#...#", "##.##", "#.#.#", "#...#", "#...#", "#...#", "#...#");
            Add('N', "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#");
            Add('O', ".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###.");
            Add('P', "####.", "#...#", "#...#", "####.", "#....", "#....", "#....");
            Add('Q', ".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#");
            Add('R', "####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#");
            Add('S', ".####", "#....", "#....", ".###.", "....#", "....#", "####.");
            Add('T', "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#..");
            Add('U', "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###.");
            Add('V', "#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#..");
            Add('W', "#...#", "#...#", "#...#", "#...#", "#.#.#", "##.##", "#...#");
            Add('X', "#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#");
            Add('Y', "#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#..");
            Add('Z', "#####", "....#", "...#.", "..#..", ".#...", "#....", "#####");

            Add('0', ".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###.");
            Add('1', "..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###.");
            Add('2', ".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####");
            Add('3', "####.", "....#", "....#", ".###.", "....#", "....#", "####.");
            Add('4', "...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#.");
            Add('5', "#####", "#....", "####.", "....#", "....#", "#...#", ".###.");
            Add('6', "..##.", ".#...", "#....", "####.", "#...#", "#...#", ".###.");
            Add('7', "#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#...");
            Add('8', ".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###.");
            Add('9', ".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##..");

            Add('.', ".....", ".....", ".....", ".....", ".....", ".##..", ".##..");
            Add(',', ".....", ".....", ".....", ".....", ".##..", ".##..", ".#...");
            Add('!', "..#..", "..#..", "..#..", "..#..", "..#..", ".....", "..#..");
            Add('?', ".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#..");
            Add(':', ".....", ".##..", ".##..", ".....", ".##..", ".##..", ".....");
            Add(';', ".....", ".##..", ".##..", ".....", ".##..", ".##..", ".#...");
            Add('-', ".....", ".....", ".....", "#####", ".....", ".....", ".....");
            Add('_', ".....", ".....", ".....", ".....", ".....", ".....", "#####");
            Add('+', ".....", "..#..", "..#..", "#####", "..#..", "..#..", ".....");
            Add('=', ".....", ".....", "#####", ".....", "#####", ".....", ".....");
            Add('/', "....#", "...#.", "...#.", "..#..", ".#...", ".#...", "#....");
            Add('\\', "#....", ".#...", ".#...", "..#..", "...#.", "...#.", "....#");
            Add('(', "...#.", "..#..", ".#...", ".#...", ".#...", "..#..", "...#.");
            Add(')', ".#...", "..#..", "...#.", "...#.", "...#.", "..#..", ".#...");
            Add('[', ".###.", ".#...", ".#...", ".#...", ".#...", ".#...", ".###.");
            Add(']', ".###.", "...#.", "...#.", "...#.", "...#.", "...#.", ".###.");
            Add('<', "...#.", "..#..", ".#...", "#....", ".#...", "..#..", "...#.");
            Add('>', ".#...", "..#..", "...#.", "....#", "...#.", "..#..", ".#...");
            Add('*', ".....", "#.#.#", ".###.", "#####", ".###.", "#.#.#", ".....");
            Add('%', "#...#", "....#", "...#.", "..#..", ".#...", "#....", "#...#");
            Add('&', ".##..", "#..#.", "#.#..", "##...", "#..##", "#..#.", ".##.#");
            Add('\'', "..#..", "..#..", ".....", ".....", ".....", ".....", ".....");
            Add('"', ".#.#.", ".#.#.", ".....", ".....", ".....", ".....", ".....");
            Add('#', ".#.#.", "#####", ".#.#.", ".#.#.", ".#.#.", "#####", ".#.#.");
        }

        private static void Add(char c, params string[] rows)
        {
            _glyphs[c] = rows;
        }

        private static string[] Glyph(char c)
        {
            if (_glyphs == null) BuildGlyphs();

            c = char.ToUpperInvariant(c);
            string[] rows;
            if (_glyphs.TryGetValue(c, out rows)) return rows;

            // Anything unmapped shows as a solid block, which is both visible and period-correct.
            return _glyphs['#'];
        }

        // ---- Measuring -------------------------------------------------------------

        /// <summary>Pixel size of a string before scaling, excluding any outline.</summary>
        public static Vector2Int Measure(string text)
        {
            if (string.IsNullOrEmpty(text)) return new Vector2Int(0, GlyphHeight);

            int lines = 1;
            int widest = 0;
            int current = 0;

            for (int i = 0; i < text.Length; i++)
            {
                if (text[i] == '\n')
                {
                    lines++;
                    widest = Mathf.Max(widest, current);
                    current = 0;
                    continue;
                }
                current += GlyphWidth + Tracking;
            }

            widest = Mathf.Max(widest, current);
            if (widest > 0) widest -= Tracking;   // no trailing gap

            return new Vector2Int(widest, lines * GlyphHeight + (lines - 1) * 2);
        }

        // ---- Rasterising --------------------------------------------------------------

        /// <summary>How a string is painted. Styling is baked into the texture, not the shader.</summary>
        public struct Style
        {
            /// <summary>Pixels per font pixel. 4 to 8 reads well on a modern display.</summary>
            public int Scale;

            /// <summary>Top and bottom of the vertical gradient. The chrome look of the era.</summary>
            public Color FillTop;
            public Color FillBottom;

            /// <summary>
            /// Optional third stop. Real 80s chrome type has a bright band across the middle
            /// where the horizon would reflect, which two stops cannot express. Set
            /// <see cref="MidPoint"/> below zero to disable it.
            /// </summary>
            public Color FillMid;
            public float MidPoint;

            /// <summary>
            /// Neon halo, faded by distance rather than dilated as a block. A square dilate
            /// reads as a rectangle round the word, which is the single easiest way to make
            /// pixel type look cheap.
            /// </summary>
            public Color Glow;
            public int GlowRadius;

            /// <summary>Outline drawn around every glyph. Transparent disables it.</summary>
            public Color Outline;
            public int OutlineWidth;

            /// <summary>Hard offset drop shadow, in font pixels. Transparent disables it.</summary>
            public Color Shadow;
            public Vector2Int ShadowOffset;

            /// <summary>Extra columns between characters, for the wide 80s title spacing.</summary>
            public int ExtraTracking;

            public static Style Plain(Color colour, int scale)
            {
                return new Style
                {
                    Scale = Mathf.Max(1, scale),
                    FillTop = colour,
                    FillBottom = colour,
                    Outline = new Color(0f, 0f, 0f, 0f),
                    OutlineWidth = 0,
                    Shadow = new Color(0f, 0f, 0f, 0f),
                    ShadowOffset = Vector2Int.zero,
                    ExtraTracking = 0,
                    FillMid = colour,
                    MidPoint = -1f,
                    Glow = new Color(0f, 0f, 0f, 0f),
                    GlowRadius = 0
                };
            }
        }

        /// <summary>
        /// Rasterises a string into a fresh sprite. Callers cache the result - this allocates a
        /// texture, so it is for headings and labels, not for anything updated every frame.
        /// </summary>
        public static Sprite Render(string text, Style style)
        {
            if (string.IsNullOrEmpty(text)) text = " ";
            if (style.Scale < 1) style.Scale = 1;

            string[] lines = text.Split('\n');

            int tracking = Tracking + Mathf.Max(0, style.ExtraTracking);
            int outline = Mathf.Max(0, style.OutlineWidth);
            bool hasShadow = style.Shadow.a > 0.004f;

            // Work out the canvas in font pixels first.
            int widest = 0;
            for (int i = 0; i < lines.Length; i++)
            {
                int w = lines[i].Length * (GlyphWidth + tracking);
                if (w > 0) w -= tracking;
                widest = Mathf.Max(widest, w);
            }

            const int lineGap = 2;
            int contentHeight = lines.Length * GlyphHeight + (lines.Length - 1) * lineGap;

            bool hasGlow = style.Glow.a > 0.004f && style.GlowRadius > 0;
            int glowPad = hasGlow ? style.GlowRadius : 0;

            int padLeft = outline + glowPad + (hasShadow ? Mathf.Max(0, -style.ShadowOffset.x) : 0);
            int padRight = outline + glowPad + (hasShadow ? Mathf.Max(0, style.ShadowOffset.x) : 0);
            int padTop = outline + glowPad + (hasShadow ? Mathf.Max(0, style.ShadowOffset.y) : 0);
            int padBottom = outline + glowPad + (hasShadow ? Mathf.Max(0, -style.ShadowOffset.y) : 0);

            int pixelWidth = widest + padLeft + padRight;
            int pixelHeight = contentHeight + padTop + padBottom;

            // A bitmask of where the ink is, which the outline pass then dilates.
            var ink = new bool[pixelWidth * pixelHeight];

            for (int line = 0; line < lines.Length; line++)
            {
                string content = lines[line];
                int lineTop = padTop + line * (GlyphHeight + lineGap);

                for (int charIndex = 0; charIndex < content.Length; charIndex++)
                {
                    string[] glyph = Glyph(content[charIndex]);
                    int left = padLeft + charIndex * (GlyphWidth + tracking);

                    for (int row = 0; row < GlyphHeight; row++)
                    {
                        string rowData = glyph[row];
                        for (int col = 0; col < GlyphWidth && col < rowData.Length; col++)
                        {
                            if (rowData[col] != '#') continue;

                            int x = left + col;
                            int y = lineTop + row;
                            if (x < 0 || y < 0 || x >= pixelWidth || y >= pixelHeight) continue;
                            ink[y * pixelWidth + x] = true;
                        }
                    }
                }
            }

            return Rasterise(ink, pixelWidth, pixelHeight, contentHeight, padTop, style, hasShadow, outline);
        }

        /// <summary>
        /// Turns the ink mask into pixels: shadow first, then outline, then the gradient fill,
        /// each scaled up so the result is blocky rather than filtered.
        /// </summary>
        private static Sprite Rasterise(bool[] ink, int pixelWidth, int pixelHeight, int contentHeight,
                                        int padTop, Style style, bool hasShadow, int outline)
        {
            int scale = style.Scale;
            int textureWidth = pixelWidth * scale;
            int textureHeight = pixelHeight * scale;

            var pixels = new Color32[textureWidth * textureHeight];
            Color32 clear = new Color32(0, 0, 0, 0);
            for (int i = 0; i < pixels.Length; i++) pixels[i] = clear;

            // ---- Glow ------------------------------------------------------
            // Computed at texture resolution rather than font resolution. A falloff measured in
            // font pixels only has as many steps as its radius, so at any usable scale it reads
            // as a rounded box around each letter instead of light. Blurring the upscaled mask
            // gives a smooth halo for a fraction of the cost of a real distance field.
            if (style.Glow.a > 0.004f && style.GlowRadius > 0)
            {
                float[] halo = BuildGlowField(ink, pixelWidth, pixelHeight, scale,
                                              textureWidth, textureHeight, style.GlowRadius);

                for (int i = 0; i < pixels.Length; i++)
                {
                    float a = halo[i];
                    if (a <= 0.004f) continue;

                    Color c = style.Glow;
                    c.a *= Mathf.Clamp01(a);
                    pixels[i] = Blend(pixels[i], c);
                }
            }

            // ---- Shadow ------------------------------------------------------
            if (hasShadow)
            {
                for (int y = 0; y < pixelHeight; y++)
                {
                    for (int x = 0; x < pixelWidth; x++)
                    {
                        if (!ink[y * pixelWidth + x]) continue;
                        Plot(pixels, textureWidth, textureHeight, pixelHeight,
                             x + style.ShadowOffset.x, y - style.ShadowOffset.y, scale, style.Shadow);
                    }
                }
            }

            // ---- Outline ------------------------------------------------------
            if (outline > 0 && style.Outline.a > 0.004f)
            {
                for (int y = 0; y < pixelHeight; y++)
                {
                    for (int x = 0; x < pixelWidth; x++)
                    {
                        if (ink[y * pixelWidth + x]) continue;
                        if (!NearInk(ink, pixelWidth, pixelHeight, x, y, outline)) continue;

                        Plot(pixels, textureWidth, textureHeight, pixelHeight, x, y, scale, style.Outline);
                    }
                }
            }

            // ---- Fill ----------------------------------------------------------
            for (int y = 0; y < pixelHeight; y++)
            {
                // Gradient runs across the glyph body, not the padding, so the chrome band sits
                // in the same place whatever the outline width.
                float t = contentHeight <= 1 ? 0f : Mathf.Clamp01((y - padTop) / (float)(contentHeight - 1));

                Color fill;
                if (style.MidPoint >= 0f && style.MidPoint <= 1f)
                {
                    // Three stops: the bright band sits at MidPoint, which is what gives chrome
                    // type its horizon reflection.
                    float mid = Mathf.Clamp01(style.MidPoint);
                    fill = t < mid
                        ? Color.Lerp(style.FillTop, style.FillMid, mid <= 0f ? 1f : t / mid)
                        : Color.Lerp(style.FillMid, style.FillBottom, mid >= 1f ? 0f : (t - mid) / (1f - mid));
                }
                else
                {
                    fill = Color.Lerp(style.FillTop, style.FillBottom, t);
                }

                for (int x = 0; x < pixelWidth; x++)
                {
                    if (!ink[y * pixelWidth + x]) continue;
                    Plot(pixels, textureWidth, textureHeight, pixelHeight, x, y, scale, fill);
                }
            }

            var texture = new Texture2D(textureWidth, textureHeight, TextureFormat.RGBA32, false)
            {
                name = "PixelText",
                filterMode = FilterMode.Point,       // the whole point: no smoothing
                wrapMode = TextureWrapMode.Clamp,
                hideFlags = HideFlags.DontSave
            };
            texture.SetPixels32(pixels);
            texture.Apply(false, false);

            return Sprite.Create(texture, new Rect(0f, 0f, textureWidth, textureHeight),
                                 new Vector2(0.5f, 0.5f), 100f);
        }

        /// <summary>Fills one font pixel as a scale-by-scale block, flipping y into texture space.</summary>
        private static void Plot(Color32[] pixels, int textureWidth, int textureHeight, int pixelHeight,
                                 int fontX, int fontY, int scale, Color colour)
        {
            if (fontX < 0 || fontY < 0) return;

            // Font rows run top-down; textures run bottom-up.
            int flipped = pixelHeight - 1 - fontY;
            int baseX = fontX * scale;
            int baseY = flipped * scale;

            var packed = (Color32)colour;

            for (int dy = 0; dy < scale; dy++)
            {
                int y = baseY + dy;
                if (y < 0 || y >= textureHeight) continue;

                int row = y * textureWidth;
                for (int dx = 0; dx < scale; dx++)
                {
                    int x = baseX + dx;
                    if (x < 0 || x >= textureWidth) continue;
                    pixels[row + x] = packed;
                }
            }
        }

        /// <summary>
        /// Upscales the ink mask to texture resolution and blurs it into a halo field.
        ///
        /// Three separable box blurs approximate a gaussian closely enough that nobody will ever
        /// tell, and each pass is a running sum - linear in pixels rather than quadratic in the
        /// radius, which matters because the radius here is measured in screen pixels.
        /// </summary>
        private static float[] BuildGlowField(bool[] ink, int pixelWidth, int pixelHeight, int scale,
                                              int textureWidth, int textureHeight, int glowRadiusFontPixels)
        {
            var field = new float[textureWidth * textureHeight];

            for (int y = 0; y < pixelHeight; y++)
            {
                int flipped = pixelHeight - 1 - y;
                for (int x = 0; x < pixelWidth; x++)
                {
                    if (!ink[y * pixelWidth + x]) continue;

                    int baseX = x * scale;
                    int baseY = flipped * scale;

                    for (int dy = 0; dy < scale; dy++)
                    {
                        int ty = baseY + dy;
                        if (ty < 0 || ty >= textureHeight) continue;
                        int row = ty * textureWidth;

                        for (int dx = 0; dx < scale; dx++)
                        {
                            int tx = baseX + dx;
                            if (tx < 0 || tx >= textureWidth) continue;
                            field[row + tx] = 1f;
                        }
                    }
                }
            }

            int radius = Mathf.Max(1, glowRadiusFontPixels * scale / 2);
            var scratch = new float[field.Length];

            for (int pass = 0; pass < 3; pass++)
            {
                BoxBlurHorizontal(field, scratch, textureWidth, textureHeight, radius);
                BoxBlurVertical(scratch, field, textureWidth, textureHeight, radius);
            }

            // Lift the result so the halo is visible, and square it so it falls off quickly.
            for (int i = 0; i < field.Length; i++)
            {
                float v = Mathf.Clamp01(field[i] * 2.2f);
                field[i] = v * v;
            }
            return field;
        }

        private static void BoxBlurHorizontal(float[] source, float[] target, int width, int height, int radius)
        {
            float inverse = 1f / (radius * 2 + 1);

            for (int y = 0; y < height; y++)
            {
                int row = y * width;
                float sum = 0f;

                for (int x = -radius; x <= radius; x++)
                    sum += source[row + Mathf.Clamp(x, 0, width - 1)];

                for (int x = 0; x < width; x++)
                {
                    target[row + x] = sum * inverse;
                    sum -= source[row + Mathf.Clamp(x - radius, 0, width - 1)];
                    sum += source[row + Mathf.Clamp(x + radius + 1, 0, width - 1)];
                }
            }
        }

        private static void BoxBlurVertical(float[] source, float[] target, int width, int height, int radius)
        {
            float inverse = 1f / (radius * 2 + 1);

            for (int x = 0; x < width; x++)
            {
                float sum = 0f;
                for (int y = -radius; y <= radius; y++)
                    sum += source[Mathf.Clamp(y, 0, height - 1) * width + x];

                for (int y = 0; y < height; y++)
                {
                    target[y * width + x] = sum * inverse;
                    sum -= source[Mathf.Clamp(y - radius, 0, height - 1) * width + x];
                    sum += source[Mathf.Clamp(y + radius + 1, 0, height - 1) * width + x];
                }
            }
        }

        /// <summary>Source-over blend, since the glow is laid down before everything else.</summary>
        private static Color32 Blend(Color32 under, Color over)
        {
            float a = Mathf.Clamp01(over.a);
            float inv = 1f - a;

            return new Color32(
                (byte)Mathf.Clamp(Mathf.RoundToInt(over.r * 255f * a + under.r * inv), 0, 255),
                (byte)Mathf.Clamp(Mathf.RoundToInt(over.g * 255f * a + under.g * inv), 0, 255),
                (byte)Mathf.Clamp(Mathf.RoundToInt(over.b * 255f * a + under.b * inv), 0, 255),
                (byte)Mathf.Clamp(Mathf.RoundToInt(255f * a + under.a * inv), 0, 255));
        }

        private static bool NearInk(bool[] ink, int width, int height, int x, int y, int radius)
        {
            for (int dy = -radius; dy <= radius; dy++)
            {
                for (int dx = -radius; dx <= radius; dx++)
                {
                    if (dx == 0 && dy == 0) continue;
                    int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= width || ny >= height) continue;
                    if (ink[ny * width + nx]) return true;
                }
            }
            return false;
        }
    }
}
