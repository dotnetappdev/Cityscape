using UnityEngine;
using Cityscape.Util;

namespace Cityscape.Meshes
{
    public enum CitizenRole
    {
        Resident = 0,
        Worker,
        Farmer,
        Child,
        Officer,
        Firefighter,
        Medic,
        Shopper,
        Student
    }

    public enum AnimalKind
    {
        Cow = 0,
        Sheep,
        Pig,
        Chicken,
        Horse
    }

    /// <summary>
    /// People and livestock. Citizens are built facing +Z and standing on y=0, with the legs as
    /// a separate sub-mesh region the agent script can swing - at city-builder zoom a bob and a
    /// leg swing is all the walk cycle anyone can see.
    /// </summary>
    public static class CitizenMeshFactory
    {
        /// <summary>Overall height in world units. A citizen is deliberately small against a house.</summary>
        public const float AdultHeight = 0.34f;
        public const float ChildHeight = 0.22f;

        public static Mesh BuildCitizen(CitizenRole role, int seed)
        {
            var rng = new Rng(seed);
            var mb = new MeshBuilder();

            bool child = role == CitizenRole.Child || role == CitizenRole.Student && rng.Chance(0.4f);
            float height = child ? ChildHeight : AdultHeight;
            float scale = height / AdultHeight;

            Color skin = rng.Pick(Palette.SkinTones);
            Color hair = rng.Pick(Palette.HairTones);
            Color top = TopColorFor(role, rng);
            Color legs = rng.Pick(Palette.ClothingLegs);

            float legH = 0.13f * scale;
            float bodyH = 0.13f * scale;
            float headR = 0.042f * scale;
            float shoulder = 0.055f * scale;

            // Legs.
            mb.AddBox(new Vector3(-0.022f * scale, legH * 0.5f, 0f), new Vector3(0.034f * scale, legH, 0.034f * scale), legs);
            mb.AddBox(new Vector3(0.022f * scale, legH * 0.5f, 0f), new Vector3(0.034f * scale, legH, 0.034f * scale), legs);

            // Torso, slightly tapered by using two stacked boxes.
            mb.AddBox(new Vector3(0f, legH + bodyH * 0.45f, 0f), new Vector3(shoulder * 1.5f, bodyH * 0.9f, 0.046f * scale), top);
            mb.AddBox(new Vector3(0f, legH + bodyH * 0.92f, 0f), new Vector3(shoulder * 1.7f, bodyH * 0.22f, 0.05f * scale),
                      Palette.Shade(top, 0.06f));

            // Arms.
            float armY = legH + bodyH * 0.55f;
            mb.AddBox(new Vector3(-shoulder, armY, 0f), new Vector3(0.026f * scale, bodyH * 0.8f, 0.026f * scale), top);
            mb.AddBox(new Vector3(shoulder, armY, 0f), new Vector3(0.026f * scale, bodyH * 0.8f, 0.026f * scale), top);
            // Hands.
            mb.AddBox(new Vector3(-shoulder, armY - bodyH * 0.45f, 0f), new Vector3(0.028f * scale, 0.028f * scale, 0.028f * scale), skin);
            mb.AddBox(new Vector3(shoulder, armY - bodyH * 0.45f, 0f), new Vector3(0.028f * scale, 0.028f * scale, 0.028f * scale), skin);

            // Head.
            float headY = legH + bodyH + headR;
            mb.AddFacetedSphere(new Vector3(0f, headY, 0f), Vector3.one * headR, 3, 6, skin);
            // Hair cap, swept slightly back.
            mb.AddFacetedSphere(new Vector3(0f, headY + headR * 0.26f, -headR * 0.12f),
                                new Vector3(headR * 1.04f, headR * 0.78f, headR * 1.04f), 2, 6, hair);

            AddRoleDetail(mb, role, rng, new Vector3(0f, headY, 0f), headR, scale, top);

            return mb.ToMesh("Citizen_" + role + "_" + seed);
        }

        private static Color TopColorFor(CitizenRole role, Rng rng)
        {
            switch (role)
            {
                case CitizenRole.Officer: return Palette.Hex("27406B");
                case CitizenRole.Firefighter: return Palette.Hex("B53A2E");
                case CitizenRole.Medic: return Palette.Hex("2E8C7A");
                case CitizenRole.Farmer: return rng.Chance(0.5f) ? Palette.Hex("6B7A3F") : Palette.Hex("8C6239");
                case CitizenRole.Worker: return rng.Chance(0.5f) ? Palette.Hex("D4902E") : Palette.Hex("4A5A6B");
                default: return rng.Pick(Palette.ClothingTops);
            }
        }

        /// <summary>Hats and high-vis - the only way to tell roles apart at this size.</summary>
        private static void AddRoleDetail(MeshBuilder mb, CitizenRole role, Rng rng, Vector3 head, float headR, float scale, Color top)
        {
            switch (role)
            {
                case CitizenRole.Farmer:
                    // Wide straw hat.
                    mb.AddCylinder(head + new Vector3(0f, headR * 0.7f, 0f), headR * 1.9f, headR * 1.9f, 0.006f * scale, 8,
                                   Palette.Hex("C2A765"), true);
                    mb.AddCylinder(head + new Vector3(0f, headR * 0.72f, 0f), headR * 0.9f, headR * 0.75f, headR * 0.8f, 8,
                                   Palette.Hex("B59A5A"), true);
                    break;

                case CitizenRole.Worker:
                    // Hard hat.
                    mb.AddFacetedSphere(head + new Vector3(0f, headR * 0.3f, 0f),
                                        new Vector3(headR * 1.15f, headR * 0.95f, headR * 1.15f), 2, 7,
                                        Palette.Hex("E8B23A"));
                    mb.AddCylinder(head + new Vector3(0f, headR * 0.22f, 0f), headR * 1.35f, headR * 1.35f, 0.005f * scale, 8,
                                   Palette.Hex("D4A02E"), true);
                    // High-vis band.
                    mb.AddBox(head + new Vector3(0f, -headR * 2.2f, 0f),
                              new Vector3(headR * 2.4f, headR * 0.5f, headR * 1.3f), Palette.Hex("D8E84A"));
                    break;

                case CitizenRole.Officer:
                    mb.AddCylinder(head + new Vector3(0f, headR * 0.6f, 0f), headR * 1.2f, headR * 1.05f, headR * 0.5f, 8,
                                   Palette.Hex("1E3052"), true);
                    mb.AddCylinder(head + new Vector3(0f, headR * 0.58f, 0f), headR * 1.5f, headR * 1.5f, 0.005f * scale, 8,
                                   Palette.Hex("151F33"), true);
                    break;

                case CitizenRole.Firefighter:
                    mb.AddFacetedSphere(head + new Vector3(0f, headR * 0.34f, 0f),
                                        new Vector3(headR * 1.2f, headR * 1.0f, headR * 1.2f), 2, 7, Palette.Hex("E0C54A"));
                    mb.AddBox(head + new Vector3(0f, headR * 0.1f, -headR * 1.2f),
                              new Vector3(headR * 1.6f, 0.006f * scale, headR * 0.9f), Palette.Hex("E0C54A"));
                    break;

                case CitizenRole.Medic:
                    mb.AddBox(head + new Vector3(0f, -headR * 2.1f, headR * 0.6f),
                              new Vector3(headR * 0.9f, headR * 0.26f, 0.004f * scale), Palette.Hex("F2F6F8"));
                    break;

                case CitizenRole.Student:
                    // Backpack.
                    mb.AddBox(head + new Vector3(0f, -headR * 2.4f, -headR * 0.9f),
                              new Vector3(headR * 1.5f, headR * 1.8f, headR * 0.6f),
                              Palette.Jitter(Palette.Hex("3A5A9E"), rng, 0.1f));
                    break;

                case CitizenRole.Shopper:
                    // Shopping bag in one hand.
                    mb.AddBox(head + new Vector3(headR * 1.5f, -headR * 2.9f, 0f),
                              new Vector3(headR * 0.7f, headR * 0.9f, headR * 0.45f),
                              Palette.Jitter(Palette.Hex("D8D2C2"), rng, 0.08f));
                    break;
            }
        }

        // ---- Livestock ----------------------------------------------------------------------

        public static Mesh BuildAnimal(AnimalKind kind, int seed)
        {
            var rng = new Rng(seed);
            var mb = new MeshBuilder();

            switch (kind)
            {
                case AnimalKind.Sheep: Sheep(mb, rng); break;
                case AnimalKind.Pig: Pig(mb, rng); break;
                case AnimalKind.Chicken: Chicken(mb, rng); break;
                case AnimalKind.Horse: Quadruped(mb, rng, 0.52f, 0.3f, Palette.Jitter(Palette.Hex("6B4A2E"), rng, 0.1f), true, false); break;
                default: Cow(mb, rng); break;
            }

            return mb.ToMesh("Animal_" + kind + "_" + seed);
        }

        /// <summary>Shared body plan: barrel, four legs, neck and head. Facing +Z.</summary>
        private static void Quadruped(MeshBuilder mb, Rng rng, float length, float height, Color coat, bool longLegs, bool woolly, Color? patchColor = null)
        {
            float bodyH = height * 0.45f;
            float legH = height - bodyH * 0.5f;
            float bodyY = legH + bodyH * 0.1f;
            float width = length * 0.42f;

            if (woolly)
                mb.AddFacetedSphere(new Vector3(0f, bodyY, 0f), new Vector3(width * 0.6f, bodyH * 0.72f, length * 0.46f),
                                    3, 7, coat, height * 0.035f, rng);
            else
                mb.AddBox(new Vector3(0f, bodyY, 0f), new Vector3(width, bodyH, length * 0.86f), coat);

            // Patches, which is what makes a cow look like a cow.
            if (patchColor.HasValue)
            {
                for (int i = 0; i < 3; i++)
                {
                    Vector3 p = new Vector3(rng.Bell() * width * 0.5f, bodyY + rng.Bell() * bodyH * 0.3f,
                                            rng.Bell() * length * 0.3f);
                    mb.AddFacetedSphere(p, Vector3.one * rng.Range(height * 0.1f, height * 0.18f), 2, 5, patchColor.Value);
                }
            }

            // Legs.
            float legR = height * 0.045f;
            for (int i = 0; i < 4; i++)
            {
                float x = (i < 2 ? -1f : 1f) * width * 0.35f;
                float z = (i % 2 == 0 ? -1f : 1f) * length * 0.3f;
                mb.AddBox(new Vector3(x, legH * 0.5f, z), new Vector3(legR * 2f, legH, legR * 2f),
                          longLegs ? Palette.Shade(coat, 0.15f) : coat);
                // Hoof.
                mb.AddBox(new Vector3(x, legR, z), new Vector3(legR * 2.3f, legR * 1.4f, legR * 2.3f), Palette.Hex("2E2A28"));
            }

            // Neck and head.
            Vector3 headPos = new Vector3(0f, bodyY + bodyH * 0.35f, length * 0.46f);
            mb.PushMatrix();
            mb.Translate(new Vector3(0f, bodyY, length * 0.38f));
            mb.RotateX(-28f);
            mb.AddBox(new Vector3(0f, height * 0.1f, 0f), new Vector3(width * 0.5f, height * 0.26f, width * 0.5f), coat);
            mb.PopMatrix();

            mb.AddBox(headPos, new Vector3(width * 0.46f, height * 0.2f, length * 0.2f), coat);
            mb.AddBox(headPos + new Vector3(0f, -height * 0.02f, length * 0.1f),
                      new Vector3(width * 0.3f, height * 0.11f, length * 0.08f), Palette.Jitter(Palette.Hex("D9A0A0"), rng, 0.08f));

            // Ears.
            mb.AddBox(headPos + new Vector3(width * 0.26f, height * 0.08f, 0f), new Vector3(width * 0.16f, height * 0.04f, length * 0.07f), coat);
            mb.AddBox(headPos + new Vector3(-width * 0.26f, height * 0.08f, 0f), new Vector3(width * 0.16f, height * 0.04f, length * 0.07f), coat);

            // Eyes.
            mb.AddBox(headPos + new Vector3(width * 0.16f, height * 0.04f, length * 0.095f), Vector3.one * height * 0.025f, Palette.Hex("1A1A1A"));
            mb.AddBox(headPos + new Vector3(-width * 0.16f, height * 0.04f, length * 0.095f), Vector3.one * height * 0.025f, Palette.Hex("1A1A1A"));

            // Tail.
            mb.AddBox(new Vector3(0f, bodyY + bodyH * 0.2f, -length * 0.46f), new Vector3(height * 0.03f, height * 0.3f, height * 0.03f),
                      Palette.Shade(coat, 0.2f));
        }

        private static void Cow(MeshBuilder mb, Rng rng)
        {
            Color coat = rng.Chance(0.6f) ? Palette.Hex("F0EDE6") : Palette.Hex("6B4A33");
            Color patch = coat.r > 0.7f ? Palette.Hex("2E2A28") : Palette.Hex("F0EDE6");
            Quadruped(mb, rng, 0.5f, 0.26f, coat, false, false, patch);

            // Horns.
            Vector3 head = new Vector3(0f, 0.26f * 0.45f * 0.1f + 0.26f * 0.77f + 0.26f * 0.16f, 0.5f * 0.46f);
            mb.AddBox(head + new Vector3(0.05f, 0.04f, 0f), new Vector3(0.05f, 0.016f, 0.016f), Palette.Hex("D8CFB0"));
            mb.AddBox(head + new Vector3(-0.05f, 0.04f, 0f), new Vector3(0.05f, 0.016f, 0.016f), Palette.Hex("D8CFB0"));
        }

        private static void Sheep(MeshBuilder mb, Rng rng)
        {
            Quadruped(mb, rng, 0.34f, 0.2f, Palette.Jitter(Palette.Hex("EDEAE2"), rng, 0.04f), false, true);
            // Dark face, which is the whole look of a sheep.
            Vector3 head = new Vector3(0f, 0.2f * 0.52f, 0.34f * 0.46f);
            mb.AddBox(head, new Vector3(0.06f, 0.05f, 0.07f), Palette.Hex("3A3630"));
        }

        private static void Pig(MeshBuilder mb, Rng rng)
        {
            Quadruped(mb, rng, 0.3f, 0.16f, Palette.Jitter(Palette.Hex("E0A8A0"), rng, 0.07f), false, false);
        }

        private static void Chicken(MeshBuilder mb, Rng rng)
        {
            Color body = rng.Chance(0.5f) ? Palette.Hex("F0EDE6") : Palette.Hex("8C6239");

            mb.AddFacetedSphere(new Vector3(0f, 0.075f, 0f), new Vector3(0.05f, 0.05f, 0.07f), 2, 6, body);
            mb.AddFacetedSphere(new Vector3(0f, 0.13f, 0.04f), Vector3.one * 0.03f, 2, 5, body);
            mb.AddBox(new Vector3(0f, 0.13f, 0.068f), new Vector3(0.012f, 0.012f, 0.022f), Palette.Hex("E0A030"));
            mb.AddBox(new Vector3(0f, 0.155f, 0.035f), new Vector3(0.012f, 0.022f, 0.025f), Palette.Hex("C23B3B"));
            mb.AddBox(new Vector3(-0.016f, 0.025f, 0f), new Vector3(0.008f, 0.05f, 0.008f), Palette.Hex("E0A030"));
            mb.AddBox(new Vector3(0.016f, 0.025f, 0f), new Vector3(0.008f, 0.05f, 0.008f), Palette.Hex("E0A030"));
            mb.AddBox(new Vector3(0f, 0.09f, -0.06f), new Vector3(0.01f, 0.045f, 0.03f), Palette.Shade(body, 0.2f));
        }
    }
}
