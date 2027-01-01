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
using System.Windows.Documents;
using UniformGrid=System.Windows.Controls.Primitives.UniformGrid;
using System.Windows.Media;
using Forms=System.Windows.Forms;
using System.Text.RegularExpressions;

internal sealed partial class Launcher {
    // Windows can supply an 8.3 alias in the launch path. Use the same
    // canonical form as each extracted file in the containment check.
    static readonly string home=Path.GetFullPath(AppDomain.CurrentDomain.BaseDirectory);
    static string At(string name){return Path.Combine(home,name);}
    static string Installed {get{return At(@".local\installed.txt");}}
    static string Revision {get{return File.ReadAllText(At("revision.txt")).Trim();}}
    // Keep working installs and their per-executable driver settings intact.
    static string GameExecutable {get{
        return new[]{"TrashCan.exe","TrashCanGame.exe","TrashCanPlayer.exe"}
            .FirstOrDefault(name=>File.Exists(At(@"build-probe\"+name))) ?? "TrashCan.exe";
    }}
    static bool GameRunning(){
        return new[]{"TrashCan","TrashCanGame","TrashCanPlayer"}.Any(name=>Process.GetProcessesByName(name).Length!=0);
    }
    static bool Ready(){
        if(!File.Exists(Installed))return false;
        var current=File.ReadAllText(Installed).Trim();
        if(current!=Revision)return false;
        bool complete=File.Exists(At(@".tools\python\python.exe")) &&
               File.Exists(At(@"probe\pso_warm.py")) &&
               File.Exists(At(@"build-probe\"+GameExecutable)) &&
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
    // A second inspection can follow a build immediately. Windows may
    // still have a runtime DLL mapped. Never reopen identical files for
    // writing, and never trust a matching filename or length on its own.
    static void EnsureRuntimeFile(ZipArchiveEntry entry,string dest){
        for(int attempt=0;;++attempt){
            try{
                if(File.Exists(dest) && new FileInfo(dest).Length==entry.Length){
                    using(var hash=System.Security.Cryptography.SHA256.Create())
                    using(var expected=entry.Open())
                    using(var current=File.OpenRead(dest)){
                        if(hash.ComputeHash(current).SequenceEqual(hash.ComputeHash(expected)))return;
                    }
                }
                entry.ExtractToFile(dest,true);
                return;
            }catch(IOException ex){
                int code=ex.HResult&0xffff;
                if((code!=32 && code!=33 && code!=1224) || attempt>=4)throw;
                System.Threading.Thread.Sleep(25<<attempt);
            }
        }
    }
    static void Install(string path, Action<string> status, bool inspect=false, string preferred=null, bool assetsOnly=false, string[] additional=null) {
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
            if(GameRunning())throw new IOException("Close the running game before updating.");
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
                    if(!item.FullName.Equals("python313._pth",StringComparison.OrdinalIgnoreCase))
                        EnsureRuntimeFile(item,dest);
                }
            }
            string paths=Path.Combine(runtime,"python313._pth");
            const string search="python313.zip\n.\n../deps\n../../probe\n../../ps3recomp/tools\n../../kit\n";
            if(!File.Exists(paths) || !File.ReadAllBytes(paths).SequenceEqual(Encoding.ASCII.GetBytes(search)))
                File.WriteAllText(paths,search,Encoding.ASCII);
            var log=At(@".local\setup.log");
            Func<string,string> quote=value=>{
                string full=Path.GetFullPath(value);
                return "\""+full+(full.EndsWith("\\")?".":"")+"\"";
            };
            string args="-B -u -X utf8 kit/build.py "+quote(path);
            // A multi-select of a whole DATA_PACK can exceed the Windows command line limit.
            string list=null;
            try{
                if(additional!=null && additional.Length>0){
                    list=At(@".local\inputs-"+Guid.NewGuid().ToString("N")+".txt");
                    File.WriteAllLines(list,additional.Select(Path.GetFullPath),new UTF8Encoding(false));
                    args+=" --file-list "+quote(list);
                }
                if(inspect)args+=" --inspect --preview";
                if(assetsOnly)args+=" --add-assets";
                if(preferred!=null && editions.Contains(preferred))args+=" --edition "+preferred;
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
                            if(line.StartsWith("BaseOptions ")||line.StartsWith("Detected ")||line.StartsWith("Verified ")||line.StartsWith("Checking ")||line.StartsWith("Preparing ")||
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
            }finally{if(list!=null)File.Delete(list);}
            if(inspect || assetsOnly)return;
            if(!File.Exists(At(@"build-probe\TrashCan.exe")))throw new IOException("The compiled game is missing.");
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
    string[] sources=new string[0];
    string[] candidates=new string[0];
    string preferredBuild;
    void ShowElement(string name, bool visible){
        Find<FrameworkElement>(name).Visibility=visible?Visibility.Visible:Visibility.Collapsed;
    }
    void SwitchPage(bool setup){
        foreach(string k in new[]{"settingsBody","tabs","menuNote","reset","playGlyph"})ShowElement(k,!setup);
        ShowElement("editionBadge",!setup);
        foreach(string k in new[]{"setupArt","setupPane","setupTitle","buildLog"})ShowElement(k,setup);
    }
    Window NoticeWindow(){
        var panel=(FrameworkElement)((DataTemplate)w.FindResource("noticePanel")).LoadContent();
        var dialog=new Window{
            Owner=w,Title="Third-party notices",ShowInTaskbar=false,WindowStartupLocation=WindowStartupLocation.CenterOwner,
            Width=Math.Min(w.Width-32,700),Height=Math.Min(w.Height-32,660),
            ResizeMode=ResizeMode.NoResize,WindowStyle=WindowStyle.None,FontFamily=w.FontFamily,
            Background=w.Background,Foreground=w.Foreground,Content=panel
        };
        dialog.Resources[typeof(Button)]=w.FindResource(typeof(Button));
        var viewer=(FlowDocumentScrollViewer)panel.FindName("noticeText");
        var doc=new FlowDocument{FontFamily=w.FontFamily,FontSize=14,TextAlignment=TextAlignment.Left,Foreground=Brushes.LightSteelBlue,
            PagePadding=new Thickness(0,0,14,0),LineHeight=21};
        // Read the same notices shipped in the ZIP. Only the headings, lists,
        // inline paths and links used by the bundled document need formatting.
        using(var reader=new StreamReader(Assembly.GetExecutingAssembly().GetManifestResourceStream("THIRD_PARTY.md"))){
            string line;
            while((line=reader.ReadLine())!=null){
                if(string.IsNullOrWhiteSpace(line))continue;
                bool heading=line.StartsWith("#"),bullet=line.StartsWith("- ");
                var p=new Paragraph{Margin=new Thickness(bullet?14:0,0,0,12)};
                if(heading){
                    p.FontSize=17;p.Foreground=Brushes.White;p.FontWeight=FontWeights.SemiBold;
                    line=line.TrimStart('#',' ');
                }else if(bullet){
                    p.TextIndent=-14;
                    line="•  "+line.Substring(2);
                }
                int start=0;
                foreach(Match m in Regex.Matches(line,@"\x60([^\x60]+)\x60|\[([^\]]+)\]\(([^)]+)\)")){
                    p.Inlines.Add(line.Substring(start,m.Index-start));
                    if(m.Groups[1].Success)p.Inlines.Add(new Run(m.Groups[1].Value){Foreground=Brushes.WhiteSmoke});
                    else{
                        string target=m.Groups[3].Value;
                        var link=new Hyperlink(new Run(m.Groups[2].Value)){Foreground=Brushes.LightSkyBlue,ToolTip=target};
                        link.Click+=delegate{
                            try{
                                if(target.StartsWith("https://",StringComparison.Ordinal))Process.Start(target);
                                else if(target=="kit/portable.json" || target=="kit/dependencies.json" || target=="src/third_party/smaa/LICENSE.txt")
                                    Process.Start(new ProcessStartInfo("notepad.exe","\""+At(target)+"\""){UseShellExecute=false});
                            }catch(System.ComponentModel.Win32Exception ex){MessageBox.Show(dialog,ex.Message,dialog.Title);}
                        };
                        p.Inlines.Add(link);
                    }
                    start=m.Index+m.Length;
                }
                p.Inlines.Add(line.Substring(start));
                doc.Blocks.Add(p);
            }
        }
        viewer.Document=doc;
        dialog.Loaded+=delegate{viewer.Focus();};
        return dialog;
    }
    void BeginSetup(){
        settingUp=true;
        SwitchPage(true);
        Find<Button>("notices").Click+=delegate{NoticeWindow().ShowDialog();};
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
            var files=PickGameFiles();
            if(files.Length!=0)SelectGame(files);
        };
        Find<Button>("clearSelection").Click+=delegate{
            sources=new string[0];
            UpdateSelection();
            ShowElement("setupArt",true);
            ShowElement("editionBadge",false);
            Find<TextBlock>("region").Text="Add files from as many locations as needed";
            Find<ProgressBar>("buildProgress").Value=0;
            Feedback("Waiting for your game files.");
            UpdateBuildButton();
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
    string[] PickGameFiles(bool assetsOnly=false){
        var picker=new Microsoft.Win32.OpenFileDialog{
            Title=assetsOnly?"Add regional artwork, text and sound files":"Add game files, a separate executable or ZIP archives",
            Filter="All files (including files without extensions)|*.*|ZIP archives|*.zip"+(assetsOnly?"":"|Game executables|*.elf;*.bin"),
            CheckFileExists=true,Multiselect=true};
        return picker.ShowDialog(w)==true?picker.FileNames:new string[0];
    }
    static string[] MergePaths(string[] old,string[] added){
        return old.Concat(added).Where(path=>File.Exists(path)||Directory.Exists(path))
            .Distinct(StringComparer.OrdinalIgnoreCase).ToArray();
    }
    void UpdateSelection(){
        validated=false;
        preferredBuild=null;
        bool any=sources.Length!=0;
        Find<Button>("pickFolder").Content=any?"Add folder":"Choose folder";
        Find<Button>("pickFile").Content=any?"Add files":"Choose files";
        Find<TextBlock>("sourcePath").Text=!any?"Drop folders, files or ZIPs here":sources.Length==1?sources[0]:sources.Length+" files or folders selected";
        Find<TextBlock>("sourcePath").ToolTip=any?string.Join("\n",sources.Take(10))+(sources.Length>10?"\n…":""):null;
        ShowElement("clearSelection",any);
        ShowElement("variantHint",true);
        ShowElement("basePanel",false);
        Find<UniformGrid>("buildChoice").Children.Clear();
        candidates=new string[0];
        ShowElement("buildChoice",false);
    }
    void SelectGame(params string[] selected){
        if(checking || !settingUp)return;
        sources=MergePaths(sources,selected);
        UpdateSelection();
        if(sources.Length!=0)CheckSelection();
        else{UpdateBuildButton();Feedback("Choose a local file or folder.",true);}
    }
    void SelectBase(string id){
        if(!candidates.Contains(id))return;
        preferredBuild=id;
        string region=regions[Array.IndexOf(editions,id)];
        Find<TextBlock>("region").Text=region+"   /   "+id;
        Find<TextBlock>("baseNotice").Text="Base regional variant   ·   "+region;
        var path=At(@".local\preview\"+id+@"\ICON0.PNG");
        if(File.Exists(path)){
            PaintEdition(id,path);
            ShowElement("setupArt",false);
        }
        if(!checking)UpdateBuildButton();
    }
    void ShowBases(string options){
        var entries=options.Split(' ');
        var found=editions.Where(id=>entries.Any(item=>item.StartsWith(id+"="))).ToArray();
        candidates=found.Where(id=>entries.Contains(id+"=ready")).ToArray();
        var grid=Find<UniformGrid>("buildChoice");
        grid.Children.Clear();
        bool multiple=found.Length>1;
        ShowElement("variantHint",!multiple);
        ShowElement("basePanel",multiple || candidates.Length==1);
        ShowElement("buildChoice",multiple);
        if(!multiple){
            if(candidates.Length==1)SelectBase(found[0]);
            else Find<TextBlock>("region").Text=found.Length==0?"No supported game detected":
                regions[Array.IndexOf(editions,found[0])]+"   /   "+found[0]+"   ·   Missing files";
            return;
        }
        Find<TextBlock>("region").Text=found.Length+" regional variants found   ·   "+candidates.Length+" ready to build";
        Find<TextBlock>("baseNotice").Text=candidates.Length==0?"Base game files needed":"Choose your base regional variant";
        foreach(var id in found){
            string label=regions[Array.IndexOf(editions,id)];
            bool ready=candidates.Contains(id);
            string detail=ready?id+(Experimental(id)?"  ·  Preview":""):
                entries.Contains(id+"=elf")?"Needs EBOOT.elf":"Missing files";
            var lines=new StackPanel();
            lines.Children.Add(new TextBlock{Text=label,FontSize=13,HorizontalAlignment=HorizontalAlignment.Center});
            lines.Children.Add(new TextBlock{Text=detail,FontSize=11,FontWeight=FontWeights.Normal,
                HorizontalAlignment=HorizontalAlignment.Center});
            var option=new RadioButton{GroupName="baseEdition",Content=lines,Tag=id,IsEnabled=ready,
                Margin=new Thickness(0,6,0,0),ToolTip=label+"   /   "+id};
            System.Windows.Automation.AutomationProperties.SetName(option,label+" "+detail);
            ToolTipService.SetShowOnDisabled(option,true);
            option.Checked+=(s,e)=>SelectBase(id);
            grid.Children.Add(option);
        }
    }
    void Feedback(string message,bool error=false){
        var text=Find<TextBlock>("buildStatus");
        text.Text=message;
        text.ToolTip=message;
        text.Foreground=new SolidColorBrush(error?Color.FromRgb(255,158,131):Color.FromRgb(193,211,233));
    }
    bool CanBuild {get{return !checking && validated && candidates.Contains(preferredBuild);}}
    void UpdateBuildButton(){
        if(!settingUp)return;
        Find<Button>("play").IsEnabled=CanBuild;
        Find<Button>("clearSelection").IsEnabled=sources.Length!=0 && !checking;
        if(!checking){
            Find<TextBlock>("launchText").Text="Build";
            if(validated && !CanBuild)Feedback("Choose a base regional variant to enable Build.");
            else if(CanBuild)Feedback(Experimental(preferredBuild)?
                "Preview regional variant. Ready to build.":"Ready to build from the selected regional variant.");
        }
    }
    void Busy(bool busy,bool inspect){
        checking=busy;
        Find<Button>("exit").IsEnabled=!busy;
        Find<StackPanel>("setupPane").IsEnabled=!busy;
        var bar=Find<ProgressBar>("buildProgress");
        bar.IsIndeterminate=busy && inspect;
        if(!busy && inspect)bar.Value=0;
        if(busy){
            bar.Value=0;
            Find<TextBlock>("launchText").Text=inspect?"Checking files…":"Building…";
        }
        UpdateBuildButton();
    }
    class SetupProgress {
        int textures;
        public int Parse(ref string message){
            if(message.StartsWith("Checking game files"))return 2;
            if(message.StartsWith("Verified "))return 4;
            if(message=="Preparing game build"){message="Copying the verified game files";return 6;}
            if(message.StartsWith("Preparing Enhanced UI") && textures>0){
                var done=Regex.Match(message,@"^Preparing Enhanced UI\s+(\d+) textures$");
                if(done.Success){
                    int count=int.Parse(done.Groups[1].Value);
                    message="Preparing Enhanced UI   "+count+" / "+textures;
                    return Math.Min(26,9+17*count/textures);
                }
            }
            if(message.StartsWith("Preparing ")){
                var total=Regex.Match(message,@"^Preparing (\d+) new UI textures$");
                if(total.Success){textures=int.Parse(total.Groups[1].Value);return 9;}
                if(message=="Preparing graphics shaders")return 32;
                if(message=="Preparing Enhanced UI from local game data")return 8;
            }
            if(message.StartsWith("Translating "))return 28;
            if(message.StartsWith("Matching "))return 37;
            var m=Regex.Match(message,@"^Compiling (\d+)/(\d+)");
            if(m.Success){
                int count=int.Parse(m.Groups[1].Value),total=int.Parse(m.Groups[2].Value);
                message="Compiling the game   "+count+" / "+total;
                return Math.Min(99,42+57*count/Math.Max(1,total));
            }
            if(message.StartsWith("Build complete"))return 100;
            return 0;
        }
    }
    SetupProgress buildSteps=new SetupProgress();
    void Step(string message){
        if(!settingUp || !checking)return;
        if(message.StartsWith("BaseOptions ")){ShowBases(message.Substring("BaseOptions ".Length));return;}
        if(message.StartsWith("Detected "))return;
        var bar=Find<ProgressBar>("buildProgress");
        bar.Value=Math.Max(bar.Value,buildSteps.Parse(ref message));
        Feedback(message);
    }
    async void CheckSelection(){
        if(checking || sources.Length==0)return;
        validated=false;
        ShowElement("setupArt",true);
        ShowElement("editionBadge",false);
        Find<TextBlock>("region").Text="Checking release…";
        Busy(true,true);
        try{
            await Task.Run(()=>Install(sources[0],Notify,true,null,false,sources.Skip(1).ToArray()));
            validated=candidates.Length>0;
            if(!validated)Feedback("No regional variant is ready to build. Check the setup log.",true);
        }catch(Exception ex){
            if(Find<TextBlock>("region").Text=="Checking release…")Find<TextBlock>("region").Text="No supported game detected";
            Feedback(ex.Message.StartsWith("Setup failed. ")?ex.Message.Substring("Setup failed. ".Length):ex.Message,true);
        }finally{
            Find<Button>("buildLog").IsEnabled=File.Exists(At(@".local\setup.log"));
            Busy(false,true);
        }
    }
    void Notify(string line){
        w.Dispatcher.Invoke(new Action(()=>Step(line)));
    }
    async void BuildGame(){
        if(!settingUp || !CanBuild)return;
        if(GameRunning()){
            Feedback("Close the running game before building.",true);
            return;
        }
        buildSteps=new SetupProgress();
        Busy(true,false);
        try{
            await Task.Run(()=>Install(sources[0],Notify,false,preferredBuild,false,sources.Skip(1).ToArray()));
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
