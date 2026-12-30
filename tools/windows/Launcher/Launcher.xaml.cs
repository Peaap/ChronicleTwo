using System.Diagnostics;
using System.IO;
using System.Text.Json.Nodes;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;

namespace ChronicleLauncher;

public partial class Launcher : Window
{
    readonly string repo, build, root, data;
    readonly Profile profile;
    readonly bool checking;
    readonly bool packaged;
    bool importing;
    GameUpdateSession? gameUpdates;
    readonly Brush gold = new SolidColorBrush(Color.FromRgb(245,194,92));
    string tab = "Home";
    string? chosen;
    Slot? selected;
    bool busy, ready;
    readonly DispatcherTimer poll = new(){Interval=TimeSpan.FromSeconds(2)};

    [STAThread]
    static int Main(string[] args)
    {
        string? check = args.Length==3 && args[1]=="--check" ? args[2] : null;
        try {
            var app = new Application();
            if(args.Length==3 && args[0]=="--apply") {
                Updates.Apply(int.Parse(args[1]),args[2]=="play");
                return 0;
            }
            bool playUpdated=args.Length==1 && args[0]=="--updated-play";
            if(playUpdated) args=[];
            var source = Path.Combine(AppContext.BaseDirectory,"ChronicleTwo-source");
            if(!Directory.Exists(source))
                source=Path.GetFullPath(Path.Combine(AppContext.BaseDirectory,"../../ChronicleTwo-source"));
            var window = new Launcher(args.Length>0 ? Path.GetFullPath(args[0]) : source,check);
            if(playUpdated && window.packaged && window.ready)
                window.Loaded+=(_,_)=>window.Launch(window.Play,new RoutedEventArgs());
            if (check!=null) { window.Verify(check); return 0; }
            return app.Run(window);
        } catch(Exception ex) {
            if(check!=null) File.WriteAllText(Path.Combine(check,"check.log"),ex.ToString());
            else MessageBox.Show(ex.Message,"Dark Chronicle");
            return 1;
        }
    }

    Launcher(string source,string? check)
    {
        repo = source;
        var parent = Directory.GetParent(repo)!.FullName;
        var game = Path.Combine(AppContext.BaseDirectory,"Game");
        packaged = check==null && (File.Exists(Path.Combine(game,"data_version.json")) ||
            File.Exists(Path.Combine(AppContext.BaseDirectory,Updates.Manifest)));
        build = packaged ? game : Path.Combine(parent,"windows-native-build");
        if(check!=null && !string.Equals(Path.GetFullPath(check),Path.Combine(build,"launcher-check","ui"),
            StringComparison.OrdinalIgnoreCase)) throw new InvalidOperationException("Use start-launcher.ps1 -Check.");
        data = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"chronicletwo");
        root = check ?? (packaged ? Path.Combine(data,"playtest") : Path.Combine(parent,"windows-native-profile"));
        checking = check!=null;
        profile = new(root,checking ? Path.Combine(root,"test-data") : data);
        InitializeComponent();
        if(packaged) {
            Setup.Content="Import PAL disc image";
            Closing+=(_,e)=>{
                if(importing || installing) e.Cancel=true;
                else if(gameUpdates!=null && (searching || gameUpdates.Offer!=null)) {
                    e.Cancel=true;
                    Hide();
                }
            };
            UpdateLink.Visibility=Visibility.Visible;
            Loaded+=(_,_)=>CheckUpdates();
        }
        ShowHighlights();
        var scale = Math.Min(1,Math.Min(SystemParameters.WorkArea.Width/1280,SystemParameters.WorkArea.Height/720));
        Width=1280*scale; Height=720*scale;
        BitmapImage? Asset(string file) {
            var path=Path.Combine(build,"Launcher","assets",file);
            return File.Exists(path)?new BitmapImage(new Uri(path)):null;
        }
        Art.Source=Asset("key-art.jpg");
        Logo.Source=Asset("logo.png");
        if(Logo.Source==null) Fallback.Visibility=Visibility.Visible;
        var prefs=profile.Preferences.Read();
        chosen=prefs["slot"]?.GetValue<string>();
        QuitAfter.IsChecked=prefs["close"]?.GetValue<bool>() ?? true;
        QuitAfter.Click+=(_,_)=>Safe(()=>profile.Preferences.Update(p=>p["close"]=QuitAfter.IsChecked==true));
        Refresh();
        poll.Tick+=(_,_)=>{
            if(busy!=Running()) Safe(Refresh);
            else if(tab=="Mods" && busy) Safe(()=>ReadUploads(false));
        };
        Closed+=(_,_)=>{ poll.Stop(); scan?.Cancel(); };
        Activated+=(_,_)=>{if(!busy && tab=="Home") Safe(Refresh);};
        if(!checking) poll.Start();
    }

    void Safe(Action action)
    {
        try { action(); }
        catch(Exception ex) when (!checking) {
            MessageBox.Show(ex.Message,"Dark Chronicle",MessageBoxButton.OK,MessageBoxImage.Warning);
        }
    }
    bool Running() => !checking && Process.GetProcessesByName("darkchronicle-raster").Length!=0;
    string Exe => Path.Combine(build,"darkchronicle-raster.exe");
    string Compiled => packaged ? Exe : Path.Combine(build,"darkchronicle-raster-build.exe");
    void Refresh()
    {
        if(importing || installing) return;
        busy=Running();
        var version=new Document(packaged ? Path.Combine(build,"data_version.json") :
            Path.Combine(repo,"tools/kazarov/data_version.json")).Read()["data_version"];
        try {
            ready=version!=null && JsonNode.DeepEquals(version,new Document(Path.Combine(data,"data.json")).Read()["data_version"])
                && (File.Exists(Path.Combine(data,"data.zip")) || Directory.Exists(Path.Combine(data,"data")));
        } catch(System.Text.Json.JsonException) { ready=false; }
        var slots=profile.Slots().Where(s=>s.Usable);
        selected=chosen==null ? slots.FirstOrDefault() : slots.FirstOrDefault(s=>s.FileName==chosen);
        ContinueTitle.Text=selected==null?"Title screen":"Continue from "+selected.Location.Split(" · ")[0];
        Detail.Text=selected?.Details ?? "Start a new game or load a save in game";
        Play.Content=busy?"Playing":ready?"Play":"Set up";
        Play.IsEnabled=Setup.IsEnabled=!busy;
        Status.Text=busy?"Game running":!ready?"Game data setup required":!File.Exists(Compiled)?
            (packaged?"Missing game files. Extract the full ZIP again.":"Build the game first"):
            selected==null?"Ready to play":"Ready  ·  "+selected.Location;
        Navigate(tab);
    }
    Button Btn(object content,Action click)
    {
        var b=new Button{Content=content};
        b.Click+=(_,_)=>Safe(click);
        return b;
    }
    void Navigate(string name)
    {
        scan?.Cancel();
        Body.IsEnabled=!busy || name=="Mods" || name=="Release notes" || name=="Updates";
        tab=name;
        Tabs.Children.Clear();
        foreach(var label in new[]{"Home","Gameplay","Graphics","Controls","Mods","Saves"}) {
            var b=Btn(label,()=>Navigate(label));
            b.FontWeight=FontWeights.Bold; b.FontSize=19; b.Padding=new Thickness(12,0,12,5);
            b.Background=Brushes.Transparent;
            if(label==name) b.Foreground=gold;
            Tabs.Children.Add(new Border{BorderThickness=new Thickness(0,5,0,0),
                BorderBrush=label==name?gold:Brushes.Transparent,Child=b});
        }
        bool home=name=="Home";
        Home.Visibility=home?Visibility.Visible:Visibility.Collapsed;
        Page.Visibility=home?Visibility.Collapsed:Visibility.Visible;
        Canvas.SetLeft(Art,home?497:-20);
        Body.Children.Clear(); Heading.Text=name; Scroller.ScrollToTop();
        Note.Text="Changes are saved automatically for the next launch.";
        switch(name) {
            case "Updates": UpdatePage(); break;
            case "Gameplay": GameplayPage(); break;
            case "Graphics": GraphicsPage(); break;
            case "Controls": ControlsPage(); break;
            case "Mods": ModsPage(); break;
            case "Saves": SavesPage(); break;
            case "Release notes": ReleasePage(); break;
        }
    }
    void Choose(object sender,RoutedEventArgs e)=>Safe(()=>Navigate("Saves"));
    void Drag(object sender,MouseButtonEventArgs e) { if(e.LeftButton==MouseButtonState.Pressed) DragMove(); }
    void Minimize(object sender,RoutedEventArgs e)=>WindowState=WindowState.Minimized;
    void CloseWindow(object sender,RoutedEventArgs e)=>Close();
    async Task ImportDisc()
    {
        if(importing || Running()) return;
        var picker=new Microsoft.Win32.OpenFileDialog {
            Title="Choose your Dark Chronicle PAL disc image",Filter="Disc images (*.iso)|*.iso"
        };
        if(picker.ShowDialog(this)!=true) return;
        if(ready && MessageBox.Show(this,"Replace the existing local game data? Your saves will stay in place.",
            "Import game data",MessageBoxButton.YesNo)!=MessageBoxResult.Yes) return;
        try {
            Directory.CreateDirectory(data);
            using var gate=File.Open(Path.Combine(data,".import.lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None);
            importing=true;
            Play.IsEnabled=Setup.IsEnabled=false;
            Status.Text="Importing game data. Please keep the launcher open.";
            var info=new ProcessStartInfo(Path.Combine(build,"dc2data.exe")){
                WorkingDirectory=build,UseShellExecute=false,CreateNoWindow=true,
                RedirectStandardError=true,RedirectStandardOutput=true
            };
            foreach(var arg in new[]{"extract",picker.FileName,Path.Combine(data,"data")}) info.ArgumentList.Add(arg);
            using var process=Process.Start(info) ?? throw new IOException("Could not start the disc importer.");
            var output=process.StandardOutput.ReadToEndAsync();
            var errors=process.StandardError.ReadToEndAsync();
            await process.WaitForExitAsync();
            var log=Path.Combine(data,"launcher-setup.log");
            await File.WriteAllTextAsync(log,(await output)+Environment.NewLine+(await errors));
            if(process.ExitCode!=0) throw new IOException("Import failed. Check your PAL ISO and see "+log);
        } catch(Exception ex) {
            MessageBox.Show(this,ex.Message,"Game data setup",MessageBoxButton.OK,MessageBoxImage.Warning);
        } finally {
            importing=false;
            Safe(Refresh);
        }
    }
    void OpenSetup(object sender,RoutedEventArgs e)=>Safe(()=>{
        if(packaged) { _=ImportDisc(); return; }
        var info=new ProcessStartInfo("powershell.exe"){UseShellExecute=false,CreateNoWindow=true};
        foreach(var a in new[]{"-NoProfile","-ExecutionPolicy","Bypass","-File",Path.Combine(repo,"tools/windows/launcher.ps1")})
            info.ArgumentList.Add(a);
        Process.Start(info);
        Close();
    });
    ProcessStartInfo GameStart()
    {
        var info=new ProcessStartInfo(Exe){WorkingDirectory=build,UseShellExecute=false};
        foreach(var a in new[]{"--run-dir",root,"--data",Path.Combine(data,"data")}) info.ArgumentList.Add(a);
        info.Environment["DC2_NATIVE_60"]="1";
        info.Environment["DC2_FIRST_FLOOR_60"]="0";
        info.Environment["DC2_LAUNCH_LANGUAGE"]=(profile.Preferences.Read()["language"]?.GetValue<int>()??1).ToString();
        info.Environment.Remove("DC2_LAUNCH_SAVE");
        if(selected!=null) info.Environment["DC2_LAUNCH_SAVE"]=selected.FileName;
        return info;
    }
    async void LaunchPackaged() {
        GameUpdateSession? session=null;
        try {
            var info=GameStart();
            session=GameUpdateSession.Attach(info);
            using var game=Process.Start(info) ?? throw new IOException("Could not start the game.");
            gameUpdates=session;
            session?.Publish(plan,releases[0].Version);
            if(QuitAfter.IsChecked==true) {
                if(session==null || (!searching && session.Offer==null)) { Close(); return; }
                Hide();
            } else Refresh();
            await game.WaitForExitAsync();
            gameUpdates=null;
            if(session?.Requested(game.ExitCode)==true) {
                Show();
                Refresh();
                Navigate("Updates");
                if(!busy && !searching && ReferenceEquals(plan,session.Offer)) Install(true);
            } else if(!IsVisible) Close();
            else Refresh();
        } catch(Exception ex) {
            Show();
            MessageBox.Show(this,ex.Message,"Dark Chronicle",MessageBoxButton.OK,MessageBoxImage.Warning);
        } finally {
            if(ReferenceEquals(session,gameUpdates)) gameUpdates=null;
            session?.Dispose();
        }
    }
    void Launch(object sender,RoutedEventArgs e)=>Safe(()=>{
        if(checking || importing || installing || gameUpdates!=null || Running()) return;
        if(!ready){ OpenSetup(sender,e); return; }
        if(packaged) {
            Directory.CreateDirectory(root);
            LaunchPackaged();
            return;
        }
        using var gate=File.Open(Path.Combine(build,".kazarov-build.lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None);
        if(!File.Exists(Compiled)) throw new FileNotFoundException("Run Build.cmd before launching the game.");
        File.Copy(Compiled,Exe,true);
        Process.Start(GameStart())?.Dispose();
        if(QuitAfter.IsChecked==true) Close();
        else Refresh();
    });
}
