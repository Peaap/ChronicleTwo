using System.Diagnostics;
using System.Text.Json;
using static ChronicleLauncher.Updates;
using static ChronicleLauncher.Installation;
namespace ChronicleLauncher;

static class UpdateTests
{
    static void Require(bool value,string note) {
        if(!value) throw new InvalidDataException(note);
        Console.WriteLine("PASS "+note);
    }
    static string NewId() => Guid.NewGuid().ToString("N");
    static JsonElement Status(string work) => JsonSerializer.Deserialize<JsonElement>(File.ReadAllBytes(Path.Combine(work,"status.json")));
    static string Field(string work,string name) => Status(work).GetProperty(name).GetString()!;
    static void Unchanged(string root) {
        var fixture = Directory.GetParent(root)!.FullName;
        foreach(var entry in JsonSerializer.Deserialize<JsonElement>(File.ReadAllBytes(Path.Combine(fixture,"before.json"))).EnumerateArray())
            if(Hash(File.ReadAllBytes(entry.GetProperty("Path").GetString()!))!=entry.GetProperty("Hash").GetString())
                throw new IOException("Profile change: "+entry.GetProperty("Path"));
        Require(File.ReadAllText(Path.Combine(root,"Game/mods/extra/foo.json")).Trim()=="loose original file",
                "profile, save, settings, mods and loose file hashes");
    }
    static async Task Main(string[] args) {
        string root=Path.GetFullPath(args[1]);
        // Require a disposable fixture and a sentinel outside the installation.
        if(!File.Exists(Path.Combine(root,"../before.json")) || Path.GetFileName(root)!="migrated")
            throw new IOException("Use the disposable R8 migration fixture.");
        if(args[0]=="crash") {
            using var gate=Lock(root);
            Install(root,args[2],args[3],args[4],at=>{if(at=="game") Environment.Exit(77);});
            throw new Exception("Interruption did not fire");
        }
        string source=Environment.GetEnvironmentVariable("DC2_UPDATE_SOURCE") ?? throw new Exception("Local release required");
        var old=Verify(Envelope(root));
        var bytes=Envelope(source);
        var next=Verify(bytes);
        var id=NewId();
        var work=Work(root,id);
        Directory.CreateDirectory(work);
        if(args[0]=="handoff") {
            var fixture=Directory.GetParent(root)!.FullName;
            var schedule=Path.Combine(fixture,"updates.input");
            File.WriteAllText(schedule,"40 start\n44\n80 left\n84\n100 cross\n104\n120 cross\n124\n");
            var run=new ProcessStartInfo(Path.Combine(root,Runtime)) {
                WorkingDirectory=Path.Combine(root,"Game"), UseShellExecute=false, CreateNoWindow=true
            };
            run.Environment["LOCALAPPDATA"]=fixture;
            run.Environment["APPDATA"]=fixture;
            run.Environment["SDL_AUDIO_DRIVER"]="dummy";
            foreach(var arg in new[]{"--offscreen","--window","960x540","--fast-load","--data",args[2],
                "--input",schedule,"--seed","1234","--frames","600","--jump","title",
                "--screenshot",Path.Combine(fixture,"updates.png")}) run.ArgumentList.Add(arg);
            using var game=Process.Start(run)!;
            await Program.WaitForExit(work,game.Id);
            Require(File.Exists(Path.Combine(work,"waiting")),"packaged game handoff and clean exit");
            Unchanged(root);
            return;
        }
        if(args[0]=="bridge") {
            Require(Rank(next.Version)>Rank(old.Version) && !Files(old).Contains(Marker),"older signed playtest "+old.Version);
            var plan=Plan(root,bytes,next);
            await Stage(root,work,plan,new Progress<string>(),CancellationToken.None,source);
            // The unchanged legacy swap is what a deployed WPF installation runs.
            LegacySwap.Swap(root,Path.Combine(work,"payload"),Backup(root,id));
            Migrate(root);
            Migrate(root);
            Require(Verify(Envelope(root)).Version==next.Version,"legacy swap and idempotent bridge migration");
            Unchanged(root);
            return;
        }
        Require(Files(old).Contains(Marker),"unified package");
        await Program.Prepare(root,"--check",id,"Stable");
        Require(Field(work,"phase")=="current","preview hidden from Stable");
        await Program.Prepare(root,"--check",id,"Playtest");
        Require(Field(work,"phase")=="current","signed release up to date");
        var invalid=(byte[])bytes.Clone();
        invalid[invalid.Length/2]^=1;
        try { Verify(invalid); throw new Exception("Invalid release accepted"); }
        catch(Exception e) when(e is InvalidDataException or FormatException or JsonException) {
            Console.WriteLine("PASS tampered manifest rejected");
        }
        string previous=Previous(root)!.Value.Build.Version;
        await Program.Prepare(root,"--restore",id,previous);
        Require(Field(work,"phase")=="rollback","verified offline rollback "+previous);
        var digest=Field(work,"digest");
        var installed=Field(work,"installed");
        using(Lock(root)) {}
        using(var reader=File.Open(Path.Combine(root,".ct-install.lock"),FileMode.Open,FileAccess.Read,FileShare.Read)) {
            try { using var gate=Lock(root); throw new Exception("Install lock failed"); }
            catch(IOException) { Console.WriteLine("PASS active game blocks installation"); }
        }
        var start=new ProcessStartInfo(Environment.ProcessPath!){UseShellExecute=false};
        if(Path.GetFileNameWithoutExtension(Environment.ProcessPath)=="dotnet")
            start.ArgumentList.Add(typeof(UpdateTests).Assembly.Location);
        foreach(var a in new[]{"crash",root,id,digest,installed}) start.ArgumentList.Add(a);
        using var child=Process.Start(start)!;
        await child.WaitForExitAsync();
        Require(child.ExitCode==77 && File.Exists(Path.Combine(root,Pending)),"process killed after directory replacement");
        using(Lock(root)) {Recover(root);Recover(root);}
        Require(Hash(Envelope(root))==installed,"repeatable recovery");
        Unchanged(root);
        id=NewId();
        work=Work(root,id);
        Directory.CreateDirectory(work);
        await Program.Prepare(root,"--restore",id,previous);
        using(Lock(root)) Install(root,id,digest,installed);
        Require(Hash(Envelope(root))==digest,"manual rollback to WPF");
        Unchanged(root);
        id=NewId();
        work=Work(root,id);
        Directory.CreateDirectory(work);
        await Program.Prepare(root,"--check",id,"Playtest");
        Require(Field(work,"phase")=="offer","native signed offer");
        await Program.Prepare(root,"--download",id,installed);
        Require(Field(work,"phase")=="ready","native staging");
        using(Lock(root)) Install(root,id,installed,digest);
        Require(Hash(Envelope(root))==installed,"native upgrade");
        Unchanged(root);
    }
}
