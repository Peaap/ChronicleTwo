using System.Buffers.Binary;
using System.IO;
using System.IO.Compression;
using System.Text.Json;
using System.Windows.Media.Imaging;

namespace ChronicleLauncher;

internal record TextureRow(string Pack,string Path,string Status,string Info);
internal record UploadLog(DateTime? When,List<TextureRow> Rows);

internal static class PackAudit
{
    const int MaxBytes=256*1024*1024;
    static bool Png(string path)=>path.EndsWith(".png",StringComparison.OrdinalIgnoreCase);
    static readonly EnumerationOptions Recursive=new(){RecurseSubdirectories=true,AttributesToSkip=FileAttributes.ReparsePoint,IgnoreInaccessible=false};

    // Never extract pack contents. Only compare against entries in the mounted base.
    sealed class Files : IDisposable
    {
        readonly ZipArchive? archive;
        readonly Dictionary<string,Func<Stream>> entries=new(StringComparer.OrdinalIgnoreCase);
        public IEnumerable<string> Names=>entries.Keys;
        public Files(string path,bool zip)
        {
            try {
                if(zip) {
                    archive=ZipFile.OpenRead(path);
                    foreach(var member in archive.Entries)
                        if(Png(member.FullName)) Add(member.FullName,member.Open);
                } else {
                    foreach(var file in Directory.EnumerateFiles(path,"*.png",Recursive))
                        Add(Path.GetRelativePath(path,file).Replace('\\','/'),()=>File.OpenRead(file));
                }
            } catch { Dispose(); throw; }
        }
        void Add(string name,Func<Stream> open)
        {
            if(!entries.TryAdd(name,open)) throw new InvalidDataException("Duplicate PNG path: "+name);
        }
        public Stream? Open(string path)=>entries.TryGetValue(path,out var open)?open():null;
        public void Dispose()=>archive?.Dispose();
    }

    static (int w,int h) Dimensions(Stream stream)
    {
        Span<byte> h=stackalloc byte[33];
        stream.ReadExactly(h);
        if(!h[..8].SequenceEqual(new byte[]{137,80,78,71,13,10,26,10}) ||
           BinaryPrimitives.ReadInt32BigEndian(h[8..])!=13 || !h.Slice(12,4).SequenceEqual("IHDR"u8) ||
           h[26]!=0 || h[27]!=0 || h[28]>1) throw new InvalidDataException("Invalid PNG header");
        int x=BinaryPrimitives.ReadInt32BigEndian(h[16..]),y=BinaryPrimitives.ReadInt32BigEndian(h[20..]);
        if(x is <1 or >16384 || y is <1 or >16384 || (long)x*y*4>MaxBytes)
            throw new InvalidDataException("Exceeds game texture limits");
        return (x,y);
    }
    static void Decode(Stream stream)
    {
        using var bytes=new MemoryStream();
        var buffer=new byte[65536];
        int read;
        while((read=stream.Read(buffer))>0) {
            if(bytes.Length+read>MaxBytes) throw new InvalidDataException("PNG file exceeds scan limit");
            bytes.Write(buffer,0,read);
        }
        bytes.Position=0;
        var image=new PngBitmapDecoder(bytes,BitmapCreateOptions.IgnoreColorProfile,BitmapCacheOption.OnDemand).Frames[0];
        var stride=(image.PixelWidth*image.Format.BitsPerPixel+7)/8;
        var rows=new byte[stride*16];
        for(int y=0;y<image.PixelHeight;y+=16)
            image.CopyPixels(new System.Windows.Int32Rect(0,y,image.PixelWidth,Math.Min(16,image.PixelHeight-y)),rows,stride,0);
    }

    public static List<TextureRow> Scan(string data,string packDir,List<string> active,List<string> installed,CancellationToken token)
    {
        var result=new List<TextureRow>();
        var owners=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
        var zip=File.Exists(Path.Combine(data,"data.zip"));
        using var originals=new Files(Path.Combine(data,zip?"data.zip":"data"),zip);
        foreach(var pack in active.Union(installed)) {
            token.ThrowIfCancellationRequested();
            try {
                if(!installed.Contains(pack)) throw new InvalidDataException("Configured pack missing");
                string file=Path.Combine(packDir,pack);
                bool zipped=File.Exists(file+".zip");
                using var files=new Files(zipped?file+".zip":file,zipped);
                foreach(var path in files.Names) {
                    token.ThrowIfCancellationRequested();
                    try {
                        using var source=originals.Open(path);
                        if(source==null) {
                            result.Add(new(pack,path,"Unmatched","No matching base PNG"));
                            continue;
                        }
                        var (w,h)=Dimensions(source);
                        using var replacement=files.Open(path)!;
                        var (x,y)=Dimensions(replacement);
                        int scale=x/w;
                        var info=$"{w}×{h} → {x}×{y}";
                        if(scale==0 || (scale&(scale-1))!=0 || w*scale!=x || h*scale!=y) {
                            result.Add(new(pack,path,"Size warning",info));
                            continue;
                        }
                        using var png=files.Open(path)!;
                        Decode(png);
                        if(active.Contains(pack) && !owners.TryAdd(path,pack))
                            result.Add(new(pack,path,"Conflict","Lower priority than "+owners[path]));
                        else result.Add(new(pack,path,"Passed",info));
                    } catch(Exception ex) when (ex is not OperationCanceledException) {
                        result.Add(new(pack,path,"Invalid",ex.Message));
                    }
                }
                if(!files.Names.Any()) result.Add(new(pack,"","No PNGs","No PNG textures to validate"));
            } catch(Exception ex) when(ex is not OperationCanceledException) {
                result.Add(new(pack,"","Pack error",ex.Message));
            }
        }
        return result;
    }

    public static UploadLog ReadLog(string file)
    {
        var rows=new List<TextureRow>();
        if(!File.Exists(file)) return new(null,rows);
        using var stream=new FileStream(file,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete);
        using var reader=new StreamReader(stream);
        while(reader.ReadLine() is string line) {
            try {
                using var doc=JsonDocument.Parse(line);
                if(doc.RootElement.TryGetProperty("pack",out var pack))
                    rows.Add(new(pack.GetString()!,doc.RootElement.GetProperty("path").GetString()!,"Loaded",""));
            } catch(JsonException) { /* A live write may still be incomplete. */ }
        }
        return new(File.GetLastWriteTime(file),rows);
    }
}
