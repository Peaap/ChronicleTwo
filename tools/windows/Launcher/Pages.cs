using System.Diagnostics;
using System.IO;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Media;

namespace ChronicleLauncher;

public partial class Launcher
{
    void Row(string title,params FrameworkElement[] fields)
    {
        var row=new DockPanel{Margin=new Thickness(0,4,0,4),MinHeight=37};
        foreach(var field in fields.Reverse()) {
            DockPanel.SetDock(field,Dock.Right);
            field.Margin=new Thickness(5,0,0,0);
            row.Children.Add(field);
        }
        row.Children.Add(new TextBlock{Text=title,VerticalAlignment=VerticalAlignment.Center,
            TextTrimming=TextTrimming.CharacterEllipsis,ToolTip=title});
        Body.Children.Add(row);
    }

    Button Picker<T>(string caption,IEnumerable<T> options,Func<T,string> label,Action<T> save,int width=184,Action? clearPad=null)
    {
        var menu=new ContextMenu{Placement=PlacementMode.Bottom,MaxHeight=355,MinWidth=width,
            Background=new SolidColorBrush(Color.FromRgb(61,37,29)),Foreground=Foreground};
        var button=Btn(caption+"  ▾",()=>menu.IsOpen=true);
        menu.PlacementTarget=button;
        if(clearPad!=null) {
            void ClearOnEscape(object sender,KeyEventArgs e) {
                if(e.Key!=Key.Escape) return;
                e.Handled=true;
                if(e.IsRepeat) return;
                menu.IsOpen=false;
                Safe(()=>{ clearPad(); button.Content="Unbound  ▾"; button.ToolTip="Unbound"; });
            }
            button.PreviewKeyDown+=ClearOnEscape;
            menu.PreviewKeyDown+=ClearOnEscape;
        }
        button.Width=width;
        foreach(var value in options) {
            var item=new MenuItem{Header=label(value)};
            item.Click+=(_,_)=>Safe(()=>{ save(value); button.Content=label(value)+"  ▾"; if(clearPad!=null) button.ToolTip=label(value); });
            menu.Items.Add(item);
        }
        return button;
    }
    void Save(string section,Action<JsonObject> edit)
    {
        if(Running()) throw new IOException("Close the game before changing settings.");
        profile.Config.Update(doc=>edit(Document.Group(doc,section)));
    }
    void Option<T>(JsonObject values,string section,string title,string key,T fallback,T[] options,Func<T,string>? label=null)
        where T:notnull
    {
        label??=v=>v.ToString()!;
        var current=values[key] is JsonNode n?n.GetValue<T>():fallback;
        Row(title,Picker(label(current),options,label,v=>Save(section,g=>g[key]=JsonSerializer.SerializeToNode(v))));
    }
    void Toggle(JsonObject values,string section,string title,string key,bool fallback=false)
    {
        var box=new CheckBox{IsChecked=values[key]?.GetValue<bool>()??fallback,VerticalAlignment=VerticalAlignment.Center};
        box.Click+=(_,_)=>Safe(()=>{
            try { Save(section,g=>g[key]=box.IsChecked==true); }
            catch { box.IsChecked=box.IsChecked!=true; throw; }
        });
        Row(title,box);
    }
    void GraphicsPage()
    {
        var video=Document.Group(profile.Config.Read(),"video");
        const string section="video";
        string Lang(int id)=>new[]{"Ask in game","English","French","German","Italian","Spanish"}[id];
        var language=profile.Preferences.Read()["language"]?.GetValue<int>()??1;
        Row("Game language",Picker(Lang(language),Enumerable.Range(0,6),Lang,
            id=>profile.Preferences.Update(doc=>doc["language"]=id)));
        Toggle(video,section,"Fullscreen","fullscreen");
        var width=video["width"]?.GetValue<int>()??0;
        string Resolution((int w,int h) v)=>v.w==0?"Auto":$"{v.w} × {v.h}";
        Row("Window size",Picker(Resolution((width,video["height"]?.GetValue<int>()??0)),
            new[]{(0,0),(1280,720),(1600,900),(1920,1080),(1920,1200),(2560,1440),(3440,1440),(3840,2160)},
            Resolution,v=>Save(section,g=>{g["width"]=v.Item1; g["height"]=v.Item2;})));
        Option(video,section,"Render resolution","render_height",0,[0,720,900,1080,1440,2160],v=>v==0?"Auto":v+"p");
        Option(video,section,"NVIDIA DLSS","dlss","off",["off","quality","balanced","performance","dlaa"],s=>s.ToUpperInvariant());
        Toggle(video,section,"Vertical sync","vsync",true);
        Toggle(video,section,"Shadows","shadows",true);
        Toggle(video,section,"Supersampling","supersampling",true);
        Toggle(video,section,"Smooth scaling","smooth_scaling",true);
        Option(video,section,"Texture filtering","anisotropy",16,[0,2,4,8,16],v=>v==0?"Off":v+"×");
        Option(video,section,"Frame cap","max_fps",0.0,[0,30,50,60,75,90,100,120,144,165,180,240,360],v=>v==0?"Auto":v+" FPS");
        Toggle(video,section,"Show FPS","show_fps");
        Option(video,section,"Menu scale","ui_scale",1.0,[.5,.75,1,1.25,1.5],v=>v.ToString("P0"));
        Option(video,section,"HUD scale","hud_scale",0.0,[0,.5,.75,1,1.25,1.5],v=>v==0?"Match menu":v.ToString("P0"));
    }

    static readonly (string id,string keys)[] actions=[
        ("cross","Mouse1, Space"),("circle","Mouse2"),("square","E"),("triangle","Tab"),
        ("l1","Z"),("r1","F, X"),("l2","Q"),("r2","R"),("l3","V"),("r3","Mouse3, B"),
        ("start","Return"),("select","Backspace, C"),("lx-","A"),("lx+","D"),("ly-","W"),("ly+","S")];
    // Matches field_input::actions. Dungeon and town may reuse a physical input.
    static readonly (string id,string label,string button,int scope)[] gameplayActions=[
        ("field_attack","Attack","cross",1),("field_charge","Charged attack","",1),
        ("field_aim","Ranged attack","l1",1),
        ("field_guard","Guard","r1",1),("field_lock","Lock on","circle",1),
        ("field_map","Dungeon map","select",1),("field_interact","Town interact","cross",2),
        ("field_item","Use item / key","square",3),("field_switch","Swap character","l3",3),
        ("field_ride","Ridepod","r3",1),("field_view","First person","r2",3),
        ("field_menu","Open menu","triangle",3)];
    void Bind(string group,string id,string key)
    {
        Save("input",input=>{
            var bindings=Document.Group(input,group);
            if(key=="Default") bindings.Remove(id);
            else if(group=="gamepad_bindings" && key=="Unbound") bindings[id]=new JsonArray();
            else {
                var scope=gameplayActions.FirstOrDefault(a=>a.id==id).scope;
                foreach(var other in gameplayActions) {
                    if(other.id==id || (scope & other.scope)==0) continue;
                    if(bindings[other.id] is JsonArray names) {
                        for(int i=names.Count-1;i>=0;--i)
                            if(string.Equals(names[i]?.ToString(),key,StringComparison.OrdinalIgnoreCase)) names.RemoveAt(i);
                    } else if(string.Equals(bindings[other.id]?.ToString(),key,StringComparison.OrdinalIgnoreCase))
                        bindings[other.id]=new JsonArray();
                }
                bindings[id]=new JsonArray(JsonValue.Create(key));
            }
        });
        // Refresh other rows after a conflicting explicit assignment is cleared.
        if(id.StartsWith("field_",StringComparison.Ordinal))
            Dispatcher.InvokeAsync(()=>{ Body.Children.Clear(); ControlsPage(); });
    }
    void ControlsPage()
    {
        const string section="input";
        var input=Document.Group(profile.Config.Read(),section);
        Option(input,section,"Button prompts","glyph_device","auto",["auto","keyboard","xbox","switch","ps3","ps4","ps5","ps5color","steamdeck"]);
        Option(input,section,"Stick sensitivity","stick_sensitivity",1.0,[.5,.75,1,1.25,1.33,1.5,2]);
        Option(input,section,"Mouse sensitivity","mouse_sensitivity",.1,[.025,.05,.075,.1,.15,.2,.3,.5,1]);
        Option(input,section,"Rumble","rumble_strength",1.0,[0,.25,.5,.75,1],v=>v.ToString("P0"));
        Toggle(input,section,"Invert camera X","stick_invert_x");
        Toggle(input,section,"Invert camera Y","stick_invert_y");
        Toggle(input,section,"Invert mouse Y","mouse_invert_y");
        Body.Children.Add(new TextBlock{Text="Action                    Keyboard / mouse         Gamepad",Foreground=gold,Margin=new Thickness(0,14,0,8)});
        string[] pads=["Default","Unbound","a","b","x","y","leftshoulder","rightshoulder","lefttrigger","righttrigger",
            "leftstick","rightstick","start","back","dpup","dpdown","dpleft","dpright"];
        var japanese=profile.Preferences.Read()["language"]?.GetValue<int>()==0;
        string Current(string group,string id,string fallback) => input[group]?[id] switch {
            JsonArray list=>list.Count==0?"Unbound":string.Join(", ",list.Select(n=>n?.ToString())),
            JsonNode node=>node.ToString(),
            _=>fallback
        };
        void Section(string text)=>Body.Children.Add(new TextBlock{Text=text,Foreground=gold,Margin=new Thickness(0,12,0,4)});
        Section("Gameplay only");
        foreach(var (id,label,button,_) in gameplayActions) {
            var target=japanese ? button switch {"cross"=>"circle","circle"=>"cross",_=>button} : button;
            var auto=id=="field_charge"?"Hold Attack":"Auto ("+target.ToUpperInvariant()+")";
            Row(label,KeyButton(id,auto,Current("bindings",id,auto)),
                Picker(Current("gamepad_bindings",id,auto),pads,v=>v=="Default"?auto:v,
                    v=>Bind("gamepad_bindings",id,v),155,clearPad:()=>Bind("gamepad_bindings",id,"Unbound")));
        }
        Section("Base controls and menus");
        foreach(var (id,defaults) in actions) {
            Button Field(string group,string[] options,string fallback) {
                var current=Current(group,id,fallback);
                var button=Picker(current,options,v=>v=="Default"?fallback:v,v=>Bind(group,id,v),155,clearPad:()=>Bind(group,id,"Unbound"));
                button.ToolTip=current;
                return button;
            }
            var keyboard=KeyButton(id,defaults,Current("bindings",id,defaults));
            if(id.StartsWith('l') && id.Length==3) Row(id switch {
                "lx-"=>"Move left","lx+"=>"Move right","ly-"=>"Forward",_=>"Back"},keyboard,new Border{Width=155});
            else Row(id.ToUpperInvariant(),keyboard,Field("gamepad_bindings",pads,"Default"));
        }
        Note.Text="Gamepad: Esc clears. Keyboard: Del resets, Esc cancels.";
    }
    Button KeyButton(string id,string defaults,string value)
    {
        var button=new Button{Content=value,Width=155,ToolTip=value};
        bool listening=false;
        void Cancel() { listening=false; button.Content=value; }
        void Accept(string key)
        {
            Cancel();
            Safe(()=>{
                Bind("bindings",id,key);
                value=key=="Default"?defaults:key;
                button.Content=button.ToolTip=value;
            });
        }
        button.Click+=(_,_)=>{ button.Focus(); listening=true; button.Content="Press a key…"; };
        button.LostKeyboardFocus+=(_,_)=>Cancel();
        button.PreviewKeyDown+=(_,e)=>{
            if(!listening) return;
            e.Handled=true;
            var k=e.Key==Key.System?e.SystemKey:e.Key;
            if(k==Key.Escape) { Cancel(); return; }
            string? key=k switch {
                >= Key.A and <= Key.Z or >= Key.F1 and <= Key.F12 or Key.Space or Key.Tab or Key.Return
                    or Key.Up or Key.Down or Key.Left or Key.Right or Key.Home or Key.End => k.ToString(),
                >= Key.D0 and <= Key.D9 => (k-Key.D0).ToString(),
                Key.LeftShift=>"Left Shift",Key.RightShift=>"Right Shift",Key.LeftCtrl=>"Left Ctrl",
                Key.RightCtrl=>"Right Ctrl",Key.Back=>"Backspace",Key.Delete=>"Default",_=>null
            };
            if(key!=null) Accept(key);
            else button.Content="Try another key";
        };
        button.PreviewMouseDown+=(_,e)=>{
            if(!listening) return;
            e.Handled=true;
            Accept(e.ChangedButton switch {MouseButton.Left=>"Mouse1",MouseButton.Right=>"Mouse2",
                MouseButton.Middle=>"Mouse3",MouseButton.XButton1=>"Mouse4",_=>"Mouse5"});
        };
        return button;
    }
    static void Folder(string path)
    {
        Directory.CreateDirectory(path);
        Process.Start(new ProcessStartInfo(path){UseShellExecute=true});
    }
    void ModsPage()=>ShowPacks(profile,checking?Path.Combine(root,"test-data"):data,ReportFile);

    void ShowPacks(Profile catalog,string baseDir,string logPath)
    {
        var active=catalog.ActivePacks();
        var installed=catalog.InstalledPacks();
        Row("Highest priority first",Btn("Refresh",()=>Navigate(tab)),Btn("Open folder",()=>Folder(catalog.PackDir)));
        void Commit() {
            if(Running()) throw new IOException("Close the game before managing mods.");
            catalog.SavePacks(active);
            Navigate("Mods");
        }
        var summaries=new Dictionary<string,TextBlock>();
        foreach(var pack in active.Union(installed).ToArray()) {
            var index=active.IndexOf(pack);
            var toggle=Btn(index>=0?"On":"Off",()=>{
                if(index>=0) active.Remove(pack); else active.Insert(0,pack);
                Commit();
            });
            if(index>=0) toggle.Foreground=gold;
            toggle.IsEnabled=!busy;
            Button Move(int delta) {
                var b=Btn(delta<0?"↑":"↓",()=>{
                    active.RemoveAt(index); active.Insert(index+delta,pack); Commit();
                });
                b.IsEnabled=!busy && index>=0 && index+delta>=0 && index+delta<active.Count;
                b.ToolTip=delta<0?"Raise priority":"Lower priority";
                return b;
            }
            Row((installed.Contains(pack)?"":"Missing · ")+pack,Move(-1),Move(1),toggle);
            var summary=new TextBlock{Text="Checking textures…",TextWrapping=TextWrapping.Wrap,FontSize=15,Foreground=gold};
            summaries.Add(pack,summary);
            Body.Children.Add(summary);
        }
        TexturePanel(active,installed,summaries,baseDir,catalog.PackDir,logPath);
    }
    void SelectSlot(string? slot)
    {
        profile.Preferences.Update(doc=>doc["slot"]=slot);
        chosen=slot;
        tab="Home"; Refresh();
    }
    void SavesPage()
    {
        Row("Start from",Btn("Latest save",()=>SelectSlot(null)),Btn("Title screen",()=>SelectSlot("")));
        var slots=profile.Slots().ToArray();
        foreach(var s in slots) {
            var card=new StackPanel();
            card.Children.Add(new TextBlock{Text=s.Location,FontSize=21,FontWeight=FontWeights.Bold,
                Foreground=s.FileName==selected?.FileName?gold:Foreground});
            card.Children.Add(new TextBlock{Text=s.Details,FontSize=15,Margin=new Thickness(0,3,0,0)});
            var button=Btn(card,()=>SelectSlot(s.FileName));
            button.Margin=new Thickness(0,5,0,5); button.IsEnabled=s.Usable;
            button.Padding=new Thickness(10,13,10,13);
            Body.Children.Add(button);
        }
        var backup=Btn("Back up saves",()=>Note.Text="Saved in profile backups · "+Path.GetFileName(profile.Backup()));
        backup.IsEnabled=slots.Length>0;
        Row("",Btn("Open saves",()=>Folder(profile.SaveDir)),backup);
        Note.Text="Choose a save to continue. Play opens the title screen if the game cannot validate the save.";
    }
}
