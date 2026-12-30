using System.Diagnostics;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Text;

namespace ChronicleLauncher;

// Only a version label and a confirmation cross the process boundary.
// The launcher keeps ownership of the verified plan and installer.
internal sealed class GameUpdateSession : IDisposable
{
    const string Key="DC2_UPDATE_SESSION";
    readonly string name=@"Local\ChronicleTwo.Update."+Guid.NewGuid().ToString("N");
    readonly MemoryMappedFile mapping;
    readonly MemoryMappedViewAccessor view;
    public UpdatePlan? Offer { get; private set; }

    GameUpdateSession() {
        mapping=MemoryMappedFile.CreateNew(name,64);
        try { view=mapping.CreateViewAccessor(); }
        catch { mapping.Dispose(); throw; }
    }
    public static GameUpdateSession? Attach(ProcessStartInfo info) {
        info.Environment.Remove(Key);
        try {
            var session=new GameUpdateSession();
            info.Environment[Key]=session.name;
            return session;
        } catch(Exception ex) when(ex is IOException or UnauthorizedAccessException) {
            return null; // IPC is optional for offline play.
        }
    }
    public void Publish(UpdatePlan? plan,string installed) {
        if(Offer!=null || plan==null || plan.Downloads.Length==0 ||
            Updates.Rank(plan.Build.Version)<=Updates.Rank(installed)) return;
        var bytes=Encoding.ASCII.GetBytes(plan.Build.Version);
        if(bytes.Length>=60) return;
        Offer=plan;
        view.WriteArray(4,bytes,0,bytes.Length);
        Thread.MemoryBarrier();
        view.Write(0,1);
    }
    public bool Requested(int exitCode) => exitCode==0 && Offer!=null && view.ReadInt32(0)==2;
    public void Dispose() {
        view.Dispose();
        mapping.Dispose();
    }
}
