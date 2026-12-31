using static ChronicleLauncher.Updates;
namespace ChronicleLauncher;

// Kept exclusively for the preview.4 migration fixture. Deployed WPF
// launchers perform these operations before transferring control to Home.
static class LegacySwap {
    static readonly string[] Managed=["Game","START HERE.txt",Manifest,LauncherExe];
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
}
