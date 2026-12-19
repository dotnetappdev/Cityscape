using UnityEngine;
using Cityscape.Util;

namespace Cityscape.Meshes
{
    /// <summary>
    /// Creates and caches every material in the game from the four hand-written shaders.
    /// Nothing is authored in the editor, so this is the single place that knows which shader
    /// each kind of object uses - and the single place the weather system reaches into when it
    /// needs to make the world look wet.
    /// </summary>
    public static class MaterialLibrary
    {
        private static Material _opaque;
        private static Material _emissive;
        private static Material _water;
        private static Material _ghostValid;
        private static Material _ghostBlocked;
        private static Material _overlay;

        private static readonly int WetId = Shader.PropertyToID("_WetFactor");
        private static readonly int RainId = Shader.PropertyToID("_RainIntensity");
        private static readonly int ColorId = Shader.PropertyToID("_Color");
        private static readonly int OpacityId = Shader.PropertyToID("_Opacity");
        private static readonly int EmissionId = Shader.PropertyToID("_Emission");

        /// <summary>Standard vertex-coloured material - terrain, buildings, trees, vehicles.</summary>
        public static Material Opaque
        {
            get
            {
                if (_opaque == null)
                {
                    _opaque = Create("Cityscape/VertexColorLit", "Cityscape Opaque");
                    _opaque.SetFloat("_Glossiness", 0.07f);
                }
                return _opaque;
            }
        }

        /// <summary>
        /// Same shader with emission enabled, used for lit windows at night, street lamps and
        /// runway lights. Vertex alpha controls which faces glow.
        /// </summary>
        public static Material Emissive
        {
            get
            {
                if (_emissive == null)
                {
                    _emissive = Create("Cityscape/VertexColorLit", "Cityscape Emissive");
                    _emissive.SetFloat("_Glossiness", 0.15f);
                    _emissive.SetFloat(EmissionId, 0f);
                }
                return _emissive;
            }
        }

        public static Material Water
        {
            get
            {
                if (_water == null) _water = Create("Cityscape/WaterSurface", "Cityscape Water");
                return _water;
            }
        }

        public static Material GhostValid
        {
            get
            {
                if (_ghostValid == null)
                {
                    _ghostValid = Create("Cityscape/GhostPreview", "Cityscape Ghost Valid");
                    _ghostValid.SetColor(ColorId, new Color(0.30f, 1f, 0.45f, 0.42f));
                }
                return _ghostValid;
            }
        }

        public static Material GhostBlocked
        {
            get
            {
                if (_ghostBlocked == null)
                {
                    _ghostBlocked = Create("Cityscape/GhostPreview", "Cityscape Ghost Blocked");
                    _ghostBlocked.SetColor(ColorId, new Color(1f, 0.30f, 0.26f, 0.45f));
                }
                return _ghostBlocked;
            }
        }

        public static Material ZoneOverlay
        {
            get
            {
                if (_overlay == null)
                {
                    _overlay = Create("Cityscape/ZoneOverlay", "Cityscape Zone Overlay");
                    _overlay.SetFloat(OpacityId, 0.55f);
                    _overlay.SetFloat("_GridScale", 1f);
                }
                return _overlay;
            }
        }

        private static Material Create(string shaderName, string materialName)
        {
            Shader shader = Shader.Find(shaderName);
            if (shader == null)
            {
                Debug.LogWarning("[Cityscape] Shader '" + shaderName +
                                 "' not found; falling back to Standard. Check the Shaders folder is in the project.");
                shader = Shader.Find("Standard");
            }
            Material m = new Material(shader);
            m.name = materialName;
            m.hideFlags = HideFlags.DontSave;
            return m;
        }

        /// <summary>Called by the weather system: darkens and glosses every surface in the rain.</summary>
        public static void SetWetness(float wetness01)
        {
            float w = Mathf.Clamp01(wetness01);
            Opaque.SetFloat(WetId, w);
            Emissive.SetFloat(WetId, w);
            Water.SetFloat(RainId, w);
        }

        /// <summary>Night-time window glow, 0 by day.</summary>
        public static void SetWindowGlow(float glow01)
        {
            Emissive.SetFloat(EmissionId, Mathf.Clamp01(glow01) * 2.2f);
        }

        public static void SetOverlayOpacity(float opacity01)
        {
            ZoneOverlay.SetFloat(OpacityId, Mathf.Clamp01(opacity01));
        }

        /// <summary>Re-reads palette-dependent defaults. Called when the colour-vision mode changes.</summary>
        public static void RefreshForAccessibility(ColorVisionMode mode)
        {
            if (mode == ColorVisionMode.HighContrast)
            {
                ZoneOverlay.SetFloat(OpacityId, 0.78f);
                ZoneOverlay.SetFloat("_GridWidth", 0.10f);
            }
            else
            {
                ZoneOverlay.SetFloat(OpacityId, 0.55f);
                ZoneOverlay.SetFloat("_GridWidth", 0.06f);
            }
        }
    }
}
