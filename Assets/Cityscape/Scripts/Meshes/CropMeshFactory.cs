using UnityEngine;
using Cityscape.Farming;
using Cityscape.Util;

namespace Cityscape.Meshes
{
    /// <summary>
    /// Builds one tile's worth of crop. Each crop form has its own silhouette, so a player can
    /// tell onions from cabbages from corn across the valley without opening a panel - which is
    /// the whole point of having two dozen crops.
    ///
    /// Growth is passed in as 0..1 and quantised by the caller into a handful of stages, so the
    /// same mesh is shared by every tile of a field at the same stage.
    /// </summary>
    public static class CropMeshFactory
    {
        public const int StageCount = 5;

        /// <summary>Builds the plants for one tile. The soil itself is drawn by the terrain.</summary>
        public static Mesh Build(CropType type, int stage, int seed)
        {
            CropDef def = CropDatabase.Get(type);
            float growth = StageCount <= 1 ? 1f : Mathf.Clamp01(stage / (float)(StageCount - 1));

            var rng = new Rng(seed);
            var mb = new MeshBuilder();

            switch (def.Form)
            {
                case CropForm.Grain: BuildGrain(mb, def, growth, rng); break;
                case CropForm.Root: BuildRoot(mb, def, growth, rng); break;
                case CropForm.Leafy: BuildLeafy(mb, def, growth, rng); break;
                case CropForm.Vine: BuildVine(mb, def, growth, rng); break;
                case CropForm.Tall: BuildTall(mb, def, growth, rng); break;
                case CropForm.Orchard: BuildOrchard(mb, def, growth, rng); break;
                case CropForm.Paddy: BuildPaddy(mb, def, growth, rng); break;
                case CropForm.Trellis: BuildTrellis(mb, def, growth, rng); break;
                default: BuildGrass(mb, def, growth, rng); break;
            }

            return mb.ToMesh("Crop_" + type + "_s" + stage);
        }

        /// <summary>Scatter positions inside one tile, jittered off a grid so rows still read.</summary>
        private static Vector3 PlantPosition(int index, int count, Rng rng, bool rows)
        {
            int perSide = Mathf.Max(1, Mathf.CeilToInt(Mathf.Sqrt(count)));
            int gx = index % perSide;
            int gz = index / perSide;
            float step = 1f / perSide;

            float x = (gx + 0.5f) * step - 0.5f;
            float z = (gz + 0.5f) * step - 0.5f;

            // Rows keep their spacing along the row but jitter across it.
            float jx = rows ? rng.Bell() * step * 0.12f : rng.Bell() * step * 0.3f;
            float jz = rng.Bell() * step * 0.3f;

            return new Vector3(x + jx, 0f, z + jz);
        }

        // ---- Forms -----------------------------------------------------------------------

        private static void BuildGrain(MeshBuilder mb, CropDef def, float growth, Rng rng)
        {
            if (growth <= 0.01f) return;

            int count = def.PlantsPerTile;
            float ripeness = Mathf.InverseLerp(0.55f, 1f, growth);
            Color stalk = Color.Lerp(Palette.Hex("6E9B45"), def.PlantColor, ripeness);
            Color head = def.ProduceColor;

            for (int i = 0; i < count; i++)
            {
                Vector3 p = PlantPosition(i, count, rng, true);
                float h = def.MatureHeight * growth * rng.Range(0.85f, 1.12f);
                float lean = rng.Range(-7f, 7f);

                mb.PushMatrix();
                mb.Translate(p);
                mb.RotateZ(lean);
                mb.AddBox(new Vector3(0f, h * 0.5f, 0f), new Vector3(0.022f, h, 0.022f), Palette.Jitter(stalk, rng, 0.05f));

                // The seed head only forms late, and it is what makes a field look ready.
                if (growth > 0.62f)
                {
                    float headLen = Mathf.Lerp(0.04f, 0.14f, ripeness);
                    mb.AddBox(new Vector3(0f, h + headLen * 0.45f, 0f),
                              new Vector3(0.045f, headLen, 0.045f),
                              Palette.Jitter(head, rng, 0.07f));
                }
                mb.PopMatrix();
            }
        }

        private static void BuildRoot(MeshBuilder mb, CropDef def, float growth, Rng rng)
        {
            if (growth <= 0.01f) return;

            int count = def.PlantsPerTile;
            Color leaf = def.PlantColor;
            Color bulb = def.ProduceColor;
            bool showBulb = growth > 0.45f;
            float bulbScale = Mathf.InverseLerp(0.45f, 1f, growth);

            for (int i = 0; i < count; i++)
            {
                Vector3 p = PlantPosition(i, count, rng, true);
                float h = def.MatureHeight * growth * rng.Range(0.85f, 1.15f);

                mb.PushMatrix();
                mb.Translate(p);

                // Leaf fan: a few flat blades splaying out of the crown.
                int blades = rng.Range(3, 6);
                for (int b = 0; b < blades; b++)
                {
                    float a = b / (float)blades * 360f + rng.Range(-20f, 20f);
                    mb.PushMatrix();
                    mb.RotateY(a);
                    mb.RotateZ(rng.Range(14f, 38f));
                    mb.Translate(0f, h * 0.45f, 0f);
                    mb.AddBox(Vector3.zero, new Vector3(0.028f, h * 0.9f, 0.055f), Palette.Jitter(leaf, rng, 0.07f));
                    mb.PopMatrix();
                }

                // The bulb or crown pushing up out of the ridge. Onions sit proud of the soil,
                // which is exactly how you spot them from the air.
                if (showBulb)
                {
                    float r = Mathf.Lerp(0.03f, 0.085f, bulbScale) * rng.Range(0.9f, 1.15f);
                    float squash = def.Type == CropType.Onion ? 0.95f : 0.7f;
                    mb.AddFacetedSphere(new Vector3(0f, r * squash * 0.75f, 0f),
                                        new Vector3(r, r * squash, r), 2, 6,
                                        Palette.Jitter(bulb, rng, 0.06f));

                    // Onions get the papery neck where the leaves meet the bulb.
                    if (def.Type == CropType.Onion && growth > 0.8f)
                        mb.AddCylinder(new Vector3(0f, r * squash * 1.2f, 0f), r * 0.45f, r * 0.2f, 0.06f, 5,
                                       Palette.Tint(bulb, 0.2f), false);
                }
                mb.PopMatrix();
            }
        }

        private static void BuildLeafy(MeshBuilder mb, CropDef def, float growth, Rng rng)
        {
            if (growth <= 0.01f) return;

            int count = def.PlantsPerTile;
            Color outer = def.PlantColor;
            Color inner = def.ProduceColor;

            for (int i = 0; i < count; i++)
            {
                Vector3 p = PlantPosition(i, count, rng, true);
                float r = def.MatureHeight * growth * rng.Range(0.8f, 1.2f);

                mb.PushMatrix();
                mb.Translate(p);

                // Outer skirt of leaves.
                int leaves = rng.Range(4, 7);
                for (int l = 0; l < leaves; l++)
                {
                    float a = l / (float)leaves * 360f + rng.Range(-15f, 15f);
                    mb.PushMatrix();
                    mb.RotateY(a);
                    mb.Translate(r * 0.45f, r * 0.25f, 0f);
                    mb.RotateZ(rng.Range(-28f, -8f));
                    mb.AddBox(Vector3.zero, new Vector3(r * 0.95f, 0.025f, r * 0.75f), Palette.Jitter(outer, rng, 0.06f));
                    mb.PopMatrix();
                }

                // Tight head in the middle once it hearts up.
                if (growth > 0.5f)
                {
                    float hr = Mathf.Lerp(0.04f, r * 0.62f, Mathf.InverseLerp(0.5f, 1f, growth));
                    mb.AddFacetedSphere(new Vector3(0f, hr * 0.85f, 0f), new Vector3(hr, hr * 0.9f, hr), 2, 6,
                                        Palette.Jitter(inner, rng, 0.05f));
                }
                mb.PopMatrix();
            }
        }

        private static void BuildVine(MeshBuilder mb, CropDef def, float growth, Rng rng)
        {
            if (growth <= 0.01f) return;

            int count = def.PlantsPerTile;
            Color leaf = def.PlantColor;
            Color fruit = def.ProduceColor;
            bool staked = def.MatureHeight > 0.6f;

            for (int i = 0; i < count; i++)
            {
                Vector3 p = PlantPosition(i, count, rng, true);
                float h = def.MatureHeight * growth * rng.Range(0.88f, 1.1f);

                mb.PushMatrix();
                mb.Translate(p);

                if (staked)
                {
                    // Cane plus a bushy column of foliage climbing it.
                    mb.AddBox(new Vector3(0.06f, def.MatureHeight * 0.55f, 0f),
                              new Vector3(0.02f, def.MatureHeight * 1.1f, 0.02f), Palette.Timber);
                    mb.AddFacetedSphere(new Vector3(0f, h * 0.55f, 0f),
                                        new Vector3(0.17f, h * 0.5f, 0.17f), 3, 6,
                                        Palette.Jitter(leaf, rng, 0.07f), 0.03f, rng);
                }
                else
                {
                    // Sprawling ground vine.
                    mb.AddFacetedSphere(new Vector3(0f, h * 0.35f, 0f),
                                        new Vector3(0.26f, h * 0.4f, 0.26f), 2, 6,
                                        Palette.Jitter(leaf, rng, 0.07f), 0.03f, rng);
                }

                if (growth > 0.68f)
                {
                    int fruits = def.Type == CropType.Pumpkin ? 1 : rng.Range(2, 5);
                    float fr = def.Type == CropType.Pumpkin
                        ? Mathf.Lerp(0.08f, 0.2f, Mathf.InverseLerp(0.68f, 1f, growth))
                        : rng.Range(0.035f, 0.06f);

                    for (int f = 0; f < fruits; f++)
                    {
                        Vector3 fp = staked
                            ? new Vector3(rng.Bell() * 0.13f, h * rng.Range(0.3f, 0.8f), rng.Bell() * 0.13f)
                            : new Vector3(rng.Bell() * 0.22f, fr * 0.8f, rng.Bell() * 0.22f);

                        mb.AddFacetedSphere(fp, new Vector3(fr, fr * (def.Type == CropType.Pumpkin ? 0.78f : 1f), fr),
                                            2, 6, Palette.Jitter(fruit, rng, 0.05f));

                        // Pumpkins get a stub of stalk, which is most of what makes them readable.
                        if (def.Type == CropType.Pumpkin)
                            mb.AddBox(fp + new Vector3(0f, fr * 0.85f, 0f), new Vector3(0.03f, 0.07f, 0.03f), Palette.Hex("5F7A33"));
                    }
                }
                mb.PopMatrix();
            }
        }

        private static void BuildTall(MeshBuilder mb, CropDef def, float growth, Rng rng)
        {
            if (growth <= 0.01f) return;

            int count = def.PlantsPerTile;
            bool sunflower = def.Type == CropType.Sunflower;
            Color stem = def.PlantColor;

            for (int i = 0; i < count; i++)
            {
                Vector3 p = PlantPosition(i, count, rng, true);
                float h = def.MatureHeight * growth * rng.Range(0.88f, 1.12f);

                mb.PushMatrix();
                mb.Translate(p);
                mb.RotateY(rng.Range(0f, 360f));
                mb.AddBox(new Vector3(0f, h * 0.5f, 0f), new Vector3(0.035f, h, 0.035f), Palette.Jitter(stem, rng, 0.05f));

                // Leaves angled off the stem at intervals.
                int leaves = Mathf.Clamp(Mathf.RoundToInt(h * 3f), 2, 7);
                for (int l = 0; l < leaves; l++)
                {
                    float t = (l + 1) / (float)(leaves + 1);
                    mb.PushMatrix();
                    mb.Translate(0f, h * t, 0f);
                    mb.RotateY(l * 97f);
                    mb.RotateZ(rng.Range(-38f, -12f));
                    mb.Translate(0.17f, 0f, 0f);
                    mb.AddBox(Vector3.zero, new Vector3(0.34f, 0.018f, 0.1f), Palette.Jitter(stem, rng, 0.08f));
                    mb.PopMatrix();
                }

                if (sunflower)
                {
                    if (growth > 0.72f)
                    {
                        // Face the flower head roughly south-east, like a real field does.
                        mb.PushMatrix();
                        mb.Translate(0f, h, 0f);
                        mb.RotateX(22f);
                        mb.AddCylinder(Vector3.zero, 0.16f, 0.16f, 0.035f, 9, Palette.Hex("4A3A20"), true, false);
                        int petals = 12;
                        for (int pt = 0; pt < petals; pt++)
                        {
                            mb.PushMatrix();
                            mb.RotateY(pt / (float)petals * 360f);
                            mb.Translate(0.22f, 0.012f, 0f);
                            mb.AddBox(Vector3.zero, new Vector3(0.17f, 0.012f, 0.06f), Palette.Jitter(def.ProduceColor, rng, 0.05f));
                            mb.PopMatrix();
                        }
                        mb.PopMatrix();
                    }
                }
                else if (growth > 0.66f)
                {
                    // Corn cobs tucked against the stem.
                    int cobs = rng.Range(1, 3);
                    for (int c = 0; c < cobs; c++)
                    {
                        mb.PushMatrix();
                        mb.Translate(0f, h * rng.Range(0.45f, 0.68f), 0f);
                        mb.RotateY(rng.Range(0f, 360f));
                        mb.Translate(0.07f, 0f, 0f);
                        mb.RotateZ(-18f);
                        mb.AddCylinder(new Vector3(0f, -0.08f, 0f), 0.045f, 0.035f, 0.2f, 6,
                                       Palette.Jitter(def.ProduceColor, rng, 0.05f), true, false);
                        mb.PopMatrix();
                    }
                    // Tassel on top.
                    mb.AddBox(new Vector3(0f, h + 0.08f, 0f), new Vector3(0.05f, 0.16f, 0.05f), Palette.Hex("C2A865"));
                }
                mb.PopMatrix();
            }
        }

        private static void BuildOrchard(MeshBuilder mb, CropDef def, float growth, Rng rng)
        {
            int count = Mathf.Max(1, def.PlantsPerTile);
            for (int i = 0; i < count; i++)
            {
                Vector3 p = PlantPosition(i, count, rng, true);
                float scale = Mathf.Lerp(0.3f, 1f, growth);

                mb.PushMatrix();
                mb.Translate(p);
                mb.Scale(scale);
                mb.RotateY(rng.Range(0f, 360f));

                float h = def.MatureHeight;
                Color bark = Palette.Jitter(Palette.TrunkBrown, rng, 0.06f);
                mb.AddCylinder(Vector3.zero, 0.1f, 0.08f, h * 0.42f, 6, bark, false);
                mb.AddFacetedSphere(new Vector3(0f, h * 0.72f, 0f), new Vector3(0.6f, 0.5f, 0.6f), 3, 6,
                                    Palette.Jitter(def.PlantColor, rng, 0.07f), 0.04f, rng);

                if (growth > 0.8f)
                {
                    for (int f = 0; f < 6; f++)
                    {
                        Vector3 fp = new Vector3(rng.Bell() * 0.45f, h * 0.72f + rng.Bell() * 0.3f, rng.Bell() * 0.45f);
                        mb.AddFacetedSphere(fp, Vector3.one * 0.06f, 2, 4, def.ProduceColor);
                    }
                }
                mb.PopMatrix();
            }
        }

        private static void BuildPaddy(MeshBuilder mb, CropDef def, float growth, Rng rng)
        {
            // Standing water across the whole tile, sitting just above the soil.
            mb.AddFlatQuad(new Vector3(0f, 0.045f, 0f), 0.98f, 0.98f, new Color(0.38f, 0.56f, 0.52f, 1f));

            if (growth <= 0.02f) return;

            int count = def.PlantsPerTile;
            for (int i = 0; i < count; i++)
            {
                Vector3 p = PlantPosition(i, count, rng, true);
                float h = def.MatureHeight * growth * rng.Range(0.85f, 1.15f);

                mb.PushMatrix();
                mb.Translate(p + new Vector3(0f, 0.04f, 0f));
                int blades = rng.Range(3, 6);
                for (int b = 0; b < blades; b++)
                {
                    mb.PushMatrix();
                    mb.RotateY(b / (float)blades * 360f + rng.Range(-18f, 18f));
                    mb.RotateZ(rng.Range(8f, 26f));
                    mb.Translate(0f, h * 0.5f, 0f);
                    mb.AddBox(Vector3.zero, new Vector3(0.016f, h, 0.03f), Palette.Jitter(def.PlantColor, rng, 0.07f));
                    mb.PopMatrix();
                }
                if (growth > 0.75f)
                    mb.AddBox(new Vector3(0f, h * 0.95f, 0f), new Vector3(0.04f, 0.1f, 0.04f),
                              Palette.Jitter(def.ProduceColor, rng, 0.05f));
                mb.PopMatrix();
            }
        }

        private static void BuildTrellis(MeshBuilder mb, CropDef def, float growth, Rng rng)
        {
            int rows = 3;
            float h = def.MatureHeight;
            Color wood = Palette.Timber;
            Color leaf = def.PlantColor;

            for (int r = 0; r < rows; r++)
            {
                float z = (r + 0.5f) / rows - 0.5f;

                // Posts and wire.
                for (int postIndex = 0; postIndex < 3; postIndex++)
                {
                    float x = (postIndex / 2f) - 0.5f;
                    mb.AddBox(new Vector3(x, h * 0.5f, z), new Vector3(0.035f, h, 0.035f), wood);
                }
                mb.AddBox(new Vector3(0f, h * 0.92f, z), new Vector3(1f, 0.012f, 0.012f), Palette.MetalSteel);

                if (growth <= 0.05f) continue;

                // Foliage grown up the wire.
                int clumps = Mathf.Max(2, def.PlantsPerTile / rows);
                for (int c = 0; c < clumps; c++)
                {
                    float x = (c + 0.5f) / clumps - 0.5f;
                    float ch = h * growth;
                    mb.AddFacetedSphere(new Vector3(x, ch * 0.62f, z),
                                        new Vector3(0.15f, ch * 0.42f, 0.13f), 3, 5,
                                        Palette.Jitter(leaf, rng, 0.07f), 0.03f, rng);

                    if (growth > 0.75f)
                    {
                        int bunches = rng.Range(1, 4);
                        for (int b = 0; b < bunches; b++)
                        {
                            Vector3 bp = new Vector3(x + rng.Bell() * 0.08f, ch * rng.Range(0.4f, 0.75f), z + rng.Bell() * 0.07f);
                            mb.AddFacetedSphere(bp, new Vector3(0.045f, 0.07f, 0.045f), 2, 5,
                                                Palette.Jitter(def.ProduceColor, rng, 0.06f));
                        }
                    }
                }
            }
        }

        private static void BuildGrass(MeshBuilder mb, CropDef def, float growth, Rng rng)
        {
            if (growth <= 0.05f) return;

            int count = def.PlantsPerTile;
            for (int i = 0; i < count; i++)
            {
                Vector3 p = PlantPosition(i, count, rng, false);
                float h = def.MatureHeight * growth * rng.Range(0.7f, 1.3f);

                mb.PushMatrix();
                mb.Translate(p);
                mb.RotateY(rng.Range(0f, 360f));
                mb.RotateZ(rng.Range(-14f, 14f));
                mb.AddBox(new Vector3(0f, h * 0.5f, 0f), new Vector3(0.02f, h, 0.05f),
                          Palette.Jitter(def.PlantColor, rng, 0.09f));
                mb.PopMatrix();
            }
        }
    }
}
