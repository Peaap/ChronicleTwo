using System.Diagnostics;
using System.IO;
using System.Windows;
using System.Windows.Controls;

namespace ChronicleLauncher;

public partial class Launcher
{
    bool installing, searching;
    UpdatePlan? plan;
    string updateMessage="Checking GitHub Releases…";
    string Channel=>profile.Preferences.Read()["channel"]?.GetValue<string>() ?? "Playtest";
    readonly TextBlock progressText=new(){TextWrapping=TextWrapping.Wrap,Margin=new Thickness(0,12,0,12)};
    CancellationTokenSource? transfer;
    void OpenUpdates(object sender,RoutedEventArgs e)=>Navigate("Updates");

    async void CheckUpdates() {
        if(!packaged || searching || installing) return;
        searching=true;
        plan=null;
        updateMessage="Checking GitHub Releases…";
        if(tab=="Updates") Navigate(tab);
        try {
            using var timeout=new CancellationTokenSource(TimeSpan.FromSeconds(40));
            plan=await Updates.Check(AppContext.BaseDirectory,releases[0].Version,Channel,timeout.Token);
            updateMessage=plan==null ? "No newer release on this channel." :
                plan.Build.Version!=releases[0].Version ? $"Available   v{plan.Build.Version}" :
                plan.Downloads.Length==0 ? "Up to date. All installed files verified." : "Some installed files need repair.";
        } catch(Exception ex) {
            updateMessage="Update check unavailable. You can still play offline. "+ex.Message;
        } finally {
            searching=false;
            gameUpdates?.Publish(plan,releases[0].Version);
            if(gameUpdates!=null && !IsVisible && gameUpdates.Offer==null) Close();
            UpdateLink.Content=plan==null || plan.Downloads.Length==0 ? "Updates" :
                plan.Build.Version==releases[0].Version ? "Repair installation" : $"Update available   ·   v{plan.Build.Version}";
            if(tab=="Updates" && !installing) Navigate(tab);
        }
    }
    void UpdatePage() {
        Note.Text="Game data and player profiles stay separate from updates.";
        void Text(string value)=>Body.Children.Add(new TextBlock{Text=value,TextWrapping=TextWrapping.Wrap,Margin=new Thickness(0,5,0,8)});
        Text($"Installed   v{releases[0].Version}    ·    {Channel}");
        progressText.Text=updateMessage;
        Body.Children.Add(progressText);
        if(installing) {
            Body.Children.Add(Btn("Cancel download",()=>transfer?.Cancel()));
            return;
        }
        if(searching) return;
        if(plan!=null && plan.Downloads.Length>0) {
            Text($"{plan.Size/1048576.0:F1} MB   ·   "+string.Join(", ",plan.Downloads.Select(c=>Path.GetFileNameWithoutExtension(c.Name))));
            foreach(var note in plan.Build.Notes) Text("•  "+note);
            if(!busy) {
                Body.Children.Add(Btn(plan.Build.Version==releases[0].Version ? "Repair files" : "Install update",()=>Install(false)));
                if(ready && plan.Build.Version!=releases[0].Version) Body.Children.Add(Btn("Update and play",()=>Install(true)));
            } else Text("Close the game before installing.");
        }
        Body.Children.Add(Btn("Check for updates",CheckUpdates));
        var choices=new WrapPanel{Margin=new Thickness(0,10,0,10)};
        foreach(var channel in new[]{"Stable","Playtest","Experimental"}) {
            var button=Btn(channel,()=>{
                profile.Preferences.Update(p=>p["channel"]=channel);
                CheckUpdates();
            });
            button.IsEnabled=Channel!=channel;
            button.Padding=new Thickness(10,5,10,5);
            choices.Children.Add(button);
        }
        Body.Children.Add(choices);
        if(busy) return;
        var previous=new DirectoryInfo(AppContext.BaseDirectory).EnumerateDirectories(".ct-previous-*")
            .Where(d=>File.Exists(Path.Combine(d.FullName,Updates.Manifest))).OrderByDescending(d=>d.CreationTimeUtc).FirstOrDefault();
        if(previous!=null) Body.Children.Add(Btn("Restore previous installation",()=>Install(false,previous.FullName)));
    }

    async void Install(bool play,string? rollback=null) {
        if(!packaged || installing || importing || Running() || searching) return;
        if(rollback!=null && MessageBox.Show(this,"Restore the previous build? Back up your saves first. Older builds may not read newer saves.",
            "Restore installation",MessageBoxButton.YesNo)!=MessageBoxResult.Yes) return;
        var dir=AppContext.BaseDirectory;
        var work=Path.Combine(dir,".ct-update-"+Guid.NewGuid().ToString("N"));
        bool launched=false;
        try {
            installing=true;
            Play.IsEnabled=Setup.IsEnabled=Tabs.IsEnabled=UpdateLink.IsEnabled=false;
            transfer=new CancellationTokenSource(TimeSpan.FromMinutes(30));
            var token=transfer.Token;
            updateMessage="Preparing files…";
            Navigate("Updates");
            var status=new Progress<string>(s=>progressText.Text=s);
            Directory.CreateDirectory(work);
            if(rollback!=null) {
                var bytes=File.ReadAllBytes(Path.Combine(rollback,Updates.Manifest));
                plan=new(Updates.Verify(bytes),bytes,[]);
            }
            var chosen=plan ?? throw new InvalidOperationException("Check for updates first.");
            await Task.Run(()=>Updates.Stage(rollback??dir,work,chosen,status,token),token);
            token.ThrowIfCancellationRequested();
            if(Running()) throw new IOException("Close the game before updating.");
            var exe=Path.Combine(work,"apply.exe");
            File.Copy(Path.Combine(dir,Updates.LauncherExe),exe);
            var start=new ProcessStartInfo(exe){WorkingDirectory=work,UseShellExecute=false};
            foreach(var arg in new[]{"--apply",Environment.ProcessId.ToString(),play?"play":"restart"}) start.ArgumentList.Add(arg);
            using var helper=Process.Start(start) ?? throw new IOException("Cannot start updater.");
            launched=true;
            installing=false;
            Close();
        } catch(Exception ex) {
            updateMessage=ex is OperationCanceledException ? "Download cancelled." : "Installation stopped. "+ex.Message;
            if(rollback!=null) plan=null;
        } finally {
            transfer?.Dispose();
            transfer=null;
            if(!launched) {
                installing=false;
                Tabs.IsEnabled=UpdateLink.IsEnabled=true;
                Safe(Refresh);
                try { if(Directory.Exists(work)) Directory.Delete(work,true); } catch(IOException) { }
            }
        }
    }
}
