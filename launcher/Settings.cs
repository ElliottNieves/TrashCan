using System;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows.Controls;
using System.Windows.Media;

internal sealed partial class Launcher {
    string[] savedProfile,diskProfile;

    // A game can replace the file while another launcher window is open.
    // Allow the rename even during a read and only process complete profiles.
    string[] ReadDisk(){
        if(!File.Exists(settings))return new string[0];
        using(var file=new FileStream(settings,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete))
        using(var reader=new StreamReader(file))
            return reader.ReadToEnd().Split(new[]{'\r','\n'},StringSplitOptions.RemoveEmptyEntries);
    }
    void WatchSettings(){
        w.Activated+=(s,e)=>RefreshFromDisk();
        string dir=Path.GetDirectoryName(settings);
        if(!Directory.Exists(dir))return;
        var watcher=new FileSystemWatcher(dir,Path.GetFileName(settings));
        FileSystemEventHandler changed=(s,e)=>{
            if(!w.Dispatcher.HasShutdownStarted)w.Dispatcher.BeginInvoke(new Action(RefreshFromDisk));
        };
        watcher.Changed+=changed;
        watcher.Created+=changed;
        watcher.Renamed+=(s,e)=>changed(s,e);
        w.Closed+=(s,e)=>watcher.Dispose();
        watcher.EnableRaisingEvents=true;
    }
    void RefreshFromDisk(){
        if(refreshing || writing || updatingRate || saveError!=null || capture!=-2)return;
        try{
            var disk=ReadDisk();
            if(disk.Length!=0 && !disk.SequenceEqual(diskProfile))Receive(disk);
        }catch(IOException){}catch(UnauthorizedAccessException){}
    }
    void Receive(string[] disk){
        int active=player;
        string draft=Rate()<0?typedRate.Text:null;
        RefreshFields(()=>{
            LoadProfile(disk);
            if(active==1)Toggle("player2").IsChecked=true;
            if(section==Pad)BuildBindings();
            if(draft!=null)typedRate.Text=draft;
        });
        diskProfile=disk;
        savedProfile=Profile();
    }
    // Keep mutually exclusive options together when the user edits the
    // launcher before its file notification from the game has arrived.
    static string GroupKey(string entry){
        var key=entry.Split('=')[0];
        switch(key){
            case "fast":case "original":case "smooth":return "fps";
            case "medium":case "low":case "high":return "size";
            case "msaa2":case "msaa4":case "fxaa":case "smaa":return "aa";
            case "hd":case "line":return "enhanced";
            case "lens":return "focus";
            case "pad2":return "pad";
            default:return key;
        }
    }
    string[] MergeEdits(string[] disk,string[] next){
        var keys=savedProfile.Except(next).Concat(next.Except(savedProfile)).Select(GroupKey).Distinct().ToArray();
        return disk.Where(x=>!keys.Contains(GroupKey(x))).Concat(next.Where(x=>keys.Contains(GroupKey(x)))).ToArray();
    }
    bool refreshing;
    string saveError;

    void EnableAutosave(){
        // The existing file can use older keys. Don't migrate it just by opening
        // the window or browsing the controller list.
        savedProfile=Profile();
        foreach(string key in flags.Concat(new[]{"aaOff","uiOriginal","swapFaces"})){
            var toggle=Toggle(key);
            toggle.Checked+=(s,e)=>SaveSettings();
            if(toggle is CheckBox)toggle.Unchecked+=(s,e)=>SaveSettings();
        }
        foreach(var box in new[]{focusMode,counter,padStyle,rates,resolutions,device,gameAssets,gameLanguage})
            box.SelectionChanged+=(s,e)=>SaveSettings();
        typedRate.TextChanged+=(s,e)=>SaveSettings();
        foreach(var slider in new[]{zone,strength,masterVolume,musicVolume,effectsVolume})
            slider.ValueChanged+=(s,e)=>SaveSettings();
        w.Closing+=(s,e)=>{if(saveError!=null)SaveSettings();};
    }

    // Switching players and rebuilding a device list populate multiple widgets.
    // A partially loaded profile must never be copied back into the model.
    void RefreshFields(Action populate){
        bool previous=refreshing;
        refreshing=true;
        try{populate();}finally{refreshing=previous;}
    }
    void ResetSettings(Action reset){
        RefreshFields(reset);
        SaveSettings();
    }
    void UpdateMenuNote(){
        var note=Find<TextBlock>("menuNote");
        note.Text=saveError==null?KeyName(hotkey)+" for in-game menu":"Settings could not be saved. Change a setting to retry.";
        note.Foreground=new SolidColorBrush(saveError==null?Color.FromRgb(189,206,227):Color.FromRgb(255,185,78));
        note.ToolTip=saveError;
    }
    void SaveSettings(){
        if(savedProfile==null || refreshing || writing || updatingRate)return;
        var next=Profile();
        if(savedProfile.SequenceEqual(next)){
            if(saveError!=null){saveError=null;UpdateMenuNote();}
            return;
        }
        try{
            string[] merged=null;
            using(var gate=new Mutex(false,@"Local\TrashCan.LauncherSettings")){
                try{
                    if(!gate.WaitOne(500))throw new IOException("Settings file is busy.");
                }catch(AbandonedMutexException){} // This thread now owns the mutex.
                try{
                    var disk=ReadDisk();
                    if(disk.Length!=0 && !disk.SequenceEqual(diskProfile))merged=MergeEdits(disk,next);
                    WriteSettings(merged??next);
                }finally{gate.ReleaseMutex();}
            }
            if(merged!=null)Receive(merged);
            else diskProfile=savedProfile=next;
            if(saveError==null)return;
            saveError=null;
        }catch(IOException ex){saveError=ex.Message;}
        catch(UnauthorizedAccessException ex){saveError=ex.Message;}
        UpdateMenuNote();
    }
    void WriteSettings(string[] lines){
        Directory.CreateDirectory(Path.GetDirectoryName(settings));
        // Publish the complete profile in one operation on the same volume.
        string temp=settings+"."+Guid.NewGuid().ToString("N")+".tmp";
        try{
            File.WriteAllLines(temp,lines);
            if(File.Exists(settings))File.Replace(temp,settings,null);
            else File.Move(temp,settings);
        }finally{
            if(File.Exists(temp))File.Delete(temp);
        }
    }
}
