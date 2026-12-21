using System.Collections.Generic;
using UnityEngine;

namespace Cityscape.Util
{
    /// <summary>A tile coordinate. Struct so the simulation can pass millions of these per tick cheaply.</summary>
    public struct Coord : System.IEquatable<Coord>
    {
        public int X;
        public int Z;

        public Coord(int x, int z) { X = x; Z = z; }

        public static readonly Coord Invalid = new Coord(int.MinValue, int.MinValue);
        public bool IsValid { get { return X != int.MinValue; } }

        public bool Equals(Coord other) { return X == other.X && Z == other.Z; }
        public override bool Equals(object obj) { return obj is Coord && Equals((Coord)obj); }
        public override int GetHashCode() { unchecked { return (X * 73856093) ^ (Z * 19349663); } }
        public override string ToString() { return "(" + X + ", " + Z + ")"; }

        public static Coord operator +(Coord a, Coord b) { return new Coord(a.X + b.X, a.Z + b.Z); }
        public static Coord operator -(Coord a, Coord b) { return new Coord(a.X - b.X, a.Z - b.Z); }
        public static bool operator ==(Coord a, Coord b) { return a.X == b.X && a.Z == b.Z; }
        public static bool operator !=(Coord a, Coord b) { return a.X != b.X || a.Z != b.Z; }
    }

    /// <summary>
    /// Grid helpers shared by the terrain, road network, zoning and pathfinder.
    /// One tile is one world unit, and tile (x,z) spans world x..x+1 / z..z+1, so the tile
    /// centre is (x + 0.5, y, z + 0.5). Everything in the game agrees on that convention.
    /// </summary>
    public static class GridMath
    {
        public const float TileSize = 1f;

        public static readonly Coord[] Neighbors4 =
        {
            new Coord(1, 0), new Coord(0, 1), new Coord(-1, 0), new Coord(0, -1)
        };

        public static readonly Coord[] Neighbors8 =
        {
            new Coord(1, 0), new Coord(1, 1), new Coord(0, 1), new Coord(-1, 1),
            new Coord(-1, 0), new Coord(-1, -1), new Coord(0, -1), new Coord(1, -1)
        };

        public static Vector3 TileCenter(Coord c, float y = 0f)
        {
            return new Vector3(c.X + 0.5f, y, c.Z + 0.5f);
        }

        public static Vector3 TileCenter(int x, int z, float y = 0f)
        {
            return new Vector3(x + 0.5f, y, z + 0.5f);
        }

        public static Coord WorldToTile(Vector3 world)
        {
            return new Coord(Mathf.FloorToInt(world.x), Mathf.FloorToInt(world.z));
        }

        public static int ManhattanDistance(Coord a, Coord b)
        {
            return Mathf.Abs(a.X - b.X) + Mathf.Abs(a.Z - b.Z);
        }

        public static int ChebyshevDistance(Coord a, Coord b)
        {
            return Mathf.Max(Mathf.Abs(a.X - b.X), Mathf.Abs(a.Z - b.Z));
        }

        public static float Distance(Coord a, Coord b)
        {
            float dx = a.X - b.X;
            float dz = a.Z - b.Z;
            return Mathf.Sqrt(dx * dx + dz * dz);
        }

        public static float DistanceSquared(Coord a, Coord b)
        {
            float dx = a.X - b.X;
            float dz = a.Z - b.Z;
            return dx * dx + dz * dz;
        }

        /// <summary>Every tile in an inclusive rectangle, row-major.</summary>
        public static IEnumerable<Coord> Rect(Coord min, Coord max)
        {
            int x0 = Mathf.Min(min.X, max.X), x1 = Mathf.Max(min.X, max.X);
            int z0 = Mathf.Min(min.Z, max.Z), z1 = Mathf.Max(min.Z, max.Z);
            for (int z = z0; z <= z1; z++)
                for (int x = x0; x <= x1; x++)
                    yield return new Coord(x, z);
        }

        /// <summary>Tiles covered by a footprint anchored at its lower-left corner.</summary>
        public static IEnumerable<Coord> Footprint(Coord origin, int sizeX, int sizeZ)
        {
            for (int z = 0; z < sizeZ; z++)
                for (int x = 0; x < sizeX; x++)
                    yield return new Coord(origin.X + x, origin.Z + z);
        }

        /// <summary>
        /// Tiles inside a radius, nearest first. Used for service coverage (police, fire,
        /// schools) and for pollution/land-value falloff.
        /// </summary>
        public static IEnumerable<Coord> Disc(Coord center, float radius)
        {
            int r = Mathf.CeilToInt(radius);
            float r2 = radius * radius;
            for (int z = -r; z <= r; z++)
            {
                for (int x = -r; x <= r; x++)
                {
                    if (x * x + z * z > r2) continue;
                    yield return new Coord(center.X + x, center.Z + z);
                }
            }
        }

        /// <summary>
        /// Bresenham line between two tiles - road dragging and river carving both walk this.
        /// </summary>
        public static List<Coord> Line(Coord a, Coord b, List<Coord> into = null)
        {
            List<Coord> result = into ?? new List<Coord>();
            result.Clear();

            int x0 = a.X, z0 = a.Z, x1 = b.X, z1 = b.Z;
            int dx = Mathf.Abs(x1 - x0), dz = Mathf.Abs(z1 - z0);
            int sx = x0 < x1 ? 1 : -1, sz = z0 < z1 ? 1 : -1;
            int err = dx - dz;

            while (true)
            {
                result.Add(new Coord(x0, z0));
                if (x0 == x1 && z0 == z1) break;
                int e2 = err * 2;
                if (e2 > -dz) { err -= dz; x0 += sx; }
                if (e2 < dx) { err += dx; z0 += sz; }
            }
            return result;
        }

        /// <summary>
        /// An L-shaped path, which is what players actually expect when they drag a road:
        /// run along one axis, turn once, then run along the other. Duplicate-free.
        /// </summary>
        public static List<Coord> ElbowPath(Coord a, Coord b, bool xFirst, List<Coord> into = null)
        {
            List<Coord> result = into ?? new List<Coord>();
            result.Clear();

            Coord corner = xFirst ? new Coord(b.X, a.Z) : new Coord(a.X, b.Z);
            AppendStraight(result, a, corner, true);
            AppendStraight(result, corner, b, false);
            return result;
        }

        /// <summary>
        /// Appends an axis-aligned run of tiles. Only straight segments are supported, which is
        /// all the elbow path needs; <paramref name="includeFirst"/> avoids a duplicated corner.
        /// </summary>
        private static void AppendStraight(List<Coord> into, Coord from, Coord to, bool includeFirst)
        {
            int dx = to.X - from.X;
            int dz = to.Z - from.Z;
            int steps = Mathf.Max(Mathf.Abs(dx), Mathf.Abs(dz));
            int sx = dx == 0 ? 0 : (dx > 0 ? 1 : -1);
            int sz = dz == 0 ? 0 : (dz > 0 ? 1 : -1);

            for (int i = includeFirst ? 0 : 1; i <= steps; i++)
                into.Add(new Coord(from.X + sx * i, from.Z + sz * i));
        }

        /// <summary>Compass direction index (0=+X, 1=+Z, 2=-X, 3=-Z) from a to b, or -1.</summary>
        public static int DirectionIndex(Coord from, Coord to)
        {
            Coord d = to - from;
            for (int i = 0; i < 4; i++)
                if (Neighbors4[i].X == d.X && Neighbors4[i].Z == d.Z) return i;
            return -1;
        }

        public static float YawForDirection(int dirIndex)
        {
            switch (dirIndex & 3)
            {
                case 0: return 90f;
                case 1: return 0f;
                case 2: return 270f;
                default: return 180f;
            }
        }
    }
}
