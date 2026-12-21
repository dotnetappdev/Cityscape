#if UNITY_EDITOR
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using Cityscape.Core;

namespace Cityscape.EditorTools
{
    /// <summary>
    /// Editor conveniences.
    ///
    /// The game builds itself at runtime, so strictly none of this is needed to play - but a
    /// build needs at least one scene in its scene list, and it is friendlier to have a menu
    /// item that makes one than to tell someone to do it by hand.
    /// </summary>
    public static class CityscapeSetup
    {
        private const string ScenePath = "Assets/Cityscape/Scenes/Cityscape.unity";

        [MenuItem("Cityscape/Create play scene", false, 1)]
        public static void CreatePlayScene()
        {
            string folder = "Assets/Cityscape/Scenes";
            if (!AssetDatabase.IsValidFolder(folder))
                AssetDatabase.CreateFolder("Assets/Cityscape", "Scenes");

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            // AppRoot shows the front end and creates the city only when one is asked for.
            // Dropping GameBootstrap in here instead would skip the menu and boot straight
            // into a generated map, which is occasionally what you want while developing.
            var go = new GameObject("Cityscape");
            go.AddComponent<AppRoot>();

            EditorSceneManager.SaveScene(scene, ScenePath);
            AddSceneToBuildSettings(ScenePath);

            Debug.Log("[Cityscape] Created " + ScenePath + " and added it to the build settings. Press Play.");
        }

        [MenuItem("Cityscape/Add current scene to build settings", false, 2)]
        public static void AddCurrentScene()
        {
            string path = EditorSceneManager.GetActiveScene().path;
            if (string.IsNullOrEmpty(path))
            {
                EditorUtility.DisplayDialog("Cityscape", "Save the scene first.", "OK");
                return;
            }
            AddSceneToBuildSettings(path);
        }

        private static void AddSceneToBuildSettings(string path)
        {
            var scenes = new System.Collections.Generic.List<EditorBuildSettingsScene>(EditorBuildSettings.scenes);

            for (int i = 0; i < scenes.Count; i++)
                if (scenes[i].path == path) return;

            scenes.Insert(0, new EditorBuildSettingsScene(path, true));
            EditorBuildSettings.scenes = scenes.ToArray();
        }

        /// <summary>
        /// Applies the project settings the game assumes.
        ///
        /// These are set through Unity's own API rather than by committing hand-written
        /// ProjectSettings YAML: the API cannot produce a malformed asset, and it means the
        /// repository does not carry a pile of generated files that conflict on every merge.
        /// </summary>
        [MenuItem("Cityscape/Apply recommended project settings", false, 3)]
        public static void ApplyRecommendedSettings()
        {
            PlayerSettings.productName = "Cityscape";
            if (string.IsNullOrEmpty(PlayerSettings.companyName) || PlayerSettings.companyName == "DefaultCompany")
                PlayerSettings.companyName = "dotnetappdev";

            // Linear colour space, because the day/night cycle and the sun are the whole look and
            // gamma lighting makes dusk muddy. MeshBuilder converts the palette to match.
            PlayerSettings.colorSpace = ColorSpace.Linear;

            PlayerSettings.runInBackground = true;
            PlayerSettings.defaultScreenWidth = 1600;
            PlayerSettings.defaultScreenHeight = 900;
            PlayerSettings.resizableWindow = true;
            PlayerSettings.fullScreenMode = FullScreenMode.Windowed;

            // Shadows carry the low-poly silhouettes, so they are worth the cost.
            QualitySettings.shadows = ShadowQuality.All;
            QualitySettings.shadowResolution = ShadowResolution.High;
            QualitySettings.shadowDistance = 220f;
            QualitySettings.shadowCascades = 4;
            QualitySettings.antiAliasing = 4;
            QualitySettings.vSyncCount = 1;

            KeepFogShaderVariants();

            AssetDatabase.SaveAssets();

            Debug.Log("[Cityscape] Applied recommended settings: linear colour, shadows on, " +
                      "fog variants kept. Unity will reimport shaders if the colour space changed.");
        }

        /// <summary>
        /// Unity strips unused fog shader variants from player builds by default, which would
        /// leave the weather system fogless in a build while looking right in the editor. This
        /// pins the mode the sky controller actually uses.
        ///
        /// The flags are not exposed through a public API, so they are set through a
        /// SerializedObject on the settings asset. It fails softly if Unity renames the fields.
        /// </summary>
        private static void KeepFogShaderVariants()
        {
            Object[] assets = AssetDatabase.LoadAllAssetsAtPath("ProjectSettings/GraphicsSettings.asset");
            if (assets == null || assets.Length == 0)
            {
                Debug.LogWarning("[Cityscape] Could not open GraphicsSettings.asset; set Fog Modes " +
                                 "to keep Exponential Squared by hand in Project Settings > Graphics.");
                return;
            }

            var serialized = new SerializedObject(assets[0]);

            SerializedProperty stripping = serialized.FindProperty("m_FogStripping");
            SerializedProperty keepExp2 = serialized.FindProperty("m_FogKeepExp2");

            if (stripping == null || keepExp2 == null)
            {
                Debug.LogWarning("[Cityscape] Fog stripping fields not found in this Unity version; " +
                                 "set them by hand in Project Settings > Graphics if builds look fogless.");
                return;
            }

            stripping.intValue = 1;          // Custom, rather than Automatic
            keepExp2.boolValue = true;       // the mode SkyController sets
            serialized.ApplyModifiedProperties();
        }

        [MenuItem("Cityscape/Create scene that skips the menu", false, 3)]
        public static void CreateDirectScene()
        {
            string folder = "Assets/Cityscape/Scenes";
            if (!AssetDatabase.IsValidFolder(folder))
                AssetDatabase.CreateFolder("Assets/Cityscape", "Scenes");

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var go = new GameObject("Cityscape Direct");
            go.AddComponent<GameBootstrap>();

            const string path = "Assets/Cityscape/Scenes/CityscapeDirect.unity";
            EditorSceneManager.SaveScene(scene, path);

            Debug.Log("[Cityscape] Created " + path +
                      ". This one boots straight into a generated city with no front end.");
        }

        [MenuItem("Cityscape/Regenerate map with a new seed", false, 20)]
        public static void NewSeed()
        {
            var bootstrap = Object.FindObjectOfType<GameBootstrap>();
            if (bootstrap == null)
            {
                EditorUtility.DisplayDialog("Cityscape",
                    "No GameBootstrap in the scene. The map seed is normally chosen on the " +
                    "new-city screen instead.", "OK");
                return;
            }

            Undo.RecordObject(bootstrap, "New map seed");
            bootstrap.Terrain.Seed = Random.Range(1, int.MaxValue);
            EditorUtility.SetDirty(bootstrap);

            Debug.Log("[Cityscape] New seed: " + bootstrap.Terrain.Seed + ". Press Play to generate it.");
        }

        [MenuItem("Cityscape/Open the design notes", false, 40)]
        public static void OpenDocs()
        {
            Object doc = AssetDatabase.LoadAssetAtPath<Object>("Assets/../docs/design.md");
            if (doc != null) AssetDatabase.OpenAsset(doc);
            else Application.OpenURL(System.IO.Path.GetFullPath("docs/design.md"));
        }
    }

    /// <summary>
    /// A tidier inspector for the bootstrap, with the controls listed where a new player will
    /// actually see them.
    /// </summary>
    [CustomEditor(typeof(GameBootstrap))]
    public sealed class GameBootstrapInspector : Editor
    {
        private bool _showControls = true;

        public override void OnInspectorGUI()
        {
            EditorGUILayout.HelpBox(
                "This component builds a city immediately, skipping the front end. The normal " +
                "entry point is AppRoot, which shows the menu first. Either way, everything is " +
                "built at runtime - there is nothing to wire up in the inspector.",
                MessageType.Info);

            DrawDefaultInspector();

            EditorGUILayout.Space();
            _showControls = EditorGUILayout.Foldout(_showControls, "Controls", true);
            if (_showControls)
            {
                EditorGUI.indentLevel++;
                Line("Camera", "W A S D / arrows, mouse wheel to zoom, middle-drag to pan");
                Line("Rotate", ", and .   |   [ and ] snap by 45 degrees");
                Line("Build wheel", "hold Q");
                Line("Data views", "hold Tab");
                Line("Crop picker", "hold F");
                Line("Place / drag", "left mouse   |   right mouse cancels");
                Line("Rotate building", "R and T");
                Line("Sow field", "Enter");
                Line("Speed", "Space pauses, 1 2 3");
                Line("Read out city", "H");
                Line("All controls", "/");
                Line("Save", "F5 quick, Ctrl+S screen");
                Line("Options", "Escape");
                EditorGUI.indentLevel--;
            }

            if (Application.isPlaying)
            {
                var bootstrap = (GameBootstrap)target;
                EditorGUILayout.Space();
                EditorGUILayout.LabelField("Live", EditorStyles.boldLabel);

                if (bootstrap.Population != null)
                    EditorGUILayout.LabelField("Population", bootstrap.Population.Population.ToString("n0"));
                if (bootstrap.Economy != null)
                    EditorGUILayout.LabelField("Funds", bootstrap.Economy.Funds.ToString("n0"));
                if (bootstrap.Xp != null)
                    EditorGUILayout.LabelField("Level", bootstrap.Xp.Level + " (" + bootstrap.Xp.LevelTitle() + ")");
                if (bootstrap.Agents != null)
                    EditorGUILayout.LabelField("Agents", bootstrap.Agents.CitizenCount + " people, "
                                                       + bootstrap.Agents.VehicleCount + " vehicles");

                Repaint();
            }
        }

        private static void Line(string label, string value)
        {
            EditorGUILayout.LabelField(label, value);
        }
    }
}
#endif
