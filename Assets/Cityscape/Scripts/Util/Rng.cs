using System;

namespace Cityscape.Util
{
    /// <summary>
    /// Small deterministic PRNG (xorshift128). Deterministic matters here: the whole map,
    /// every building's colour jitter and every citizen's name is generated from a seed, so
    /// the same seed must always rebuild the same city.
    /// </summary>
    public sealed class Rng
    {
        private uint _x, _y, _z, _w;

        public int Seed { get; private set; }

        public Rng(int seed)
        {
            Reseed(seed);
        }

        public void Reseed(int seed)
        {
            Seed = seed;
            unchecked
            {
                // Splitmix-style spreading so neighbouring seeds don't produce similar streams.
                uint s = (uint)seed;
                _x = Mix(ref s);
                _y = Mix(ref s);
                _z = Mix(ref s);
                _w = Mix(ref s);
                if ((_x | _y | _z | _w) == 0u) _x = 0x9E3779B9u;
            }
        }

        private static uint Mix(ref uint s)
        {
            unchecked
            {
                s += 0x9E3779B9u;
                uint z = s;
                z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
                z = (z ^ (z >> 13)) * 0xC2B2AE35u;
                return z ^ (z >> 16);
            }
        }

        public uint NextUInt()
        {
            unchecked
            {
                uint t = _x ^ (_x << 11);
                _x = _y; _y = _z; _z = _w;
                _w = _w ^ (_w >> 19) ^ t ^ (t >> 8);
                return _w;
            }
        }

        /// <summary>Uniform float in [0,1).</summary>
        public float NextFloat()
        {
            return (NextUInt() >> 8) * (1.0f / 16777216.0f);
        }

        /// <summary>Uniform float in [min,max).</summary>
        public float Range(float min, float max)
        {
            return min + (max - min) * NextFloat();
        }

        /// <summary>Uniform int in [min,max) - matches UnityEngine.Random.Range semantics.</summary>
        public int Range(int minInclusive, int maxExclusive)
        {
            if (maxExclusive <= minInclusive) return minInclusive;
            uint span = (uint)(maxExclusive - minInclusive);
            return minInclusive + (int)(NextUInt() % span);
        }

        public bool Chance(float probability)
        {
            return NextFloat() < probability;
        }

        /// <summary>Random sign, handy for jitter.</summary>
        public float Sign()
        {
            return (NextUInt() & 1u) == 0u ? -1f : 1f;
        }

        /// <summary>Bell-ish distribution in [-1,1] without a sqrt/log.</summary>
        public float Bell()
        {
            return (NextFloat() + NextFloat() + NextFloat()) * (2f / 3f) - 1f;
        }

        public T Pick<T>(T[] items)
        {
            if (items == null || items.Length == 0) return default(T);
            return items[Range(0, items.Length)];
        }

        public void Shuffle<T>(System.Collections.Generic.IList<T> list)
        {
            if (list == null) return;
            for (int i = list.Count - 1; i > 0; i--)
            {
                int j = Range(0, i + 1);
                T tmp = list[i];
                list[i] = list[j];
                list[j] = tmp;
            }
        }

        /// <summary>A derived stream, so subsystems can branch without disturbing each other.</summary>
        public Rng Branch(int salt)
        {
            unchecked
            {
                uint s = (uint)Seed ^ ((uint)salt * 0x9E3779B9u);
                return new Rng((int)Mix(ref s));
            }
        }
    }
}
