using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Text;
using UnityEngine;
using Cityscape.World;

namespace Cityscape.Persistence
{
    /// <summary>
    /// What a save slot can tell you without opening the map.
    ///
    /// Written uncompressed at the front of the file so the slot list can be built by reading a
    /// few hundred bytes per save rather than decompressing a few hundred kilobytes.
    /// </summary>
    public sealed class SaveHeader
    {
        public int FormatVersion;
        public string CityName = "Cityscape";
        public long SavedAtUtcTicks;
        public string GameVersion = "";

        public int DayNumber;
        public int Year;
        public int Season;
        public int Population;
        public int Funds;
        public int Level;
        public string LevelTitle = "";

        public int MapWidth;
        public int MapDepth;
        public int Seed;

        /// <summary>Set by the loader, not stored: where this header came from.</summary>
        public string FilePath;

        public DateTime SavedAtLocal
        {
            get { return new DateTime(SavedAtUtcTicks, DateTimeKind.Utc).ToLocalTime(); }
        }

        /// <summary>One line for the slot list.</summary>
        public string Describe()
        {
            return string.Format("{0} - {1} people, level {2}, year {3}",
                CityName, Population.ToString("n0"), Level, Year);
        }

        public string DescribeTime()
        {
            return SavedAtUtcTicks == 0 ? "empty" : SavedAtLocal.ToString("d MMM yyyy, HH:mm");
        }
    }

    /// <summary>One placed building, as stored.</summary>
    public struct BuildingRecord
    {
        public int DefIndex;        // into the file's string table
        public int OriginX;
        public int OriginZ;
        public byte Rotation;
        public int Seed;
        public float BuildProgress;
        public int StaffedJobs;
        public int Occupants;
        public float Condition;
        public float FoodStored;
        public float AgeDays;
        public bool OnFire;
        public float FireIntensity;
    }

    /// <summary>One sown tile. Fallow tiles are not stored at all.</summary>
    public struct FarmRecord
    {
        public int TileIndex;
        public byte Crop;
        public float Growth;
        public float Health;
        public float DaysSown;
    }

    /// <summary>
    /// The complete state of a city.
    ///
    /// Everything here is either something the player did or something that cannot be
    /// recomputed. Coverage fields, pollution, land value, the road connection masks and every
    /// agent are all left out and rebuilt on load - they are derived from this, and storing them
    /// would double the file size to save about a second of work.
    /// </summary>
    public sealed class SaveData
    {
        public SaveHeader Header = new SaveHeader();

        // ---- World -------------------------------------------------------------
        public TerrainSettings Terrain = new TerrainSettings();
        public float[] Corners;             // (W+1) * (D+1)
        public byte[] TerrainTypes;         // W * D
        public byte[] Zones;
        public ushort[] Flags;
        public byte[] Fertility;
        public byte[] TreeDensity;
        public float[] WaterLevels;

        // ---- Roads --------------------------------------------------------------
        public byte[] RoadClasses;
        public byte[] RoadWear;             // quantised to a byte; exact wear is cosmetic

        // ---- Contents -------------------------------------------------------------
        public List<string> StringTable = new List<string>();
        public List<BuildingRecord> Buildings = new List<BuildingRecord>();
        public List<FarmRecord> Farms = new List<FarmRecord>();

        // ---- Economy ----------------------------------------------------------------
        public int Funds;
        public float ResidentialTax, CommercialTax, IndustrialTax, AgriculturalTax;
        public int LoanPrincipal;

        // ---- People -------------------------------------------------------------------
        public int Population;
        public float Happiness;
        public float EducationLevel;
        public float FoodStores;

        // ---- Time and weather ------------------------------------------------------------
        public float TotalDays;
        public int SpeedIndex;
        public int WeatherCurrent, WeatherNext;
        public float WeatherTransition, Wind, WindDirection, Dryness, Wetness;

        // ---- Progression -------------------------------------------------------------------
        public int Level;
        public int Xp;
        public string AchievedMilestones = "";

        // ---- Camera, so loading puts you back where you were ---------------------------------
        public float CameraX, CameraZ, CameraYaw, CameraDistance;

        /// <summary>Index of a string in the table, adding it if new.</summary>
        public int Intern(string value)
        {
            if (value == null) value = "";
            int existing = StringTable.IndexOf(value);
            if (existing >= 0) return existing;

            StringTable.Add(value);
            return StringTable.Count - 1;
        }

        public string Resolve(int index)
        {
            if (index < 0 || index >= StringTable.Count) return "";
            return StringTable[index];
        }
    }

    /// <summary>
    /// Reads and writes <see cref="SaveData"/>.
    ///
    /// Binary rather than JSON: a 192x192 map is nearly 37,000 tiles, and as JSON that is several
    /// megabytes of text to parse. Packed binary under gzip is a couple of hundred kilobytes and
    /// loads in one pass.
    ///
    /// The layout is: a magic number and version, then an uncompressed header, then a gzip stream
    /// holding everything else. Buildings refer to their definition by *name* through a string
    /// table, not by catalogue index, so adding or reordering buildings later does not silently
    /// corrupt old saves.
    /// </summary>
    public static class SaveFormat
    {
        private const uint Magic = 0x53595443;   // "CTYS" little-endian
        public const int CurrentVersion = 1;

        /// <summary>Oldest format this build can still read.</summary>
        public const int MinimumReadableVersion = 1;

        // ---- Writing ---------------------------------------------------------------

        public static void Write(string path, SaveData data)
        {
            string directory = Path.GetDirectoryName(path);
            if (!string.IsNullOrEmpty(directory) && !Directory.Exists(directory))
                Directory.CreateDirectory(directory);

            // Write to a temporary file and move it into place, so a crash mid-write cannot
            // destroy the previous save.
            string temp = path + ".tmp";

            using (var stream = new FileStream(temp, FileMode.Create, FileAccess.Write))
            using (var writer = new BinaryWriter(stream, Encoding.UTF8))
            {
                writer.Write(Magic);
                writer.Write(CurrentVersion);

                data.Header.FormatVersion = CurrentVersion;
                WriteHeader(writer, data.Header);

                // Everything past this point is compressed.
                using (var gzip = new GZipStream(stream, CompressionLevel.Optimal, true))
                using (var body = new BinaryWriter(gzip, Encoding.UTF8))
                {
                    WriteBody(body, data);
                }
            }

            if (File.Exists(path)) File.Delete(path);
            File.Move(temp, path);
        }

        private static void WriteHeader(BinaryWriter w, SaveHeader h)
        {
            w.Write(h.CityName ?? "");
            w.Write(h.SavedAtUtcTicks);
            w.Write(h.GameVersion ?? "");
            w.Write(h.DayNumber);
            w.Write(h.Year);
            w.Write(h.Season);
            w.Write(h.Population);
            w.Write(h.Funds);
            w.Write(h.Level);
            w.Write(h.LevelTitle ?? "");
            w.Write(h.MapWidth);
            w.Write(h.MapDepth);
            w.Write(h.Seed);
        }

        private static void WriteBody(BinaryWriter w, SaveData d)
        {
            // ---- Terrain settings -------------------------------------------
            w.Write(d.Terrain.Seed);
            w.Write(d.Terrain.Width);
            w.Write(d.Terrain.Depth);
            w.Write(d.Terrain.HeightScale);
            w.Write(d.Terrain.OceanShare);
            w.Write(d.Terrain.MountainAmount);
            w.Write(d.Terrain.LakeAmount);
            w.Write(d.Terrain.RiverCount);
            w.Write(d.Terrain.ForestAmount);
            w.Write(d.Terrain.OceanEdge);

            // ---- Grid ---------------------------------------------------------
            WriteFloats(w, d.Corners);
            WriteBytes(w, d.TerrainTypes);
            WriteBytes(w, d.Zones);
            WriteUShorts(w, d.Flags);
            WriteBytes(w, d.Fertility);
            WriteBytes(w, d.TreeDensity);
            WriteFloats(w, d.WaterLevels);

            // ---- Roads ----------------------------------------------------------
            WriteBytes(w, d.RoadClasses);
            WriteBytes(w, d.RoadWear);

            // ---- String table ------------------------------------------------------
            w.Write(d.StringTable.Count);
            for (int i = 0; i < d.StringTable.Count; i++) w.Write(d.StringTable[i] ?? "");

            // ---- Buildings -----------------------------------------------------------
            w.Write(d.Buildings.Count);
            for (int i = 0; i < d.Buildings.Count; i++)
            {
                BuildingRecord b = d.Buildings[i];
                w.Write(b.DefIndex);
                w.Write(b.OriginX);
                w.Write(b.OriginZ);
                w.Write(b.Rotation);
                w.Write(b.Seed);
                w.Write(b.BuildProgress);
                w.Write(b.StaffedJobs);
                w.Write(b.Occupants);
                w.Write(b.Condition);
                w.Write(b.FoodStored);
                w.Write(b.AgeDays);
                w.Write(b.OnFire);
                w.Write(b.FireIntensity);
            }

            // ---- Crops -------------------------------------------------------------------
            w.Write(d.Farms.Count);
            for (int i = 0; i < d.Farms.Count; i++)
            {
                FarmRecord f = d.Farms[i];
                w.Write(f.TileIndex);
                w.Write(f.Crop);
                w.Write(f.Growth);
                w.Write(f.Health);
                w.Write(f.DaysSown);
            }

            // ---- Economy ---------------------------------------------------------------------
            w.Write(d.Funds);
            w.Write(d.ResidentialTax);
            w.Write(d.CommercialTax);
            w.Write(d.IndustrialTax);
            w.Write(d.AgriculturalTax);
            w.Write(d.LoanPrincipal);

            // ---- People -------------------------------------------------------------------------
            w.Write(d.Population);
            w.Write(d.Happiness);
            w.Write(d.EducationLevel);
            w.Write(d.FoodStores);

            // ---- Time and weather --------------------------------------------------------------------
            w.Write(d.TotalDays);
            w.Write(d.SpeedIndex);
            w.Write(d.WeatherCurrent);
            w.Write(d.WeatherNext);
            w.Write(d.WeatherTransition);
            w.Write(d.Wind);
            w.Write(d.WindDirection);
            w.Write(d.Dryness);
            w.Write(d.Wetness);

            // ---- Progression -------------------------------------------------------------------------
            w.Write(d.Level);
            w.Write(d.Xp);
            w.Write(d.AchievedMilestones ?? "");

            // ---- Camera ---------------------------------------------------------------------------------
            w.Write(d.CameraX);
            w.Write(d.CameraZ);
            w.Write(d.CameraYaw);
            w.Write(d.CameraDistance);
        }

        // ---- Reading ------------------------------------------------------------------

        /// <summary>
        /// Reads just the header. Used to build the slot list without touching the map data.
        /// Returns null for a file that is missing, truncated or from a future version.
        /// </summary>
        public static SaveHeader ReadHeader(string path)
        {
            try
            {
                using (var stream = new FileStream(path, FileMode.Open, FileAccess.Read))
                using (var reader = new BinaryReader(stream, Encoding.UTF8))
                {
                    if (stream.Length < 16) return null;
                    if (reader.ReadUInt32() != Magic) return null;

                    int version = reader.ReadInt32();
                    if (version < MinimumReadableVersion || version > CurrentVersion) return null;

                    SaveHeader header = ReadHeaderBlock(reader);
                    header.FormatVersion = version;
                    header.FilePath = path;
                    return header;
                }
            }
            catch (Exception e)
            {
                Debug.LogWarning("[Cityscape] Could not read save header at " + path + ": " + e.Message);
                return null;
            }
        }

        private static SaveHeader ReadHeaderBlock(BinaryReader r)
        {
            var h = new SaveHeader();
            h.CityName = r.ReadString();
            h.SavedAtUtcTicks = r.ReadInt64();
            h.GameVersion = r.ReadString();
            h.DayNumber = r.ReadInt32();
            h.Year = r.ReadInt32();
            h.Season = r.ReadInt32();
            h.Population = r.ReadInt32();
            h.Funds = r.ReadInt32();
            h.Level = r.ReadInt32();
            h.LevelTitle = r.ReadString();
            h.MapWidth = r.ReadInt32();
            h.MapDepth = r.ReadInt32();
            h.Seed = r.ReadInt32();
            return h;
        }

        /// <summary>Reads a whole save. Returns null and logs if the file is unusable.</summary>
        public static SaveData Read(string path)
        {
            try
            {
                using (var stream = new FileStream(path, FileMode.Open, FileAccess.Read))
                using (var reader = new BinaryReader(stream, Encoding.UTF8))
                {
                    if (reader.ReadUInt32() != Magic)
                    {
                        Debug.LogError("[Cityscape] " + path + " is not a Cityscape save.");
                        return null;
                    }

                    int version = reader.ReadInt32();
                    if (version > CurrentVersion)
                    {
                        Debug.LogError("[Cityscape] Save was written by a newer version of the game (format "
                                       + version + ", this build reads up to " + CurrentVersion + ").");
                        return null;
                    }
                    if (version < MinimumReadableVersion)
                    {
                        Debug.LogError("[Cityscape] Save format " + version + " is too old to read.");
                        return null;
                    }

                    var data = new SaveData();
                    data.Header = ReadHeaderBlock(reader);
                    data.Header.FormatVersion = version;
                    data.Header.FilePath = path;

                    using (var gzip = new GZipStream(stream, CompressionMode.Decompress, true))
                    using (var body = new BinaryReader(gzip, Encoding.UTF8))
                    {
                        ReadBody(body, data, version);
                    }

                    return data;
                }
            }
            catch (Exception e)
            {
                Debug.LogError("[Cityscape] Failed to read save " + path + ": " + e);
                return null;
            }
        }

        private static void ReadBody(BinaryReader r, SaveData d, int version)
        {
            d.Terrain = new TerrainSettings
            {
                Seed = r.ReadInt32(),
                Width = r.ReadInt32(),
                Depth = r.ReadInt32(),
                HeightScale = r.ReadSingle(),
                OceanShare = r.ReadSingle(),
                MountainAmount = r.ReadSingle(),
                LakeAmount = r.ReadSingle(),
                RiverCount = r.ReadInt32(),
                ForestAmount = r.ReadSingle(),
                OceanEdge = r.ReadInt32()
            };

            d.Corners = ReadFloats(r);
            d.TerrainTypes = ReadBytes(r);
            d.Zones = ReadBytes(r);
            d.Flags = ReadUShorts(r);
            d.Fertility = ReadBytes(r);
            d.TreeDensity = ReadBytes(r);
            d.WaterLevels = ReadFloats(r);

            d.RoadClasses = ReadBytes(r);
            d.RoadWear = ReadBytes(r);

            int stringCount = r.ReadInt32();
            d.StringTable = new List<string>(stringCount);
            for (int i = 0; i < stringCount; i++) d.StringTable.Add(r.ReadString());

            int buildingCount = r.ReadInt32();
            d.Buildings = new List<BuildingRecord>(buildingCount);
            for (int i = 0; i < buildingCount; i++)
            {
                d.Buildings.Add(new BuildingRecord
                {
                    DefIndex = r.ReadInt32(),
                    OriginX = r.ReadInt32(),
                    OriginZ = r.ReadInt32(),
                    Rotation = r.ReadByte(),
                    Seed = r.ReadInt32(),
                    BuildProgress = r.ReadSingle(),
                    StaffedJobs = r.ReadInt32(),
                    Occupants = r.ReadInt32(),
                    Condition = r.ReadSingle(),
                    FoodStored = r.ReadSingle(),
                    AgeDays = r.ReadSingle(),
                    OnFire = r.ReadBoolean(),
                    FireIntensity = r.ReadSingle()
                });
            }

            int farmCount = r.ReadInt32();
            d.Farms = new List<FarmRecord>(farmCount);
            for (int i = 0; i < farmCount; i++)
            {
                d.Farms.Add(new FarmRecord
                {
                    TileIndex = r.ReadInt32(),
                    Crop = r.ReadByte(),
                    Growth = r.ReadSingle(),
                    Health = r.ReadSingle(),
                    DaysSown = r.ReadSingle()
                });
            }

            d.Funds = r.ReadInt32();
            d.ResidentialTax = r.ReadSingle();
            d.CommercialTax = r.ReadSingle();
            d.IndustrialTax = r.ReadSingle();
            d.AgriculturalTax = r.ReadSingle();
            d.LoanPrincipal = r.ReadInt32();

            d.Population = r.ReadInt32();
            d.Happiness = r.ReadSingle();
            d.EducationLevel = r.ReadSingle();
            d.FoodStores = r.ReadSingle();

            d.TotalDays = r.ReadSingle();
            d.SpeedIndex = r.ReadInt32();
            d.WeatherCurrent = r.ReadInt32();
            d.WeatherNext = r.ReadInt32();
            d.WeatherTransition = r.ReadSingle();
            d.Wind = r.ReadSingle();
            d.WindDirection = r.ReadSingle();
            d.Dryness = r.ReadSingle();
            d.Wetness = r.ReadSingle();

            d.Level = r.ReadInt32();
            d.Xp = r.ReadInt32();
            d.AchievedMilestones = r.ReadString();

            d.CameraX = r.ReadSingle();
            d.CameraZ = r.ReadSingle();
            d.CameraYaw = r.ReadSingle();
            d.CameraDistance = r.ReadSingle();
        }

        // ---- Array helpers --------------------------------------------------------------
        // Length-prefixed so a format change that drops an array cannot desynchronise the
        // rest of the stream.

        private static void WriteFloats(BinaryWriter w, float[] values)
        {
            if (values == null) { w.Write(0); return; }
            w.Write(values.Length);
            for (int i = 0; i < values.Length; i++) w.Write(values[i]);
        }

        private static float[] ReadFloats(BinaryReader r)
        {
            int count = r.ReadInt32();
            var values = new float[count];
            for (int i = 0; i < count; i++) values[i] = r.ReadSingle();
            return values;
        }

        private static void WriteBytes(BinaryWriter w, byte[] values)
        {
            if (values == null) { w.Write(0); return; }
            w.Write(values.Length);
            w.Write(values);
        }

        private static byte[] ReadBytes(BinaryReader r)
        {
            int count = r.ReadInt32();
            if (count <= 0) return new byte[0];

            // BinaryReader.ReadBytes can return fewer bytes than asked for on a compressed
            // stream, so loop until the buffer is full or the stream ends.
            var buffer = new byte[count];
            int read = 0;
            while (read < count)
            {
                int chunk = r.Read(buffer, read, count - read);
                if (chunk <= 0) break;
                read += chunk;
            }
            return buffer;
        }

        private static void WriteUShorts(BinaryWriter w, ushort[] values)
        {
            if (values == null) { w.Write(0); return; }
            w.Write(values.Length);
            for (int i = 0; i < values.Length; i++) w.Write(values[i]);
        }

        private static ushort[] ReadUShorts(BinaryReader r)
        {
            int count = r.ReadInt32();
            var values = new ushort[count];
            for (int i = 0; i < count; i++) values[i] = r.ReadUInt16();
            return values;
        }
    }
}
