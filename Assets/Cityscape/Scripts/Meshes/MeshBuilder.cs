using System.Collections.Generic;
using UnityEngine;
using Cityscape.Util;

namespace Cityscape.Meshes
{
    /// <summary>
    /// The workhorse behind every visible object in the game. There are no imported models:
    /// terrain, houses, tractors, onions, aeroplanes and citizens are all assembled from these
    /// primitives and handed to Unity as a <see cref="Mesh"/> with colours baked into the
    /// vertices.
    ///
    /// Two deliberate choices:
    ///  - Triangles never share vertices, so every face is flat-shaded. That hard faceting is
    ///    the low-poly look; smooth normals would wash it out.
    ///  - There is a transform stack, so a factory can build a chimney in local space and
    ///    stamp it onto a roof without doing the matrix maths by hand.
    /// </summary>
    public sealed class MeshBuilder
    {
        private readonly List<Vector3> _verts = new List<Vector3>(512);
        private readonly List<Vector3> _normals = new List<Vector3>(512);
        private readonly List<Color> _colors = new List<Color>(512);
        private readonly List<int> _tris = new List<int>(768);

        private Matrix4x4 _matrix = Matrix4x4.identity;
        private readonly Stack<Matrix4x4> _matrixStack = new Stack<Matrix4x4>();

        /// <summary>
        /// Bakes a directional shade into vertex colours so faces read as separate planes even
        /// under flat ambient light. Switched off for terrain, which is lit properly.
        /// </summary>
        public bool FaceShading = true;

        /// <summary>Strength of that baked shade.</summary>
        public float FaceShadingStrength = 0.22f;

        public int VertexCount { get { return _verts.Count; } }
        public int TriangleCount { get { return _tris.Count / 3; } }

        public void Clear()
        {
            _verts.Clear();
            _normals.Clear();
            _colors.Clear();
            _tris.Clear();
            _matrix = Matrix4x4.identity;
            _matrixStack.Clear();
        }

        // ---- Transform stack -----------------------------------------------------------

        public void PushMatrix()
        {
            _matrixStack.Push(_matrix);
        }

        public void PopMatrix()
        {
            if (_matrixStack.Count > 0) _matrix = _matrixStack.Pop();
        }

        public void LoadIdentity()
        {
            _matrix = Matrix4x4.identity;
        }

        public void Translate(Vector3 t)
        {
            _matrix *= Matrix4x4.Translate(t);
        }

        public void Translate(float x, float y, float z)
        {
            Translate(new Vector3(x, y, z));
        }

        public void RotateY(float degrees)
        {
            _matrix *= Matrix4x4.Rotate(Quaternion.Euler(0f, degrees, 0f));
        }

        public void RotateX(float degrees)
        {
            _matrix *= Matrix4x4.Rotate(Quaternion.Euler(degrees, 0f, 0f));
        }

        public void RotateZ(float degrees)
        {
            _matrix *= Matrix4x4.Rotate(Quaternion.Euler(0f, 0f, degrees));
        }

        public void Scale(Vector3 s)
        {
            _matrix *= Matrix4x4.Scale(s);
        }

        public void Scale(float s)
        {
            Scale(new Vector3(s, s, s));
        }

        // ---- Primitives ----------------------------------------------------------------

        /// <summary>One flat-shaded triangle, wound counter-clockwise when seen from the front.</summary>
        public void AddTriangle(Vector3 a, Vector3 b, Vector3 c, Color color)
        {
            a = _matrix.MultiplyPoint3x4(a);
            b = _matrix.MultiplyPoint3x4(b);
            c = _matrix.MultiplyPoint3x4(c);

            Vector3 n = Vector3.Cross(b - a, c - a);
            float len = n.magnitude;
            n = len > 1e-6f ? n / len : Vector3.up;

            Color shaded = ToRenderSpace(ApplyFaceShading(color, n));

            int baseIndex = _verts.Count;
            _verts.Add(a); _verts.Add(b); _verts.Add(c);
            _normals.Add(n); _normals.Add(n); _normals.Add(n);
            _colors.Add(shaded); _colors.Add(shaded); _colors.Add(shaded);
            _tris.Add(baseIndex); _tris.Add(baseIndex + 1); _tris.Add(baseIndex + 2);
        }

        /// <summary>A quad as two triangles. Corners in order around the perimeter.</summary>
        public void AddQuad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color color)
        {
            AddTriangle(a, b, c, color);
            AddTriangle(a, c, d, color);
        }

        /// <summary>
        /// Axis-aligned box from its centre. The separate roof colour is what makes buildings
        /// read: walls one colour, top another.
        /// </summary>
        public void AddBox(Vector3 center, Vector3 size, Color wallColor, Color? topColor = null, Color? bottomColor = null)
        {
            Vector3 h = size * 0.5f;
            Vector3 p000 = center + new Vector3(-h.x, -h.y, -h.z);
            Vector3 p100 = center + new Vector3(h.x, -h.y, -h.z);
            Vector3 p101 = center + new Vector3(h.x, -h.y, h.z);
            Vector3 p001 = center + new Vector3(-h.x, -h.y, h.z);
            Vector3 p010 = center + new Vector3(-h.x, h.y, -h.z);
            Vector3 p110 = center + new Vector3(h.x, h.y, -h.z);
            Vector3 p111 = center + new Vector3(h.x, h.y, h.z);
            Vector3 p011 = center + new Vector3(-h.x, h.y, h.z);

            Color top = topColor ?? Palette.Tint(wallColor, 0.08f);
            Color bottom = bottomColor ?? Palette.Shade(wallColor, 0.35f);

            AddQuad(p011, p111, p110, p010, top);      // +Y
            AddQuad(p000, p100, p101, p001, bottom);   // -Y
            AddQuad(p001, p101, p111, p011, wallColor); // +Z
            AddQuad(p100, p000, p010, p110, wallColor); // -Z
            AddQuad(p101, p100, p110, p111, wallColor); // +X
            AddQuad(p000, p001, p011, p010, wallColor); // -X
        }

        /// <summary>Box described by its own corners, which suits terrain and wall segments.</summary>
        public void AddBoxMinMax(Vector3 min, Vector3 max, Color wallColor, Color? topColor = null)
        {
            Vector3 center = (min + max) * 0.5f;
            Vector3 size = max - min;
            AddBox(center, size, wallColor, topColor);
        }

        /// <summary>
        /// A box with no bottom face. Most buildings sit on the ground, so the underside is
        /// never seen and skipping it saves two triangles per building across thousands.
        /// </summary>
        public void AddGroundedBox(Vector3 baseCenter, Vector3 size, Color wallColor, Color? topColor = null)
        {
            Vector3 h = size * 0.5f;
            Vector3 c = baseCenter + new Vector3(0f, h.y, 0f);
            Vector3 p010 = c + new Vector3(-h.x, h.y, -h.z);
            Vector3 p110 = c + new Vector3(h.x, h.y, -h.z);
            Vector3 p111 = c + new Vector3(h.x, h.y, h.z);
            Vector3 p011 = c + new Vector3(-h.x, h.y, h.z);
            Vector3 p000 = c + new Vector3(-h.x, -h.y, -h.z);
            Vector3 p100 = c + new Vector3(h.x, -h.y, -h.z);
            Vector3 p101 = c + new Vector3(h.x, -h.y, h.z);
            Vector3 p001 = c + new Vector3(-h.x, -h.y, h.z);

            Color top = topColor ?? Palette.Tint(wallColor, 0.08f);
            AddQuad(p011, p111, p110, p010, top);
            AddQuad(p001, p101, p111, p011, wallColor);
            AddQuad(p100, p000, p010, p110, wallColor);
            AddQuad(p101, p100, p110, p111, wallColor);
            AddQuad(p000, p001, p011, p010, wallColor);
        }

        /// <summary>
        /// Classic gable roof: two sloping faces and two triangular ends. Ridge runs along Z
        /// when <paramref name="ridgeAlongZ"/> is true.
        /// </summary>
        public void AddGableRoof(Vector3 baseCenter, Vector3 footprint, float height, Color color, bool ridgeAlongZ = true, float overhang = 0.08f)
        {
            float hx = footprint.x * 0.5f + overhang;
            float hz = footprint.z * 0.5f + overhang;
            Vector3 c = baseCenter;

            if (ridgeAlongZ)
            {
                Vector3 ridgeA = c + new Vector3(0f, height, -hz);
                Vector3 ridgeB = c + new Vector3(0f, height, hz);
                Vector3 eaveNX0 = c + new Vector3(-hx, 0f, -hz);
                Vector3 eaveNX1 = c + new Vector3(-hx, 0f, hz);
                Vector3 eavePX0 = c + new Vector3(hx, 0f, -hz);
                Vector3 eavePX1 = c + new Vector3(hx, 0f, hz);

                AddQuad(eavePX1, eavePX0, ridgeA, ridgeB, color);
                AddQuad(eaveNX0, eaveNX1, ridgeB, ridgeA, Palette.Shade(color, 0.12f));
                AddTriangle(eaveNX0, ridgeA, eavePX0, Palette.Shade(color, 0.2f));
                AddTriangle(eavePX1, ridgeB, eaveNX1, Palette.Shade(color, 0.2f));
            }
            else
            {
                Vector3 ridgeA = c + new Vector3(-hx, height, 0f);
                Vector3 ridgeB = c + new Vector3(hx, height, 0f);
                Vector3 eaveNZ0 = c + new Vector3(-hx, 0f, -hz);
                Vector3 eaveNZ1 = c + new Vector3(hx, 0f, -hz);
                Vector3 eavePZ0 = c + new Vector3(-hx, 0f, hz);
                Vector3 eavePZ1 = c + new Vector3(hx, 0f, hz);

                AddQuad(eavePZ0, eavePZ1, ridgeB, ridgeA, color);
                AddQuad(eaveNZ1, eaveNZ0, ridgeA, ridgeB, Palette.Shade(color, 0.12f));
                AddTriangle(eaveNZ0, eavePZ0, ridgeA, Palette.Shade(color, 0.2f));
                AddTriangle(eavePZ1, eaveNZ1, ridgeB, Palette.Shade(color, 0.2f));
            }
        }

        /// <summary>Hipped roof - all four sides slope to a short ridge. Reads as "civic" or "suburban".</summary>
        public void AddHipRoof(Vector3 baseCenter, Vector3 footprint, float height, Color color, float ridgeFraction = 0.4f, float overhang = 0.08f)
        {
            float hx = footprint.x * 0.5f + overhang;
            float hz = footprint.z * 0.5f + overhang;
            float rx = hx * Mathf.Clamp01(ridgeFraction);
            Vector3 c = baseCenter;

            Vector3 e0 = c + new Vector3(-hx, 0f, -hz);
            Vector3 e1 = c + new Vector3(hx, 0f, -hz);
            Vector3 e2 = c + new Vector3(hx, 0f, hz);
            Vector3 e3 = c + new Vector3(-hx, 0f, hz);
            Vector3 r0 = c + new Vector3(-rx, height, 0f);
            Vector3 r1 = c + new Vector3(rx, height, 0f);

            AddQuad(e3, e2, r1, r0, color);                          // +Z slope
            AddQuad(e1, e0, r0, r1, Palette.Shade(color, 0.12f));    // -Z slope
            AddTriangle(e2, e1, r1, Palette.Shade(color, 0.06f));    // +X hip
            AddTriangle(e0, e3, r0, Palette.Shade(color, 0.2f));     // -X hip
        }

        /// <summary>Pyramid roof / spire. Used for churches, town halls and farm silos.</summary>
        public void AddPyramid(Vector3 baseCenter, Vector3 footprint, float height, Color color)
        {
            float hx = footprint.x * 0.5f;
            float hz = footprint.z * 0.5f;
            Vector3 apex = baseCenter + new Vector3(0f, height, 0f);
            Vector3 e0 = baseCenter + new Vector3(-hx, 0f, -hz);
            Vector3 e1 = baseCenter + new Vector3(hx, 0f, -hz);
            Vector3 e2 = baseCenter + new Vector3(hx, 0f, hz);
            Vector3 e3 = baseCenter + new Vector3(-hx, 0f, hz);

            AddTriangle(e1, e0, apex, Palette.Shade(color, 0.12f));
            AddTriangle(e2, e1, apex, Palette.Shade(color, 0.04f));
            AddTriangle(e3, e2, apex, color);
            AddTriangle(e0, e3, apex, Palette.Shade(color, 0.2f));
        }

        /// <summary>
        /// Prism/cylinder with a chosen number of sides. Six or eight sides is plenty at this
        /// scale and keeps silos, water towers and tree trunks cheap.
        /// </summary>
        public void AddCylinder(Vector3 baseCenter, float radiusBottom, float radiusTop, float height, int sides, Color color, bool capTop = true, bool capBottom = false, Color? topColor = null)
        {
            sides = Mathf.Max(3, sides);
            float step = Mathf.PI * 2f / sides;
            Vector3 topCenter = baseCenter + new Vector3(0f, height, 0f);

            for (int i = 0; i < sides; i++)
            {
                float a0 = i * step;
                float a1 = (i + 1) * step;
                Vector3 b0 = baseCenter + new Vector3(Mathf.Cos(a0) * radiusBottom, 0f, Mathf.Sin(a0) * radiusBottom);
                Vector3 b1 = baseCenter + new Vector3(Mathf.Cos(a1) * radiusBottom, 0f, Mathf.Sin(a1) * radiusBottom);
                Vector3 t0 = topCenter + new Vector3(Mathf.Cos(a0) * radiusTop, 0f, Mathf.Sin(a0) * radiusTop);
                Vector3 t1 = topCenter + new Vector3(Mathf.Cos(a1) * radiusTop, 0f, Mathf.Sin(a1) * radiusTop);

                // A touch of per-side shade gives curvature without smooth normals.
                float facing = 0.5f + 0.5f * Mathf.Cos(a0 + step * 0.5f - Mathf.PI * 0.25f);
                Color side = Palette.Shade(color, (1f - facing) * 0.18f);

                if (radiusTop > 0.0001f) AddQuad(b0, b1, t1, t0, side);
                else AddTriangle(b0, b1, topCenter, side);
            }

            if (capTop && radiusTop > 0.0001f)
            {
                Color cap = topColor ?? Palette.Tint(color, 0.1f);
                for (int i = 0; i < sides; i++)
                {
                    float a0 = i * step, a1 = (i + 1) * step;
                    Vector3 t0 = topCenter + new Vector3(Mathf.Cos(a0) * radiusTop, 0f, Mathf.Sin(a0) * radiusTop);
                    Vector3 t1 = topCenter + new Vector3(Mathf.Cos(a1) * radiusTop, 0f, Mathf.Sin(a1) * radiusTop);
                    AddTriangle(topCenter, t0, t1, cap);
                }
            }

            if (capBottom)
            {
                Color cap = Palette.Shade(color, 0.3f);
                for (int i = 0; i < sides; i++)
                {
                    float a0 = i * step, a1 = (i + 1) * step;
                    Vector3 b0 = baseCenter + new Vector3(Mathf.Cos(a0) * radiusBottom, 0f, Mathf.Sin(a0) * radiusBottom);
                    Vector3 b1 = baseCenter + new Vector3(Mathf.Cos(a1) * radiusBottom, 0f, Mathf.Sin(a1) * radiusBottom);
                    AddTriangle(baseCenter, b1, b0, cap);
                }
            }
        }

        /// <summary>Cone - pine canopies, spires, traffic cones.</summary>
        public void AddCone(Vector3 baseCenter, float radius, float height, int sides, Color color)
        {
            AddCylinder(baseCenter, radius, 0f, height, sides, color, false, true);
        }

        /// <summary>
        /// Faceted blob used for tree canopies, bushes and crop foliage. Low segment counts on
        /// purpose - it should look carved, not smooth.
        /// </summary>
        public void AddFacetedSphere(Vector3 center, Vector3 radii, int rings, int segments, Color color, float jitter = 0f, Rng rng = null)
        {
            rings = Mathf.Max(2, rings);
            segments = Mathf.Max(3, segments);

            for (int r = 0; r < rings; r++)
            {
                float phi0 = Mathf.PI * r / rings;
                float phi1 = Mathf.PI * (r + 1) / rings;

                for (int s = 0; s < segments; s++)
                {
                    float th0 = Mathf.PI * 2f * s / segments;
                    float th1 = Mathf.PI * 2f * (s + 1) / segments;

                    Vector3 a = SpherePoint(center, radii, phi0, th0, jitter, rng);
                    Vector3 b = SpherePoint(center, radii, phi1, th0, jitter, rng);
                    Vector3 c = SpherePoint(center, radii, phi1, th1, jitter, rng);
                    Vector3 d = SpherePoint(center, radii, phi0, th1, jitter, rng);

                    // Top-lit shading: faces pointing up catch more light.
                    float up = Mathf.Cos((phi0 + phi1) * 0.5f);
                    Color shaded = up > 0f
                        ? Palette.Tint(color, up * 0.14f)
                        : Palette.Shade(color, -up * 0.3f);

                    if (r == 0) AddTriangle(a, c, d, shaded);
                    else if (r == rings - 1) AddTriangle(a, b, c, shaded);
                    else AddQuad(a, b, c, d, shaded);
                }
            }
        }

        private static Vector3 SpherePoint(Vector3 center, Vector3 radii, float phi, float theta, float jitter, Rng rng)
        {
            float sp = Mathf.Sin(phi);
            Vector3 dir = new Vector3(sp * Mathf.Cos(theta), Mathf.Cos(phi), sp * Mathf.Sin(theta));
            Vector3 p = center + Vector3.Scale(dir, radii);
            if (jitter > 0f && rng != null)
                p += new Vector3(rng.Bell(), rng.Bell(), rng.Bell()) * jitter;
            return p;
        }

        /// <summary>
        /// A flat horizontal quad - road surfaces, field soil, car parks. Slightly raised off
        /// the terrain by the caller to avoid z-fighting.
        /// </summary>
        public void AddFlatQuad(Vector3 center, float sizeX, float sizeZ, Color color)
        {
            float hx = sizeX * 0.5f, hz = sizeZ * 0.5f;
            AddQuad(
                center + new Vector3(-hx, 0f, hz),
                center + new Vector3(hx, 0f, hz),
                center + new Vector3(hx, 0f, -hz),
                center + new Vector3(-hx, 0f, -hz),
                color);
        }

        /// <summary>A vertical quad facing +Z - windows, signs, doors.</summary>
        public void AddPanel(Vector3 center, float width, float height, Color color)
        {
            float hw = width * 0.5f, hh = height * 0.5f;
            AddQuad(
                center + new Vector3(-hw, -hh, 0f),
                center + new Vector3(hw, -hh, 0f),
                center + new Vector3(hw, hh, 0f),
                center + new Vector3(-hw, hh, 0f),
                color);
        }

        // ---- Output ---------------------------------------------------------------------

        /// <summary>
        /// Vertex colours are handed to the shader untouched, so in a linear-colour-space project
        /// an sRGB-authored palette would render noticeably washed out. Unity converts material
        /// and UI colours automatically but not mesh vertex colours, so the conversion happens
        /// here, once, on the way into the buffer.
        ///
        /// Cached because <see cref="QualitySettings.activeColorSpace"/> is a property call and
        /// this runs per vertex across hundreds of thousands of vertices at startup.
        /// </summary>
        private static int _linearSpace = -1;

        private static bool IsLinearColorSpace
        {
            get
            {
                if (_linearSpace < 0)
                    _linearSpace = QualitySettings.activeColorSpace == ColorSpace.Linear ? 1 : 0;
                return _linearSpace == 1;
            }
        }

        /// <summary>Call if the project's colour space changes at runtime, which only the editor does.</summary>
        public static void InvalidateColorSpaceCache()
        {
            _linearSpace = -1;
        }

        private static Color ToRenderSpace(Color color)
        {
            if (!IsLinearColorSpace) return color;

            // Keep alpha as-is: it carries the emissive mask, not a colour.
            Color linear = color.linear;
            linear.a = color.a;
            return linear;
        }

        private Color ApplyFaceShading(Color color, Vector3 normal)
        {
            if (!FaceShading) return color;

            // Key light comes from up/-Z/+X, matching the default sun the sky controller sets up.
            Vector3 key = new Vector3(0.45f, 0.82f, -0.35f).normalized;
            float d = Vector3.Dot(normal, key) * 0.5f + 0.5f;   // 0 = facing away, 1 = facing the key light
            float factor = Mathf.Clamp(1f - FaceShadingStrength + FaceShadingStrength * d * 2f, 0.55f, 1.25f);
            return new Color(
                Mathf.Clamp01(color.r * factor),
                Mathf.Clamp01(color.g * factor),
                Mathf.Clamp01(color.b * factor),
                color.a);
        }

        /// <summary>Builds a Mesh. Switches to 32-bit indices automatically for big terrain chunks.</summary>
        public Mesh ToMesh(string name, bool recalculateBounds = true)
        {
            Mesh mesh = new Mesh();
            mesh.name = name;
            if (_verts.Count > 65000) mesh.indexFormat = UnityEngine.Rendering.IndexFormat.UInt32;

            mesh.SetVertices(_verts);
            mesh.SetNormals(_normals);
            mesh.SetColors(_colors);
            mesh.SetTriangles(_tris, 0, recalculateBounds);
            if (recalculateBounds) mesh.RecalculateBounds();
            return mesh;
        }

        /// <summary>Overwrites an existing mesh - used when a terrain chunk is re-generated.</summary>
        public void ToMesh(Mesh mesh, bool recalculateBounds = true)
        {
            if (mesh == null) return;
            mesh.Clear();
            if (_verts.Count > 65000) mesh.indexFormat = UnityEngine.Rendering.IndexFormat.UInt32;
            mesh.SetVertices(_verts);
            mesh.SetNormals(_normals);
            mesh.SetColors(_colors);
            mesh.SetTriangles(_tris, 0, recalculateBounds);
            if (recalculateBounds) mesh.RecalculateBounds();
        }
    }
}
