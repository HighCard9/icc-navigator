// SPDX-License-Identifier: CPAL-1.0
// Integration test. Use a disposable copy of the portable build.
using System;
using System.IO;
using System.Linq;
using System.Reflection;
internal static class SetupTest {
  static void Main(string[] args) {
    string root=Path.GetFullPath(args[0]), game=args[1];
    if(!File.Exists(Path.Combine(root,"TEST-ONLY"))) throw new Exception("Use a test folder.");
    if(!SetupEngine.GameOK(game)||SetupEngine.GameOK(root))throw new Exception("client validation");
    var engine=new SetupEngine(root);
    engine.stop=false;
    string last=null;
    engine.report=(percent,title,detail)=>{ if(last!=title)Console.WriteLine(title);last=title; };
    if(args.Length>2) {
        // Seed the outputs of the two long-running extraction commands for downstream testing.
        var key=(string)typeof(SetupEngine).GetMethod("Fingerprint",BindingFlags.Static|BindingFlags.NonPublic).Invoke(null,new object[]{game});
        string cache=Path.Combine(root,".setup",key);
        Directory.CreateDirectory(cache);
        foreach(string name in new[]{"maps","Buildings","dbc"}) {
            string dest=Path.Combine(cache,name);
            Directory.CreateDirectory(dest);
            foreach(string f in Directory.GetFiles(Path.Combine(args[2],name)))
                File.Copy(f,Path.Combine(dest,Path.GetFileName(f)),true);
        }
        foreach(string stage in new[]{"terrain","objects"}) {
            string[] files=stage=="terrain"?Directory.GetFiles(Path.Combine(cache,"maps"),"*.map").Concat(new[]{Path.Combine(cache,"dbc","LiquidType.dbc")}).ToArray():Directory.GetFiles(Path.Combine(cache,"Buildings"));
            File.WriteAllLines(Path.Combine(cache,stage+".ok"),files.OrderBy(f=>f,StringComparer.Ordinal).Select(f=>Path.GetFileName(f)+" "+SetupEngine.Hash(f)));
        }
    }
    var area=new[]{631};
    engine.Prepare(game,area,true);
    string tile=Directory.GetFiles(Path.Combine(root,"data","mmaps"),"631*.mmtile").First();
    var sum=SetupEngine.Hash(tile);
    if(!SetupEngine.Header(tile))throw new Exception("tile header");
    File.WriteAllText(tile,"test damaged file");
    string keep=Path.Combine(root,"data","local-test.txt");
    File.WriteAllText(keep,"unchanged");
    engine.Prepare(game,area,true);
    if(SetupEngine.Hash(tile)!=sum || File.ReadAllText(keep)!="unchanged")throw new Exception("repair");
    Console.WriteLine("PASS repair, saved stages, map images and user files");
  }
}
