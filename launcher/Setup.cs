using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using Forms=System.Windows.Forms;
using System.Text.RegularExpressions;

internal sealed partial class Launcher {
    static readonly string home=AppDomain.CurrentDomain.BaseDirectory;
    static string At(string name){return Path.Combine(home,name);}
    static string Installed {get{return At(@".local\installed.txt");}}
    static string Revision {get{return File.ReadAllText(At("revision.txt")).Trim();}}
    static bool Ready(){
        if(!File.Exists(Installed))return false;
        var current=File.ReadAllText(Installed).Trim();
        if(current!=Revision)return false;
        bool complete=File.Exists(At(@".tools\python\python.exe")) &&
               File.Exists(At(@"probe\pso_warm.py")) &&
               File.Exists(At(@"build-probe\TrashCanPlayer.exe")) &&
               File.Exists(At(@"build-probe\SDL3.dll")) &&
               File.Exists(At(@"build-probe\libdeflate.dll")) &&
               File.Exists(At(@"probe\play_options.ps1")) &&
               File.Exists(At("play.ps1")) && File.Exists(At("smoke.ps1")) &&
               File.Exists(At("av-options.ps1")) && File.Exists(At("prepare-shaders.ps1")) &&
               BuildEdition()!=null;
        if(!complete)return false;
        if(!File.Exists(At(@"probe\pso_history.py"))){
            using(var guard=new FileStream(At(@".local\setup.lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None)){
                InstallScripts();
                File.WriteAllText(Installed,Revision);
            }
        }
        return true;
    }
    static void Install(string path, Action<string> status, bool inspect=false, string elf=null, bool assetsOnly=false, string[] additional=null) {
        if(!Directory.Exists(path) && !File.Exists(path))throw new IOException("Choose your game folder or ZIP.");
        if(!Environment.Is64BitOperatingSystem)throw new PlatformNotSupportedException("Windows x64 is required.");
        if(home.Length>90 || home.IndexOf(';')!=-1)
            throw new IOException(@"Extract the complete kit to a short local path such as C:\Games\TrashCan.");
        var info=new DirectoryInfo(home);
        if((info.Attributes&FileAttributes.ReadOnly)!=0 && File.Exists(At("revision.txt"))==false)
            throw new IOException("Extract the entire kit into a writable folder first.");
        var local=At(".local");
        Directory.CreateDirectory(local);
        using (var guard=new FileStream(At(@".local\setup.lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None)){
            if(Process.GetProcessesByName("TrashCanPlayer").Length!=0)throw new IOException("Close the running game before updating.");
            status("Preparing the local builder…");
            string runtime=At(@".tools\python");
            Directory.CreateDirectory(runtime);
            using(var stream=Assembly.GetExecutingAssembly().GetManifestResourceStream("python.zip"))
            using(var zip=new ZipArchive(stream,ZipArchiveMode.Read)){
                foreach(var item in zip.Entries){
                    if(item.Name.Length==0)continue;
                    string dest=Path.GetFullPath(Path.Combine(runtime,item.FullName));
                    if(!dest.StartsWith(runtime+@"\",StringComparison.OrdinalIgnoreCase))throw new InvalidDataException();
                    Directory.CreateDirectory(Path.GetDirectoryName(dest));
                    item.ExtractToFile(dest,true);
                }
            }
            File.WriteAllText(Path.Combine(runtime,"python313._pth"),
                "python313.zip\n.\n../deps\n../../probe\n../../ps3recomp/tools\n../../kit\n",Encoding.ASCII);
            var log=At(@".local\setup.log");
            Func<string,string> quote=value=>{
                string full=Path.GetFullPath(value);
                return "\""+full+(full.EndsWith("\\")?".":"")+"\"";
            };
            string args="-B -u -X utf8 kit/build.py "+quote(path);
            if(additional!=null)foreach(var item in additional)args+=" "+quote(item);
            if(inspect)args+=" --inspect --preview";
            if(assetsOnly)args+=" --add-assets";
            if(elf!=null)args+=" --elf "+quote(elf);
            var proc=new ProcessStartInfo(Path.Combine(runtime,"python.exe"),args){
                WorkingDirectory=home, CreateNoWindow=true,UseShellExecute=false,
                RedirectStandardError=true,RedirectStandardOutput=true,
                StandardOutputEncoding=Encoding.UTF8, StandardErrorEncoding=Encoding.UTF8
            };
            proc.EnvironmentVariables["PYTHONIOENCODING"]="utf-8";
            string reason=null;
            using(var file=new StreamWriter(log,false,new UTF8Encoding(false)))
            using(var p=new Process{StartInfo=proc}){
                DataReceivedEventHandler read=delegate(object sender,DataReceivedEventArgs e){
                    var line=e.Data;
                    if(line==null)return;
                    lock(file){
                        file.WriteLine(line);
                        if(line.StartsWith("Setup failed. "))reason=line.Length>220?"The build stopped. See the local setup log.":line;
                        if(line.StartsWith("Preview ")||line.StartsWith("Detected ")||line.StartsWith("Verified ")||line.StartsWith("Checking ")||line.StartsWith("Preparing ")||
                           line.StartsWith("Matching ")||line.StartsWith("Translating ")||line.StartsWith("Compiling ")||
                           line.StartsWith("Build complete")||line.StartsWith("  ... emitting ")||
                           (line.StartsWith("[") && line.Contains("] Building "))){
                            file.Flush();
                            status(line.Contains("] Building ")?"Compiling "+line.Split(']')[0].TrimStart('['):line);
                        }
                    }
                };
                p.OutputDataReceived+=read;p.ErrorDataReceived+=read;
                p.Start();p.BeginErrorReadLine();p.BeginOutputReadLine();p.WaitForExit();
                if(p.ExitCode!=0)throw new IOException(reason??"Setup could not finish. Open the local setup log for details.");
            }
            if(inspect || assetsOnly)return;
            if(!File.Exists(At(@"build-probe\TrashCanPlayer.exe")))throw new IOException("Build output is missing.");
            InstallScripts();
            File.WriteAllText(Installed,Revision);
        }
    }
    static void InstallScripts(){
        foreach(string name in new[]{"play.ps1","smoke.ps1","av-options.ps1","prepare-shaders.ps1",@"probe\pso_history.py"}){
            using(var script=Assembly.GetExecutingAssembly().GetManifestResourceStream(Path.GetFileName(name))){
                if(script==null)throw new IOException("Missing launcher resource "+name);
                using(var buffer=new MemoryStream()){
                    script.CopyTo(buffer);
                    var bytes=buffer.ToArray();
                    if(File.Exists(At(name)) && File.ReadAllBytes(At(name)).SequenceEqual(bytes))continue;
                    if(Directory.Exists(At(".git")) && File.Exists(At(name)) && name.EndsWith(".ps1"))
                        throw new IOException("Local script has changed. Rebuild the launcher to include "+name);
                    File.WriteAllBytes(At(name),bytes);
                }
            }
        }
    }
    bool settingUp, checking, validated;
    string source, customElf;
    void ShowElement(string name, bool visible){
        Find<FrameworkElement>(name).Visibility=visible?Visibility.Visible:Visibility.Collapsed;
    }
    void SwitchPage(bool setup){
        foreach(string k in new[]{"settingsBody","tabs","menuNote","reset","playGlyph"})ShowElement(k,!setup);
        ShowElement("editionBadge",!setup);
        foreach(string k in new[]{"setupArt","setupPane","setupTab","buildLog"})ShowElement(k,setup);
    }
    void BeginSetup(){
        settingUp=true;
        SwitchPage(true);
        var log=Find<Button>("buildLog");
        log.IsEnabled=File.Exists(At(@".local\setup.log"));
        log.Click+=delegate{
            try{Process.Start(new ProcessStartInfo("notepad.exe","\""+At(@".local\setup.log")+"\""){UseShellExecute=false});}
            catch(Exception ex){Feedback(ex.Message,true);}
        };
        if(!File.Exists(At(@"tools\llvm-mingw-x64.zip"))){
            Find<TextBlock>("toolInfo").Text=Directory.Exists(At(".git"))
                ?"Source checkout. Prepare the build tools with kit/portable.py before building."
                :"Build tools missing. Extract the complete Windows kit before building.";
        }
        Find<Button>("pickFolder").Click+=delegate{
            using(var picker=new Forms.FolderBrowserDialog{Description="Select your decrypted game folder",ShowNewFolderButton=false}){
                if(picker.ShowDialog()==Forms.DialogResult.OK)SelectGame(picker.SelectedPath);
            }
        };
        Find<Button>("pickFile").Click+=delegate{
            string file=Pick("Game files|*.zip;PARAM.SFO;EBOOT.elf;EBOOT.BIN|Identify a PS3 package|*.pkg|All files|*.*");
            if(file!=null)SelectGame(file);
        };
        Find<Button>("pickElf").Click+=delegate{
            if(customElf!=null)customElf=null;
            else{
                var file=Pick("Decrypted game executable|*.elf;EBOOT.BIN");
                if(file==null)return;
                customElf=file;
            }
            Find<Button>("pickElf").Content=customElf==null?"Use a separate EBOOT.elf":"Remove separate executable";
            CheckSelection();
        };
        w.AllowDrop=true;
        w.DragOver+=(s,e)=>{
            if(!settingUp)return;
            e.Effects=!checking && e.Data.GetDataPresent(DataFormats.FileDrop)?DragDropEffects.Copy:DragDropEffects.None;
            e.Handled=true;
        };
        w.Drop+=(s,e)=>{
            if(!settingUp || checking)return;
            var items=e.Data.GetData(DataFormats.FileDrop) as string[];
            if(items!=null && items.Length>0)SelectGame(items);
        };
        w.Closing+=(s,e)=>{if(checking)e.Cancel=true;};
        UpdateBuildButton();
        var primary=BuildEdition();
        var previous=editions.OrderBy(id=>id==primary?0:1).Select(id=>At(@"original\"+id)).Where(folder=>File.Exists(Path.Combine(folder,@"USRDIR\EBOOT.elf"))).ToArray();
        if(previous.Length>0){
            Find<TextBlock>("setupTitle").Text="Update your build";
            w.Loaded+=delegate{SelectGame(previous);};
        }
    }
    string Pick(string filter){
        var picker=new Microsoft.Win32.OpenFileDialog{Filter=filter,CheckFileExists=true,Multiselect=false};
        return picker.ShowDialog(w)==true?picker.FileName:null;
    }
    string[] sources;
    void SelectGame(params string[] selected){
        if(checking || !settingUp)return;
        sources=selected;
        source=selected[0];
        customElf=null;
        Find<Button>("pickElf").Content="Use a separate EBOOT.elf";
        Find<TextBlock>("sourcePath").Text=selected.Length==1?source:selected.Length+" game folders or archives";
        Find<TextBlock>("sourcePath").ToolTip=string.Join("\n",selected);
        CheckSelection();
    }
    void Feedback(string message,bool error=false){
        var text=Find<TextBlock>("buildStatus");
        text.Text=message;
        text.ToolTip=message;
        text.Foreground=new SolidColorBrush(error?Color.FromRgb(255,158,131):Color.FromRgb(193,211,233));
    }
    void UpdateBuildButton(){
        if(!settingUp)return;
        Find<Button>("play").IsEnabled=!checking && validated;
        Find<Button>("pickElf").IsEnabled=source!=null && !checking;
        if(!checking){
            Find<TextBlock>("launchText").Text="Build";
            if(validated)Feedback("Ready to build. The first build may take several minutes.");
        }
    }
    void Busy(bool busy,bool inspect){
        checking=busy;
        Find<Button>("exit").IsEnabled=!busy;
        Find<StackPanel>("setupPane").IsEnabled=!busy;
        var bar=Find<ProgressBar>("buildProgress");
        bar.IsIndeterminate=busy && inspect;
        if(busy){
            bar.Value=0;
            Find<TextBlock>("launchText").Text=inspect?"Checking files…":"Building…";
        }
        UpdateBuildButton();
    }
    void Step(string message){
        if(!settingUp || !checking)return;
        if(message.StartsWith("Preview ")){
            var parts=message.Substring(8).Split(' ');
            var id=parts[0];
            if(!editions.Contains(id))return;
            var path=At(@".local\preview\"+id+@"\ICON0.PNG");
            if(File.Exists(path)){
                PaintEdition(id,path);
                ShowElement("setupArt",false);
                ShowElement("editionBadge",true);
                var count=parts.Length>1 && parts[1]!="1"?"   ·   "+parts[1]+" editions":"";
                Find<TextBlock>("region").Text=regions[Array.IndexOf(editions,id)]+"   /   "+id+count;
            }
            return;
        }
        if(message.StartsWith("Detected ")){Find<TextBlock>("region").Text=message.Substring(9);return;}
        var bar=Find<ProgressBar>("buildProgress");
        double progress=bar.Value;
        var m=Regex.Match(message,@"^Compiling (\d+)/(\d+)");
        if(m.Success){
            progress=42+57*double.Parse(m.Groups[1].Value)/Math.Max(1,double.Parse(m.Groups[2].Value));
            message="Compiling the player   "+m.Groups[1].Value+" / "+m.Groups[2].Value;
        }else if(message.StartsWith("Build complete"))progress=100;
        else if(message.StartsWith("Matching "))progress=37;
        else if(message.StartsWith("Translating "))progress=28;
        else if(message.StartsWith("Preparing "))progress=12;
        else if(message.StartsWith("Verified "))progress=6;
        bar.Value=Math.Max(bar.Value,progress);
        Feedback(message);
    }
    async void CheckSelection(){
        if(checking || source==null)return;
        validated=false;
        ShowElement("setupArt",true);
        ShowElement("editionBadge",false);
        Find<TextBlock>("region").Text="Checking release…";
        Busy(true,true);
        try{
            await Task.Run(()=>Install(source,Notify,true,customElf,false,sources.Skip(1).ToArray()));
            validated=true;
        }catch(Exception ex){
            if(Find<TextBlock>("region").Text=="Checking release…")Find<TextBlock>("region").Text="No supported game detected";
            Feedback(ex.Message,true);
        }finally{
            Find<Button>("buildLog").IsEnabled=File.Exists(At(@".local\setup.log"));
            Busy(false,true);
        }
    }
    void Notify(string line){
        w.Dispatcher.BeginInvoke(new Action(()=>Step(line)));
    }
    async void BuildGame(){
        if(!settingUp || checking || !validated)return;
        Busy(true,false);
        try{
            await Task.Run(()=>Install(source,Notify,false,customElf,false,sources.Skip(1).ToArray()));
            FinishSetup();
        }catch(Exception ex){
            Busy(false,false);
            Feedback(ex.Message,true);
        }
    }
    void FinishSetup(){
        Busy(false,false);
        ShowGame();
        WatchSettings();
        Find<Button>("play").Focus();
    }
}
