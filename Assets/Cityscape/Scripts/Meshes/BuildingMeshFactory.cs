using UnityEngine;
using Cityscape.Buildings;
using Cityscape.Util;

namespace Cityscape.Meshes
{
    /// <summary>
    /// Builds a mesh for any building in the catalogue. Roughly forty archetypes cover every
    /// definition, and each one is driven by the footprint, storey count and a per-instance
    /// seed, so two factories of the same type on the same street still look like two buildings
    /// rather than a copy-paste.
    /// </summary>
    public static class BuildingMeshFactory
    {
        private const float FloorHeight = 1.05f;

        public static Mesh Build(BuildingDef def, int seed)
        {
            var rng = new Rng(seed);
            var mb = new MeshBuilder();

            // Footprint in world units, inset slightly so neighbouring buildings never touch.
            float sx = def.SizeX - 0.14f;
            float sz = def.SizeZ - 0.14f;
            Vector3 foot = new Vector3(sx, 0f, sz);

            switch (def.Archetype)
            {
                case BuildingArchetype.Cottage: Cottage(mb, foot, rng); break;
                case BuildingArchetype.House: House(mb, foot, def, rng); break;
                case BuildingArchetype.Townhouse: Townhouse(mb, foot, def, rng); break;
                case BuildingArchetype.ApartmentBlock: ApartmentBlock(mb, foot, def, rng); break;
                case BuildingArchetype.Tower: Tower(mb, foot, def, rng); break;
                case BuildingArchetype.Shop: Shop(mb, foot, def, rng); break;
                case BuildingArchetype.BigBox: BigBox(mb, foot, rng); break;
                case BuildingArchetype.OfficeBlock: OfficeBlock(mb, foot, def, rng); break;
                case BuildingArchetype.Warehouse: Warehouse(mb, foot, rng); break;
                case BuildingArchetype.Factory: Factory(mb, foot, rng); break;
                case BuildingArchetype.Barn: Barn(mb, foot, rng); break;
                case BuildingArchetype.Farmhouse: Farmhouse(mb, foot, rng); break;
                case BuildingArchetype.Silo: Silo(mb, foot, rng); break;
                case BuildingArchetype.Greenhouse: Greenhouse(mb, foot, rng); break;
                case BuildingArchetype.Windmill: Windmill(mb, foot, rng); break;
                case BuildingArchetype.WaterTower: WaterTower(mb, foot, rng); break;
                case BuildingArchetype.PumpHouse: PumpHouse(mb, foot, rng); break;
                case BuildingArchetype.TreatmentWorks: TreatmentWorks(mb, foot, rng); break;
                case BuildingArchetype.PowerPlant: PowerPlant(mb, foot, rng); break;
                case BuildingArchetype.CoolingTower: CoolingTower(mb, foot, rng); break;
                case BuildingArchetype.SolarArray: SolarArray(mb, foot, rng); break;
                case BuildingArchetype.WindTurbine: WindTurbine(mb, foot, rng); break;
                case BuildingArchetype.HydroDam: HydroDam(mb, foot, rng); break;
                case BuildingArchetype.CivicHall: CivicHall(mb, foot, def, rng); break;
                case BuildingArchetype.Church: Church(mb, foot, rng); break;
                case BuildingArchetype.SchoolBlock: SchoolBlock(mb, foot, def, rng); break;
                case BuildingArchetype.Hospital: Hospital(mb, foot, def, rng); break;
                case BuildingArchetype.PoliceStation: PoliceStation(mb, foot, rng); break;
                case BuildingArchetype.FireStation: FireStation(mb, foot, rng); break;
                case BuildingArchetype.Stadium: Stadium(mb, foot, rng); break;
                case BuildingArchetype.Terminal: Terminal(mb, foot, rng); break;
                case BuildingArchetype.Hangar: Hangar(mb, foot, rng); break;
                case BuildingArchetype.ControlTower: ControlTower(mb, foot, rng); break;
                case BuildingArchetype.Dock: Dock(mb, foot, rng); break;
                case BuildingArchetype.Park: Park(mb, foot, rng); break;
                case BuildingArchetype.Plaza: Plaza(mb, foot, rng); break;
                case BuildingArchetype.Playground: Playground(mb, foot, rng); break;
                case BuildingArchetype.Cemetery: Cemetery(mb, foot, rng); break;
                case BuildingArchetype.Monument: Monument(mb, foot, rng); break;
                case BuildingArchetype.Lighthouse: Lighthouse(mb, foot, rng); break;
                case BuildingArchetype.BusDepot: BusDepot(mb, foot, rng); break;
                case BuildingArchetype.Market: Market(mb, foot, rng); break;
                default: House(mb, foot, def, rng); break;
            }

            return mb.ToMesh("Building_" + def.Id + "_" + seed);
        }

        // ---- Shared details ---------------------------------------------------------------

        /// <summary>
        /// Window strip on one wall. Vertex alpha is 1 on the glass so the emissive material
        /// can light exactly these faces after dark and nothing else.
        /// </summary>
        private static void WindowRow(MeshBuilder mb, Vector3 wallCenter, float wallWidth, float y, int count, float windowW, float windowH, Color glass, float facing)
        {
            if (count <= 0) return;
            float spacing = wallWidth / count;

            for (int i = 0; i < count; i++)
            {
                float x = -wallWidth * 0.5f + spacing * (i + 0.5f);
                mb.PushMatrix();
                mb.Translate(wallCenter + new Vector3(x, y, 0f));
                mb.RotateY(facing);
                mb.Translate(0f, 0f, 0.012f);
                mb.AddPanel(Vector3.zero, windowW, windowH, Palette.WithAlpha(glass, 1f));
                mb.PopMatrix();
            }
        }

        /// <summary>Wraps window rows around all four walls of a rectangular block.</summary>
        private static void WindowBand(MeshBuilder mb, Vector3 foot, float y, float windowH, Color glass, float density = 1.1f)
        {
            int nx = Mathf.Max(1, Mathf.RoundToInt(foot.x * density));
            int nz = Mathf.Max(1, Mathf.RoundToInt(foot.z * density));
            float w = Mathf.Min(0.34f, foot.x / (nx + 0.6f));
            float wz = Mathf.Min(0.34f, foot.z / (nz + 0.6f));

            WindowRow(mb, new Vector3(0f, 0f, foot.z * 0.5f), foot.x, y, nx, w, windowH, glass, 0f);
            WindowRow(mb, new Vector3(0f, 0f, -foot.z * 0.5f), foot.x, y, nx, w, windowH, glass, 180f);
            WindowRow(mb, new Vector3(foot.x * 0.5f, 0f, 0f), foot.z, y, nz, wz, windowH, glass, 90f);
            WindowRow(mb, new Vector3(-foot.x * 0.5f, 0f, 0f), foot.z, y, nz, wz, windowH, glass, 270f);
        }

        private static void Door(MeshBuilder mb, Vector3 foot, Color color)
        {
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.3f, foot.z * 0.5f + 0.013f));
            mb.AddPanel(Vector3.zero, 0.34f, 0.58f, color);
            mb.PopMatrix();
        }

        private static void Chimney(MeshBuilder mb, Vector3 foot, float roofTop, Rng rng, Color brick)
        {
            float x = rng.Range(-foot.x * 0.3f, foot.x * 0.3f);
            float z = rng.Range(-foot.z * 0.25f, foot.z * 0.25f);
            mb.AddBox(new Vector3(x, roofTop + 0.22f, z), new Vector3(0.18f, 0.55f, 0.18f), brick,
                      Palette.Shade(brick, 0.4f));
        }

        private static void RooftopClutter(MeshBuilder mb, Vector3 foot, float roofY, Rng rng)
        {
            int units = rng.Range(1, 4);
            for (int i = 0; i < units; i++)
            {
                Vector3 p = new Vector3(rng.Range(-foot.x * 0.3f, foot.x * 0.3f), roofY,
                                        rng.Range(-foot.z * 0.3f, foot.z * 0.3f));
                Vector3 s = new Vector3(rng.Range(0.25f, 0.55f), rng.Range(0.14f, 0.3f), rng.Range(0.25f, 0.55f));
                mb.AddGroundedBox(p, s, Palette.MetalSteel, Palette.Shade(Palette.MetalSteel, 0.15f));
            }
            // A vent stack or two.
            if (rng.Chance(0.6f))
                mb.AddCylinder(new Vector3(rng.Range(-foot.x * 0.3f, foot.x * 0.3f), roofY,
                                           rng.Range(-foot.z * 0.3f, foot.z * 0.3f)),
                               0.07f, 0.07f, rng.Range(0.25f, 0.6f), 6, Palette.MetalSteel, true);
        }

        // ---- Residential -----------------------------------------------------------------------

        private static void Cottage(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            Color wall = Palette.Jitter(rng.Chance(0.5f) ? Palette.Plaster : Palette.Timber, rng, 0.07f);
            Color roof = Palette.Jitter(rng.Chance(0.4f) ? Palette.RoofThatch : Palette.RoofTile, rng, 0.07f);

            float h = rng.Range(0.85f, 1.05f);
            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.86f, h, foot.z * 0.86f), wall);
            mb.AddGableRoof(new Vector3(0f, h, 0f), new Vector3(foot.x * 0.86f, 0f, foot.z * 0.86f),
                            rng.Range(0.5f, 0.75f), roof, foot.x >= foot.z);
            Door(mb, new Vector3(foot.x * 0.86f, 0f, foot.z * 0.86f), Palette.Shade(Palette.Timber, 0.3f));
            WindowBand(mb, new Vector3(foot.x * 0.86f, 0f, foot.z * 0.86f), h * 0.55f, 0.3f, Palette.GlassDay, 0.8f);
            Chimney(mb, foot, h, rng, Palette.BrickRed);
        }

        private static void House(MeshBuilder mb, Vector3 foot, BuildingDef def, Rng rng)
        {
            int floors = Mathf.Max(1, def.Floors);
            Color wall = Palette.Jitter(rng.Pick(new[] { Palette.Plaster, Palette.BrickPale, Palette.BrickRed, Palette.Timber }), rng, 0.07f);
            Color roof = Palette.Jitter(rng.Chance(0.5f) ? Palette.RoofTile : Palette.RoofSlate, rng, 0.06f);

            float h = floors * FloorHeight;
            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.88f, h, foot.z * 0.88f), wall);

            // A small porch or side wing breaks up the box.
            if (rng.Chance(0.55f))
            {
                float wingX = foot.x * rng.Range(0.3f, 0.45f);
                float wingZ = foot.z * rng.Range(0.3f, 0.45f);
                Vector3 p = new Vector3(foot.x * 0.3f * rng.Sign(), 0f, foot.z * 0.3f * rng.Sign());
                mb.AddGroundedBox(p, new Vector3(wingX, h * 0.72f, wingZ), Palette.Shade(wall, 0.06f));
                mb.AddGableRoof(p + new Vector3(0f, h * 0.72f, 0f), new Vector3(wingX, 0f, wingZ), 0.38f, roof, wingX >= wingZ);
            }

            mb.AddGableRoof(new Vector3(0f, h, 0f), new Vector3(foot.x * 0.88f, 0f, foot.z * 0.88f),
                            rng.Range(0.55f, 0.85f), roof, foot.x >= foot.z);

            for (int f = 0; f < floors; f++)
                WindowBand(mb, new Vector3(foot.x * 0.88f, 0f, foot.z * 0.88f), f * FloorHeight + 0.6f, 0.36f, Palette.GlassDay, 0.9f);

            Door(mb, new Vector3(foot.x * 0.88f, 0f, foot.z * 0.88f), Palette.Shade(Palette.Timber, 0.25f));
            Chimney(mb, foot, h, rng, Palette.BrickRed);
        }

        private static void Townhouse(MeshBuilder mb, Vector3 foot, BuildingDef def, Rng rng)
        {
            int floors = Mathf.Max(2, def.Floors);
            float h = floors * FloorHeight;

            // A terrace: two or three narrow units sharing party walls.
            int units = Mathf.Max(2, Mathf.RoundToInt(foot.x / 1.1f));
            float unitW = foot.x / units;

            for (int i = 0; i < units; i++)
            {
                float x = -foot.x * 0.5f + unitW * (i + 0.5f);
                Color wall = Palette.Jitter(rng.Pick(new[] { Palette.BrickRed, Palette.BrickPale, Palette.Plaster }), rng, 0.05f);
                float unitH = h + rng.Range(-0.12f, 0.12f);

                mb.AddGroundedBox(new Vector3(x, 0f, 0f), new Vector3(unitW * 0.96f, unitH, foot.z * 0.9f), wall);
                mb.AddBox(new Vector3(x, unitH + 0.07f, 0f), new Vector3(unitW, 0.14f, foot.z * 0.94f),
                          Palette.RoofSlate);

                for (int f = 0; f < floors; f++)
                {
                    WindowRow(mb, new Vector3(x, 0f, foot.z * 0.45f), unitW * 0.8f, f * FloorHeight + 0.62f, 2, 0.24f, 0.4f, Palette.GlassDay, 0f);
                    WindowRow(mb, new Vector3(x, 0f, -foot.z * 0.45f), unitW * 0.8f, f * FloorHeight + 0.62f, 2, 0.24f, 0.4f, Palette.GlassDay, 180f);
                }

                mb.PushMatrix();
                mb.Translate(new Vector3(x, 0.32f, foot.z * 0.45f + 0.014f));
                mb.AddPanel(Vector3.zero, 0.26f, 0.6f, Palette.Shade(Palette.Timber, 0.3f));
                mb.PopMatrix();
            }
        }

        private static void ApartmentBlock(MeshBuilder mb, Vector3 foot, BuildingDef def, Rng rng)
        {
            int floors = Mathf.Max(3, def.Floors);
            float h = floors * FloorHeight;
            Color wall = Palette.Jitter(rng.Pick(new[] { Palette.Concrete, Palette.BrickPale, Palette.Plaster }), rng, 0.05f);

            // Stepped massing: a taller core with a lower wing.
            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.92f, h, foot.z * 0.92f), wall);
            if (rng.Chance(0.6f) && floors > 4)
            {
                float coreH = h * rng.Range(1.1f, 1.35f);
                mb.AddGroundedBox(new Vector3(foot.x * 0.18f, 0f, 0f),
                                  new Vector3(foot.x * 0.45f, coreH, foot.z * 0.6f), Palette.Shade(wall, 0.06f));
                RooftopClutter(mb, foot * 0.5f, coreH, rng);
            }

            for (int f = 0; f < floors; f++)
            {
                WindowBand(mb, new Vector3(foot.x * 0.92f, 0f, foot.z * 0.92f), f * FloorHeight + 0.62f, 0.44f, Palette.GlassDay, 1.2f);

                // Balconies on alternate floors.
                if (f % 2 == 1)
                {
                    mb.AddBox(new Vector3(0f, f * FloorHeight + 0.42f, foot.z * 0.5f + 0.12f),
                              new Vector3(foot.x * 0.7f, 0.05f, 0.26f), Palette.ConcreteDark);
                    mb.AddBox(new Vector3(0f, f * FloorHeight + 0.62f, foot.z * 0.5f + 0.24f),
                              new Vector3(foot.x * 0.7f, 0.36f, 0.03f), Palette.WithAlpha(Palette.MetalSteel, 0f));
                }
            }

            mb.AddBox(new Vector3(0f, h + 0.06f, 0f), new Vector3(foot.x * 0.96f, 0.12f, foot.z * 0.96f), Palette.ConcreteDark);
            RooftopClutter(mb, foot, h + 0.12f, rng);
        }

        private static void Tower(MeshBuilder mb, Vector3 foot, BuildingDef def, Rng rng)
        {
            int floors = Mathf.Max(8, def.Floors);
            float h = floors * FloorHeight;
            Color glass = Palette.Jitter(Palette.GlassDay, rng, 0.08f);
            Color frame = Palette.Jitter(Palette.ConcreteDark, rng, 0.05f);

            // Setbacks every few floors give the tower a profile instead of a slab.
            int sections = rng.Range(2, 4);
            float y = 0f;
            float shrink = 1f;

            for (int s = 0; s < sections; s++)
            {
                float sectionH = h / sections * rng.Range(0.85f, 1.15f);
                Vector3 size = new Vector3(foot.x * 0.9f * shrink, sectionH, foot.z * 0.9f * shrink);
                mb.AddGroundedBox(new Vector3(0f, y, 0f), size, frame);

                int bandCount = Mathf.Max(1, Mathf.RoundToInt(sectionH / FloorHeight));
                for (int f = 0; f < bandCount; f++)
                    WindowBand(mb, new Vector3(size.x, 0f, size.z), y + f * FloorHeight + 0.6f, 0.7f, glass, 1.5f);

                y += sectionH;
                shrink *= rng.Range(0.76f, 0.9f);
            }

            // Crown.
            mb.AddBox(new Vector3(0f, y + 0.1f, 0f), new Vector3(foot.x * 0.5f, 0.2f, foot.z * 0.5f), frame);
            mb.AddCylinder(new Vector3(0f, y + 0.2f, 0f), 0.05f, 0.03f, rng.Range(0.8f, 2.2f), 5, Palette.MetalSteel, true);
        }

        // ---- Commercial -------------------------------------------------------------------------

        private static void Shop(MeshBuilder mb, Vector3 foot, BuildingDef def, Rng rng)
        {
            int floors = Mathf.Max(1, def.Floors);
            float h = floors * FloorHeight;
            Color wall = Palette.Jitter(rng.Pick(new[] { Palette.Plaster, Palette.BrickPale, Palette.Concrete }), rng, 0.06f);
            Color awning = Palette.Jitter(rng.Pick(Palette.CarBodies), rng, 0.1f);

            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.92f, h, foot.z * 0.92f), wall);

            // Full-height shopfront glazing at street level.
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.46f, foot.z * 0.46f + 0.015f));
            mb.AddPanel(Vector3.zero, foot.x * 0.78f, 0.78f, Palette.WithAlpha(Palette.GlassDay, 1f));
            mb.PopMatrix();

            // Awning over the pavement.
            mb.AddBox(new Vector3(0f, 0.96f, foot.z * 0.5f + 0.2f), new Vector3(foot.x * 0.86f, 0.06f, 0.42f), awning);

            // Sign band.
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 1.16f, foot.z * 0.46f + 0.02f));
            mb.AddPanel(Vector3.zero, foot.x * 0.7f, 0.22f, Palette.WithAlpha(awning, 1f));
            mb.PopMatrix();

            for (int f = 1; f < floors; f++)
                WindowBand(mb, new Vector3(foot.x * 0.92f, 0f, foot.z * 0.92f), f * FloorHeight + 0.6f, 0.4f, Palette.GlassDay, 1.1f);

            mb.AddBox(new Vector3(0f, h + 0.05f, 0f), new Vector3(foot.x * 0.96f, 0.1f, foot.z * 0.96f), Palette.ConcreteDark);
        }

        private static void BigBox(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            float h = rng.Range(1.5f, 2.0f);
            Color wall = Palette.Jitter(Palette.Concrete, rng, 0.05f);
            Color band = Palette.Jitter(rng.Pick(Palette.CarBodies), rng, 0.08f);

            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.94f, h, foot.z * 0.94f), wall);
            mb.AddBox(new Vector3(0f, h * 0.82f, 0f), new Vector3(foot.x * 0.95f, 0.18f, foot.z * 0.95f), band);
            mb.AddBox(new Vector3(0f, h + 0.06f, 0f), new Vector3(foot.x * 0.98f, 0.12f, foot.z * 0.98f), Palette.ConcreteDark);

            // Entrance canopy and glazing.
            mb.AddBox(new Vector3(0f, h * 0.55f, foot.z * 0.5f + 0.3f), new Vector3(foot.x * 0.4f, 0.07f, 0.6f), band);
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.5f, foot.z * 0.47f + 0.015f));
            mb.AddPanel(Vector3.zero, foot.x * 0.36f, 0.86f, Palette.WithAlpha(Palette.GlassDay, 1f));
            mb.PopMatrix();

            RooftopClutter(mb, foot, h + 0.12f, rng);
        }

        private static void OfficeBlock(MeshBuilder mb, Vector3 foot, BuildingDef def, Rng rng)
        {
            int floors = Mathf.Max(3, def.Floors == 1 ? 5 : def.Floors);
            float h = floors * FloorHeight;
            Color frame = Palette.Jitter(Palette.ConcreteDark, rng, 0.05f);
            Color glass = Palette.Jitter(Palette.GlassDay, rng, 0.07f);

            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.9f, h, foot.z * 0.9f), frame);

            // Continuous ribbon glazing reads as "office" instantly.
            for (int f = 0; f < floors; f++)
            {
                float y = f * FloorHeight + 0.62f;
                mb.PushMatrix();
                mb.Translate(new Vector3(0f, y, foot.z * 0.45f + 0.016f));
                mb.AddPanel(Vector3.zero, foot.x * 0.82f, 0.56f, Palette.WithAlpha(glass, 1f));
                mb.PopMatrix();
                mb.PushMatrix();
                mb.Translate(new Vector3(0f, y, -foot.z * 0.45f - 0.016f));
                mb.RotateY(180f);
                mb.AddPanel(Vector3.zero, foot.x * 0.82f, 0.56f, Palette.WithAlpha(glass, 1f));
                mb.PopMatrix();
                mb.PushMatrix();
                mb.Translate(new Vector3(foot.x * 0.45f + 0.016f, y, 0f));
                mb.RotateY(90f);
                mb.AddPanel(Vector3.zero, foot.z * 0.82f, 0.56f, Palette.WithAlpha(glass, 1f));
                mb.PopMatrix();
                mb.PushMatrix();
                mb.Translate(new Vector3(-foot.x * 0.45f - 0.016f, y, 0f));
                mb.RotateY(270f);
                mb.AddPanel(Vector3.zero, foot.z * 0.82f, 0.56f, Palette.WithAlpha(glass, 1f));
                mb.PopMatrix();
            }

            mb.AddBox(new Vector3(0f, h + 0.07f, 0f), new Vector3(foot.x * 0.94f, 0.14f, foot.z * 0.94f), frame);
            RooftopClutter(mb, foot, h + 0.14f, rng);
        }

        // ---- Industrial --------------------------------------------------------------------------

        private static void Warehouse(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            float h = rng.Range(1.3f, 1.8f);
            Color wall = Palette.Jitter(Palette.MetalSteel, rng, 0.06f);
            Color roof = Palette.Shade(wall, 0.2f);

            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.94f, h, foot.z * 0.94f), wall);

            // Shallow sawtooth roof, which is what industrial sheds actually look like.
            int teeth = Mathf.Max(2, Mathf.RoundToInt(foot.x / 1.4f));
            float toothW = foot.x * 0.94f / teeth;
            for (int i = 0; i < teeth; i++)
            {
                float x = -foot.x * 0.47f + toothW * (i + 0.5f);
                mb.AddGableRoof(new Vector3(x, h, 0f), new Vector3(toothW, 0f, foot.z * 0.94f), 0.26f, roof, false, 0.01f);
            }

            // Roller shutter doors.
            int doors = Mathf.Max(1, Mathf.RoundToInt(foot.x / 1.6f));
            for (int i = 0; i < doors; i++)
            {
                float x = -foot.x * 0.5f + foot.x / doors * (i + 0.5f);
                mb.PushMatrix();
                mb.Translate(new Vector3(x, 0.44f, foot.z * 0.47f + 0.014f));
                mb.AddPanel(Vector3.zero, 0.68f, 0.82f, Palette.Shade(Palette.MetalSteel, 0.3f));
                mb.PopMatrix();
            }
        }

        private static void Factory(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            float h = rng.Range(1.4f, 2.1f);
            Color wall = Palette.Jitter(rng.Chance(0.5f) ? Palette.BrickRed : Palette.ConcreteDark, rng, 0.07f);

            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.94f, h, foot.z * 0.94f), wall);
            mb.AddBox(new Vector3(0f, h + 0.06f, 0f), new Vector3(foot.x * 0.97f, 0.12f, foot.z * 0.97f), Palette.Shade(wall, 0.3f));

            // Chimneys - the visual tell for pollution.
            int stacks = rng.Range(1, 4);
            for (int i = 0; i < stacks; i++)
            {
                Vector3 p = new Vector3(rng.Range(-foot.x * 0.3f, foot.x * 0.3f), h,
                                        rng.Range(-foot.z * 0.3f, foot.z * 0.3f));
                float stackH = rng.Range(1.1f, 2.6f);
                mb.AddCylinder(p, 0.17f, 0.14f, stackH, 7, Palette.Jitter(Palette.BrickRed, rng, 0.08f), true);
                mb.AddCylinder(p + new Vector3(0f, stackH, 0f), 0.16f, 0.16f, 0.1f, 7, Palette.Shade(Palette.BrickRed, 0.4f), true);
            }

            // Storage tanks alongside.
            if (rng.Chance(0.6f))
            {
                int tanks = rng.Range(1, 3);
                for (int i = 0; i < tanks; i++)
                {
                    Vector3 p = new Vector3(foot.x * 0.3f, 0f, -foot.z * 0.3f + i * 0.7f);
                    mb.AddCylinder(p, 0.33f, 0.33f, rng.Range(0.6f, 1.0f), 8, Palette.MetalSteel, true);
                }
            }

            WindowBand(mb, new Vector3(foot.x * 0.94f, 0f, foot.z * 0.94f), h * 0.6f, 0.3f, Palette.GlassDay, 0.9f);
        }

        // ---- Farm --------------------------------------------------------------------------------

        private static void Barn(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            Color wall = Palette.Jitter(Palette.BrickRed, rng, 0.08f);
            Color roof = Palette.Jitter(Palette.RoofSlate, rng, 0.06f);
            float h = rng.Range(1.1f, 1.45f);

            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.9f, h, foot.z * 0.9f), wall);

            // Gambrel-ish roof: two slopes stacked, which is the classic barn silhouette.
            mb.AddGableRoof(new Vector3(0f, h, 0f), new Vector3(foot.x * 0.9f, 0f, foot.z * 0.9f), 0.32f, roof, foot.x >= foot.z, 0.1f);
            mb.AddGableRoof(new Vector3(0f, h + 0.32f, 0f), new Vector3(foot.x * 0.56f, 0f, foot.z * 0.9f), 0.52f, roof, foot.x >= foot.z, 0.02f);

            // Big sliding door with cross-bracing.
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.5f, foot.z * 0.45f + 0.014f));
            mb.AddPanel(Vector3.zero, Mathf.Min(1.1f, foot.x * 0.5f), 0.92f, Palette.Shade(wall, 0.3f));
            mb.AddPanel(new Vector3(0f, 0f, 0.004f), Mathf.Min(1.1f, foot.x * 0.5f) * 0.9f, 0.07f, Palette.Plaster);
            mb.PopMatrix();
        }

        private static void Farmhouse(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            Color wall = Palette.Jitter(Palette.Plaster, rng, 0.06f);
            Color roof = Palette.Jitter(Palette.RoofTile, rng, 0.07f);
            float h = rng.Range(1.0f, 1.25f);

            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.8f, h, foot.z * 0.8f), wall);
            mb.AddGableRoof(new Vector3(0f, h, 0f), new Vector3(foot.x * 0.8f, 0f, foot.z * 0.8f), 0.62f, roof, foot.x >= foot.z, 0.12f);

            // Lean-to porch along the front.
            mb.AddBox(new Vector3(0f, 0.86f, foot.z * 0.42f + 0.2f), new Vector3(foot.x * 0.74f, 0.05f, 0.42f), Palette.Timber);
            for (int i = 0; i < 3; i++)
            {
                float x = (i - 1) * foot.x * 0.3f;
                mb.AddBox(new Vector3(x, 0.43f, foot.z * 0.42f + 0.38f), new Vector3(0.06f, 0.86f, 0.06f), Palette.Timber);
            }

            WindowBand(mb, new Vector3(foot.x * 0.8f, 0f, foot.z * 0.8f), 0.58f, 0.34f, Palette.GlassDay, 0.85f);
            Door(mb, new Vector3(foot.x * 0.8f, 0f, foot.z * 0.8f), Palette.Shade(Palette.Timber, 0.3f));
            Chimney(mb, foot, h, rng, Palette.BrickRed);
        }

        private static void Silo(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            int count = Mathf.Max(1, Mathf.RoundToInt(foot.x / 1.1f));
            float radius = Mathf.Min(foot.x / (count * 2.2f), foot.z * 0.42f);

            for (int i = 0; i < count; i++)
            {
                float x = count == 1 ? 0f : -foot.x * 0.5f + foot.x / count * (i + 0.5f);
                float h = rng.Range(2.2f, 3.4f);
                Color body = Palette.Jitter(Palette.Concrete, rng, 0.05f);

                mb.AddCylinder(new Vector3(x, 0f, 0f), radius, radius, h, 10, body, false);
                // Corrugation rings.
                for (int r = 1; r < 5; r++)
                    mb.AddCylinder(new Vector3(x, h * r / 5f, 0f), radius * 1.03f, radius * 1.03f, 0.03f, 10,
                                   Palette.Shade(body, 0.12f), false);
                mb.AddCone(new Vector3(x, h, 0f), radius * 1.06f, radius * 0.75f, 10, Palette.MetalSteel);
            }
        }

        private static void Greenhouse(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            Color glass = Palette.WithAlpha(Palette.Hex("BFE0DC"), 1f);
            Color frame = Palette.MetalSteel;
            float h = 0.9f;

            // Low knee wall, glazed body, curved-ish roof made of two slopes.
            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.92f, 0.22f, foot.z * 0.92f), Palette.ConcreteDark);
            mb.AddGroundedBox(new Vector3(0f, 0.22f, 0f), new Vector3(foot.x * 0.9f, h, foot.z * 0.9f), glass, glass);
            mb.AddGableRoof(new Vector3(0f, 0.22f + h, 0f), new Vector3(foot.x * 0.9f, 0f, foot.z * 0.9f), 0.42f, glass, foot.x >= foot.z, 0.04f);

            // Frame members so it does not read as a block of jelly.
            int bays = Mathf.Max(2, Mathf.RoundToInt(foot.x / 0.8f));
            for (int i = 0; i <= bays; i++)
            {
                float x = -foot.x * 0.45f + foot.x * 0.9f * i / bays;
                mb.AddBox(new Vector3(x, 0.22f + h * 0.5f, 0f), new Vector3(0.035f, h, foot.z * 0.91f), frame);
            }
            mb.AddBox(new Vector3(0f, 0.22f + h + 0.42f, 0f), new Vector3(foot.x * 0.92f, 0.04f, 0.04f), frame);
        }

        private static void Windmill(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            float baseR = Mathf.Min(foot.x, foot.z) * 0.33f;
            float h = rng.Range(2.6f, 3.4f);
            Color body = Palette.Jitter(Palette.Plaster, rng, 0.05f);

            // Tapered tower.
            mb.AddCylinder(Vector3.zero, baseR, baseR * 0.66f, h, 10, body, false);
            // Cap.
            mb.AddCone(new Vector3(0f, h, 0f), baseR * 0.78f, 0.6f, 10, Palette.RoofSlate);

            // Sails. The actual spinning is done by a script rotating a child transform, but the
            // static mesh still needs a believable set of blades.
            Vector3 hub = new Vector3(0f, h * 0.84f, baseR * 0.8f);
            mb.AddCylinder(hub, 0.09f, 0.09f, 0.18f, 6, Palette.Timber, true);

            for (int i = 0; i < 4; i++)
            {
                mb.PushMatrix();
                mb.Translate(hub + new Vector3(0f, 0f, 0.12f));
                mb.RotateZ(i * 90f + 18f);
                mb.Translate(0f, 1.15f, 0f);
                mb.AddBox(Vector3.zero, new Vector3(0.1f, 2.1f, 0.035f), Palette.Timber);
                mb.AddBox(new Vector3(0.16f, 0f, 0.01f), new Vector3(0.22f, 1.9f, 0.012f), Palette.Plaster);
                mb.PopMatrix();
            }

            WindowRow(mb, new Vector3(0f, 0f, -baseR), baseR * 1.2f, h * 0.45f, 1, 0.2f, 0.3f, Palette.GlassDay, 180f);
        }

        // ---- Utilities -----------------------------------------------------------------------------

        private static void WaterTower(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            float legH = rng.Range(1.6f, 2.4f);
            float tankR = Mathf.Min(foot.x, foot.z) * 0.38f;
            Color metal = Palette.Jitter(Palette.MetalSteel, rng, 0.05f);

            // Four splayed legs.
            for (int i = 0; i < 4; i++)
            {
                float a = i * 90f + 45f;
                mb.PushMatrix();
                mb.RotateY(a);
                mb.Translate(tankR * 0.72f, 0f, 0f);
                mb.RotateZ(5f);
                mb.AddBox(new Vector3(0f, legH * 0.5f, 0f), new Vector3(0.08f, legH, 0.08f), metal);
                mb.PopMatrix();
            }
            // Cross bracing.
            mb.AddCylinder(new Vector3(0f, legH * 0.5f, 0f), tankR * 0.7f, tankR * 0.7f, 0.04f, 8, Palette.Shade(metal, 0.2f), false);

            mb.AddCylinder(new Vector3(0f, legH, 0f), tankR, tankR, 0.95f, 10, metal, true, true);
            mb.AddCone(new Vector3(0f, legH + 0.95f, 0f), tankR * 1.02f, 0.4f, 10, Palette.Shade(metal, 0.15f));
        }

        private static void PumpHouse(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            Color wall = Palette.Jitter(Palette.Concrete, rng, 0.05f);
            float h = rng.Range(0.7f, 0.95f);

            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.78f, h, foot.z * 0.78f), wall);
            mb.AddBox(new Vector3(0f, h + 0.05f, 0f), new Vector3(foot.x * 0.84f, 0.1f, foot.z * 0.84f), Palette.ConcreteDark);

            // Pipework running out of the side - makes its purpose legible.
            mb.AddCylinder(new Vector3(foot.x * 0.36f, h * 0.45f, 0f), 0.1f, 0.1f, 0.45f, 7, Palette.MetalSteel, true);
            mb.PushMatrix();
            mb.Translate(new Vector3(foot.x * 0.36f, h * 0.45f, 0f));
            mb.RotateZ(90f);
            mb.AddCylinder(Vector3.zero, 0.1f, 0.1f, foot.x * 0.3f, 7, Palette.MetalSteel, true);
            mb.PopMatrix();

            if (rng.Chance(0.5f))
                mb.AddCylinder(new Vector3(-foot.x * 0.28f, h, 0f), 0.14f, 0.12f, 0.5f, 6, Palette.MetalRust, true);
        }

        private static void TreatmentWorks(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            // Circular settling tanks, which is how a treatment plant reads from the air.
            int tanks = Mathf.Clamp(Mathf.RoundToInt(foot.x * foot.z / 4.5f), 2, 6);
            float r = Mathf.Min(foot.x, foot.z) * 0.22f;

            for (int i = 0; i < tanks; i++)
            {
                float t = i / (float)Mathf.Max(1, tanks - 1);
                float x = Mathf.Lerp(-foot.x * 0.3f, foot.x * 0.3f, t);
                float z = (i % 2 == 0 ? -1f : 1f) * foot.z * 0.22f;

                mb.AddCylinder(new Vector3(x, 0f, z), r, r, 0.42f, 12, Palette.ConcreteDark, false);
                mb.AddCylinder(new Vector3(x, 0.4f, z), r * 0.94f, r * 0.94f, 0.02f, 12,
                               new Color(0.32f, 0.4f, 0.36f, 1f), true);
                // The rotating scraper arm.
                mb.AddBox(new Vector3(x, 0.48f, z), new Vector3(r * 1.9f, 0.05f, 0.08f), Palette.MetalSteel);
                mb.AddCylinder(new Vector3(x, 0.42f, z), 0.07f, 0.07f, 0.22f, 6, Palette.MetalSteel, true);
            }

            // Control building.
            mb.AddGroundedBox(new Vector3(-foot.x * 0.34f, 0f, foot.z * 0.3f),
                              new Vector3(foot.x * 0.3f, 0.78f, foot.z * 0.3f), Palette.Concrete);
        }

        private static void PowerPlant(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            float h = rng.Range(1.8f, 2.4f);
            Color wall = Palette.Jitter(Palette.ConcreteDark, rng, 0.05f);

            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.86f, h, foot.z * 0.7f), wall);
            mb.AddBox(new Vector3(0f, h + 0.07f, 0f), new Vector3(foot.x * 0.9f, 0.14f, foot.z * 0.74f), Palette.Shade(wall, 0.25f));

            // Turbine hall with a curved roof.
            mb.AddGableRoof(new Vector3(0f, h + 0.14f, 0f), new Vector3(foot.x * 0.86f, 0f, foot.z * 0.7f), 0.4f,
                            Palette.MetalSteel, foot.x >= foot.z, 0.04f);

            // Two tall stacks with banding.
            for (int i = 0; i < 2; i++)
            {
                float x = (i == 0 ? -1f : 1f) * foot.x * 0.3f;
                float z = -foot.z * 0.34f;
                float stackH = rng.Range(3.4f, 4.6f);
                mb.AddCylinder(new Vector3(x, 0f, z), 0.3f, 0.22f, stackH, 10, Palette.Concrete, false);
                for (int b = 1; b <= 3; b++)
                    mb.AddCylinder(new Vector3(x, stackH * b / 4f, z), 0.26f, 0.26f, 0.22f, 10, Palette.Hex("C23B3B"), false);
                mb.AddCylinder(new Vector3(x, stackH, z), 0.23f, 0.23f, 0.08f, 10, Palette.Shade(Palette.Concrete, 0.4f), true);
            }

            // Coal yard / switchgear.
            mb.AddGroundedBox(new Vector3(0f, 0f, foot.z * 0.38f), new Vector3(foot.x * 0.7f, 0.3f, foot.z * 0.2f),
                              Palette.Hex("2E2A28"));
        }

        private static void CoolingTower(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            // Hyperbolic towers approximated by stacked rings - unmistakably nuclear.
            int towers = 2;
            for (int i = 0; i < towers; i++)
            {
                float x = (i == 0 ? -1f : 1f) * foot.x * 0.24f;
                float z = -foot.z * 0.2f;
                float h = rng.Range(3.6f, 4.4f);
                int rings = 7;

                for (int r = 0; r < rings; r++)
                {
                    float t0 = r / (float)rings;
                    float t1 = (r + 1) / (float)rings;
                    float r0 = HyperbolicRadius(t0) * foot.x * 0.2f;
                    float r1 = HyperbolicRadius(t1) * foot.x * 0.2f;
                    mb.AddCylinder(new Vector3(x, h * t0, z), r0, r1, h / rings, 12,
                                   Palette.Jitter(Palette.Concrete, rng, 0.03f), false);
                }
            }

            // Reactor containment dome.
            mb.AddCylinder(new Vector3(foot.x * 0.22f, 0f, foot.z * 0.3f), 0.68f, 0.68f, 1.1f, 12, Palette.Concrete, false);
            mb.AddFacetedSphere(new Vector3(foot.x * 0.22f, 1.1f, foot.z * 0.3f), new Vector3(0.68f, 0.5f, 0.68f), 3, 12,
                                Palette.Hex("C2D4C7"));

            mb.AddGroundedBox(new Vector3(-foot.x * 0.28f, 0f, foot.z * 0.32f),
                              new Vector3(foot.x * 0.34f, 0.9f, foot.z * 0.26f), Palette.ConcreteDark);
        }

        /// <summary>Waist-in profile of a cooling tower, narrowest around 60% of the way up.</summary>
        private static float HyperbolicRadius(float t)
        {
            return Mathf.Lerp(1f, 0.72f, Mathf.Sin(Mathf.Clamp01(t) * Mathf.PI * 0.62f)) + t * t * 0.22f;
        }

        private static void SolarArray(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            int rows = Mathf.Max(2, Mathf.RoundToInt(foot.z / 0.9f));
            int cols = Mathf.Max(2, Mathf.RoundToInt(foot.x / 1.2f));
            Color panel = Palette.Hex("1E3356");
            Color frame = Palette.MetalSteel;

            for (int r = 0; r < rows; r++)
            {
                for (int c = 0; c < cols; c++)
                {
                    float x = -foot.x * 0.5f + foot.x / cols * (c + 0.5f);
                    float z = -foot.z * 0.5f + foot.z / rows * (r + 0.5f);

                    mb.PushMatrix();
                    mb.Translate(new Vector3(x, 0.32f, z));
                    mb.RotateX(-28f);
                    mb.AddBox(Vector3.zero, new Vector3(foot.x / cols * 0.88f, 0.03f, foot.z / rows * 0.6f),
                              panel, Palette.Tint(panel, 0.12f));
                    mb.PopMatrix();

                    mb.AddBox(new Vector3(x, 0.16f, z), new Vector3(0.05f, 0.32f, 0.05f), frame);
                }
            }

            // Inverter cabin.
            mb.AddGroundedBox(new Vector3(foot.x * 0.4f, 0f, foot.z * 0.42f), new Vector3(0.5f, 0.5f, 0.4f), Palette.Concrete);
        }

        private static void WindTurbine(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            float h = rng.Range(4.2f, 5.6f);
            Color white = Palette.Hex("EEF2F6");

            mb.AddCylinder(Vector3.zero, 0.22f, 0.1f, h, 10, white, false);
            mb.AddCylinder(new Vector3(0f, 0f, 0f), 0.36f, 0.34f, 0.12f, 10, Palette.Concrete, true);

            // Nacelle.
            mb.PushMatrix();
            mb.Translate(0f, h, 0f);
            mb.AddBox(new Vector3(0f, 0.06f, -0.08f), new Vector3(0.2f, 0.18f, 0.6f), white);

            // Blades, 120 degrees apart.
            for (int i = 0; i < 3; i++)
            {
                mb.PushMatrix();
                mb.Translate(0f, 0.06f, 0.22f);
                mb.RotateZ(i * 120f);
                mb.Translate(0f, 1.5f, 0f);
                mb.AddBox(Vector3.zero, new Vector3(0.13f, 2.9f, 0.03f), white, Palette.Shade(white, 0.1f));
                mb.PopMatrix();
            }
            mb.AddCylinder(new Vector3(0f, 0.06f, 0.2f), 0.09f, 0.06f, 0.1f, 6, white, true);
            mb.PopMatrix();
        }

        private static void HydroDam(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            Color concrete = Palette.Jitter(Palette.Concrete, rng, 0.04f);
            float h = 2.2f;

            // Dam wall, battered on the downstream face.
            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.96f, h, foot.z * 0.55f), concrete);
            mb.PushMatrix();
            mb.Translate(0f, 0f, -foot.z * 0.32f);
            mb.RotateX(-12f);
            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.96f, h * 0.95f, foot.z * 0.25f), Palette.Shade(concrete, 0.1f));
            mb.PopMatrix();

            // Roadway along the crest.
            mb.AddBox(new Vector3(0f, h + 0.08f, 0f), new Vector3(foot.x, 0.16f, foot.z * 0.62f), Palette.Asphalt);
            for (int i = 0; i <= 6; i++)
            {
                float x = -foot.x * 0.5f + foot.x * i / 6f;
                mb.AddBox(new Vector3(x, h + 0.34f, foot.z * 0.3f), new Vector3(0.07f, 0.4f, 0.07f), concrete);
            }

            // Spillway gates and powerhouse.
            for (int i = 0; i < 3; i++)
            {
                float x = (i - 1) * foot.x * 0.28f;
                mb.AddBox(new Vector3(x, h * 0.42f, -foot.z * 0.28f), new Vector3(foot.x * 0.18f, h * 0.7f, 0.1f),
                          Palette.MetalRust);
            }
            mb.AddGroundedBox(new Vector3(foot.x * 0.34f, 0f, -foot.z * 0.5f),
                              new Vector3(foot.x * 0.26f, 0.8f, foot.z * 0.35f), Palette.MetalSteel);
        }

        // ---- Civic ----------------------------------------------------------------------------------

        private static void CivicHall(MeshBuilder mb, Vector3 foot, BuildingDef def, Rng rng)
        {
            float h = Mathf.Max(1.4f, def.Floors * FloorHeight);
            Color stone = Palette.Jitter(Palette.Plaster, rng, 0.04f);
            Color roof = Palette.RoofSlate;

            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.9f, h, foot.z * 0.9f), stone);
            mb.AddHipRoof(new Vector3(0f, h, 0f), new Vector3(foot.x * 0.9f, 0f, foot.z * 0.9f), 0.5f, roof, 0.45f, 0.12f);

            // Portico: steps, columns and a pediment. This is what makes it read as civic.
            float porchZ = foot.z * 0.5f + 0.28f;
            mb.AddBox(new Vector3(0f, 0.06f, porchZ), new Vector3(foot.x * 0.6f, 0.12f, 0.56f), Palette.ConcreteDark);
            mb.AddBox(new Vector3(0f, 0.16f, porchZ + 0.1f), new Vector3(foot.x * 0.52f, 0.1f, 0.4f), Palette.Concrete);

            int columns = Mathf.Max(4, Mathf.RoundToInt(foot.x * 0.9f));
            for (int i = 0; i < columns; i++)
            {
                float x = -foot.x * 0.26f + foot.x * 0.52f * i / Mathf.Max(1, columns - 1);
                mb.AddCylinder(new Vector3(x, 0.2f, porchZ), 0.075f, 0.07f, h * 0.78f, 8, stone, true);
            }
            mb.AddBox(new Vector3(0f, 0.2f + h * 0.78f, porchZ), new Vector3(foot.x * 0.58f, 0.14f, 0.5f), stone);
            mb.AddGableRoof(new Vector3(0f, 0.27f + h * 0.78f, porchZ), new Vector3(foot.x * 0.58f, 0f, 0.5f), 0.3f, roof, false, 0.05f);

            for (int f = 0; f < Mathf.Max(1, def.Floors); f++)
                WindowBand(mb, new Vector3(foot.x * 0.9f, 0f, foot.z * 0.9f), f * FloorHeight + 0.66f, 0.46f, Palette.GlassDay, 0.9f);

            // Clock cupola.
            if (rng.Chance(0.7f))
            {
                mb.AddCylinder(new Vector3(0f, h + 0.5f, 0f), 0.26f, 0.24f, 0.5f, 8, stone, true);
                mb.AddCone(new Vector3(0f, h + 1.0f, 0f), 0.3f, 0.45f, 8, Palette.Hex("4A6B5A"));
                mb.PushMatrix();
                mb.Translate(new Vector3(0f, h + 0.72f, 0.25f));
                mb.AddPanel(Vector3.zero, 0.26f, 0.26f, Palette.WithAlpha(Palette.Hex("F2EDD9"), 1f));
                mb.PopMatrix();
            }
        }

        private static void Church(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            Color stone = Palette.Jitter(Palette.Hex("D8CFB8"), rng, 0.04f);
            Color roof = Palette.Hex("4A6B5A");
            float navH = 1.5f;

            // Nave.
            mb.AddGroundedBox(new Vector3(0f, 0f, -foot.z * 0.1f), new Vector3(foot.x * 0.5f, navH, foot.z * 0.78f), stone);
            mb.AddGableRoof(new Vector3(0f, navH, -foot.z * 0.1f), new Vector3(foot.x * 0.5f, 0f, foot.z * 0.78f), 0.8f, roof, true, 0.1f);

            // Tower and spire.
            float towerH = 2.8f;
            Vector3 towerPos = new Vector3(0f, 0f, foot.z * 0.36f);
            mb.AddGroundedBox(towerPos, new Vector3(foot.x * 0.3f, towerH, foot.x * 0.3f), stone);
            mb.AddPyramid(towerPos + new Vector3(0f, towerH, 0f), new Vector3(foot.x * 0.33f, 0f, foot.x * 0.33f), 1.5f, roof);

            // Cross.
            mb.AddBox(towerPos + new Vector3(0f, towerH + 1.7f, 0f), new Vector3(0.035f, 0.42f, 0.035f), Palette.MetalSteel);
            mb.AddBox(towerPos + new Vector3(0f, towerH + 1.78f, 0f), new Vector3(0.22f, 0.035f, 0.035f), Palette.MetalSteel);

            // Arched windows along the nave.
            for (int i = 0; i < 3; i++)
            {
                float z = -foot.z * 0.32f + i * foot.z * 0.22f;
                mb.PushMatrix();
                mb.Translate(new Vector3(foot.x * 0.25f + 0.015f, 0.8f, z));
                mb.RotateY(90f);
                mb.AddPanel(Vector3.zero, 0.22f, 0.7f, Palette.WithAlpha(Palette.Hex("6B5A9E"), 1f));
                mb.PopMatrix();
                mb.PushMatrix();
                mb.Translate(new Vector3(-foot.x * 0.25f - 0.015f, 0.8f, z));
                mb.RotateY(270f);
                mb.AddPanel(Vector3.zero, 0.22f, 0.7f, Palette.WithAlpha(Palette.Hex("6B5A9E"), 1f));
                mb.PopMatrix();
            }

            // Rose window in the tower face.
            mb.PushMatrix();
            mb.Translate(towerPos + new Vector3(0f, 1.6f, foot.x * 0.15f + 0.016f));
            mb.AddPanel(Vector3.zero, 0.34f, 0.34f, Palette.WithAlpha(Palette.Hex("8C5A9E"), 1f));
            mb.PopMatrix();
        }

        private static void SchoolBlock(MeshBuilder mb, Vector3 foot, BuildingDef def, Rng rng)
        {
            float h = Mathf.Max(1.1f, Mathf.Max(2, def.Floors) * FloorHeight * 0.85f);
            Color wall = Palette.Jitter(Palette.BrickPale, rng, 0.05f);

            // An L-shaped plan with a flat roof.
            mb.AddGroundedBox(new Vector3(0f, 0f, -foot.z * 0.14f), new Vector3(foot.x * 0.9f, h, foot.z * 0.52f), wall);
            mb.AddGroundedBox(new Vector3(-foot.x * 0.28f, 0f, foot.z * 0.26f), new Vector3(foot.x * 0.34f, h, foot.z * 0.44f), wall);

            mb.AddBox(new Vector3(0f, h + 0.06f, -foot.z * 0.14f), new Vector3(foot.x * 0.93f, 0.12f, foot.z * 0.55f), Palette.ConcreteDark);
            mb.AddBox(new Vector3(-foot.x * 0.28f, h + 0.06f, foot.z * 0.26f), new Vector3(foot.x * 0.37f, 0.12f, foot.z * 0.47f), Palette.ConcreteDark);

            // Long classroom window ribbons.
            int floors = Mathf.Max(2, def.Floors);
            for (int f = 0; f < floors; f++)
            {
                float y = f * (h / floors) + h / floors * 0.55f;
                mb.PushMatrix();
                mb.Translate(new Vector3(0f, y, -foot.z * 0.14f + foot.z * 0.26f + 0.016f));
                mb.AddPanel(Vector3.zero, foot.x * 0.8f, 0.4f, Palette.WithAlpha(Palette.GlassDay, 1f));
                mb.PopMatrix();
            }

            // Playground equipment and a ball court out front.
            mb.AddFlatQuad(new Vector3(foot.x * 0.22f, 0.03f, foot.z * 0.3f), foot.x * 0.4f, foot.z * 0.35f, Palette.Hex("5A7A8C"));
            mb.AddBox(new Vector3(foot.x * 0.22f, 0.5f, foot.z * 0.42f), new Vector3(0.5f, 0.05f, 0.05f), Palette.MetalSteel);
        }

        private static void Hospital(MeshBuilder mb, Vector3 foot, BuildingDef def, Rng rng)
        {
            int floors = Mathf.Max(2, def.Floors == 1 ? 3 : def.Floors);
            float h = floors * FloorHeight;
            Color wall = Palette.Hex("E8EDF0");

            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.9f, h, foot.z * 0.68f), wall);
            // Lower wing.
            mb.AddGroundedBox(new Vector3(0f, 0f, foot.z * 0.36f), new Vector3(foot.x * 0.6f, h * 0.45f, foot.z * 0.3f),
                              Palette.Shade(wall, 0.06f));

            for (int f = 0; f < floors; f++)
                WindowBand(mb, new Vector3(foot.x * 0.9f, 0f, foot.z * 0.68f), f * FloorHeight + 0.62f, 0.44f, Palette.GlassDay, 1.3f);

            mb.AddBox(new Vector3(0f, h + 0.07f, 0f), new Vector3(foot.x * 0.94f, 0.14f, foot.z * 0.72f), Palette.ConcreteDark);

            // Red cross on the facade.
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, h * 0.78f, foot.z * 0.34f + 0.018f));
            mb.AddPanel(Vector3.zero, 0.5f, 0.16f, Palette.WithAlpha(Palette.Hex("D43A33"), 1f));
            mb.AddPanel(new Vector3(0f, 0f, 0.002f), 0.16f, 0.5f, Palette.WithAlpha(Palette.Hex("D43A33"), 1f));
            mb.PopMatrix();

            // Helipad, because a hospital should look like one from above.
            mb.AddFlatQuad(new Vector3(foot.x * 0.22f, h + 0.15f, 0f), 1.1f, 1.1f, Palette.Hex("3A4046"));
            mb.AddFlatQuad(new Vector3(foot.x * 0.22f, h + 0.16f, 0f), 0.62f, 0.14f, Palette.Hex("E8EDF0"));
            mb.AddFlatQuad(new Vector3(foot.x * 0.22f, h + 0.16f, 0f), 0.14f, 0.62f, Palette.Hex("E8EDF0"));

            // Ambulance canopy.
            mb.AddBox(new Vector3(0f, h * 0.32f, foot.z * 0.5f + 0.25f), new Vector3(foot.x * 0.45f, 0.07f, 0.52f), Palette.Concrete);
        }

        private static void PoliceStation(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            float h = 1.35f;
            Color wall = Palette.Jitter(Palette.Hex("5A6472"), rng, 0.04f);

            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.88f, h, foot.z * 0.84f), wall);
            mb.AddBox(new Vector3(0f, h + 0.06f, 0f), new Vector3(foot.x * 0.92f, 0.12f, foot.z * 0.88f), Palette.ConcreteDark);
            WindowBand(mb, new Vector3(foot.x * 0.88f, 0f, foot.z * 0.84f), 0.7f, 0.36f, Palette.GlassDay, 1f);

            // Blue lamp over the door.
            mb.AddBox(new Vector3(0f, 0.34f, foot.z * 0.42f + 0.014f), new Vector3(0.36f, 0.66f, 0.03f), Palette.Shade(wall, 0.4f));
            mb.AddFacetedSphere(new Vector3(0f, 0.92f, foot.z * 0.44f), Vector3.one * 0.1f, 2, 6,
                                Palette.WithAlpha(Palette.Hex("3A6FD4"), 1f));

            // Blue stripe.
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, h * 0.84f, foot.z * 0.42f + 0.016f));
            mb.AddPanel(Vector3.zero, foot.x * 0.8f, 0.12f, Palette.WithAlpha(Palette.Hex("2F6FB5"), 1f));
            mb.PopMatrix();
        }

        private static void FireStation(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            float h = 1.5f;
            Color wall = Palette.Jitter(Palette.BrickRed, rng, 0.05f);

            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.9f, h, foot.z * 0.84f), wall);
            mb.AddBox(new Vector3(0f, h + 0.06f, 0f), new Vector3(foot.x * 0.94f, 0.12f, foot.z * 0.88f), Palette.ConcreteDark);

            // Appliance bay doors - the defining feature.
            int bays = Mathf.Max(1, Mathf.RoundToInt(foot.x / 1.5f));
            for (int i = 0; i < bays; i++)
            {
                float x = -foot.x * 0.5f + foot.x / bays * (i + 0.5f);
                mb.PushMatrix();
                mb.Translate(new Vector3(x, 0.52f, foot.z * 0.42f + 0.015f));
                mb.AddPanel(Vector3.zero, Mathf.Min(1.0f, foot.x / bays * 0.78f), 0.96f, Palette.Hex("E8E2D6"));
                mb.PopMatrix();
            }

            // Hose-drying tower.
            mb.AddGroundedBox(new Vector3(foot.x * 0.36f, 0f, -foot.z * 0.3f), new Vector3(0.52f, h + 1.2f, 0.52f),
                              Palette.Shade(wall, 0.08f));
            mb.AddBox(new Vector3(foot.x * 0.36f, h + 1.26f, -foot.z * 0.3f), new Vector3(0.6f, 0.1f, 0.6f), Palette.ConcreteDark);
        }

        private static void Stadium(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            // Pitch.
            mb.AddFlatQuad(new Vector3(0f, 0.05f, 0f), foot.x * 0.56f, foot.z * 0.56f, Palette.Hex("4A8C3A"));
            // Mown stripes.
            int stripes = 7;
            for (int i = 0; i < stripes; i += 2)
            {
                float z = -foot.z * 0.28f + foot.z * 0.56f * i / stripes;
                mb.AddFlatQuad(new Vector3(0f, 0.055f, z + foot.z * 0.28f / stripes), foot.x * 0.56f, foot.z * 0.56f / stripes,
                               Palette.Hex("55A043"));
            }

            // Tiered bowl around it.
            Color concrete = Palette.Concrete;
            int tiers = 3;
            for (int t = 0; t < tiers; t++)
            {
                float inset = 0.56f + t * 0.1f;
                float y = t * 0.55f;
                float ringH = 0.55f;

                // Four straight stands rather than a true ellipse - cheaper and reads fine.
                mb.AddGroundedBox(new Vector3(0f, y, foot.z * inset * 0.5f + 0.1f),
                                  new Vector3(foot.x * (inset + 0.12f), ringH, foot.z * 0.1f), concrete);
                mb.AddGroundedBox(new Vector3(0f, y, -foot.z * inset * 0.5f - 0.1f),
                                  new Vector3(foot.x * (inset + 0.12f), ringH, foot.z * 0.1f), concrete);
                mb.AddGroundedBox(new Vector3(foot.x * inset * 0.5f + 0.1f, y, 0f),
                                  new Vector3(foot.x * 0.1f, ringH, foot.z * inset), concrete);
                mb.AddGroundedBox(new Vector3(-foot.x * inset * 0.5f - 0.1f, y, 0f),
                                  new Vector3(foot.x * 0.1f, ringH, foot.z * inset), concrete);
            }

            // Floodlight pylons at the corners.
            for (int i = 0; i < 4; i++)
            {
                float sx = (i < 2 ? -1f : 1f) * foot.x * 0.42f;
                float sz = (i % 2 == 0 ? -1f : 1f) * foot.z * 0.42f;
                mb.AddCylinder(new Vector3(sx, 0f, sz), 0.1f, 0.07f, 3.4f, 6, Palette.MetalSteel, false);
                mb.AddBox(new Vector3(sx, 3.5f, sz), new Vector3(0.7f, 0.3f, 0.1f),
                          Palette.WithAlpha(Palette.Hex("F2EDD0"), 1f));
            }
        }

        // ---- Transport ----------------------------------------------------------------------------------

        private static void Terminal(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            float h = 1.6f;
            Color wall = Palette.Jitter(Palette.Concrete, rng, 0.04f);

            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.92f, h, foot.z * 0.7f), wall);

            // Sweeping curved roof approximated with angled slabs.
            int ribs = 7;
            for (int i = 0; i < ribs; i++)
            {
                float t = i / (float)(ribs - 1);
                float x = Mathf.Lerp(-foot.x * 0.46f, foot.x * 0.46f, t);
                float lift = Mathf.Sin(t * Mathf.PI) * 0.4f;
                mb.AddBox(new Vector3(x, h + 0.1f + lift, 0f),
                          new Vector3(foot.x * 0.92f / ribs, 0.1f, foot.z * 0.78f),
                          Palette.MetalSteel, Palette.Tint(Palette.MetalSteel, 0.1f));
            }

            // Glazed curtain wall facing the apron.
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, h * 0.55f, -foot.z * 0.35f - 0.018f));
            mb.RotateY(180f);
            mb.AddPanel(Vector3.zero, foot.x * 0.86f, h * 0.84f, Palette.WithAlpha(Palette.GlassDay, 1f));
            mb.PopMatrix();

            // Landside glazing and a drop-off canopy.
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, h * 0.5f, foot.z * 0.35f + 0.018f));
            mb.AddPanel(Vector3.zero, foot.x * 0.86f, h * 0.7f, Palette.WithAlpha(Palette.GlassDay, 1f));
            mb.PopMatrix();
            mb.AddBox(new Vector3(0f, h * 0.72f, foot.z * 0.5f + 0.35f), new Vector3(foot.x * 0.8f, 0.08f, 0.7f), wall);

            // Jet bridges reaching out.
            for (int i = 0; i < 2; i++)
            {
                float x = (i == 0 ? -1f : 1f) * foot.x * 0.26f;
                mb.AddBox(new Vector3(x, h * 0.6f, -foot.z * 0.58f), new Vector3(0.34f, 0.34f, foot.z * 0.3f), Palette.MetalSteel);
            }
        }

        private static void Hangar(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            Color metal = Palette.Jitter(Palette.MetalSteel, rng, 0.04f);
            float h = 1.9f;

            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.94f, h, foot.z * 0.94f), metal);
            // Barrel roof from stacked slabs.
            int ribs = 9;
            for (int i = 0; i < ribs; i++)
            {
                float t = (i + 0.5f) / ribs;
                float x = Mathf.Lerp(-foot.x * 0.47f, foot.x * 0.47f, t);
                float lift = Mathf.Sin(t * Mathf.PI) * 0.75f;
                mb.AddBox(new Vector3(x, h + lift * 0.5f, 0f),
                          new Vector3(foot.x * 0.94f / ribs, lift, foot.z * 0.96f),
                          Palette.Shade(metal, 0.1f), Palette.Tint(metal, 0.08f));
            }

            // The enormous sliding door.
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, h * 0.5f, foot.z * 0.47f + 0.016f));
            mb.AddPanel(Vector3.zero, foot.x * 0.86f, h * 0.9f, Palette.Shade(metal, 0.22f));
            mb.PopMatrix();
            for (int i = 1; i < 5; i++)
            {
                float x = -foot.x * 0.43f + foot.x * 0.86f * i / 5f;
                mb.AddBox(new Vector3(x, h * 0.5f, foot.z * 0.47f + 0.02f), new Vector3(0.03f, h * 0.9f, 0.01f),
                          Palette.Shade(metal, 0.35f));
            }
        }

        private static void ControlTower(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            float shaftH = 4.2f;
            float r = Mathf.Min(foot.x, foot.z) * 0.22f;
            Color concrete = Palette.Concrete;

            mb.AddCylinder(Vector3.zero, r * 1.35f, r, shaftH, 10, concrete, false);

            // Cab: wider than the shaft, with raked glazing all round.
            mb.AddCylinder(new Vector3(0f, shaftH, 0f), r * 1.5f, r * 1.9f, 0.62f, 10, Palette.ConcreteDark, false);
            mb.AddCylinder(new Vector3(0f, shaftH + 0.1f, 0f), r * 1.55f, r * 1.95f, 0.46f, 10,
                           Palette.WithAlpha(Palette.GlassDay, 1f), false);
            mb.AddCylinder(new Vector3(0f, shaftH + 0.62f, 0f), r * 2.0f, r * 1.7f, 0.18f, 10, Palette.ConcreteDark, true);

            // Radar and aerials.
            mb.AddCylinder(new Vector3(0f, shaftH + 0.8f, 0f), 0.05f, 0.04f, 0.5f, 6, Palette.MetalSteel, true);
            mb.PushMatrix();
            mb.Translate(0f, shaftH + 1.3f, 0f);
            mb.RotateZ(28f);
            mb.AddBox(Vector3.zero, new Vector3(0.7f, 0.05f, 0.3f), Palette.MetalSteel);
            mb.PopMatrix();
        }

        private static void Dock(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            Color timber = Palette.Jitter(Palette.Timber, rng, 0.06f);

            // Decking out over the water on piles.
            mb.AddBox(new Vector3(0f, 0.22f, 0f), new Vector3(foot.x * 0.94f, 0.14f, foot.z * 0.94f), timber,
                      Palette.Tint(timber, 0.08f));

            int pilesX = Mathf.Max(2, Mathf.RoundToInt(foot.x / 1.2f));
            int pilesZ = Mathf.Max(2, Mathf.RoundToInt(foot.z / 1.2f));
            for (int i = 0; i < pilesX; i++)
            {
                for (int j = 0; j < pilesZ; j++)
                {
                    float x = -foot.x * 0.42f + foot.x * 0.84f * i / Mathf.Max(1, pilesX - 1);
                    float z = -foot.z * 0.42f + foot.z * 0.84f * j / Mathf.Max(1, pilesZ - 1);
                    mb.AddCylinder(new Vector3(x, -1.2f, z), 0.09f, 0.09f, 1.45f, 6, Palette.Shade(timber, 0.3f), false);
                }
            }

            // Warehouse shed and a crane.
            mb.AddGroundedBox(new Vector3(-foot.x * 0.22f, 0.29f, 0f), new Vector3(foot.x * 0.42f, 1.1f, foot.z * 0.62f),
                              Palette.MetalSteel);
            mb.AddCylinder(new Vector3(foot.x * 0.3f, 0.29f, 0f), 0.12f, 0.1f, 2.2f, 6, Palette.MetalRust, false);
            mb.PushMatrix();
            mb.Translate(new Vector3(foot.x * 0.3f, 2.4f, 0f));
            mb.RotateZ(-14f);
            mb.AddBox(new Vector3(0.9f, 0f, 0f), new Vector3(1.9f, 0.1f, 0.12f), Palette.MetalRust);
            mb.PopMatrix();

            // Bollards.
            for (int i = 0; i < 3; i++)
                mb.AddCylinder(new Vector3(-foot.x * 0.3f + i * foot.x * 0.3f, 0.29f, foot.z * 0.42f), 0.07f, 0.06f, 0.2f, 6,
                               Palette.Hex("2E2E33"), true);
        }

        // ---- Open space ---------------------------------------------------------------------------------

        private static void Park(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            // Lawn, a winding path, trees and benches. Built here rather than scattered as
            // separate objects so a park is one mesh and one draw call.
            mb.AddFlatQuad(new Vector3(0f, 0.035f, 0f), foot.x * 0.96f, foot.z * 0.96f, Palette.Hex("63993F"));

            // Path.
            int steps = 7;
            for (int i = 0; i < steps; i++)
            {
                float t = i / (float)(steps - 1);
                float x = Mathf.Lerp(-foot.x * 0.46f, foot.x * 0.46f, t);
                float z = Mathf.Sin(t * Mathf.PI * 1.4f) * foot.z * 0.2f;
                mb.AddFlatQuad(new Vector3(x, 0.045f, z), foot.x / steps * 1.3f, 0.34f, Palette.Hex("B0A890"));
            }

            int trees = Mathf.Clamp(Mathf.RoundToInt(foot.x * foot.z * 0.45f), 2, 9);
            for (int i = 0; i < trees; i++)
            {
                Vector3 p = new Vector3(rng.Range(-foot.x * 0.42f, foot.x * 0.42f), 0f,
                                        rng.Range(-foot.z * 0.42f, foot.z * 0.42f));
                float scale = rng.Range(0.5f, 0.8f);
                Color leaf = Palette.Jitter(Palette.LeafSummer, rng, 0.08f);

                mb.AddCylinder(p, 0.08f * scale, 0.06f * scale, 0.9f * scale, 5, Palette.TrunkBrown, false);
                mb.AddFacetedSphere(p + new Vector3(0f, 1.15f * scale, 0f), Vector3.one * 0.55f * scale, 3, 6, leaf, 0.04f, rng);
            }

            // Benches.
            for (int i = 0; i < 2; i++)
            {
                Vector3 p = new Vector3(rng.Range(-foot.x * 0.3f, foot.x * 0.3f), 0.1f, rng.Range(-foot.z * 0.3f, foot.z * 0.3f));
                mb.PushMatrix();
                mb.Translate(p);
                mb.RotateY(rng.Range(0f, 360f));
                mb.AddBox(Vector3.zero, new Vector3(0.52f, 0.05f, 0.16f), Palette.Timber);
                mb.AddBox(new Vector3(0f, 0.14f, -0.07f), new Vector3(0.52f, 0.22f, 0.04f), Palette.Timber);
                mb.PopMatrix();
            }
        }

        private static void Plaza(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            // Paving laid as a checker so it does not read as a flat grey slab.
            int tilesX = Mathf.Max(2, Mathf.RoundToInt(foot.x));
            int tilesZ = Mathf.Max(2, Mathf.RoundToInt(foot.z));
            for (int i = 0; i < tilesX; i++)
            {
                for (int j = 0; j < tilesZ; j++)
                {
                    float x = -foot.x * 0.5f + foot.x / tilesX * (i + 0.5f);
                    float z = -foot.z * 0.5f + foot.z / tilesZ * (j + 0.5f);
                    Color c = (i + j) % 2 == 0 ? Palette.Hex("C2BCAE") : Palette.Hex("B2ACA0");
                    mb.AddFlatQuad(new Vector3(x, 0.035f, z), foot.x / tilesX, foot.z / tilesZ, c);
                }
            }

            // Fountain in the middle.
            mb.AddCylinder(new Vector3(0f, 0.04f, 0f), 0.62f, 0.62f, 0.24f, 12, Palette.Concrete, false);
            mb.AddCylinder(new Vector3(0f, 0.26f, 0f), 0.56f, 0.56f, 0.02f, 12, new Color(0.36f, 0.6f, 0.68f, 1f), true);
            mb.AddCylinder(new Vector3(0f, 0.28f, 0f), 0.12f, 0.08f, 0.5f, 8, Palette.Concrete, true);
            mb.AddFacetedSphere(new Vector3(0f, 0.82f, 0f), Vector3.one * 0.14f, 2, 6, Palette.Concrete);

            // Planters and lamps.
            for (int i = 0; i < 4; i++)
            {
                float a = i * 90f + 45f;
                mb.PushMatrix();
                mb.RotateY(a);
                mb.Translate(foot.x * 0.33f, 0f, 0f);
                mb.AddGroundedBox(Vector3.zero, new Vector3(0.4f, 0.2f, 0.4f), Palette.ConcreteDark);
                mb.AddFacetedSphere(new Vector3(0f, 0.3f, 0f), Vector3.one * 0.22f, 2, 5, Palette.BushGreen);
                mb.PopMatrix();
            }
        }

        private static void Playground(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            mb.AddFlatQuad(new Vector3(0f, 0.035f, 0f), foot.x * 0.94f, foot.z * 0.94f, Palette.Hex("C4A878"));

            // Swings.
            mb.AddBox(new Vector3(-foot.x * 0.22f, 0.62f, 0f), new Vector3(0.05f, 1.24f, 0.05f), Palette.MetalSteel);
            mb.AddBox(new Vector3(foot.x * 0.22f, 0.62f, 0f), new Vector3(0.05f, 1.24f, 0.05f), Palette.MetalSteel);
            mb.AddBox(new Vector3(0f, 1.22f, 0f), new Vector3(foot.x * 0.5f, 0.05f, 0.05f), Palette.MetalSteel);
            for (int i = 0; i < 2; i++)
            {
                float x = (i == 0 ? -0.2f : 0.2f);
                mb.AddBox(new Vector3(x, 0.85f, 0f), new Vector3(0.015f, 0.68f, 0.015f), Palette.Hex("3A3A3A"));
                mb.AddBox(new Vector3(x, 0.5f, 0f), new Vector3(0.22f, 0.04f, 0.12f), Palette.Hex("C23B3B"));
            }

            // Slide and a climbing frame.
            mb.AddGroundedBox(new Vector3(foot.x * 0.3f, 0f, foot.z * 0.26f), new Vector3(0.42f, 0.8f, 0.42f), Palette.Hex("E8B23A"));
            mb.PushMatrix();
            mb.Translate(new Vector3(foot.x * 0.3f, 0.6f, foot.z * 0.26f - 0.5f));
            mb.RotateX(34f);
            mb.AddBox(Vector3.zero, new Vector3(0.3f, 0.04f, 0.95f), Palette.Hex("4FA8D4"));
            mb.PopMatrix();

            mb.AddFacetedSphere(new Vector3(-foot.x * 0.26f, 0.2f, -foot.z * 0.26f), Vector3.one * 0.26f, 2, 6,
                                Palette.Hex("6FA83F"));
        }

        private static void Cemetery(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            mb.AddFlatQuad(new Vector3(0f, 0.035f, 0f), foot.x * 0.96f, foot.z * 0.96f, Palette.Hex("5A7A48"));

            int rows = Mathf.Max(2, Mathf.RoundToInt(foot.z / 0.7f));
            int cols = Mathf.Max(2, Mathf.RoundToInt(foot.x / 0.6f));
            for (int r = 0; r < rows; r++)
            {
                for (int c = 0; c < cols; c++)
                {
                    if (rng.Chance(0.18f)) continue;
                    float x = -foot.x * 0.42f + foot.x * 0.84f * c / Mathf.Max(1, cols - 1);
                    float z = -foot.z * 0.42f + foot.z * 0.84f * r / Mathf.Max(1, rows - 1);
                    Color stone = Palette.Jitter(Palette.Hex("B8B4AC"), rng, 0.06f);

                    mb.PushMatrix();
                    mb.Translate(new Vector3(x, 0f, z));
                    mb.RotateY(rng.Range(-6f, 6f));
                    mb.AddGroundedBox(Vector3.zero, new Vector3(0.2f, rng.Range(0.24f, 0.38f), 0.06f), stone);
                    mb.PopMatrix();
                }
            }

            // Boundary hedge and a gate.
            mb.AddBox(new Vector3(0f, 0.2f, foot.z * 0.48f), new Vector3(foot.x * 0.96f, 0.4f, 0.1f), Palette.BushGreen);
            mb.AddBox(new Vector3(0f, 0.2f, -foot.z * 0.48f), new Vector3(foot.x * 0.96f, 0.4f, 0.1f), Palette.BushGreen);
        }

        private static void Monument(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            Color stone = Palette.Hex("D8D2C2");

            // Stepped plinth.
            mb.AddGroundedBox(Vector3.zero, new Vector3(foot.x * 0.9f, 0.18f, foot.z * 0.9f), Palette.ConcreteDark);
            mb.AddGroundedBox(new Vector3(0f, 0.18f, 0f), new Vector3(foot.x * 0.7f, 0.16f, foot.z * 0.7f), Palette.Concrete);
            mb.AddGroundedBox(new Vector3(0f, 0.34f, 0f), new Vector3(foot.x * 0.46f, 0.5f, foot.z * 0.46f), stone);

            // Obelisk.
            mb.AddCylinder(new Vector3(0f, 0.84f, 0f), foot.x * 0.16f, foot.x * 0.09f, 3.6f, 4, stone, false);
            mb.AddPyramid(new Vector3(0f, 4.44f, 0f), new Vector3(foot.x * 0.19f, 0f, foot.x * 0.19f), 0.5f,
                          Palette.WithAlpha(Palette.Hex("E0C54A"), 1f));

            // Inscription panel.
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.58f, foot.z * 0.23f + 0.012f));
            mb.AddPanel(Vector3.zero, foot.x * 0.3f, 0.26f, Palette.Hex("8C8578"));
            mb.PopMatrix();
        }

        private static void Lighthouse(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            float h = 4.4f;
            float r = Mathf.Min(foot.x, foot.z) * 0.26f;

            // Banded tower.
            int bands = 6;
            for (int i = 0; i < bands; i++)
            {
                float t0 = i / (float)bands;
                float t1 = (i + 1) / (float)bands;
                Color c = i % 2 == 0 ? Palette.Hex("F0EDE4") : Palette.Hex("C23B3B");
                mb.AddCylinder(new Vector3(0f, h * t0, 0f),
                               Mathf.Lerp(r, r * 0.6f, t0), Mathf.Lerp(r, r * 0.6f, t1),
                               h / bands, 10, c, false);
            }

            // Gallery and lamp room.
            mb.AddCylinder(new Vector3(0f, h, 0f), r * 0.85f, r * 0.85f, 0.08f, 10, Palette.ConcreteDark, true);
            mb.AddCylinder(new Vector3(0f, h + 0.08f, 0f), r * 0.6f, r * 0.6f, 0.52f, 8,
                           Palette.WithAlpha(Palette.Hex("F2E6A0"), 1f), false);
            mb.AddCone(new Vector3(0f, h + 0.6f, 0f), r * 0.72f, 0.42f, 8, Palette.Hex("2E3A44"));

            // Keeper's cottage.
            mb.AddGroundedBox(new Vector3(foot.x * 0.3f, 0f, foot.z * 0.3f), new Vector3(0.7f, 0.7f, 0.6f), Palette.Plaster);
            mb.AddGableRoof(new Vector3(foot.x * 0.3f, 0.7f, foot.z * 0.3f), new Vector3(0.7f, 0f, 0.6f), 0.3f,
                            Palette.RoofSlate, true);
        }

        private static void BusDepot(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            mb.AddFlatQuad(new Vector3(0f, 0.035f, 0f), foot.x * 0.96f, foot.z * 0.96f, Palette.Asphalt);

            // Canopy on columns over the stands.
            mb.AddBox(new Vector3(0f, 1.5f, 0f), new Vector3(foot.x * 0.9f, 0.1f, foot.z * 0.6f), Palette.MetalSteel);
            for (int i = 0; i < 4; i++)
            {
                float x = (i < 2 ? -1f : 1f) * foot.x * 0.38f;
                float z = (i % 2 == 0 ? -1f : 1f) * foot.z * 0.24f;
                mb.AddCylinder(new Vector3(x, 0f, z), 0.08f, 0.08f, 1.5f, 6, Palette.MetalSteel, false);
            }

            // Bay markings.
            int bays = Mathf.Max(2, Mathf.RoundToInt(foot.x / 1.3f));
            for (int i = 1; i < bays; i++)
            {
                float x = -foot.x * 0.45f + foot.x * 0.9f * i / bays;
                mb.AddFlatQuad(new Vector3(x, 0.045f, 0f), 0.07f, foot.z * 0.7f, Palette.RoadMarking);
            }

            // Ticket office.
            mb.AddGroundedBox(new Vector3(0f, 0f, -foot.z * 0.4f), new Vector3(foot.x * 0.4f, 0.9f, foot.z * 0.18f),
                              Palette.Concrete);
        }

        private static void Market(MeshBuilder mb, Vector3 foot, Rng rng)
        {
            mb.AddFlatQuad(new Vector3(0f, 0.035f, 0f), foot.x * 0.96f, foot.z * 0.96f, Palette.Hex("BCB6A8"));

            // Rows of striped stalls - the most recognisable market shape there is.
            int stalls = Mathf.Clamp(Mathf.RoundToInt(foot.x * foot.z / 2.2f), 3, 10);
            for (int i = 0; i < stalls; i++)
            {
                float x = rng.Range(-foot.x * 0.36f, foot.x * 0.36f);
                float z = rng.Range(-foot.z * 0.36f, foot.z * 0.36f);
                Color canopy = rng.Pick(new[]
                {
                    Palette.Hex("C23B3B"), Palette.Hex("2F6FB5"), Palette.Hex("E8B23A"), Palette.Hex("4F8C3F")
                });

                mb.PushMatrix();
                mb.Translate(new Vector3(x, 0f, z));
                mb.RotateY(rng.Chance(0.5f) ? 0f : 90f);

                // Table and legs.
                mb.AddBox(new Vector3(0f, 0.4f, 0f), new Vector3(0.8f, 0.05f, 0.5f), Palette.Timber);
                for (int l = 0; l < 4; l++)
                {
                    float lx = (l < 2 ? -0.35f : 0.35f);
                    float lz = (l % 2 == 0 ? -0.2f : 0.2f);
                    mb.AddBox(new Vector3(lx, 0.2f, lz), new Vector3(0.04f, 0.4f, 0.04f), Palette.Timber);
                }
                // Striped awning.
                mb.AddBox(new Vector3(0f, 0.95f, 0f), new Vector3(0.9f, 0.04f, 0.6f), canopy);
                mb.AddBox(new Vector3(0f, 0.95f, 0f), new Vector3(0.9f, 0.045f, 0.2f), Palette.Plaster);
                mb.AddBox(new Vector3(-0.4f, 0.68f, -0.25f), new Vector3(0.03f, 0.55f, 0.03f), Palette.Timber);
                mb.AddBox(new Vector3(0.4f, 0.68f, 0.25f), new Vector3(0.03f, 0.55f, 0.03f), Palette.Timber);

                // Produce piled on the table.
                for (int p = 0; p < 4; p++)
                {
                    Vector3 pp = new Vector3(rng.Range(-0.3f, 0.3f), 0.46f, rng.Range(-0.16f, 0.16f));
                    mb.AddFacetedSphere(pp, Vector3.one * 0.05f, 2, 4,
                                        rng.Pick(new[]
                                        {
                                            Palette.Hex("E08430"), Palette.Hex("C8332C"),
                                            Palette.Hex("9FC27F"), Palette.Hex("C9A36A")
                                        }));
                }
                mb.PopMatrix();
            }
        }
    }
}
