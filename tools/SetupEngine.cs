// SPDX-License-Identifier: CPAL-1.0
// ICC Navigator and RouteForge created by HighCard9. See LICENSE.
using System;
using System.Diagnostics;
using System.IO;
using System.Collections.Generic;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using Microsoft.Win32;

internal sealed class SetupEngine {
    internal static readonly int[] Ids = {571, 0, 1, 530, 631};
    internal static readonly string[] Areas = {"Northrend", "Eastern Kingdoms", "Kalimdor", "Outland", "Icecrown Citadel"};
    internal readonly string root;
    internal volatile bool stop;
    internal Action<int,string,string> report = delegate {};
    string work;
    int completed, total;
    readonly List<string> ready = new List<string>();
    internal SetupEngine(string folder) { root = Path.GetFullPath(folder); }
    internal static string FindGame() {
        var paths=new List<string>();
        foreach(string hive in new[]{"HKEY_CURRENT_USER","HKEY_LOCAL_MACHINE"})
            foreach(string key in new[]{@"\SOFTWARE\Blizzard Entertainment\World of Warcraft",@"\SOFTWARE\WOW6432Node\Blizzard Entertainment\World of Warcraft"})
                try { paths.Add(Registry.GetValue(hive+key,"InstallPath","") as string); } catch(System.Security.SecurityException) {}
        foreach(var folder in new[]{Environment.SpecialFolder.DesktopDirectory,Environment.SpecialFolder.ProgramFilesX86,Environment.SpecialFolder.ProgramFiles})
            foreach(var name in new[]{"World of Warcraft 3.3.5a","World of Warcraft","WoW"})
                paths.Add(Path.Combine(Environment.GetFolderPath(folder),name));
        paths.Add(@"C:\Games\World of Warcraft");
        paths.Add(@"C:\Games\WoW");
        return paths.FirstOrDefault(GameOK) ?? "";
    }
    internal static bool GameOK(string folder) {
        if(string.IsNullOrWhiteSpace(folder)) return false;
        try {
            string wow=Path.Combine(folder,"Wow.exe");
            return File.Exists(wow) && FileVersionInfo.GetVersionInfo(wow).FilePrivatePart==12340
                && File.Exists(Path.Combine(folder,"Data","lichking.MPQ"))
                && File.Exists(Path.Combine(folder,"Data","common.MPQ"));
        } catch(Exception) { return false; }
    }
    internal static string Hash(string file) {
        using(var sha=SHA256.Create())
        using(var stream=File.OpenRead(file)) return BitConverter.ToString(sha.ComputeHash(stream)).Replace("-","");
    }
    static string Fingerprint(string folder) {
        var keys=Directory.GetFiles(Path.Combine(folder,"Data"),"*.mpq",SearchOption.TopDirectoryOnly)
            .OrderBy(x=>x).Select(x=>new FileInfo(x)).Select(x=>x.Name+"|"+x.Length+"|"+x.LastWriteTimeUtc.Ticks);
        using(var sha=SHA256.Create()) return BitConverter.ToString(sha.ComputeHash(Encoding.UTF8.GetBytes(string.Join("\n",keys)))).Replace("-","").Substring(0,20);
    }
    void Check() { if(stop) throw new OperationCanceledException(); }
    internal static bool Header(string path) {
        if(!File.Exists(path)) return false;
        using(var s=File.OpenRead(path))
        using(var r=new BinaryReader(s)) {
            if(s.Length<8) return false;
            string ext=Path.GetExtension(path).ToLowerInvariant();
            switch(ext) {
             case ".mmap":
                if(s.Length!=28) return false;
                s.Position=20; int count=r.ReadInt32();return count>0 && count<=4096;
             case ".mmtile":
                if(s.Length<120 || r.ReadUInt32()!=0x4d4d4150 || r.ReadInt32()!=7) return false;
                int gen=r.ReadInt32();
                if((gen!=15 && gen!=5) || r.ReadUInt32()!=s.Length-20) return false;
                s.Position=20;return r.ReadUInt32()==0x444e4156 && r.ReadInt32()==7;
             case ".map": return s.Length>=44 && r.ReadInt32()==0x5350414d && r.ReadInt32()==10;
             case ".vmtile": case ".vmtree": case ".vmo": return Encoding.ASCII.GetString(r.ReadBytes(7))=="VMAP_4.";
             case ".png": return r.ReadUInt32()==0x474e5089;
             case ".dbc": return r.ReadInt32()==0x43424457;
             default: return s.Length>8;
            }
        }
    }
    static readonly Dictionary<string,string> pins=new Dictionary<string,string>{
        {"mapextractor.exe","CD07B04A066B2E8880BE5E2DE2473A928F09F36DDD3755E0B76BB1FF3F9B6D6A"},
        {"vmap4extractor.exe","EE4D1458AD7DDA7384DC95EBA1B3C3FD183F6C08B4DDA590E15814A0B8D30DAE"},
        {"vmap4assembler.exe","4ACC4A97992DE01B6C06F08E0B53BEAE3754D3F945AB22A03FABD58F192D12FD"},
        {"mmaps_generator.exe","19DE7671DA5900C5233C426A9FFE1A3C78AFB736D06747813065077C58DF76DE"}
    };
    string Tool(string name) {
        if(name=="ExtractWowMaps.exe") return Path.Combine(root,name);
        string path=Path.Combine(root,"Tools",name);
        if(!File.Exists(path) || Hash(path)!=pins[name])
            throw new InvalidDataException(name+" is missing or changed. Extract the complete setup package again.");
        return path;
    }
    void Run(string name,string args,string title) {
        Check();
        string exe=Tool(name);
        var info=new ProcessStartInfo(exe,args){WorkingDirectory=work,UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true};
        using(var p=new Process {StartInfo=info}) {
            string detail="This step can take several minutes.";
            DataReceivedEventHandler read=delegate(object sender, DataReceivedEventArgs e) {
                if(string.IsNullOrEmpty(e.Data))return;
                var m=System.Text.RegularExpressions.Regex.Match(e.Data,@"(?:^|\s)(\d{1,3})%");
                if(m.Success) Interlocked.Exchange(ref detail,"Tool progress  "+m.Groups[1].Value+"%");
            };
            p.OutputDataReceived+=read;p.ErrorDataReceived+=read;
            p.Start();p.BeginOutputReadLine();p.BeginErrorReadLine();
            try {
                var timer=Stopwatch.StartNew();
                while(!p.WaitForExit(500)) {
                    Check();
                    report(completed*100/total,title,detail+"     "+timer.Elapsed.ToString(@"hh\:mm\:ss"));
                }
                p.WaitForExit();
                if(p.ExitCode!=0) throw new InvalidDataException(name+" stopped (code "+p.ExitCode+"). Check your client files and disk space, then retry.");
            } finally { if(!p.HasExited){p.Kill();p.WaitForExit();} }
        }
    }
    static string[] Files(string folder,string pattern) {
        return Directory.Exists(folder)?Directory.GetFiles(folder,pattern):new string[0];
    }
    // Only reuse a completed step when its file set and hashes still match.
    bool Matches(string mark,string[] files) {
        if(!File.Exists(mark)||files.Length==0)return false;
        string[] lines=File.ReadAllLines(mark);
        if(lines.Length!=files.Length)return false;
        for(int i=0;i<files.Length;i++) {
            Check();
            if(lines[i]!=Path.GetFileName(files[i])+" "+Hash(files[i]))return false;
        }
        return true;
    }
    void Stage(string key,string label,Func<string[]> getFiles,Action create,Func<bool> required,bool publish) {
        Check();
        string stamp=Path.Combine(work,key+".ok");
        report(completed*100/total,label,"Checking saved progress");
        string[] files=getFiles().OrderBy(f=>f,StringComparer.Ordinal).ToArray();
        if(!required() || !Matches(stamp,files)) {
            if(File.Exists(stamp))File.Delete(stamp);
            report(completed*100/total,label,"Working locally");
            create();Check();
            files=getFiles().OrderBy(f=>f,StringComparer.Ordinal).ToArray();
            if(!required() || files.Length==0)throw new InvalidDataException(label+" did not produce all required files. Check that the client is complete.");
            var lines=new List<string>();
            foreach(string file in files) {
                Check();
                if(!Header(file)) throw new InvalidDataException("Unexpected file format in "+Path.GetFileName(file)+". Check the 3.3.5a client and tools.");
                lines.Add(Path.GetFileName(file)+" "+Hash(file));
            }
            File.WriteAllLines(stamp,lines);
        }
        if(publish) ready.AddRange(files);
        ++completed;
    }
    void Fresh(string folder) {
        string path=Path.Combine(work,folder);
        if(Directory.Exists(path)) Directory.Move(path,path+".partial-"+Guid.NewGuid().ToString("N"));
    }
    void Install() {
        // Only known generated files are installed. User routes and settings are never copied.
        string backup=Path.Combine(work,"backup-"+DateTime.UtcNow.ToString("yyyyMMdd-HHmmss")+"-"+Guid.NewGuid().ToString("N"));
        int i=0;
        foreach(string src in ready) {
            Check();
            if(i++%150==0)report((completed*100+i*100/ready.Count)/total,"Installing and checking files",i+" of "+ready.Count);
            string part=Path.GetFileName(Path.GetDirectoryName(src));
            string folder=Path.Combine(root,"data",part);
            Directory.CreateDirectory(folder);
            if((File.GetAttributes(folder)&FileAttributes.ReparsePoint)!=0)throw new IOException("Use a normal data folder instead of a linked folder.");
            string name=Path.GetFileName(src),dest=Path.Combine(folder,name);
            string hash=Hash(src);
            if(File.Exists(dest)&&Hash(dest)==hash)continue;
            string tmp=Path.Combine(folder,Guid.NewGuid().ToString("N")+".tmp");
            try {
                File.Copy(src,tmp);
                if(Hash(tmp)!=hash)throw new IOException("Copy failed for "+name);
                if(File.Exists(dest)) {
                    Directory.CreateDirectory(Path.Combine(backup,part));
                    File.Replace(tmp,dest,Path.Combine(backup,part,name));
                } else File.Move(tmp,dest);
            } finally {if(File.Exists(tmp))File.Delete(tmp);}
        }
    }
    internal void Prepare(string game,int[] selected,bool art) {
        if(!GameOK(game))throw new InvalidDataException("Choose the 3.3.5a folder containing Wow.exe (build 12340) and Data.");
        if(selected.Length==0 || selected.Any(i=>!Ids.Contains(i))) throw new InvalidDataException("Select at least one map.");
        game=Path.GetFullPath(game).TrimEnd('\\');
        if(String.Equals(game,root.TrimEnd('\\'),StringComparison.OrdinalIgnoreCase))throw new IOException("Extract Navigator to its own folder outside WoW.");
        string data=Path.Combine(root,"data");
        Directory.CreateDirectory(data);
        if((File.GetAttributes(data)&FileAttributes.ReparsePoint)!=0)throw new IOException("Choose an installation with a regular data folder.");
        foreach(var name in pins.Keys) Tool(name);
        if(art && !File.Exists(Tool("ExtractWowMaps.exe")))throw new FileNotFoundException("ExtractWowMaps.exe is missing. Uncheck map images or restore it.");
        var drive=new DriveInfo(Path.GetPathRoot(root));
        if(drive.AvailableFreeSpace<6L*1024*1024*1024)throw new IOException("Free at least 6 GB on the Navigator drive before starting.");
        string cache=Directory.CreateDirectory(Path.Combine(root,".setup")).FullName;
        if((File.GetAttributes(cache)&FileAttributes.ReparsePoint)!=0)throw new IOException("The setup cache cannot be a linked folder.");
        work=Path.Combine(cache,Fingerprint(game));
        Directory.CreateDirectory(work);
        using(var gate=new FileStream(Path.Combine(root,".setup","active.lock"),FileMode.OpenOrCreate,FileAccess.Write,FileShare.None)){
            total=4+selected.Length+(art?1:0);completed=0;ready.Clear();
            string maps=Path.Combine(work,"maps"),dbc=Path.Combine(work,"dbc","LiquidType.dbc"),buildings=Path.Combine(work,"Buildings"),vm=Path.Combine(work,"vmaps"),mm=Path.Combine(work,"mmaps"),images=Path.Combine(work,"worldmaps");
            string q="\""+game+"\"";
            Stage("terrain","Reading terrain",()=>Files(maps,"*.map").Concat(new[]{dbc}).ToArray(),
                ()=>{Fresh("maps");Fresh("dbc");Run("mapextractor.exe","-e 3 -i "+q+" -o .","Reading terrain");},
                ()=>Header(dbc)&&Files(maps,"*.map").Length>0,false);
            ready.AddRange(Files(maps,"*.map"));
            Stage("objects","Extracting buildings",()=>Files(buildings,"*"),
                ()=>{Fresh("Buildings");Run("vmap4extractor.exe","-d "+q,"Extracting buildings");},
                ()=>File.Exists(Path.Combine(buildings,"dir_bin")),false);
            Stage("collision","Building collision data",()=>Files(vm,"*").Where(f=>new[]{".vmo",".vmtree",".vmtile"}.Contains(Path.GetExtension(f))).ToArray(),
                ()=>{Fresh("vmaps");Directory.CreateDirectory(vm);Run("vmap4assembler.exe","Buildings vmaps","Building collision data");},
                ()=>Files(vm,"*.vmo").Length>0 && Files(vm,"*.vmtree").Length>0,true);
            Directory.CreateDirectory(mm);
            foreach(int id in selected){
                string prefix=id.ToString("000"),label="Building paths for "+Areas[Array.IndexOf(Ids,id)];
                if(!Header(Path.Combine(vm,prefix+".vmtree")) || Files(vm,prefix+"_*.vmtile").Length==0 || Files(maps,prefix+"????.map").Length==0)
                    throw new InvalidDataException("Missing terrain or collision data for map "+prefix+". Check your game archives.");
                string map=Path.Combine(mm,prefix+".mmap");
                Func<string[]> batch=()=>Files(mm,prefix+"????.mmtile").Concat(File.Exists(map)?new[]{map}:new string[0]).ToArray();
                Stage("mesh-"+prefix,label,batch,()=>{
                    var stale=batch();
                    if(stale.Length>0){
                        string old=Directory.CreateDirectory(Path.Combine(work,"partial-"+Guid.NewGuid().ToString("N"))).FullName;
                        foreach(var f in stale)File.Move(f,Path.Combine(old,Path.GetFileName(f)));
                    }
                    Run("mmaps_generator.exe",id+" --maxAngle 50 --maxAngleNotSteep 50 --threads "+Math.Min(8,Math.Max(1,Environment.ProcessorCount/2))+" --silent",label);
                },()=>Header(map)&&Files(mm,prefix+"????.mmtile").Length>0,true);
            }
            if(art)Stage("pictures","Creating map images",()=>Files(images,"*.png").Concat(new[]{Path.Combine(images,"worldmaps.json")}).ToArray(),
                ()=>{Fresh("worldmaps");Run("ExtractWowMaps.exe",q+" worldmaps","Creating map images");},
                ()=>File.Exists(Path.Combine(images,"worldmaps.json"))&&Files(images,"*.png").Length>0,true);
            string pending=Path.Combine(cache,"installing");
            File.WriteAllText(pending,string.Join(",",selected));
            Install();
            File.Delete(pending);
            report(100,"Your maps are ready","Open Navigator to start.");
        }
    }
}
