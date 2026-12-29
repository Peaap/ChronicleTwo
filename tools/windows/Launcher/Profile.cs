using System.IO;
using System.IO.Compression;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Text.RegularExpressions;

namespace ChronicleLauncher;

// Refresh before each edit. Preserve options written by the game or other tools.
internal sealed class Document(string path)
{
    public string PathName => path;
    public JsonObject Read() => File.Exists(path)
        ? JsonNode.Parse(File.ReadAllText(path))!.AsObject() : new();
    public void Update(Action<JsonObject> change)
    {
        var data = Read();
        change(data);
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        var tmp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try {
            File.WriteAllText(tmp, data.ToJsonString(new JsonSerializerOptions(JsonSerializerOptions.Default){WriteIndented = true}));
            File.Move(tmp, path, true);
        } finally { if (File.Exists(tmp)) File.Delete(tmp); }
    }
    public static JsonObject Group(JsonObject obj, string name) =>
        (obj[name] ??= new JsonObject()).AsObject();
}

internal record Slot(string FileName, string Location, string Details, bool Usable);

internal sealed class Profile(string root, string data)
{
    public readonly Document Config = new(Path.Combine(root,"config.json"));
    public readonly Document Balance = new(Path.Combine(root,"balance.json"));
    public readonly Document Preferences = new(Path.Combine(root,"launcher.json"));
    public readonly Document Packs = new(Path.Combine(data,"datapacks","datapacks.json"));
    public string PackDir => Path.GetDirectoryName(Packs.PathName)!;
    public string SaveDir => Path.Combine(root,"saves","saves");
    private static readonly string[] Dungeons = ["Underground Channel","Rainbow Butterfly Wood","Starlight Canyon",
        "Ocean’s Roar Cave","Mount Gundor","Kazarov Stonehenge","Moon Flower Palace","Zelmite Mine"];
    private static readonly Regex SlotName = new(@"^(autosave|BESCES-51190dkcl[0-9]+(\.card2)?)\.json$");

    public IEnumerable<Slot> Slots()
    {
        if (!Directory.Exists(SaveDir)) yield break;
        foreach (var file in new DirectoryInfo(SaveDir).GetFiles("*.json")
                     .Where(f => SlotName.IsMatch(f.Name)).OrderByDescending(f => f.LastWriteTimeUtc))
            yield return Describe(file);
    }

    static Slot Describe(FileInfo file)
    {
        try {
            if (file.Length > 32 * 1024 * 1024) throw new InvalidDataException();
            using var stream = file.OpenRead();
            using var json = JsonDocument.Parse(stream);
            var doc = json.RootElement;
            if (doc.GetProperty("format").GetString() != "chronicletwo-save" ||
                doc.GetProperty("schema_version").GetInt32()!=1 || !doc.TryGetProperty("save",out _))
                throw new InvalidDataException();
            var h = doc.GetProperty("header");
            int Num(string key) => h.GetProperty(key).GetInt32();
            int stage = Num("dungeon_no"), map = Num("map_no");
            var name = Num("program_loop_no") == 2
                ? (stage >= 0 && stage < Dungeons.Length ? Dungeons[stage] : $"Dungeon {stage}") + $" · Floor {Num("floor_id")}"
                : map is >= 10 and <= 14 ? "Palm Brinks" : $"Map {map}";
            long minutes = h.GetProperty("play_time").GetInt64() / 3000;
            var label = file.Name=="autosave.json" ? "Autosave" :
                "Slot " + Path.GetFileNameWithoutExtension(file.Name)["BESCES-51190dkcl".Length..].Replace(".card2"," · Card 2");
            return new(file.Name,name,$"{label}   ·   {file.LastWriteTime:MMM d, yyyy  h:mm tt}   ·   {minutes/60}h {minutes%60:00}m",true);
        } catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or InvalidOperationException
                                      or JsonException or KeyNotFoundException or FormatException or InvalidDataException) {
            return new(file.Name,"Unavailable save",file.Name,false);
        }
    }

    public string Backup()
    {
        var dir = Path.Combine(root,"backups");
        Directory.CreateDirectory(dir);
        var dest = Path.Combine(dir,$"Dark-Chronicle-{DateTime.Now:yyyyMMdd-HHmmss-fff}.zip");
        ZipFile.CreateFromDirectory(SaveDir,dest,CompressionLevel.Fastest,false);
        return dest;
    }

    public List<string> ActivePacks()
    {
        var doc = Packs.Read();
        if (doc["schema_version"]?.GetValue<int>() is int v && v != 1)
            throw new InvalidDataException("Unsupported datapack format.");
        return (doc["load_order"]?.AsArray() ?? new JsonArray()).Select(n=>n!.GetValue<string>())
            .Select(n=>n.EndsWith(".zip",StringComparison.OrdinalIgnoreCase)?n[..^4]:n)
            .Reverse().ToList();
    }
    public List<string> InstalledPacks()
    {
        if (!Directory.Exists(PackDir)) return [];
        return Directory.EnumerateDirectories(PackDir).Select(p=>Path.GetFileName(p))
            .Concat(Directory.EnumerateFiles(PackDir,"*.zip").Select(p=>Path.GetFileNameWithoutExtension(p)))
            .Where(s=>s.Length>0 && !s.Contains("..")).Distinct(StringComparer.OrdinalIgnoreCase).Order().ToList();
    }
    public void SavePacks(List<string> highestFirst)
    {
        Packs.Update(doc=>{
            doc["schema_version"]=1;
            doc["load_order"]=JsonSerializer.SerializeToNode(highestFirst.AsEnumerable().Reverse().ToArray());
        });
    }
}
