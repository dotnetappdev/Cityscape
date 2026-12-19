using UnityEngine;
using Cityscape.Util;

namespace Cityscape.Meshes
{
    public enum VehicleKind
    {
        Car = 0,
        Van,
        Pickup,
        Bus,
        Truck,
        Tractor,
        PoliceCar,
        FireEngine,
        Ambulance,
        Taxi,
        Harvester
    }

    public enum AircraftKind
    {
        Airliner = 0,
        PropPlane,
        Helicopter,
        CropDuster
    }

    public enum BoatKind
    {
        FishingBoat = 0,
        Barge,
        Sailboat,
        Ferry
    }

    /// <summary>
    /// Everything that moves. Vehicles are built facing +Z, so an agent only has to point its
    /// transform down the road and the model faces the right way.
    /// </summary>
    public static class VehicleMeshFactory
    {
        public static Mesh BuildVehicle(VehicleKind kind, int seed)
        {
            var rng = new Rng(seed);
            var mb = new MeshBuilder();

            switch (kind)
            {
                case VehicleKind.Van: Van(mb, rng, Palette.Jitter(Palette.Hex("E0E0E0"), rng, 0.1f)); break;
                case VehicleKind.Pickup: Pickup(mb, rng); break;
                case VehicleKind.Bus: Bus(mb, rng, Palette.Hex("E0A046")); break;
                case VehicleKind.Truck: Truck(mb, rng); break;
                case VehicleKind.Tractor: Tractor(mb, rng); break;
                case VehicleKind.Harvester: Harvester(mb, rng); break;
                case VehicleKind.PoliceCar: Car(mb, rng, Palette.Hex("223A6B"), true, Palette.Hex("3A6FD4")); break;
                case VehicleKind.FireEngine: Truck(mb, rng, Palette.Hex("C23B3B"), true); break;
                case VehicleKind.Ambulance: Van(mb, rng, Palette.Hex("F0F4F6"), true); break;
                case VehicleKind.Taxi: Car(mb, rng, Palette.Hex("E8C23A"), false, default(Color), true); break;
                default: Car(mb, rng, rng.Pick(Palette.CarBodies), false, default(Color)); break;
            }

            return mb.ToMesh("Vehicle_" + kind + "_" + seed);
        }

        /// <summary>Four wheels at the corners of a given wheelbase.</summary>
        private static void Wheels(MeshBuilder mb, float halfWidth, float frontZ, float rearZ, float radius)
        {
            Color tyre = Palette.Hex("1E1E22");
            Color hub = Palette.Hex("9A9AA2");

            for (int i = 0; i < 4; i++)
            {
                float x = (i < 2 ? -1f : 1f) * halfWidth;
                float z = (i % 2 == 0 ? rearZ : frontZ);

                mb.PushMatrix();
                mb.Translate(new Vector3(x, radius, z));
                mb.RotateZ(90f);
                mb.AddCylinder(new Vector3(0f, -0.035f, 0f), radius, radius, 0.07f, 8, tyre, true, true, hub);
                mb.PopMatrix();
            }
        }

        private static void Beacon(MeshBuilder mb, Vector3 at, Color color)
        {
            mb.AddBox(at, new Vector3(0.26f, 0.055f, 0.1f), Palette.WithAlpha(color, 1f));
        }

        private static void Car(MeshBuilder mb, Rng rng, Color body, bool beacon, Color beaconColor, bool taxiSign = false)
        {
            float length = rng.Range(0.82f, 0.95f);
            float width = rng.Range(0.38f, 0.44f);
            Color glass = Palette.Hex("2E3A44");

            // Lower body.
            mb.AddGroundedBox(new Vector3(0f, 0.09f, 0f), new Vector3(width, 0.17f, length), body);
            // Cabin, set back and narrower.
            mb.AddGroundedBox(new Vector3(0f, 0.26f, -0.03f), new Vector3(width * 0.88f, 0.15f, length * 0.52f),
                              body, Palette.Shade(body, 0.08f));
            // Glazing.
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.33f, length * 0.2f));
            mb.AddPanel(Vector3.zero, width * 0.8f, 0.13f, glass);
            mb.PopMatrix();
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.33f, -length * 0.27f));
            mb.RotateY(180f);
            mb.AddPanel(Vector3.zero, width * 0.8f, 0.13f, glass);
            mb.PopMatrix();

            // Lights.
            mb.AddBox(new Vector3(width * 0.3f, 0.14f, length * 0.5f), new Vector3(0.1f, 0.05f, 0.02f),
                      Palette.WithAlpha(Palette.Hex("F2EDD0"), 1f));
            mb.AddBox(new Vector3(-width * 0.3f, 0.14f, length * 0.5f), new Vector3(0.1f, 0.05f, 0.02f),
                      Palette.WithAlpha(Palette.Hex("F2EDD0"), 1f));
            mb.AddBox(new Vector3(width * 0.3f, 0.14f, -length * 0.5f), new Vector3(0.1f, 0.05f, 0.02f),
                      Palette.WithAlpha(Palette.Hex("C23B3B"), 1f));
            mb.AddBox(new Vector3(-width * 0.3f, 0.14f, -length * 0.5f), new Vector3(0.1f, 0.05f, 0.02f),
                      Palette.WithAlpha(Palette.Hex("C23B3B"), 1f));

            Wheels(mb, width * 0.5f, length * 0.3f, -length * 0.3f, 0.085f);

            if (beacon) Beacon(mb, new Vector3(0f, 0.42f, -0.03f), beaconColor);
            if (taxiSign) mb.AddBox(new Vector3(0f, 0.42f, -0.03f), new Vector3(0.18f, 0.07f, 0.08f),
                                    Palette.WithAlpha(Palette.Hex("1E1E22"), 1f));
        }

        private static void Van(MeshBuilder mb, Rng rng, Color body, bool ambulance = false)
        {
            float length = rng.Range(1.0f, 1.15f);
            float width = 0.44f;

            mb.AddGroundedBox(new Vector3(0f, 0f, -length * 0.1f), new Vector3(width, 0.42f, length * 0.78f), body);
            mb.AddGroundedBox(new Vector3(0f, 0f, length * 0.36f), new Vector3(width * 0.96f, 0.3f, length * 0.26f), body);

            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.23f, length * 0.49f));
            mb.AddPanel(Vector3.zero, width * 0.8f, 0.14f, Palette.Hex("2E3A44"));
            mb.PopMatrix();

            Wheels(mb, width * 0.5f, length * 0.32f, -length * 0.3f, 0.09f);

            if (ambulance)
            {
                Beacon(mb, new Vector3(0f, 0.44f, length * 0.3f), Palette.Hex("3A6FD4"));
                mb.PushMatrix();
                mb.Translate(new Vector3(width * 0.5f + 0.004f, 0.24f, 0f));
                mb.RotateY(90f);
                mb.AddPanel(Vector3.zero, 0.3f, 0.09f, Palette.Hex("D43A33"));
                mb.AddPanel(new Vector3(0f, 0f, 0.002f), 0.09f, 0.3f, Palette.Hex("D43A33"));
                mb.PopMatrix();
            }
        }

        private static void Pickup(MeshBuilder mb, Rng rng)
        {
            Color body = rng.Pick(Palette.CarBodies);
            float length = 1.0f, width = 0.44f;

            mb.AddGroundedBox(new Vector3(0f, 0.1f, 0f), new Vector3(width, 0.18f, length), body);
            mb.AddGroundedBox(new Vector3(0f, 0.28f, length * 0.16f), new Vector3(width * 0.9f, 0.19f, length * 0.4f), body);
            // Open bed with side walls.
            mb.AddBox(new Vector3(width * 0.46f, 0.33f, -length * 0.22f), new Vector3(0.04f, 0.14f, length * 0.48f), body);
            mb.AddBox(new Vector3(-width * 0.46f, 0.33f, -length * 0.22f), new Vector3(0.04f, 0.14f, length * 0.48f), body);
            mb.AddBox(new Vector3(0f, 0.33f, -length * 0.47f), new Vector3(width, 0.14f, 0.04f), body);

            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.36f, length * 0.36f));
            mb.AddPanel(Vector3.zero, width * 0.78f, 0.13f, Palette.Hex("2E3A44"));
            mb.PopMatrix();

            Wheels(mb, width * 0.5f, length * 0.32f, -length * 0.3f, 0.1f);
        }

        private static void Bus(MeshBuilder mb, Rng rng, Color body)
        {
            float length = 2.1f, width = 0.5f;

            mb.AddGroundedBox(new Vector3(0f, 0.12f, 0f), new Vector3(width, 0.62f, length), body);
            mb.AddBox(new Vector3(0f, 0.76f, 0f), new Vector3(width * 1.01f, 0.06f, length * 1.01f),
                      Palette.Shade(body, 0.2f));

            // Window strip down both sides.
            int windows = 7;
            for (int i = 0; i < windows; i++)
            {
                float z = -length * 0.4f + length * 0.8f * i / (windows - 1);
                mb.PushMatrix();
                mb.Translate(new Vector3(width * 0.5f + 0.004f, 0.52f, z));
                mb.RotateY(90f);
                mb.AddPanel(Vector3.zero, length * 0.09f, 0.22f, Palette.Hex("2E3A44"));
                mb.PopMatrix();
                mb.PushMatrix();
                mb.Translate(new Vector3(-width * 0.5f - 0.004f, 0.52f, z));
                mb.RotateY(270f);
                mb.AddPanel(Vector3.zero, length * 0.09f, 0.22f, Palette.Hex("2E3A44"));
                mb.PopMatrix();
            }

            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.52f, length * 0.5f + 0.004f));
            mb.AddPanel(Vector3.zero, width * 0.86f, 0.26f, Palette.Hex("2E3A44"));
            mb.PopMatrix();

            Wheels(mb, width * 0.5f, length * 0.34f, -length * 0.3f, 0.11f);
        }

        private static void Truck(MeshBuilder mb, Rng rng, Color cabColor = default(Color), bool fireEngine = false)
        {
            Color cab = cabColor.a > 0f ? cabColor : rng.Pick(Palette.CarBodies);
            float width = 0.5f;

            // Cab over the front axle.
            mb.AddGroundedBox(new Vector3(0f, 0.14f, 0.7f), new Vector3(width, 0.56f, 0.6f), cab);
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.54f, 1.0f));
            mb.AddPanel(Vector3.zero, width * 0.84f, 0.2f, Palette.Hex("2E3A44"));
            mb.PopMatrix();

            if (fireEngine)
            {
                // Appliance body with lockers and a ladder on top.
                mb.AddGroundedBox(new Vector3(0f, 0.14f, -0.35f), new Vector3(width, 0.44f, 1.5f), cab);
                for (int i = 0; i < 3; i++)
                {
                    float z = -0.9f + i * 0.55f;
                    mb.PushMatrix();
                    mb.Translate(new Vector3(width * 0.5f + 0.004f, 0.34f, z));
                    mb.RotateY(90f);
                    mb.AddPanel(Vector3.zero, 0.4f, 0.26f, Palette.Shade(cab, 0.28f));
                    mb.PopMatrix();
                }
                mb.AddBox(new Vector3(0f, 0.62f, -0.35f), new Vector3(0.14f, 0.05f, 1.5f), Palette.MetalSteel);
                mb.AddBox(new Vector3(0.12f, 0.62f, -0.35f), new Vector3(0.03f, 0.06f, 1.5f), Palette.MetalSteel);
                mb.AddBox(new Vector3(-0.12f, 0.62f, -0.35f), new Vector3(0.03f, 0.06f, 1.5f), Palette.MetalSteel);
                Beacon(mb, new Vector3(0f, 0.74f, 0.7f), Palette.Hex("E05A4A"));
            }
            else
            {
                // Flatbed with a container.
                mb.AddBox(new Vector3(0f, 0.3f, -0.35f), new Vector3(width, 0.08f, 1.55f), Palette.Hex("3A3A40"));
                Color container = rng.Pick(new[]
                {
                    Palette.Hex("2F6FB5"), Palette.Hex("C23B3B"), Palette.Hex("6FA83F"), Palette.Hex("B5B8BE")
                });
                mb.AddGroundedBox(new Vector3(0f, 0.34f, -0.35f), new Vector3(width * 0.98f, 0.62f, 1.5f), container);
                for (int i = 0; i < 6; i++)
                {
                    float z = -1.05f + i * 0.28f;
                    mb.AddBox(new Vector3(width * 0.5f, 0.65f, z), new Vector3(0.012f, 0.6f, 0.03f),
                              Palette.Shade(container, 0.2f));
                }
            }

            Wheels(mb, width * 0.5f, 0.78f, -0.42f, 0.12f);
            Wheels(mb, width * 0.5f, -0.78f, -1.05f, 0.12f);
        }

        private static void Tractor(MeshBuilder mb, Rng rng)
        {
            Color body = rng.Chance(0.5f) ? Palette.Hex("3A7A3A") : Palette.Hex("C23B3B");

            mb.AddGroundedBox(new Vector3(0f, 0.22f, 0.1f), new Vector3(0.34f, 0.26f, 0.8f), body);
            // Bonnet tapers forward.
            mb.AddGroundedBox(new Vector3(0f, 0.48f, 0.32f), new Vector3(0.28f, 0.16f, 0.36f), body);
            // Cab.
            mb.AddGroundedBox(new Vector3(0f, 0.48f, -0.18f), new Vector3(0.34f, 0.42f, 0.34f),
                              Palette.WithAlpha(Palette.Hex("2E3A44"), 0f), Palette.Shade(body, 0.1f));
            for (int i = 0; i < 4; i++)
            {
                float x = (i < 2 ? -0.17f : 0.17f);
                float z = (i % 2 == 0 ? -0.35f : -0.01f);
                mb.AddBox(new Vector3(x, 0.69f, z), new Vector3(0.03f, 0.42f, 0.03f), Palette.MetalSteel);
            }
            mb.AddBox(new Vector3(0f, 0.92f, -0.18f), new Vector3(0.38f, 0.05f, 0.38f), body);

            // Exhaust stack.
            mb.AddCylinder(new Vector3(0.13f, 0.56f, 0.44f), 0.025f, 0.025f, 0.42f, 6, Palette.Hex("3A3A3A"), true);

            // Big rear wheels, small fronts - the whole silhouette of a tractor.
            Color tyre = Palette.Hex("1E1E22");
            for (int i = 0; i < 2; i++)
            {
                float x = (i == 0 ? -1f : 1f) * 0.24f;
                mb.PushMatrix();
                mb.Translate(new Vector3(x, 0.22f, -0.3f));
                mb.RotateZ(90f);
                mb.AddCylinder(new Vector3(0f, -0.06f, 0f), 0.22f, 0.22f, 0.12f, 9, tyre, true, true, Palette.Hex("C2B048"));
                mb.PopMatrix();

                mb.PushMatrix();
                mb.Translate(new Vector3(x * 0.78f, 0.12f, 0.45f));
                mb.RotateZ(90f);
                mb.AddCylinder(new Vector3(0f, -0.04f, 0f), 0.12f, 0.12f, 0.08f, 8, tyre, true, true, Palette.Hex("C2B048"));
                mb.PopMatrix();
            }
        }

        private static void Harvester(MeshBuilder mb, Rng rng)
        {
            Color body = Palette.Hex("C2A02E");

            mb.AddGroundedBox(new Vector3(0f, 0.3f, -0.1f), new Vector3(0.6f, 0.5f, 1.2f), body);
            mb.AddGroundedBox(new Vector3(0f, 0.8f, 0.25f), new Vector3(0.44f, 0.4f, 0.4f),
                              Palette.WithAlpha(Palette.Hex("2E3A44"), 0f), Palette.Shade(body, 0.1f));

            // Cutting header out front with reel and teeth.
            mb.AddBox(new Vector3(0f, 0.22f, 0.86f), new Vector3(1.3f, 0.2f, 0.3f), Palette.Shade(body, 0.12f));
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.38f, 0.92f));
            mb.RotateZ(90f);
            mb.AddCylinder(new Vector3(0f, -0.6f, 0f), 0.11f, 0.11f, 1.2f, 7, Palette.MetalSteel, false);
            mb.PopMatrix();
            for (int i = 0; i < 13; i++)
            {
                float x = -0.6f + i * 0.1f;
                mb.AddBox(new Vector3(x, 0.14f, 1.0f), new Vector3(0.02f, 0.03f, 0.1f), Palette.MetalSteel);
            }

            // Unloading auger.
            mb.PushMatrix();
            mb.Translate(new Vector3(-0.3f, 0.78f, -0.3f));
            mb.RotateY(-28f);
            mb.AddCylinder(new Vector3(0f, 0f, 0f), 0.07f, 0.07f, 0.9f, 6, Palette.MetalSteel, true);
            mb.PopMatrix();

            Color tyre = Palette.Hex("1E1E22");
            for (int i = 0; i < 2; i++)
            {
                float x = (i == 0 ? -1f : 1f) * 0.32f;
                mb.PushMatrix();
                mb.Translate(new Vector3(x, 0.24f, 0.3f));
                mb.RotateZ(90f);
                mb.AddCylinder(new Vector3(0f, -0.08f, 0f), 0.24f, 0.24f, 0.16f, 9, tyre, true, true, Palette.Hex("9A9AA2"));
                mb.PopMatrix();
                mb.PushMatrix();
                mb.Translate(new Vector3(x * 0.72f, 0.13f, -0.62f));
                mb.RotateZ(90f);
                mb.AddCylinder(new Vector3(0f, -0.05f, 0f), 0.13f, 0.13f, 0.1f, 8, tyre, true, true, Palette.Hex("9A9AA2"));
                mb.PopMatrix();
            }
        }

        // ---- Aircraft ----------------------------------------------------------------------

        public static Mesh BuildAircraft(AircraftKind kind, int seed)
        {
            var rng = new Rng(seed);
            var mb = new MeshBuilder();

            switch (kind)
            {
                case AircraftKind.PropPlane: PropPlane(mb, rng); break;
                case AircraftKind.Helicopter: Helicopter(mb, rng); break;
                case AircraftKind.CropDuster: CropDuster(mb, rng); break;
                default: Airliner(mb, rng); break;
            }

            return mb.ToMesh("Aircraft_" + kind + "_" + seed);
        }

        private static void Airliner(MeshBuilder mb, Rng rng)
        {
            Color body = Palette.Hex("F0F2F4");
            Color accent = rng.Pick(new[] { Palette.Hex("2F6FB5"), Palette.Hex("C23B3B"), Palette.Hex("3FA89B") });
            float length = 7.5f;

            // Fuselage as a tapered tube, nose at +Z.
            mb.PushMatrix();
            mb.RotateX(90f);
            mb.AddCylinder(new Vector3(0f, -length * 0.42f, 0f), 0.42f, 0.46f, length * 0.2f, 10, body, false);
            mb.AddCylinder(new Vector3(0f, -length * 0.22f, 0f), 0.46f, 0.46f, length * 0.48f, 10, body, false);
            mb.AddCylinder(new Vector3(0f, length * 0.26f, 0f), 0.46f, 0.12f, length * 0.2f, 10, body, false);
            mb.PopMatrix();

            // Cockpit glazing and a cheat line down the side.
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.16f, length * 0.42f));
            mb.AddPanel(Vector3.zero, 0.4f, 0.16f, Palette.Hex("2E3A44"));
            mb.PopMatrix();
            mb.AddBox(new Vector3(0f, 0.08f, 0f), new Vector3(0.94f, 0.07f, length * 0.78f), accent);

            // Wings, swept back.
            for (int i = 0; i < 2; i++)
            {
                float sign = i == 0 ? -1f : 1f;
                mb.PushMatrix();
                mb.Translate(new Vector3(sign * 0.4f, -0.08f, -0.2f));
                mb.RotateY(sign * -22f);
                mb.Translate(sign * 1.9f, 0f, 0f);
                mb.AddBox(Vector3.zero, new Vector3(3.8f, 0.1f, 1.25f), body, Palette.Tint(body, 0.06f));
                // Winglet.
                mb.AddBox(new Vector3(sign * 1.9f, 0.22f, -0.1f), new Vector3(0.06f, 0.45f, 0.5f), accent);
                // Engine nacelle slung under the leading edge.
                mb.PushMatrix();
                mb.Translate(new Vector3(sign * -0.5f, -0.26f, 0.3f));
                mb.RotateX(90f);
                mb.AddCylinder(new Vector3(0f, -0.5f, 0f), 0.26f, 0.26f, 1.0f, 9, Palette.MetalSteel, true);
                mb.PopMatrix();
                mb.PopMatrix();
            }

            // Tailplane and fin.
            mb.AddBox(new Vector3(0f, 0.1f, -length * 0.42f), new Vector3(2.2f, 0.08f, 0.7f), body);
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.9f, -length * 0.44f));
            mb.RotateX(-18f);
            mb.AddBox(Vector3.zero, new Vector3(0.08f, 1.5f, 0.9f), accent);
            mb.PopMatrix();

            // Undercarriage.
            mb.AddCylinder(new Vector3(0f, -0.62f, length * 0.3f), 0.05f, 0.05f, 0.3f, 6, Palette.MetalSteel, true);
            mb.AddCylinder(new Vector3(-0.5f, -0.62f, -0.3f), 0.05f, 0.05f, 0.3f, 6, Palette.MetalSteel, true);
            mb.AddCylinder(new Vector3(0.5f, -0.62f, -0.3f), 0.05f, 0.05f, 0.3f, 6, Palette.MetalSteel, true);
        }

        private static void PropPlane(MeshBuilder mb, Rng rng)
        {
            Color body = rng.Pick(new[] { Palette.Hex("E8E8E8"), Palette.Hex("D4A03A"), Palette.Hex("5A8CC2") });

            mb.PushMatrix();
            mb.RotateX(90f);
            mb.AddCylinder(new Vector3(0f, -1.1f, 0f), 0.2f, 0.26f, 0.6f, 8, body, false);
            mb.AddCylinder(new Vector3(0f, -0.5f, 0f), 0.26f, 0.14f, 1.9f, 8, body, false);
            mb.PopMatrix();

            mb.AddBox(new Vector3(0f, 0.12f, 0.3f), new Vector3(3.4f, 0.07f, 0.6f), body);
            mb.AddBox(new Vector3(0f, 0.06f, -1.25f), new Vector3(1.2f, 0.05f, 0.4f), body);
            mb.AddBox(new Vector3(0f, 0.42f, -1.3f), new Vector3(0.05f, 0.65f, 0.45f), body);

            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.05f, 0.72f));
            mb.AddPanel(Vector3.zero, 0.28f, 0.2f, Palette.Hex("2E3A44"));
            mb.PopMatrix();

            // Propeller disc.
            mb.AddCylinder(new Vector3(0f, 0.05f, 1.12f), 0.07f, 0.05f, 0.1f, 6, Palette.Hex("3A3A3A"), true);
            mb.AddBox(new Vector3(0f, 0.05f, 1.18f), new Vector3(0.06f, 1.5f, 0.02f), Palette.Hex("2E2E33"));

            mb.AddCylinder(new Vector3(-0.6f, -0.3f, 0.3f), 0.04f, 0.04f, 0.3f, 6, Palette.MetalSteel, true);
            mb.AddCylinder(new Vector3(0.6f, -0.3f, 0.3f), 0.04f, 0.04f, 0.3f, 6, Palette.MetalSteel, true);
        }

        private static void CropDuster(MeshBuilder mb, Rng rng)
        {
            PropPlane(mb, rng);
            // Spray booms under the wings.
            mb.AddBox(new Vector3(0f, -0.14f, 0.2f), new Vector3(3.0f, 0.03f, 0.05f), Palette.MetalSteel);
            for (int i = 0; i < 9; i++)
            {
                float x = -1.4f + i * 0.35f;
                mb.AddBox(new Vector3(x, -0.2f, 0.2f), new Vector3(0.015f, 0.1f, 0.015f), Palette.MetalSteel);
            }
        }

        private static void Helicopter(MeshBuilder mb, Rng rng)
        {
            Color body = rng.Pick(new[] { Palette.Hex("2E3A44"), Palette.Hex("C23B3B"), Palette.Hex("3FA896") });

            mb.AddFacetedSphere(new Vector3(0f, 0f, 0.3f), new Vector3(0.45f, 0.42f, 0.75f), 3, 8, body);
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.04f, 0.9f));
            mb.AddPanel(Vector3.zero, 0.5f, 0.38f, Palette.Hex("2E3A44"));
            mb.PopMatrix();

            // Tail boom and rotor.
            mb.PushMatrix();
            mb.RotateX(90f);
            mb.AddCylinder(new Vector3(0f, 0.3f, 0.1f), 0.13f, 0.06f, 1.9f, 7, body, false);
            mb.PopMatrix();
            mb.AddBox(new Vector3(0f, 0.3f, -2.0f), new Vector3(0.04f, 0.5f, 0.3f), body);
            mb.AddBox(new Vector3(0.06f, 0.34f, -2.0f), new Vector3(0.02f, 0.8f, 0.05f), Palette.Hex("2E2E33"));

            // Main rotor.
            mb.AddCylinder(new Vector3(0f, 0.42f, 0.2f), 0.07f, 0.06f, 0.2f, 6, Palette.MetalSteel, true);
            for (int i = 0; i < 4; i++)
            {
                mb.PushMatrix();
                mb.Translate(new Vector3(0f, 0.6f, 0.2f));
                mb.RotateY(i * 90f);
                mb.Translate(1.5f, 0f, 0f);
                mb.AddBox(Vector3.zero, new Vector3(3.0f, 0.03f, 0.18f), Palette.Hex("2E2E33"));
                mb.PopMatrix();
            }

            // Skids.
            for (int i = 0; i < 2; i++)
            {
                float x = (i == 0 ? -1f : 1f) * 0.32f;
                mb.AddBox(new Vector3(x, -0.48f, 0.25f), new Vector3(0.04f, 0.04f, 1.3f), Palette.MetalSteel);
                mb.AddBox(new Vector3(x, -0.3f, 0.55f), new Vector3(0.03f, 0.36f, 0.03f), Palette.MetalSteel);
                mb.AddBox(new Vector3(x, -0.3f, -0.05f), new Vector3(0.03f, 0.36f, 0.03f), Palette.MetalSteel);
            }
        }

        // ---- Boats -------------------------------------------------------------------------

        public static Mesh BuildBoat(BoatKind kind, int seed)
        {
            var rng = new Rng(seed);
            var mb = new MeshBuilder();

            float length = kind == BoatKind.Barge ? 3.6f : (kind == BoatKind.Ferry ? 3.0f : 1.8f);
            float width = kind == BoatKind.Barge ? 0.9f : 0.7f;
            Color hull = kind == BoatKind.Barge ? Palette.Hex("3A4A52") : rng.Pick(Palette.CarBodies);

            // Hull: a box with a tapered bow.
            mb.AddGroundedBox(new Vector3(0f, -0.12f, -length * 0.08f), new Vector3(width, 0.34f, length * 0.84f), hull);
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, 0.05f, length * 0.42f));
            mb.AddTriangle(new Vector3(-width * 0.5f, -0.17f, 0f), new Vector3(width * 0.5f, -0.17f, 0f), new Vector3(0f, -0.17f, length * 0.16f), Palette.Shade(hull, 0.3f));
            mb.AddQuad(new Vector3(-width * 0.5f, 0.17f, 0f), new Vector3(0f, 0.17f, length * 0.16f),
                       new Vector3(0f, -0.17f, length * 0.16f), new Vector3(-width * 0.5f, -0.17f, 0f), hull);
            mb.AddQuad(new Vector3(0f, 0.17f, length * 0.16f), new Vector3(width * 0.5f, 0.17f, 0f),
                       new Vector3(width * 0.5f, -0.17f, 0f), new Vector3(0f, -0.17f, length * 0.16f), hull);
            mb.PopMatrix();

            Color deck = Palette.Timber;
            mb.AddBox(new Vector3(0f, 0.06f, -length * 0.08f), new Vector3(width * 0.98f, 0.04f, length * 0.84f), deck);

            switch (kind)
            {
                case BoatKind.Sailboat:
                    mb.AddCylinder(new Vector3(0f, 0.08f, 0.1f), 0.035f, 0.025f, 2.2f, 6, Palette.MetalSteel, true);
                    mb.PushMatrix();
                    mb.Translate(new Vector3(0f, 1.1f, -0.1f));
                    mb.AddTriangle(new Vector3(0.01f, 1.1f, 0.2f), new Vector3(0.01f, -1.0f, 0.2f), new Vector3(0.01f, -1.0f, -0.85f), Palette.Hex("F2F2EE"));
                    mb.AddTriangle(new Vector3(-0.01f, 1.1f, 0.2f), new Vector3(-0.01f, -1.0f, -0.85f), new Vector3(-0.01f, -1.0f, 0.2f), Palette.Hex("E8E8E4"));
                    mb.PopMatrix();
                    break;

                case BoatKind.Barge:
                    for (int i = 0; i < 4; i++)
                    {
                        Color container = rng.Pick(new[] { Palette.Hex("2F6FB5"), Palette.Hex("C23B3B"), Palette.Hex("6FA83F") });
                        mb.AddGroundedBox(new Vector3(0f, 0.08f, -1.1f + i * 0.62f), new Vector3(width * 0.8f, 0.4f, 0.56f), container);
                    }
                    mb.AddGroundedBox(new Vector3(0f, 0.08f, length * 0.32f), new Vector3(width * 0.6f, 0.5f, 0.4f), Palette.Plaster);
                    break;

                case BoatKind.Ferry:
                    mb.AddGroundedBox(new Vector3(0f, 0.08f, 0f), new Vector3(width * 0.9f, 0.5f, length * 0.6f), Palette.Plaster);
                    for (int i = 0; i < 6; i++)
                    {
                        float z = -length * 0.25f + length * 0.5f * i / 5f;
                        mb.PushMatrix();
                        mb.Translate(new Vector3(width * 0.45f + 0.004f, 0.34f, z));
                        mb.RotateY(90f);
                        mb.AddPanel(Vector3.zero, 0.18f, 0.18f, Palette.Hex("2E3A44"));
                        mb.PopMatrix();
                    }
                    mb.AddGroundedBox(new Vector3(0f, 0.58f, length * 0.12f), new Vector3(width * 0.5f, 0.34f, 0.5f), Palette.Plaster);
                    break;

                default:
                    // Fishing boat: wheelhouse aft and a derrick.
                    mb.AddGroundedBox(new Vector3(0f, 0.08f, -length * 0.22f), new Vector3(width * 0.66f, 0.42f, 0.5f), Palette.Plaster);
                    mb.PushMatrix();
                    mb.Translate(new Vector3(0f, 0.3f, -length * 0.22f + 0.26f));
                    mb.AddPanel(Vector3.zero, width * 0.5f, 0.18f, Palette.Hex("2E3A44"));
                    mb.PopMatrix();
                    mb.AddCylinder(new Vector3(0f, 0.5f, -length * 0.22f), 0.03f, 0.025f, 0.9f, 6, Palette.Timber, true);
                    mb.PushMatrix();
                    mb.Translate(new Vector3(0f, 1.2f, -length * 0.22f));
                    mb.RotateZ(34f);
                    mb.AddBox(new Vector3(0f, 0.5f, 0f), new Vector3(0.04f, 1.0f, 0.04f), Palette.Timber);
                    mb.PopMatrix();
                    break;
            }

            return mb.ToMesh("Boat_" + kind + "_" + seed);
        }
    }
}
