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

            var go = new GameObject("Cityscape");
            go.AddComponent<GameBootstrap>();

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

        [MenuItem("Cityscape/Regenerate map with a new seed", false, 20)]
        public static void NewSeed()
        {
            var bootstrap = Object.FindObjectOfType<GameBootstrap>();
            if (bootstrap == null)
            {
                EditorUtility.DisplayDialog("Cityscape", "No Cityscape object in the scene.", "OK");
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
                "Press Play. The world, the UI and the city are all built at runtime - there is " +
                "nothing to wire up in the inspector.",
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
