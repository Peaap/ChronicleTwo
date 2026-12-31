using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text.Json;
using static ChronicleLauncher.Installation;
using static ChronicleLauncher.Updates;

namespace ChronicleLauncher;

// Non-UI sidecar. Retain the legacy filename so the last WPF updater can install this build.
internal static class Program
{
    [DllImport("user32.dll", CharSet=CharSet.Unicode)]
    static extern int MessageBoxW(nint owner, string text, string caption, uint flags);

    static void Launch(string root, string exe, params string[] args) {
        var path = Path.Combine(root, exe);
        var info = new ProcessStartInfo(path) { WorkingDirectory = Path.GetDirectoryName(path)!, UseShellExecute=false };
        foreach (string arg in args) info.ArgumentList.Add(arg);
        info.Environment.Remove("DC2_UPDATE_SESSION");
        if (exe == Runtime || exe == "darkchronicle-raster.exe") {
            info.Environment["DC2_NATIVE_HOME"]="1";
            info.Environment["DC2_NATIVE_60"]="1";
            info.Environment["DC2_FIRST_FLOOR_60"]="0";
            info.Environment.Remove("DC2_LAUNCH_SAVE");
            info.Environment.Remove("DC2_LAUNCH_LANGUAGE");
        }
        using var child = Process.Start(info) ?? throw new IOException("Could not launch Dark Chronicle.");
    }

    // The workstation shortcut shares the build lock and profile with run.bat.
    static void LaunchDevelopment(string home, string[] args) {
        var build=Path.Combine(home,"windows-native-build");
        using var gate=File.Open(Path.Combine(build,".kazarov-build.lock"),FileMode.OpenOrCreate,
                                 FileAccess.ReadWrite,FileShare.None);
        const string game="darkchronicle-raster.exe";
        string target=Path.Combine(build,game);
        string temp=target+"."+Guid.NewGuid().ToString("N");
        try {
            File.Copy(Path.Combine(build,"darkchronicle-raster-build.exe"),temp);
            File.Move(temp,target,true);
        } finally { File.Delete(temp); }
        var data=Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
        Launch(build,game,["--run-dir",Path.Combine(home,"windows-native-profile"),
                           "--data",Path.Combine(data,"chronicletwo","data"),..args]);
    }

    internal static async Task WaitForExit(string work, int pid) {
        using var client = Process.GetProcessById(pid);
        if (!string.Equals(client.MainModule?.FileName, Path.GetFullPath(Runtime,Directory.GetParent(work)!.FullName),
                           StringComparison.OrdinalIgnoreCase)) throw new IOException("Unexpected client.");
        Write(Path.Combine(work, "waiting"), []);
        using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(60));
        await client.WaitForExitAsync(timeout.Token);
        if (client.ExitCode != 0) throw new IOException("The client did not exit cleanly.");
    }

    sealed class Transfer(Action<string> publish) : IProgress<string> {
        long next;
        public void Report(string value) {
            long now = Environment.TickCount64;
            if (now < next && !value.StartsWith("Verifying")) return;
            next = now + 250;
            publish(value);
        }
    }

    internal static async Task Prepare(string root, string op, string id, string argument) {
        string work = Work(root, id);
        Plain(work);
        string offer = Path.Combine(work,"offer.json");
        string current = "", version = "", digest = "", previous = "", installed = "";
        string? source = Environment.GetEnvironmentVariable("DC2_UPDATE_SOURCE");
        if (string.IsNullOrWhiteSpace(source)) source = null;
        string[] notes = [];
        long size = 0;
        void Publish(string phase, string message) {
            Write(Path.Combine(work, "status.json"), JsonSerializer.SerializeToUtf8Bytes(new {
                phase, message, current, version, digest, previous, installed, size, notes
            }));
        }
        using var timeout = new CancellationTokenSource(op=="--check" ? TimeSpan.FromSeconds(40) : TimeSpan.FromMinutes(30));
        await using var timer = new Timer(_ => {
            if (File.Exists(Path.Combine(work,"cancel"))) timeout.Cancel();
        }, null, 50, 200);
        var token = timeout.Token;
        try {
            var bytes = Envelope(root);
            installed = Hash(bytes);
            current = Verify(bytes).Version;
            var prior = Previous(root);
            previous = prior?.Build.Version ?? "";
            if (op=="--check") {
                if (argument is not ("Playtest" or "Stable" or "Experimental")) throw new InvalidDataException();
                Publish("checking", "Checking for updates...");
                UpdatePlan? plan = null;
                if (source == null) plan = await Check(root, current, argument, token);
                else {
                    // Offline distribution uses exactly the same pinned key and component checks.
                    var local = Envelope(source);
                    var candidate = Verify(local);
                    if (Visible(candidate.Version, argument) && Rank(candidate.Version) >= Rank(current))
                        plan = Plan(root, local, candidate);
                }
                token.ThrowIfCancellationRequested();
                if (plan == null || (plan.Build.Version==current && plan.Downloads.Length==0)) {
                    Publish("current","No update needed on this channel.");
                    return;
                }
                if (!Files(plan.Build).Contains(Marker)) throw new InvalidDataException("Incompatible release.");
                version = plan.Build.Version;
                digest = Hash(plan.Envelope);
                notes = plan.Build.Notes;
                size = plan.Size;
                Write(offer, plan.Envelope);
                Publish("offer", version==current ? "Repair available for this installation." : "A newer version is available.");
                return;
            }

            bool restore = op == "--restore";
            if (restore && (prior == null || previous != argument)) throw new InvalidDataException("Backup changed.");
            var target = restore ? Envelope(prior!.Value.Path) : File.ReadAllBytes(offer);
            var release = Verify(target);
            digest = Hash(target);
            version = release.Version;
            if (!restore && (digest!=argument || Rank(version)<Rank(current) || !Files(release).Contains(Marker)))
                throw new InvalidDataException("Offer changed.");
            Publish("transfer", restore ? "Checking the backup..." : "Checking installed files...");
            var selected = restore ? new UpdatePlan(release,target,[]) : Plan(root, target, release);
            size = selected.Size;
            await Stage(restore ? prior!.Value.Path : root, work, selected,
                new Transfer(s=>Publish("transfer",s)), token, source);
            token.ThrowIfCancellationRequested();
            Publish(restore ? "rollback" : "ready", restore ?
                "Previous build verified. Older versions may not read newer saves." : "Files verified. Save your game before restarting.");
        } catch (Exception error) {
            bool cancelled = File.Exists(Path.Combine(work,"cancel"));
            Publish("error", cancelled ? "Cancelled. No files changed." :
                error is InvalidDataException or System.Security.Cryptography.CryptographicException ?
                "Verification failed. Nothing was installed." :
                op=="--check" ? "Check unavailable. You can keep playing offline." : "Could not prepare the installation. Check disk space and retry.");
        }
    }

    static async Task<int> Main(string[] args) {
        var home = Path.TrimEndingDirectorySeparator(AppContext.BaseDirectory);
        try {
            if (!File.Exists(Path.Combine(home,Manifest)) && !File.Exists(Path.Combine(home,Pending)) &&
                !Directory.Exists(Path.Combine(home,"Game")) &&
                Directory.Exists(Path.Combine(home,"windows-native-build")) &&
                (args.Length==0 || args[0]=="--offscreen" || (args.Length==1 && Directory.Exists(args[0])))) {
                LaunchDevelopment(home,args is ["--offscreen", ..] ? args : []);
                return 0;
            }
            if (args.Length == 3 && args[0] is "--check" or "--download" or "--restore") {
                await Prepare(home,args[0],args[1],args[2]);
                return 0;
            }
            if (args.Length == 4 && args[0] is "--install" or "--recover") {
                var root = Directory.GetParent(home)!.FullName;
                string name = Path.GetFileName(home);
                if (!name.StartsWith(".ct-update-")) throw new InvalidOperationException();
                string id = Id(name[".ct-update-".Length..]);
                if (args[0]=="--install") await WaitForExit(home,int.Parse(args[1]));
                else {
                    try { using var parent = Process.GetProcessById(int.Parse(args[1]));
                          if (!parent.WaitForExit(10000)) throw new IOException("Close the launcher before retrying."); }
                    catch (ArgumentException) { }
                }
                using (Lock(root)) {
                    if (args[0]=="--recover") Recover(root);
                    else Install(root,id,args[2],args[3]);
                }
                Launch(root, LauncherExe);
                return 0;
            }
            bool offscreen = args is ["--offscreen", ..];
            if (args.Length != 0 && args is not ["--updated-play"] && !offscreen) return 2;
            using (Lock(home)) {
                string journal = Path.Combine(home, Pending);
                if (File.Exists(journal)) {
                    var dir = Work(home, File.ReadAllText(journal));
                    Plain(dir);
                    var recovery = Path.Combine(dir, "recover-" + Guid.NewGuid().ToString("N") + ".exe");
                    File.Copy(Environment.ProcessPath!, recovery);
                    Launch(dir,recovery,"--recover",Environment.ProcessId.ToString(),"-","-");
                    return 0;
                }
                Migrate(home);
            }
            Launch(home,Runtime,offscreen ? args : []);
            return 0;
        } catch (Exception e) {
            if (args.Length==0 || args[0] is "--recover" or "--install" or "--updated-play" || Directory.Exists(args[0]))
                MessageBoxW(0,"Dark Chronicle could not finish starting or updating.\n"+e.Message+
                    "\nClose other copies of the game and reopen the shortcut to recover.","Dark Chronicle",0x10);
            return 1;
        }
    }
}
