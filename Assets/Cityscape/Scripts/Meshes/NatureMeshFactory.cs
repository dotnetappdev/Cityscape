using UnityEngine;
using Cityscape.Util;

namespace Cityscape.Meshes
{
    public enum TreeKind
    {
        Oak = 0,
        Pine = 1,
        Birch = 2,
        Willow = 3,
        Poplar = 4,
        Palm = 5,
        DeadTree = 6,
        AppleTree = 7
    }

    /// <summary>
    /// Trees, bushes, rocks and flowers. Every one is generated, and the seed is derived from
    /// the tile it stands on, so a given map always grows the same forest - but no two trees in
    /// it are identical.
    /// </summary>
    public static class NatureMeshFactory
    {
        /// <summary>Season drives canopy colour and whether the tree has leaves at all.</summary>
        public static Mesh BuildTree(TreeKind kind, int seed, float season01 = 0.35f)
        {
            var rng = new Rng(seed);
            var mb = new MeshBuilder();

            switch (kind)
            {
                case TreeKind.Pine: BuildPine(mb, rng); break;
                case TreeKind.Birch: BuildBirch(mb, rng, season01); break;
                case TreeKind.Willow: BuildWillow(mb, rng, season01); break;
                case TreeKind.Poplar: BuildPoplar(mb, rng, season01); break;
                case TreeKind.Palm: BuildPalm(mb, rng); break;
                case TreeKind.DeadTree: BuildDeadTree(mb, rng); break;
                case TreeKind.AppleTree: BuildAppleTree(mb, rng, season01); break;
                default: BuildOak(mb, rng, season01); break;
            }

            return mb.ToMesh("Tree_" + kind + "_" + seed);
        }

        /// <summary>
        /// Canopy colour for the time of year: fresh green in spring, deep green in summer,
        /// orange in autumn, bare in winter (handled by the caller).
        /// </summary>
        public static Color SeasonalLeaf(float season01, Rng rng)
        {
            Color c;
            if (season01 < 0.25f) c = Color.Lerp(Palette.LeafSpring, Palette.LeafSummer, season01 / 0.25f);
            else if (season01 < 0.55f) c = Palette.LeafSummer;
            else if (season01 < 0.8f) c = Color.Lerp(Palette.LeafSummer, Palette.LeafAutumn, (season01 - 0.55f) / 0.25f);
            else c = Color.Lerp(Palette.LeafAutumn, Palette.Shade(Palette.LeafAutumn, 0.35f), (season01 - 0.8f) / 0.2f);
            return Palette.Jitter(c, rng, 0.08f);
        }

        private static void BuildOak(MeshBuilder mb, Rng rng, float season01)
        {
            float height = rng.Range(2.6f, 4.4f);
            float trunkR = rng.Range(0.1f, 0.17f);
            Color bark = Palette.Jitter(Palette.TrunkBrown, rng, 0.07f);
            Color leaf = SeasonalLeaf(season01, rng);

            mb.AddCylinder(Vector3.zero, trunkR * 1.25f, trunkR, height * 0.52f, 6, bark, false);

            // Two or three overlapping blobs read as a broad, lumpy canopy.
            int blobs = rng.Range(2, 4);
            for (int i = 0; i < blobs; i++)
            {
                Vector3 offset = new Vector3(rng.Bell() * 0.42f, height * 0.56f + i * 0.28f + rng.Range(0f, 0.2f), rng.Bell() * 0.42f);
                float r = rng.Range(0.62f, 0.95f) * (1f - i * 0.12f);
                mb.AddFacetedSphere(offset, new Vector3(r, r * rng.Range(0.75f, 1.0f), r), 3, 6, leaf, 0.05f, rng);
            }
        }

        private static void BuildPine(MeshBuilder mb, Rng rng)
        {
            float height = rng.Range(3.4f, 6.2f);
            Color bark = Palette.Jitter(Palette.Shade(Palette.TrunkBrown, 0.15f), rng, 0.06f);
            Color needle = Palette.Jitter(Palette.LeafPine, rng, 0.07f);

            mb.AddCylinder(Vector3.zero, 0.15f, 0.08f, height, 5, bark, false);

            // Stacked cones, each smaller and narrower than the one below.
            int tiers = rng.Range(3, 6);
            for (int i = 0; i < tiers; i++)
            {
                float t = i / (float)tiers;
                float y = height * (0.22f + t * 0.66f);
                float radius = Mathf.Lerp(1.05f, 0.34f, t) * rng.Range(0.92f, 1.08f);
                float coneHeight = Mathf.Lerp(1.3f, 0.75f, t);
                mb.AddCone(new Vector3(0f, y, 0f), radius, coneHeight, 7, i % 2 == 0 ? needle : Palette.Shade(needle, 0.08f));
            }
        }

        private static void BuildBirch(MeshBuilder mb, Rng rng, float season01)
        {
            float height = rng.Range(3.0f, 4.6f);
            Color bark = Palette.Jitter(Palette.Hex("E8E4DA"), rng, 0.04f);
            Color leaf = SeasonalLeaf(Mathf.Min(0.95f, season01 + 0.08f), rng);

            mb.AddCylinder(Vector3.zero, 0.09f, 0.065f, height * 0.68f, 6, bark, false);

            // The dark flecks that make a birch read as a birch.
            for (int i = 0; i < 5; i++)
            {
                float y = rng.Range(0.3f, height * 0.6f);
                float a = rng.Range(0f, 360f);
                mb.PushMatrix();
                mb.RotateY(a);
                mb.AddBox(new Vector3(0.085f, y, 0f), new Vector3(0.012f, 0.05f, 0.09f), Palette.Hex("3A3630"));
                mb.PopMatrix();
            }

            mb.AddFacetedSphere(new Vector3(0f, height * 0.82f, 0f), new Vector3(0.72f, 0.95f, 0.72f), 3, 6, leaf, 0.06f, rng);
        }

        private static void BuildWillow(MeshBuilder mb, Rng rng, float season01)
        {
            float height = rng.Range(2.8f, 3.8f);
            Color bark = Palette.Jitter(Palette.TrunkPale, rng, 0.06f);
            Color leaf = Palette.ShiftHue(SeasonalLeaf(season01, rng), 12f);

            mb.AddCylinder(Vector3.zero, 0.2f, 0.14f, height * 0.45f, 6, bark, false);
            mb.AddFacetedSphere(new Vector3(0f, height * 0.62f, 0f), new Vector3(1.15f, 0.6f, 1.15f), 3, 7, leaf, 0.07f, rng);

            // Drooping fronds - thin tapered boxes hanging off the canopy edge.
            int fronds = rng.Range(7, 12);
            for (int i = 0; i < fronds; i++)
            {
                float a = i / (float)fronds * 360f + rng.Range(-14f, 14f);
                float r = rng.Range(0.6f, 1.05f);
                float len = rng.Range(0.7f, 1.5f);
                mb.PushMatrix();
                mb.RotateY(a);
                mb.Translate(r, height * 0.58f - len * 0.5f, 0f);
                mb.RotateZ(rng.Range(-12f, 12f));
                mb.AddBox(Vector3.zero, new Vector3(0.09f, len, 0.09f), Palette.Shade(leaf, 0.1f));
                mb.PopMatrix();
            }
        }

        private static void BuildPoplar(MeshBuilder mb, Rng rng, float season01)
        {
            float height = rng.Range(4.2f, 6.4f);
            Color bark = Palette.Jitter(Palette.TrunkBrown, rng, 0.05f);
            Color leaf = SeasonalLeaf(season01, rng);

            mb.AddCylinder(Vector3.zero, 0.12f, 0.08f, height * 0.3f, 5, bark, false);
            // Tall narrow column of foliage.
            mb.AddFacetedSphere(new Vector3(0f, height * 0.62f, 0f), new Vector3(0.52f, height * 0.42f, 0.52f), 4, 6, leaf, 0.07f, rng);
        }

        private static void BuildPalm(MeshBuilder mb, Rng rng)
        {
            float height = rng.Range(3.2f, 5.0f);
            Color bark = Palette.Jitter(Palette.Hex("8A7A5C"), rng, 0.06f);
            Color frond = Palette.Jitter(Palette.Hex("4E8F42"), rng, 0.07f);
            float lean = rng.Range(-9f, 9f);

            mb.PushMatrix();
            mb.RotateZ(lean);
            // Segmented trunk, so it curves slightly rather than being a straight pole.
            int segments = 6;
            for (int i = 0; i < segments; i++)
            {
                float t = i / (float)segments;
                float y = height * t;
                mb.PushMatrix();
                mb.Translate(Mathf.Sin(t * 2.2f) * 0.12f, y, 0f);
                mb.AddCylinder(Vector3.zero, Mathf.Lerp(0.16f, 0.1f, t), Mathf.Lerp(0.15f, 0.09f, t), height / segments * 1.05f, 6, bark, false);
                mb.PopMatrix();
            }

            int fronds = rng.Range(6, 9);
            for (int i = 0; i < fronds; i++)
            {
                float a = i / (float)fronds * 360f + rng.Range(-10f, 10f);
                mb.PushMatrix();
                mb.Translate(Mathf.Sin(2.2f) * 0.12f, height, 0f);
                mb.RotateY(a);
                mb.RotateZ(rng.Range(18f, 42f));
                mb.Translate(0.7f, 0f, 0f);
                mb.AddBox(Vector3.zero, new Vector3(1.5f, 0.05f, 0.34f), frond, Palette.Tint(frond, 0.12f));
                mb.PopMatrix();
            }
            mb.PopMatrix();
        }

        private static void BuildDeadTree(MeshBuilder mb, Rng rng)
        {
            float height = rng.Range(2.2f, 3.6f);
            Color bark = Palette.Jitter(Palette.Hex("6A5F52"), rng, 0.08f);

            mb.AddCylinder(Vector3.zero, 0.14f, 0.07f, height, 5, bark, false);
            int branches = rng.Range(3, 6);
            for (int i = 0; i < branches; i++)
            {
                float a = rng.Range(0f, 360f);
                float y = rng.Range(height * 0.4f, height * 0.9f);
                float len = rng.Range(0.5f, 1.1f);
                mb.PushMatrix();
                mb.RotateY(a);
                mb.Translate(0f, y, 0f);
                mb.RotateZ(rng.Range(-55f, -25f));
                mb.Translate(len * 0.5f, 0f, 0f);
                mb.AddBox(Vector3.zero, new Vector3(len, 0.06f, 0.06f), bark);
                mb.PopMatrix();
            }
        }

        private static void BuildAppleTree(MeshBuilder mb, Rng rng, float season01)
        {
            float height = rng.Range(2.2f, 3.0f);
            Color bark = Palette.Jitter(Palette.TrunkBrown, rng, 0.06f);
            Color leaf = SeasonalLeaf(season01, rng);

            mb.AddCylinder(Vector3.zero, 0.11f, 0.09f, height * 0.45f, 6, bark, false);
            mb.AddFacetedSphere(new Vector3(0f, height * 0.78f, 0f), new Vector3(0.78f, 0.68f, 0.78f), 3, 6, leaf, 0.05f, rng);

            // Fruit appears only in the back half of the year.
            if (season01 > 0.5f && season01 < 0.9f)
            {
                int apples = rng.Range(4, 9);
                Color apple = rng.Chance(0.3f) ? Palette.Hex("D8C24A") : Palette.Hex("C43A33");
                for (int i = 0; i < apples; i++)
                {
                    Vector3 p = new Vector3(rng.Bell() * 0.62f, height * 0.78f + rng.Bell() * 0.4f, rng.Bell() * 0.62f);
                    mb.AddFacetedSphere(p, Vector3.one * 0.085f, 2, 4, apple);
                }
            }
        }

        /// <summary>Low scrub used to dress parks, verges and untended farmland.</summary>
        public static Mesh BuildBush(int seed)
        {
            var rng = new Rng(seed);
            var mb = new MeshBuilder();
            Color c = Palette.Jitter(Palette.BushGreen, rng, 0.08f);

            int blobs = rng.Range(2, 4);
            for (int i = 0; i < blobs; i++)
            {
                Vector3 p = new Vector3(rng.Bell() * 0.22f, rng.Range(0.14f, 0.3f), rng.Bell() * 0.22f);
                float r = rng.Range(0.22f, 0.4f);
                mb.AddFacetedSphere(p, new Vector3(r, r * 0.8f, r), 2, 5, c, 0.04f, rng);
            }
            return mb.ToMesh("Bush_" + seed);
        }

        /// <summary>Boulders. Also used as the quarry's visible stone.</summary>
        public static Mesh BuildRock(int seed, float scale = 1f)
        {
            var rng = new Rng(seed);
            var mb = new MeshBuilder();
            Color c = Palette.Jitter(Palette.Rock, rng, 0.1f);

            int lumps = rng.Range(1, 4);
            for (int i = 0; i < lumps; i++)
            {
                Vector3 p = new Vector3(rng.Bell() * 0.3f, rng.Range(0.05f, 0.25f), rng.Bell() * 0.3f) * scale;
                Vector3 r = new Vector3(rng.Range(0.25f, 0.5f), rng.Range(0.18f, 0.38f), rng.Range(0.25f, 0.5f)) * scale;
                mb.AddFacetedSphere(p, r, 2, 5, c, 0.07f * scale, rng);
            }
            return mb.ToMesh("Rock_" + seed);
        }

        /// <summary>A clump of wildflowers - cheap scenery that sells the meadows.</summary>
        public static Mesh BuildFlowerPatch(int seed)
        {
            var rng = new Rng(seed);
            var mb = new MeshBuilder();
            Color stem = Palette.Hex("5A8C3F");
            Color[] petals = { Palette.FlowerPink, Palette.FlowerYellow, Palette.Hex("B98BD9"), Palette.Hex("E8E8E8") };

            int count = rng.Range(5, 11);
            for (int i = 0; i < count; i++)
            {
                Vector3 p = new Vector3(rng.Bell() * 0.4f, 0f, rng.Bell() * 0.4f);
                float h = rng.Range(0.12f, 0.26f);
                mb.AddBox(p + new Vector3(0f, h * 0.5f, 0f), new Vector3(0.018f, h, 0.018f), stem);
                mb.AddFacetedSphere(p + new Vector3(0f, h, 0f), Vector3.one * 0.045f, 2, 4, rng.Pick(petals));
            }
            return mb.ToMesh("Flowers_" + seed);
        }
    }
}
