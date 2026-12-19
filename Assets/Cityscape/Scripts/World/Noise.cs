using UnityEngine;

namespace Cityscape.World
{
    /// <summary>
    /// Self-contained gradient noise. Unity's Mathf.PerlinNoise is fine but it is not seedable
    /// and it tiles oddly at large coordinates, and the map generator needs both a seed and
    /// several octaves, so the noise lives here instead.
    /// </summary>
    public sealed class Noise
    {
        private readonly int[] _perm = new int[512];

        public Noise(int seed)
        {
            // Build a permutation table from the seed (Fisher-Yates on 0..255).
            int[] p = new int[256];
            for (int i = 0; i < 256; i++) p[i] = i;

            var rng = new Util.Rng(seed);
            for (int i = 255; i > 0; i--)
            {
                int j = rng.Range(0, i + 1);
                int tmp = p[i]; p[i] = p[j]; p[j] = tmp;
            }
            for (int i = 0; i < 512; i++) _perm[i] = p[i & 255];
        }

        private static float Fade(float t)
        {
            return t * t * t * (t * (t * 6f - 15f) + 10f);
        }

        private static float Grad(int hash, float x, float y)
        {
            // 8 gradient directions is enough and cheaper than the classic 12.
            switch (hash & 7)
            {
                case 0: return x + y;
                case 1: return -x + y;
                case 2: return x - y;
                case 3: return -x - y;
                case 4: return x;
                case 5: return -x;
                case 6: return y;
                default: return -y;
            }
        }

        /// <summary>2D gradient noise, roughly in [-1,1].</summary>
        public float Sample(float x, float y)
        {
            int xi = Mathf.FloorToInt(x) & 255;
            int yi = Mathf.FloorToInt(y) & 255;
            float xf = x - Mathf.Floor(x);
            float yf = y - Mathf.Floor(y);

            float u = Fade(xf);
            float v = Fade(yf);

            int aa = _perm[_perm[xi] + yi];
            int ab = _perm[_perm[xi] + yi + 1];
            int ba = _perm[_perm[xi + 1] + yi];
            int bb = _perm[_perm[xi + 1] + yi + 1];

            float x1 = Mathf.Lerp(Grad(aa, xf, yf), Grad(ba, xf - 1f, yf), u);
            float x2 = Mathf.Lerp(Grad(ab, xf, yf - 1f), Grad(bb, xf - 1f, yf - 1f), u);
            return Mathf.Lerp(x1, x2, v) * 1.4f;
        }

        /// <summary>Normalised to [0,1].</summary>
        public float Sample01(float x, float y)
        {
            return Sample(x, y) * 0.5f + 0.5f;
        }

        /// <summary>
        /// Fractal Brownian motion - the bread and butter of the heightmap. Each octave halves
        /// the amplitude and roughly doubles the frequency.
        /// </summary>
        public float Fbm(float x, float y, int octaves, float frequency = 1f, float lacunarity = 2.03f, float gain = 0.5f)
        {
            float sum = 0f;
            float amp = 1f;
            float norm = 0f;
            float freq = frequency;

            for (int i = 0; i < octaves; i++)
            {
                sum += Sample(x * freq, y * freq) * amp;
                norm += amp;
                amp *= gain;
                freq *= lacunarity;
            }
            return norm > 0f ? sum / norm : 0f;
        }

        public float Fbm01(float x, float y, int octaves, float frequency = 1f, float lacunarity = 2.03f, float gain = 0.5f)
        {
            return Fbm(x, y, octaves, frequency, lacunarity, gain) * 0.5f + 0.5f;
        }

        /// <summary>
        /// Ridged noise - absolute value inverted. Produces the sharp spines that read as
        /// mountain ranges rather than rolling hills.
        /// </summary>
        public float Ridged(float x, float y, int octaves, float frequency = 1f, float lacunarity = 2.07f, float gain = 0.5f)
        {
            float sum = 0f;
            float amp = 1f;
            float norm = 0f;
            float freq = frequency;

            for (int i = 0; i < octaves; i++)
            {
                float n = 1f - Mathf.Abs(Sample(x * freq, y * freq));
                sum += n * n * amp;
                norm += amp;
                amp *= gain;
                freq *= lacunarity;
            }
            return norm > 0f ? sum / norm : 0f;
        }

        /// <summary>
        /// Domain warping. Feeding noise through itself removes the "grid of blobs" feel and
        /// gives coastlines their wandering, bay-and-headland shape.
        /// </summary>
        public Vector2 Warp(float x, float y, float strength, float frequency)
        {
            float wx = Sample(x * frequency + 11.3f, y * frequency - 4.7f);
            float wy = Sample(x * frequency - 7.1f, y * frequency + 19.2f);
            return new Vector2(x + wx * strength, y + wy * strength);
        }
    }
}
