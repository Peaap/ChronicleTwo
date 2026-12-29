using System.Text.Json;
using System.Windows;
using System.Windows.Controls;

namespace ChronicleLauncher;

public partial class Launcher
{
    sealed record Release(string Version, string[] Highlights, Dictionary<string,string[]> Sections);
    readonly Release[] releases = ReadReleases();

    static Release[] ReadReleases()
    {
        using var stream = typeof(Launcher).Assembly.GetManifestResourceStream("releases.json")!;
        return JsonSerializer.Deserialize<Release[]>(stream, JsonSerializerOptions.Web)!;
    }

    void ShowHighlights()
    {
        var latest = releases[0];
        ReleaseTitle.Text = $"What’s new in v{latest.Version}";
        Title = $"Dark Chronicle  ·  v{latest.Version}";
        foreach (var line in latest.Highlights.Take(3))
            Highlights.Children.Add(new TextBlock {
                Text=line, ToolTip=line, TextTrimming=TextTrimming.CharacterEllipsis,
                Margin=new Thickness(0,0,0,4)
            });
    }

    void OpenNotes(object sender,RoutedEventArgs e) => Navigate("Release notes");

    void ReleasePage()
    {
        Note.Text = "Select Home to return to your save.";
        foreach (var release in releases) {
            Body.Children.Add(new TextBlock {
                Text=$"Windows-native  ·  v{release.Version}", FontSize=22,
                Foreground=gold, FontWeight=FontWeights.Bold, Margin=new Thickness(0,6,0,8)
            });
            foreach (var (name, lines) in release.Sections) {
                Body.Children.Add(new TextBlock {
                    Text=name, FontSize=19, FontWeight=FontWeights.Bold, Margin=new Thickness(0,10,0,6)
                });
                foreach (var line in lines)
                    Body.Children.Add(new TextBlock {
                        Text=line, TextWrapping=TextWrapping.Wrap, LineHeight=23,
                        Margin=new Thickness(0,0,0,9)
                    });
            }
        }
    }
}
