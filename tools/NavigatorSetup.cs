// SPDX-License-Identifier: CPAL-1.0
// ICC Navigator and RouteForge created by HighCard9. See LICENSE.
using System;
using System.Drawing;
using System.Linq;
using System.Threading.Tasks;
using System.Windows.Forms;
using System.Diagnostics;
using System.IO;

internal sealed class NavigatorSetup : Form {
    readonly Color ink=Color.FromArgb(233,240,247), muted=Color.FromArgb(171,187,203),
        accent=Color.FromArgb(255,166,84), panel=Color.FromArgb(34,45,58);
    TextBox path;
    Label title,detail;
    CheckBox[] maps=new CheckBox[5];
    CheckBox art;
    Button browse,go,cancel;
    ProgressBar bar;
    SetupEngine engine;
    bool done;
    string root=AppDomain.CurrentDomain.BaseDirectory;

    Label Caption(string text,int x,int y,int w,int h,float size,Color color,bool bold=false) {
        var l=new Label {Text=text,Location=new Point(x,y),Size=new Size(w,h),ForeColor=color,
            Font=new Font("Segoe UI",size,bold?FontStyle.Bold:FontStyle.Regular),UseMnemonic=false};
        Controls.Add(l);return l;
    }
    Button ActionButton(string text,int x,int y,int width,bool primary=false) {
        var b=new Button {Text=text,Location=new Point(x,y),Size=new Size(width,38),
            BackColor=primary?accent:panel,ForeColor=primary?BackColor:ink,
            FlatStyle=FlatStyle.Flat,Cursor=Cursors.Hand,UseVisualStyleBackColor=false};
        b.FlatAppearance.BorderSize=0;Controls.Add(b);return b;
    }
    CheckBox Option(string text,int x,int y,int w,bool initial){
        var c=new CheckBox {Text=text,Location=new Point(x,y),Size=new Size(w,30),Checked=initial};
        Controls.Add(c);return c;
    }
    internal NavigatorSetup() {
        Text="ICC Navigator   /   Map setup";
        BackColor=Color.FromArgb(18,25,34);ForeColor=ink;
        Font=new Font("Segoe UI",10);FormBorderStyle=FormBorderStyle.FixedSingle;
        StartPosition=FormStartPosition.CenterScreen;MaximizeBox=false;
        AutoScaleDimensions=new SizeF(96,96); AutoScaleMode=AutoScaleMode.Dpi;
        ClientSize=new Size(678,558);
        Caption("ICC NAVIGATOR     /     MAP SETUP",30,21,600,22,9,accent,true);
        Caption("Prepare your maps",28,44,600,43,22,ink,true);
        Caption("Choose your WoW 3.3.5a folder. Setup reads your game files locally.",30,92,625,28,10,muted);
        path=new TextBox {Location=new Point(32,130),Size=new Size(498,30),BackColor=panel,
            ForeColor=ink,BorderStyle=BorderStyle.FixedSingle,Font=new Font("Segoe UI",12),AccessibleName="WoW folder"};
        Controls.Add(path);
        path.Text=SetupEngine.FindGame();
        browse=ActionButton("Browse...",542,125,104);
        browse.Click+=delegate {
            using(var picker=new OpenFileDialog {Title="Choose Wow.exe in your game folder",Filter="World of Warcraft|Wow.exe",FileName="Wow.exe"}) {
                if(Directory.Exists(path.Text))picker.InitialDirectory=path.Text;
                if(picker.ShowDialog(this)==DialogResult.OK) path.Text=Path.GetDirectoryName(picker.FileName);
            }
        };
        Caption("Navigation areas",30,180,600,28,12,ink,true);
        for(int i=0;i<maps.Length;i++){
            int id=SetupEngine.Ids[i];
            bool found=File.Exists(Path.Combine(root,"data","mmaps",id.ToString("000")+".mmap"));
            string pending=Path.Combine(root,".setup","installing");
            if(File.Exists(pending)) {
                try { found=File.ReadAllText(pending).Split(',').Contains(id.ToString()); }
                catch(IOException) { /* Other setup window is writing its progress. */ }
            }
            maps[i]=Option(SetupEngine.Areas[i],32+205*(i%3),214+34*(i/3),200,found);
        }
        if(!maps.Any(c=>c.Checked))maps[0].Checked=true;
        art=Option("Add map images",442,248,200,true);
        Caption("Terrain and collision files are shared. More areas take longer to build.",30,290,620,25,10,muted);
        title=Caption("Ready to set up",30,334,615,29,12,accent,true);
        bar=new ProgressBar {Location=new Point(32,375),Size=new Size(614,10),Style=ProgressBarStyle.Continuous};
        Controls.Add(bar);
        detail=Caption("Allow at least 6 GB of free space. A full build can take several hours.\nYou can stop and resume from the last completed step.",30,399,620,55,10,muted);
        cancel=ActionButton("Close",334,465,104);
        go=ActionButton("Set up maps",450,465,196,true);
        cancel.Click+=delegate {if(engine==null) Close(); else RequestStop();};
        go.Click+=async delegate {await StartSetup();};
        FormClosing+=delegate(object s,FormClosingEventArgs e){if(engine!=null){e.Cancel=true;RequestStop();}};
        Caption("ICC Navigator and RouteForge created by HighCard9   /   Copyright (c) 2026 HighCard9",31,518,624,17,8,muted);
        Caption("https://github.com/HighCard9/icc-navigator",31,535,620,18,8,muted);
        AcceptButton=go;
    }
    void RequestStop(){
        if(engine.stop)return;
        engine.stop=true;cancel.Enabled=false;
        title.Text="Stopping after the current file...";
    }
    void Progress(int value,string stage,string message){
        if(engine==null || engine.stop)return;
        bar.Value=value;title.Text=stage;detail.Text=message;
    }
    async Task StartSetup(){
        if(done){
            try{
                Process.Start(new ProcessStartInfo(Path.Combine(root,"ICCNavigator.exe")){WorkingDirectory=root,UseShellExecute=false});
                Close();
            }catch(Exception){detail.Text="Keep ICCNavigator.exe in the same folder as NavigatorSetup.exe.";}
            return;
        }
        var game=path.Text.Trim().Trim('"');
        if(File.Exists(game))game=Path.GetDirectoryName(game);
        var ids=SetupEngine.Ids.Where((id,i)=>maps[i].Checked).ToArray();
        bool pictures=art.Checked;
        var run=engine=new SetupEngine(root);
        run.report=(n,label,msg)=>BeginInvoke(new Action(()=>Progress(n,label,msg)));
        go.Enabled=browse.Enabled=path.Enabled=art.Enabled=false;
        foreach(var c in maps)c.Enabled=false;
        cancel.Text="Stop";go.Text="Working...";Progress(0,"Checking your files","Looking for WoW and the four extraction tools.");
        try{
            await Task.Run(()=>run.Prepare(game,ids,pictures));
            done=true;bar.Value=100;title.Text="Maps ready";
            detail.Text="Prepared "+string.Join(", ",maps.Where(c=>c.Checked).Select(c=>c.Text))+".";
        }catch(OperationCanceledException){
            title.Text="Setup stopped";detail.Text="Your completed steps are saved. Choose Resume to continue.";
        }catch(Exception ex){
            title.Text="Setup needs attention";
            detail.Text=ex is InvalidDataException || ex is FileNotFoundException || ex is IOException ? ex.Message :
                ex is UnauthorizedAccessException ? "Choose a writable folder for Navigator and check file permissions." :
                "Check the game folder and extraction tools. Close any other setup window, then retry.";
        }finally{
            engine=null;go.Enabled=cancel.Enabled=true;
            go.Text=done?"Open Navigator":run.stop?"Resume":"Try again";cancel.Text="Close";
            browse.Enabled=path.Enabled=art.Enabled=!done;
            foreach(var c in maps)c.Enabled=!done;
        }
    }
    [STAThread] static void Main(){
        Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
        Application.Run(new NavigatorSetup());
    }
}
