using System.Security.Cryptography;
using System.Text;
using static ChronicleLauncher.Updates;

namespace ChronicleLauncher;

// Swap only the four objects understood by the original playtest updater.
// No path from a save, profile, log or unsigned journal is a move target.
internal static class Installation
{
    internal const string Pending = ".ct-installing";
    internal const string Runtime = "Game/darkchronicle-raster.exe";
    internal const string Marker = "Game/unified.json";
    static readonly string[] Metadata = ["START HERE.txt", Manifest, LauncherExe];
    internal static string Id(string token) => Guid.ParseExact(token, "N").ToString("N");
    internal static string Work(string root, string id) => Path.Combine(root, ".ct-update-" + Id(id));
    internal static string Backup(string root, string id) => Path.Combine(root, ".ct-previous-" + Id(id));
    internal static string Hash(byte[] bytes) => Convert.ToHexString(SHA256.HashData(bytes));
    internal static FileStream Lock(string root) => File.Open(Path.Combine(root, ".ct-install.lock"),
        FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None);

    // Windows can briefly hold a freshly extracted executable open for scanning.
    // Never overwrite a destination or repeat a move whose outcome is uncertain.
    static void MoveGame(string from, string to) {
        for (int attempt = 0; ; ++attempt) {
            try { Directory.Move(from, to); return; }
            catch (Exception e) when (attempt < 10 && e is IOException or UnauthorizedAccessException
                                      && (e.HResult & 0xffff) is 5 or 32 or 33
                                      && Directory.Exists(from) && !Directory.Exists(to)) {
                Thread.Sleep(200);
            }
        }
    }

    internal static void Write(string path, byte[] bytes) {
        string temp = path + "." + Guid.NewGuid().ToString("N");
        using (var output = new FileStream(temp, FileMode.CreateNew, FileAccess.Write, FileShare.None)) {
            output.Write(bytes);
            output.Flush(true);
        }
        File.Move(temp, path, true);
    }

    internal static byte[] Envelope(string dir) => File.ReadAllBytes(Path.Combine(dir, Manifest));
    internal static HashSet<string> Files(BuildInfo build) =>
        build.Parts.SelectMany(p=>p.Files).Select(f=>f.Path).ToHashSet(StringComparer.OrdinalIgnoreCase);

    internal static void Plain(string path) {
        if ((File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
            throw new IOException("Linked installation paths are unsupported. Move the link outside Game first.");
    }

    // Do not follow junctions. The old updater backs up the entire Game directory,
    // including unlisted mod files. Copy only loose files, never obsolete managed DLLs.
    internal static void Preserve(string from, string to, BuildInfo old, BuildInfo next, bool migration=false) {
        var managed = Files(old);
        var incoming = Files(next);
        void Walk(string relative) {
            string directory = Path.Combine(from, relative);
            Plain(directory);
            foreach (var entry in Directory.EnumerateFileSystemEntries(directory)) {
                Plain(entry);
                var name = relative + "/" + Path.GetFileName(entry);
                if (Directory.Exists(entry)) { Walk(name); continue; }
                if (managed.Contains(name)) continue;
                var dest = Path.Combine(to, name);
                if (incoming.Contains(name) || File.Exists(dest)) {
                    if (migration) continue; // original remains available in the WPF backup
                    throw new IOException("A custom file conflicts with an incoming file: " + name);
                }
                Directory.CreateDirectory(Path.GetDirectoryName(dest)!);
                File.Copy(entry, dest);
            }
        }
        Walk("Game");
    }

    internal static (string Path, BuildInfo Build)? Previous(string root) {
        foreach (var dir in new DirectoryInfo(root).EnumerateDirectories(".ct-previous-*")
                     .OrderByDescending(d=>d.CreationTimeUtc)) {
            if (!Guid.TryParseExact(dir.Name[".ct-previous-".Length..], "N", out _) ||
                !File.Exists(Path.Combine(dir.FullName, Runtime))) continue;
            try {
                Plain(dir.FullName);
                return (dir.FullName, Verify(Envelope(dir.FullName)));
            } catch (Exception) { /* ignore incomplete or unverifiable backups */ }
        }
        return null;
    }

    internal static void Migrate(string root) {
        var done = Path.Combine(root, ".ct-migrated");
        if (File.Exists(done)) return;
        var previous = Previous(root);
        if (previous is {} prior && !Files(prior.Build).Contains(Marker)) {
            Preserve(prior.Path, root, prior.Build, Verify(Envelope(root)), migration:true);
        }
        Write(done, "1"u8.ToArray());
    }

    // Caller owns .ct-install.lock. Recovery is idempotent, including a second
    // interruption between removing the candidate and restoring the old directory.
    internal static void Recover(string root) {
        var journal = Path.Combine(root, Pending);
        if (!File.Exists(journal)) return;
        var id = Id(File.ReadAllText(journal));
        string backup = Backup(root, id), work = Work(root, id);
        Plain(backup);
        Plain(work);
        var prior = Verify(Envelope(backup));
        string game = Path.Combine(root, "Game"), original = Path.Combine(backup, "Game");
        // The original game may already be back in place after an interrupted
        // recovery. Check both executables before restoring the entry point.
        foreach (var file in prior.Parts.SelectMany(p=>p.Files).Where(f=>f.Path is LauncherExe or Runtime)) {
            string source = file.Path == Runtime && !Directory.Exists(original) ? root : backup;
            string path = Path.Combine(source,file.Path);
            Plain(path);
            if (!Matches(path,file)) throw new IOException("Recovery executable failed verification.");
        }
        if (Directory.Exists(original)) {
            if (Directory.Exists(game)) MoveGame(game, Path.Combine(work, "rejected"));
            MoveGame(original, game);
        }
        if (!File.Exists(Path.Combine(root, Runtime))) throw new IOException("Previous game files are missing.");
        foreach (string name in Metadata) {
            string src = Path.Combine(backup, name);
            Plain(src);
            Write(Path.Combine(root, name), File.ReadAllBytes(src));
        }
        File.Delete(journal);
    }

    internal static void Install(string root, string id, string expected, string current,
                                 Action<string>? checkpoint=null) {
        string work = Work(root, id), backup = Backup(root, id);
        string payload = Path.Combine(work, "payload"), journal = Path.Combine(root, Pending);
        Plain(work);
        Plain(payload);
        if (File.Exists(journal) || Directory.Exists(backup)) throw new IOException("An installation needs recovery.");
        byte[] before = Envelope(root), after = Envelope(payload);
        if (Hash(after) != expected || Hash(before) != current) throw new IOException("The selected release changed.");
        var old = Verify(before);
        var next = Verify(after);
        Validate(payload, next);
        // Validate the selected backup before moving any live files. Also reject
        // junctions anywhere in the game tree during the loose file pass.
        Preserve(root, payload, old, next);
        Directory.CreateDirectory(backup);
        foreach (string name in Metadata) {
            Plain(Path.Combine(root, name));
            File.Copy(Path.Combine(root, name), Path.Combine(backup, name));
        }
        Write(journal, Encoding.ASCII.GetBytes(Id(id)));
        try {
            checkpoint?.Invoke("prepared");
            MoveGame(Path.Combine(root, "Game"), Path.Combine(backup, "Game"));
            checkpoint?.Invoke("backup");
            MoveGame(Path.Combine(payload, "Game"), Path.Combine(root, "Game"));
            checkpoint?.Invoke("game");
            foreach (string name in Metadata) {
                File.Move(Path.Combine(payload, name), Path.Combine(root, name), true);
                checkpoint?.Invoke(name);
            }
            File.Delete(journal);
        } catch {
            Recover(root);
            throw;
        }
    }
}
