using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;

namespace ChronicleLauncher;

public partial class Launcher
{
    CancellationTokenSource? scan;
    UploadLog uploads=new(null,[]);
    List<TextureRow> validation=[];
    readonly TextBlock sessionLabel=new(){FontSize=15};
    readonly StackPanel results=new();
    string filter="Loaded",query="";
    int limit=30;
    string ReportFile=>Path.Combine(root,"saves","texture-uploads.jsonl");

    void ReadUploads(bool force,string? file=null)
    {
        file??=ReportFile;
        if(!force && uploads.When==File.GetLastWriteTime(file)) return;
        try {
            uploads=PackAudit.ReadLog(file);
            sessionLabel.Text=uploads.When is DateTime when ?
                $"{(busy?"Live":"Last session")}  ·  {uploads.Rows.Count} unique uploads  ·  {when:MMM d, h:mm tt}" :
                "No session report yet. Play to record texture uploads.";
        } catch(IOException) { sessionLabel.Text="Waiting for the game’s texture report…"; }
        DisplayTextures();
    }

    void DisplayTextures()
    {
        results.Children.Clear();
        IEnumerable<TextureRow> source=filter switch {
            "Loaded"=>uploads.Rows,
            "Issues"=>validation.Where(r=>r.Status!="Passed"),
            _=>validation
        };
        var items=source.Where(r=>r.Path.Contains(query,StringComparison.OrdinalIgnoreCase) ||
            r.Pack.Contains(query,StringComparison.OrdinalIgnoreCase) ||
            r.Status.Contains(query,StringComparison.OrdinalIgnoreCase)).ToArray();
        if(items.Length==0)
            results.Children.Add(new TextBlock{Text=query!=""?"No matches.":filter=="Loaded"?
                "No replacements uploaded in this report.":scan is {IsCancellationRequested:false}?"Checking…":"No entries.",
                Margin=new Thickness(0,10,0,0)});
        foreach(var item in items.Take(limit)) {
            var card=new StackPanel{Margin=new Thickness(0,4,0,4)};
            card.Children.Add(new TextBlock{Text=item.Path.Length>0?item.Path:item.Pack,
                FontSize=16,TextWrapping=TextWrapping.Wrap});
            card.Children.Add(new TextBlock{Text=string.Join("  ·  ",new[]{item.Status,item.Pack,item.Info}.Where(v=>v.Length>0)),
                FontSize=14,Foreground=item.Status is "Loaded" or "Passed"?gold:Brushes.LightSalmon,
                TextWrapping=TextWrapping.Wrap});
            results.Children.Add(card);
        }
        if(items.Length>limit) results.Children.Add(Btn($"Show more  ·  {limit} of {items.Length}",()=>{
            limit+=30; DisplayTextures();
        }));
    }

    async void TexturePanel(List<string> active,List<string> installed,Dictionary<string,TextBlock> summaries,
        string baseDir,string packDir,string logPath)
    {
        validation=[];
        sessionLabel.Margin=new Thickness(0,19,0,6);
        Body.Children.Add(sessionLabel);
        var search=new TextBox{Text=query,Width=245,FontSize=16,Padding=new Thickness(6,3,6,3),
            VerticalContentAlignment=VerticalAlignment.Center,Background=new SolidColorBrush(Color.FromRgb(61,37,29)),
            Foreground=Foreground,CaretBrush=gold,ToolTip="Search texture path, pack or status"};
        search.TextChanged+=(_,_)=>{ query=search.Text;limit=30;DisplayTextures(); };
        Row("Find",search,Picker(filter,new[]{"Loaded","Validation","Issues"},v=>v,v=>{
            filter=v;limit=30;DisplayTextures();
        },135));
        Body.Children.Add(results);
        Note.Text=busy?"Live uploads refresh every two seconds. Close the game to edit mods.":
            "Loaded shows the last run. Leave the launcher open during play for live updates.";
        var job=scan=new CancellationTokenSource();
        var token=job.Token;
        try {
            ReadUploads(true,logPath);
            List<TextureRow> Run()=>PackAudit.Scan(baseDir,packDir,active,installed,token);
            var rows=checking?Run():await Task.Run(Run,token);
            if(token.IsCancellationRequested) return;
            validation=rows;
            foreach(var (pack,text) in summaries) {
                var group=rows.Where(r=>r.Pack==pack).ToList();
                text.Text=string.Join("   ·   ",group.GroupBy(r=>r.Status).Select(g=>$"{g.Count()} {g.Key}"));
            }
        } catch(OperationCanceledException) { }
        catch(Exception ex) {
            if(!token.IsCancellationRequested) {
                foreach(var label in summaries.Values) label.Text="Validation unavailable";
                Note.Text=ex.Message;
            }
        } finally {
            if(scan==job) {
                scan=null;
                if(!token.IsCancellationRequested) DisplayTextures();
            }
            job.Dispose();
        }
    }
}
