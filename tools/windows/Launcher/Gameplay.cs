using System.IO;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Windows;
using System.Windows.Controls;

namespace ChronicleLauncher;

public partial class Launcher
{
    static JsonObject ReadBalanceCatalog()
    {
        using var stream=typeof(Launcher).Assembly.GetManifestResourceStream("balance-presets.json")!;
        return JsonNode.Parse(stream)!.AsObject();
    }
    static readonly JsonObject catalog=ReadBalanceCatalog();
    static JsonObject Presets=>catalog["presets"]!.AsObject();
    static string DefaultPreset=>catalog["default"]!.GetValue<string>();
    static int[] Choices(string key)=>catalog["choices"]![key]!.Deserialize<int[]>()!;

    static (string Name,JsonObject Rules) ResolveBalance(JsonObject settings)
    {
        var name=settings["preset"]?.ToString()??DefaultPreset;
        if(Presets[name] is JsonObject preset) return (name,preset);
        var rules=Presets[DefaultPreset]!.DeepClone().AsObject();
        if(name!="Custom") return (DefaultPreset,rules);
        if(settings["custom"] is JsonObject custom) {
            foreach(var key in catalog["choices"]!.AsObject().Select(p=>p.Key))
                if(custom[key] is JsonValue n && n.TryGetValue<int>(out var value) && Choices(key).Contains(value))
                    rules[key]=value;
            if(custom["abs_overflow"] is JsonValue flag && flag.TryGetValue<bool>(out var carry))
                rules["abs_overflow"]=carry;
        }
        return (name,rules);
    }

    void SelectBalance(string name,string? key=null,JsonNode? value=null)
    {
        if(Running()) throw new IOException("Close the game before changing gameplay balance.");
        profile.Balance.Update(doc=>{
            if(name=="Custom") {
                if(doc["custom"] is not JsonObject) doc["custom"]=ResolveBalance(doc).Rules.DeepClone();
                if(key!=null) doc["custom"]![key]=value;
            }
            doc["preset"]=name;
        });
        Navigate("Gameplay");
    }

    void SetFastFishing(bool enabled)
    {
        if(Running()) throw new IOException("Close the game before changing fishing speed.");
        profile.Balance.Update(doc=>doc["fast_fishing"]=enabled);
    }

    void SetGuaranteedSpheda(bool enabled)
    {
        if(Running()) throw new IOException("Close the game before changing Spheda assistance.");
        profile.Balance.Update(doc=>doc["guaranteed_spheda"]=enabled);
    }

    void GameplayPage()
    {
        JsonObject settings;
        try { settings=profile.Balance.Read(); }
        catch(Exception ex) when(ex is JsonException or InvalidOperationException) {
            Note.Text="Invalid balance.json. The game will use Enhanced.";
            Body.Children.Add(Btn("Open profile folder",()=>Folder(root)));
            return;
        }
        var (name,rules)=ResolveBalance(settings);
        var custom=name=="Custom";
        int Number(string key)=>rules[key]!.GetValue<int>();
        void Label(string text,bool header=false) => Body.Children.Add(new TextBlock{
            Text=text,TextWrapping=TextWrapping.Wrap,Foreground=header?gold:Foreground,
            FontWeight=header?FontWeights.Bold:FontWeights.Normal,FontSize=header?20:16,
            Margin=header?new Thickness(0,16,0,3):new Thickness(0,4,0,0)});
        void Field(string title,string key,string suffix) {
            string Format(int n)=>key=="fp_percent" ? $"{n/100m:0.##}×" : n+suffix;
            var current=Format(Number(key));
            if(custom) Row(title,Picker(current,Choices(key),Format,v=>SelectBalance("Custom",key,v)));
            else Row(title,new TextBlock{Text=current,VerticalAlignment=VerticalAlignment.Center,Margin=new Thickness(0)});
        }

        Row("Balance preset",Picker(name,Presets.Select(p=>p.Key).Append("Custom"),v=>v,v=>SelectBalance(v)));
        Label(name switch {
            "Enhanced"=>"Faster weapon growth and more points per catch.",
            "Original"=>"Original fishing rewards and weapon costs. Excess ABS is discarded on level-up.",
            "Hardcore"=>"Catches pay fewer points and later weapon levels cost more. Excess ABS is discarded.",
            _=>"Choose your own values. Switching presets keeps these settings."
        });
        Label("Weapon progression",true);
        Field("ABS growth per level","abs_growth_percent","%");
        bool overflow=rules["abs_overflow"]!.GetValue<bool>();
        if(custom) Row("Carry excess ABS",Picker(overflow?"On":"Off",new[]{true,false},v=>v?"On":"Off",
            v=>SelectBalance("Custom","abs_overflow",v)));
        else Row("Carry excess ABS",new TextBlock{Text=overflow?"On":"Off",VerticalAlignment=VerticalAlignment.Center});
        int cost=32+(32*Number("abs_growth_percent")*8+50)/100;
        Label($"Battle Wrench   ·   +1 costs 32 ABS   ·   +10 costs {cost} ABS");
        Label("Fishing",true);
        bool fast=settings["fast_fishing"] is JsonValue toggle && toggle.TryGetValue<bool>(out var on) && on;
        Row("Fast Fishing",Picker(fast?"On":"Off",new[]{false,true},v=>v?"On":"Off",SetFastFishing));
        Label("Press L3 or V while fishing to toggle auto-fishing. Fast Fishing speeds up waits, fights and results only while auto-fishing is on.");
        Field("Fishing points","fp_percent","");
        Field("Lure multiplier","lure_multiplier","×");
        int points=(50*Number("fp_percent")+50)/100;
        Label($"A 50 FP catch earns {points} FP with bait or {points*Number("lure_multiplier")} FP with a lure.");
        if(!custom) {
            var edit=Btn(settings["custom"] is JsonObject?"Edit saved Custom preset":"Customize these values",()=>SelectBalance("Custom"));
            edit.Margin=new Thickness(0,15,0,0);
            Body.Children.Add(edit);
        }
        Label("Spheda",true);
        bool guided=settings["guaranteed_spheda"] is JsonValue assist && assist.TryGetValue<bool>(out var enabled) && enabled;
        Row("Guaranteed shot",Picker(guided?"On":"Off",new[]{false,true},v=>v?"On":"Off",SetGuaranteedSpheda));
        Label("Swing to seal the distortion in one shot. Dungeon prizes and medals still count. Personal bests and bonus courses are unchanged.");
        Label("Discord",true);
        bool presence=profile.Preferences.Read()["discord_enabled"]?.GetValue<bool>()??false;
        Row("Rich Presence",Picker(presence?"On":"Off",new[]{false,true},v=>v?"On":"Off",
            enabled=>profile.Preferences.Update(doc=>doc["discord_enabled"]=enabled)));
        Label("Show your map or dungeon floor, activity and elapsed time in Discord.");
        Note.Text="Applies next launch. Existing weapons keep their ABS bar percentage.";
    }
}
