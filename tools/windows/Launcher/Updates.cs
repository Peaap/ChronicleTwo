using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Net.Http;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace ChronicleLauncher;

internal sealed record PayloadFile(string Path, long Size, string Hash);
internal sealed record Component(string Name, long Size, string Hash, PayloadFile[] Files);
internal sealed record BuildInfo(int Format, string Version, string[] Notes, Component[] Parts);
internal sealed record UpdatePlan(BuildInfo Build, byte[] Envelope, Component[] Downloads)
{
    public long Size => Downloads.Sum(p=>p.Size);
}

internal static class Updates
{
    internal const string Repo="Peaap/ChronicleTwo-Releases";
    internal const string PublicKey="MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEhHvHjtQRUagLGPrnQTVDlQFo2TJDVl/e6X3bjO+KME2Jgmz6L+f8r9vQ+QIfo0+6Wn+TfppJNz464HQ5/4V43g==";
    internal const string Manifest="release.json";
    internal const string LauncherExe="DarkChronicle.Launcher.exe";
    static readonly string[] Managed=["Game","START HERE.txt",Manifest,LauncherExe];
    static readonly HttpClient client=new(){Timeout=TimeSpan.FromMinutes(15)};
    static readonly JsonSerializerOptions json=JsonSerializerOptions.Web;
    static readonly Regex versionPattern=new(@"^(\d+)\.(\d+)\.(\d+)(?:-(preview|experimental)\.(\d+))?\z");
    static readonly Regex componentPattern=new(@"^[a-z0-9-]+\.zip\z");
    static readonly Regex hashPattern=new(@"^[0-9A-F]{64}\z");
    static Updates() { client.DefaultRequestHeaders.UserAgent.ParseAdd("ChronicleTwo-Windows/1.0"); }

    internal static Version Rank(string text) {
        var g=versionPattern.Match(text).Groups;
        if(!g[0].Success) throw new InvalidDataException("Invalid release version.");
        int Part(int i)=>int.Parse(g[i].Value);
        return new(Part(1),Part(2),Part(3),g[5].Success ? Part(5) : int.MaxValue);
    }
    static bool Visible(string version,string channel) =>
        version.Contains("-experimental.") ? channel=="Experimental" :
        version.Contains("-preview.") ? channel!="Stable" : true;

    static string PathIn(string root,string name) {
        if(!(name==LauncherExe || name=="START HERE.txt" || name.StartsWith("Game/",StringComparison.Ordinal))
            || name.Contains('\\') || name.Contains(':') || name.Split('/').Any(p=>p=="" || p=="." || p==".." || p.TrimEnd(' ','.')!=p))
            throw new InvalidDataException("Invalid package path.");
        return Path.Combine(root,name);
    }
    internal static BuildInfo Verify(byte[] bytes) {
        using var wrapper=JsonDocument.Parse(bytes);
        var body=wrapper.RootElement.GetProperty("payload").GetBytesFromBase64();
        var signature=wrapper.RootElement.GetProperty("signature").GetBytesFromBase64();
        using var key=ECDsa.Create();
        key.ImportSubjectPublicKeyInfo(Convert.FromBase64String(PublicKey),out _);
        if(!key.VerifyData(body,signature,HashAlgorithmName.SHA256))
            throw new InvalidDataException("Release signature failed.");
        var release=JsonSerializer.Deserialize<BuildInfo>(body,json)!;
        Rank(release.Version);
        if(release.Format!=1) throw new InvalidDataException("Unsupported update format.");
        var paths=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var packages=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach(var part in release.Parts) {
            if(!componentPattern.IsMatch(part.Name) || !packages.Add(part.Name) ||
               part.Size<=0 || !hashPattern.IsMatch(part.Hash)) throw new InvalidDataException("Invalid component.");
            foreach(var file in part.Files) {
                PathIn("",file.Path);
                if(!paths.Add(file.Path) || file.Size<0 || !hashPattern.IsMatch(file.Hash))
                    throw new InvalidDataException("Invalid file list.");
            }
        }
        foreach(string required in new[]{LauncherExe,"START HERE.txt","Game/darkchronicle-raster.exe","Game/dc2data.exe","Game/data_version.json"})
            if(!paths.Contains(required)) throw new InvalidDataException("Incomplete update.");
        return release;
    }

    static string Url(string version,string asset) =>
        $"https://github.com/{Repo}/releases/download/v{version}/{asset}";
    internal static async Task<UpdatePlan?> Check(string root,string current,string channel,CancellationToken token) {
        using var response=await client.GetAsync($"https://api.github.com/repos/{Repo}/releases?per_page=100",token);
        response.EnsureSuccessStatusCode();
        using var data=JsonDocument.Parse(await response.Content.ReadAsByteArrayAsync(token));
        var latest=data.RootElement.EnumerateArray()
            .Where(r=>!r.GetProperty("draft").GetBoolean() && r.GetProperty("assets").EnumerateArray()
                .Any(a=>a.GetProperty("name").GetString()==Manifest))
            .Select(r=>r.GetProperty("tag_name").GetString()!)
            .Where(t=>t.StartsWith('v') && versionPattern.IsMatch(t[1..]) && Visible(t[1..],channel))
            .Select(t=>t[1..]).OrderByDescending(Rank).FirstOrDefault();
        if(latest==null || Rank(latest)<Rank(current)) return null;
        var bytes=await client.GetByteArrayAsync(Url(latest,Manifest),token);
        var build=Verify(bytes);
        if(build.Version!=latest) throw new InvalidDataException("Release tag mismatch.");
        return await Task.Run(()=>Plan(root,bytes,build),token);
    }

    static bool Matches(string path,PayloadFile file) {
        if(!File.Exists(path) || new FileInfo(path).Length!=file.Size) return false;
        using var stream=File.OpenRead(path);
        return Convert.ToHexString(SHA256.HashData(stream))==file.Hash;
    }
    internal static UpdatePlan Plan(string root,byte[] envelope,BuildInfo build) =>
        new(build,envelope,build.Parts.Where(p=>p.Files.Any(f=>!Matches(PathIn(root,f.Path),f))).ToArray());

    internal static void Validate(string dir,BuildInfo build) {
        var files=build.Parts.SelectMany(p=>p.Files).ToArray();
        foreach(var f in files)
            if(!Matches(PathIn(dir,f.Path),f)) throw new InvalidDataException($"File check failed for {f.Path}");
        if(Directory.EnumerateFiles(Path.Combine(dir,"Game"),"*",SearchOption.AllDirectories).Count()!=files.Length-2)
            throw new InvalidDataException("Unexpected files in staged game.");
    }
    internal static async Task Stage(string root,string work,UpdatePlan plan,IProgress<string> status,CancellationToken token) {
        var dir=Path.Combine(work,"payload");
        Directory.CreateDirectory(dir);
        long total=0;
        var watch=Stopwatch.StartNew();
        foreach(var p in plan.Build.Parts) {
            token.ThrowIfCancellationRequested();
            if(!plan.Downloads.Contains(p)) {
                foreach(var f in p.Files) {
                    var dest=PathIn(dir,f.Path);
                    Directory.CreateDirectory(Path.GetDirectoryName(dest)!);
                    File.Copy(PathIn(root,f.Path),dest);
                }
                continue;
            }
            string archive=Path.Combine(work,p.Name);
            using var response=await client.GetAsync(Url(plan.Build.Version,p.Name),HttpCompletionOption.ResponseHeadersRead,token);
            response.EnsureSuccessStatusCode();
            using(var source=await response.Content.ReadAsStreamAsync(token))
            using(var output=File.Create(archive)) {
                var block=new byte[131072];
                int n;
                while((n=await source.ReadAsync(block,token))!=0) {
                    if(output.Length+n>p.Size) throw new InvalidDataException("Oversized download.");
                    await output.WriteAsync(block.AsMemory(0,n),token);
                    total+=n;
                    status.Report($"{total*100/plan.Size}%   ·   {total/1048576.0:F1} MB   ·   {total/1048576.0/Math.Max(0.1,watch.Elapsed.TotalSeconds):F1} MB/s");
                }
            }
            if(!Matches(archive,new("",p.Size,p.Hash))) throw new InvalidDataException("Download verification failed.");
            using(var zip=ZipFile.OpenRead(archive)) {
                if(zip.Entries.Count!=p.Files.Length) throw new InvalidDataException("Unexpected package contents.");
                foreach(var f in p.Files) {
                    var entry=zip.GetEntry(f.Path);
                    if(entry==null || entry.Length!=f.Size) throw new InvalidDataException("Missing update file.");
                    var dest=PathIn(dir,f.Path);
                    Directory.CreateDirectory(Path.GetDirectoryName(dest)!);
                    entry.ExtractToFile(dest);
                }
            }
            File.Delete(archive);
        }
        status.Report("Verifying the new installation…");
        File.WriteAllBytes(Path.Combine(dir,Manifest),plan.Envelope);
        Validate(dir,plan.Build);
    }

    internal static void Swap(string root,string payload,string backup) {
        var release=Verify(File.ReadAllBytes(Path.Combine(payload,Manifest)));
        Validate(payload,release);
        if(Directory.Exists(backup)) throw new IOException("Backup already exists.");
        Directory.CreateDirectory(backup);
        var undo=new Stack<Action>();
        void Move(string from,string to,string name) {
            var src=Path.Combine(from,name);
            var dst=Path.Combine(to,name);
            if(name=="Game") Directory.Move(src,dst); else File.Move(src,dst);
        }
        try {
            foreach(var name in Managed) {
                if(!File.Exists(Path.Combine(root,name)) && !Directory.Exists(Path.Combine(root,name))) continue;
                Move(root,backup,name);
                undo.Push(()=>Move(backup,root,name));
            }
            foreach(var name in Managed) {
                Move(payload,root,name);
                undo.Push(()=>Move(root,payload,name));
            }
        } catch {
            while(undo.TryPop(out var restore)) restore();
            throw;
        }
    }
    internal static void Apply(int pid,bool play) {
        var work=new DirectoryInfo(AppContext.BaseDirectory);
        if(!Regex.IsMatch(work.Name,@"^\.ct-update-[0-9a-f]{32}$")) throw new InvalidOperationException("Invalid installer directory.");
        var root=work.Parent!.FullName;
        try {
            using var old=Process.GetProcessById(pid);
            if(!old.WaitForExit(30000)) throw new IOException("Close the launcher and retry.");
        } catch(ArgumentException) { }
        using(var gate=File.Open(Path.Combine(root,".ct-install.lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None)) {
            if(Process.GetProcessesByName("darkchronicle-raster").Length>0) throw new IOException("Close the game and retry.");
            var backup=Path.Combine(root,".ct-previous-"+Guid.NewGuid().ToString("N"));
            Swap(root,Path.Combine(work.FullName,"payload"),backup);
        }
        Process.Start(new ProcessStartInfo(Path.Combine(root,LauncherExe)){WorkingDirectory=root,
            Arguments=play ? "--updated-play" : "",UseShellExecute=false});
    }
}
