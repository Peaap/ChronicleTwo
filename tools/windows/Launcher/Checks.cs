using System.IO;
using System.IO.Compression;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace ChronicleLauncher;

public partial class Launcher
{
    void Verify(string dir)
    {
        static void Require(bool condition,string what) {
            if(!condition) throw new InvalidDataException(what);
        }
        void Click(Button button)=>button.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
        void Capture(string name,bool navigate=true) {
            if(navigate) Navigate(name);
            Surface.Measure(new Size(1280,720));
            Surface.Arrange(new Rect(0,0,1280,720));
            Surface.UpdateLayout();
            var bmp=new RenderTargetBitmap(1280,720,96,96,PixelFormats.Pbgra32);
            bmp.Render(Surface);
            var png=new PngBitmapEncoder();
            png.Frames.Add(BitmapFrame.Create(bmp));
            using var stream=File.Create(Path.Combine(dir,name+".png"));
            png.Save(stream);
        }
        Require(Art.Source!=null && Logo.Source!=null,"Missing handoff assets");
        var slots=profile.Slots().Where(s=>s.Usable).ToArray();
        Require(slots.Length>0,"Provide copied saves for the check");
        SelectSlot(null);
        Capture("Home");
        Require(Tabs.ActualWidth+20<Status.TranslatePoint(new Point(0,0),Surface).X,"Tabs overlap status");
        Require(ReleaseTitle.Text.Contains(releases[0].Version) && ReleaseTitle.ActualWidth<=450 &&
            Setup.TranslatePoint(new Point(0,Setup.ActualHeight),Surface).Y<=632,"Release block overlaps navigation");
        foreach(var line in Highlights.Children.OfType<TextBlock>()) {
            line.Measure(new Size(double.PositiveInfinity,double.PositiveInfinity));
            Require(line.DesiredSize.Width<=450,"Release highlight too wide");
        }
        Click(NotesLink);
        Require(tab=="Release notes" && Body.Children.Count>1,"Release notes link");
        Capture("Release notes");
        Click(((Border)Tabs.Children[0]).Child as Button ?? throw new InvalidDataException("Home tab"));
        Require(tab=="Home","Return from release notes");
        Capture("Saves");
        Click(Body.Children.OfType<Button>().First(b=>b.IsEnabled));
        Require(GameStart().Environment["DC2_LAUNCH_SAVE"]==slots[0].FileName,"Save selection");
        SelectSlot("");
        Require(!GameStart().Environment.ContainsKey("DC2_LAUNCH_SAVE"),"Title selection");
        SelectSlot(null);
        Require(GameStart().ArgumentList.Contains(dir),"Profile argument");
        using(var zip=ZipFile.OpenRead(profile.Backup()))
            foreach(var slot in slots) Require(zip.GetEntry(slot.FileName)!=null,"Backup missing slot");
        profile.Config.Update(c=>{ c["preserve"]=42; Document.Group(c,"video")["anisotropy"]=0; });
        profile.Balance.Update(doc=>doc.Clear());
        Require(ResolveBalance(profile.Balance.Read()).Name=="Enhanced","Default balance");
        Click((Button)((Border)Tabs.Children[1]).Child);
        Require(tab=="Gameplay","Gameplay tab");
        Capture("Gameplay");
        SelectBalance("Original");
        Require(ResolveBalance(profile.Balance.Read()).Rules["fp_percent"]!.GetValue<int>()==100,"Original FP");
        Click(Body.Children.OfType<Button>().Single());
        var copied=ResolveBalance(profile.Balance.Read());
        Require(copied.Name=="Custom" && copied.Rules["abs_growth_percent"]!.GetValue<int>()==50,
            "Customize copies selected preset");
        SetGuaranteedSpheda(true);
        SetFastFishing(true);
        SelectBalance("Custom","fp_percent",1000);
        SelectBalance("Custom","abs_growth_percent",35);
        SelectBalance("Custom","abs_overflow",true);
        SelectBalance("Hardcore");
        SelectBalance("Custom");
        var restored=ResolveBalance(profile.Balance.Read()).Rules;
        Require(profile.Balance.Read()["guaranteed_spheda"]!.GetValue<bool>() &&
            profile.Balance.Read()["fast_fishing"]!.GetValue<bool>() &&
            restored["fp_percent"]!.GetValue<int>()==1000 && restored["abs_growth_percent"]!.GetValue<int>()==35 &&
            restored["abs_overflow"]!.GetValue<bool>(),"Retained custom balance");
        Navigate("Gameplay");
        Capture("Custom",false);
        Capture("Graphics");
        var box=Body.Children.OfType<DockPanel>().SelectMany(p=>p.Children.OfType<CheckBox>()).First();
        box.IsChecked=true;
        box.RaiseEvent(new RoutedEventArgs(CheckBox.ClickEvent));
        Require(profile.Config.Read()["video"]!["fullscreen"]!.GetValue<bool>(),"Fullscreen");
        Capture("Controls");
        Require(Body.Children.OfType<DockPanel>().SelectMany(p=>p.Children.OfType<TextBlock>())
            .Any(t=>t.Text=="Charged attack"),"Charged attack row");
        Bind("bindings","field_attack","H");
        Bind("bindings","field_charge","G");
        Bind("gamepad_bindings","field_attack","a");
        Bind("gamepad_bindings","field_charge","lefttrigger");
        var inputs=profile.Config.Read()["input"]!;
        Require(inputs["bindings"]!["field_attack"]![0]!.ToString()=="H" &&
            inputs["bindings"]!["field_charge"]![0]!.ToString()=="G" &&
            inputs["gamepad_bindings"]!["field_attack"]![0]!.ToString()=="a" &&
            inputs["gamepad_bindings"]!["field_charge"]![0]!.ToString()=="lefttrigger","Independent charge bindings");
        Bind("gamepad_bindings","field_charge","Unbound");
        Require(profile.Config.Read()["input"]!["gamepad_bindings"]!["field_charge"]!.AsArray().Count==0,"Clear charge");
        foreach(var group in new[]{"bindings","gamepad_bindings"}) {
            Bind(group,"field_charge","Default");
            Require(profile.Config.Read()["input"]![group]!["field_charge"]==null,"Restore hold to charge");
            Bind(group,"field_attack","Default");
        }
        Bind("bindings","cross","Space");
        Bind("gamepad_bindings","square","x");
        var doc=profile.Config.Read();
        Require(doc["input"]!["bindings"]!["cross"]![0]!.GetValue<string>()=="Space" &&
            doc["input"]!["gamepad_bindings"]!["square"]![0]!.GetValue<string>()=="x" &&
            doc["preserve"]!.GetValue<int>()==42,"Bindings / config preservation");
        Bind("bindings","cross","Default");
        Require(profile.Config.Read()["input"]!["bindings"]!["cross"]==null,"Reset binding");
        profile.Config.Update(c=>{ c.Remove("preserve"); Document.Group(c,"video")["fullscreen"]=false; });
        foreach(var p in new[]{"Test A","Test B"}) Directory.CreateDirectory(Path.Combine(profile.PackDir,p));
        var basis=Path.Combine(dir,"test-data","data","textures");
        Directory.CreateDirectory(basis);
        var png=File.ReadAllBytes(Path.Combine(dir,"Home.png"));
        File.WriteAllBytes(Path.Combine(basis,"wall.png"),png);
        File.WriteAllBytes(Path.Combine(basis,"bad.png"),png);
        var folder=Path.Combine(profile.PackDir,"Test A","textures");
        Directory.CreateDirectory(folder);
        File.WriteAllBytes(Path.Combine(folder,"wall.png"),png);
        File.WriteAllBytes(Path.Combine(folder,"bad.png"),[1,2,3]);
        File.WriteAllBytes(Path.Combine(folder,"unknown.png"),png);
        using(var output=File.Create(Path.Combine(profile.PackDir,"Test B.zip")))
        using(var zip=new ZipArchive(output,ZipArchiveMode.Create))
        using(var asset=zip.CreateEntry("textures/wall.png").Open()) asset.Write(png);
        File.WriteAllText(ReportFile,"{\"session\":1}\n{\"pack\":\"Test A\",\"path\":\"textures/wall.png\"}\n");
        profile.SavePacks(["Test A","Test B"]);
        Capture("Mods");
        Require(uploads.Rows.Count==1 && validation.Count==4 &&
            new[]{"Unmatched","Invalid","Conflict","Passed"}.All(s=>validation.Any(r=>r.Status==s)),
            "Validation: "+string.Join(" / ",validation));
        Require(profile.Packs.Read()["load_order"]![0]!.GetValue<string>()=="Test B","Pack priority");
        Click(((DockPanel)Body.Children[1]).Children.OfType<Button>().Single(b=>b.Content.ToString()=="↓"));
        Require(profile.ActivePacks()[0]=="Test B","Pack reorder");
        Require(validation.Single(r=>r.Status=="Passed").Pack=="Test B","Conflict after priority change");
        var actual=new Profile(dir,data);
        Body.Children.Clear();
        ShowPacks(actual,data,Path.Combine(build,"launcher-check","saves","texture-uploads.jsonl"));
        Capture("Session",false);
        File.WriteAllLines(Path.Combine(dir,"pack-audit.tsv"),validation.Select(r=>$"{r.Pack}\t{r.Status}\t{r.Path}\t{r.Info}"));
        filter="Validation"; DisplayTextures();
        Capture("Validation",false);
        File.WriteAllText(Path.Combine(dir,"check.log"),$"PASS {slots.Length} saves, backup, launch arguments, gameplay presets, settings, bindings, priority, release notes, validation, {uploads.Rows.Count} uploads and ten captures");
    }
}
