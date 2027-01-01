using System;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using System.Windows;

// Optional RecompLauncher entry points. The normal launcher still owns the
// profile, importer, build and game command. No network access is needed.
internal sealed partial class Launcher {
    sealed class LibraryProgress : SetupProgress {
        int last=-1;
        public bool Accepted;
        public string[] Bases=new string[0];
        public void Report(int percent,string text){
            if(percent<=last)return;
            last=percent;
            Console.WriteLine("progress "+(percent/100.0).ToString("0.##",CultureInfo.InvariantCulture)+" "+text);
        }
        public void Step(string line){
            if(line.StartsWith("BaseOptions ")){
                Bases=line.Split(' ').Where(x=>x.EndsWith("=ready")).Select(x=>x.Split('=')[0]).ToArray();
            }else if(line=="Preparing game build")Accepted=true;
            // Reserve the last percent until scripts, settings and completion
            // markers have all been published. Never forward personal paths.
            int percent=Parse(ref line);
            if(Accepted && percent>0 && percent<100)Report(percent,line);
        }
    }
    static int RejectCopy(string message){
        Console.WriteLine("wrong-input game "+message);
        return 2;
    }
    static int PrepareForLibrary(string supplied,string settingsPath){
        var progress=new LibraryProgress();
        progress.Report(1,"Checking the installed game");
        bool marker=File.Exists(At(@".local\build-edition.txt"));
        string title=marker?BuildEdition():null;
        bool ready=marker && Ready();
        string path=supplied;
        if(path==null){
            // The library omits --game on updates if the user removed the
            // external copy. Never silently switch to a different base.
            if(title==null){
                var bases=editions.Where(HasEdition).ToArray();
                if(bases.Length!=1 || marker)
                    return RejectCopy("Choose one complete decrypted regional variant to build.");
                title=bases[0];
            }
            path=At(@"original\"+title);
        }else if(!Directory.Exists(path) && !File.Exists(path)){
            return RejectCopy("Choose an existing folder or archive containing the decrypted game.");
        }
        try{
            // A user can deliberately replace their copy with a different
            // regional variant. Verify the selection even at the same version.
            if(ready && supplied!=null){
                Install(path,progress.Step,true);
                if(progress.Bases.Length!=1)
                    return RejectCopy("Choose a single regional variant or use TrashCanLauncher to select a base.");
                ready=title==progress.Bases[0];
                // Ready only checks the presence of the data directory. On
                // explicit re-import, verify the retained files too before
                // skipping a repair. Normal --play and --prepare without
                // external input keep their inexpensive presence checks.
                string retained=At(@"original\"+title);
                if(ready && !string.Equals(Path.GetFullPath(path).TrimEnd('\\','/'),retained,StringComparison.OrdinalIgnoreCase)){
                    try{
                        Install(retained,progress.Step,true,title);
                    }catch(IOException ex){
                        // A failed input check here concerns the installed
                        // copy. Reimport the already verified external one.
                        if(!ex.Message.StartsWith("Setup failed. ",StringComparison.Ordinal))throw;
                        ready=false;
                    }
                }
            }
            if(!ready){
                progress.Report(3,"Checking the game files");
                Install(path,progress.Step,false,supplied==null?title:null);
                if(!Ready())throw new IOException("The build did not finish. See .local\\setup.log.");
            }
        }catch(IOException ex){
            // A compiler or disk failure is not a reason to discard the
            // selected input. Only return it to the picker on validation errors.
            if(!progress.Accepted && ex.Message.StartsWith("Setup failed. ")){
                string reason=ex.Message.Substring("Setup failed. ".Length);
                if(reason.StartsWith("Choose a base regional variant"))
                    reason="Choose one regional variant or use TrashCanLauncher to select a base.";
                if(reason.IndexOfAny(new[]{'\\','\r','\n',':'})>=0)
                    reason="Check the decrypted game files. See .local\\setup.log for details.";
                return RejectCopy(reason);
            }
            throw;
        }
        // A partial INI created with just a volume or resolution would drop
        // default flags such as fullscreen. Seed all settings once, under the
        // same lock as the game. Preserve existing controls and save slots.
        if(!File.Exists(settingsPath)){
            var launcher=new Launcher(settingsPath);
            try{
                using(var gate=new Mutex(false,@"Local\TrashCan.LauncherSettings")){
                    try{
                        if(!gate.WaitOne(500))throw new IOException("The settings file is busy.");
                    }catch(AbandonedMutexException){}
                    try{
                        if(!File.Exists(settingsPath))launcher.WriteSettings(launcher.Profile());
                    }finally{gate.ReleaseMutex();}
                }
            }finally{launcher.w.Close();}
        }
        progress.Report(100,ready?"Already built":"Ready to play");
        return 0;
    }
    static int RunLibraryCommand(string[] args){
        // A Windows GUI executable has no console. Write directly to the
        // redirected pipe without a byte-order mark or a console window.
        Console.SetOut(new StreamWriter(Console.OpenStandardOutput(),new UTF8Encoding(false)){AutoFlush=true});
        string local=At(".local"),settingsPath=At(@".local\launcher.ini");
        try{
            Directory.CreateDirectory(local);
            var app=new Application{ShutdownMode=ShutdownMode.OnExplicitShutdown};
            if(args[0]=="--prepare"){
                if(args.Length>2 || (args.Length==2 && !args[1].StartsWith("--game=",StringComparison.Ordinal)))
                    return RejectCopy("Use --prepare with one --game=<folder or archive> argument.");
                return PrepareForLibrary(args.Length==2?args[1].Substring(7):null,settingsPath);
            }
            if(args.Length!=1 || !Ready()){
                Console.WriteLine("Run setup before playing this version of TrashCan.");
                return 1;
            }
            InstallScripts();
            var game=new Launcher(settingsPath);
            try{game.RunGameScript(false,true).GetAwaiter().GetResult();}
            finally{game.w.Close();}
            return 0;
        }catch(Exception ex){
            try{File.WriteAllText(At(@".local\library-error.log"),ex.ToString());}
            catch(IOException){}catch(UnauthorizedAccessException){}
            Console.WriteLine(args[0]=="--play"?"Could not run TrashCan.":"Setup could not finish.");
            Console.WriteLine("Close any running game and check .local\\library-error.log in the installation folder.");
            return 1;
        }
    }
}
