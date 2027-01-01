using System;
using System.IO;
using System.Windows;
using System.Windows.Input;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Markup;
using System.Diagnostics;
using System.Reflection;
using System.Linq;
using System.Threading.Tasks;
using Path=System.IO.Path;

internal sealed partial class Launcher {
    readonly string root = AppDomain.CurrentDomain.BaseDirectory;
    readonly Window w;
    readonly string settings;
    readonly string[] flags={"fxaa","smaa","msaa2","msaa4","vrr","fullscreen","enhanced","shadows","xbox","rumble","skipIntro","drops","boss","smash","burn","rot","protect","reach"};
    T Find<T>(string name) where T:class {return (T)w.FindName(name);}
    ToggleButton Toggle(string key){return Find<ToggleButton>(key);}
    bool On(string key){return Toggle(key).IsChecked==true;}
    string Here(string relative){return Path.Combine(root,relative);}
    void CheckPack(){
        string path=Here(@".local\ui-enhanced");
        var option=Toggle("enhanced");
        option.IsEnabled=File.Exists(Path.Combine(path,"ready.tsv")) &&
                         Directory.EnumerateFiles(path,"*.tprgba").Any();
        if(!option.IsEnabled)option.ToolTip="This artwork pack is unavailable. Restart the launcher after it has been prepared.";
    }
    ComboBox rates;
    TextBox typedRate;
    bool updatingRate;
    int lastValidRate=60;
    static int NumericRate(string value){
        int n;
        return int.TryParse(value,System.Globalization.NumberStyles.None,System.Globalization.CultureInfo.InvariantCulture,out n)
            && n>=30 && n<=1000?n:-1;
    }
    int Rate(){
        return (string)rates.SelectedItem=="Unlimited"?0:NumericRate(typedRate.Text);
    }
    void RateHint(){
        var hint=Find<TextBlock>("rateHint");
        int n=Rate();
        Toggle("vrr").IsEnabled=n!=0;
        // Incomplete custom FPS input must not prevent other controls saving.
        if(n>=0)lastValidRate=n;
        UpdateMenuNote();
        hint.Text=n<0?"Enter a whole number from 30 to 1000 FPS.":"Object physics run at original PS3 30Hz";
        hint.Foreground=new SolidColorBrush(n<0?Color.FromRgb(255,185,78):Color.FromRgb(157,176,200));
    }
    void SetRate(int n){
        updatingRate=true;
        typedRate.Text=n==0?"":n.ToString();
        rates.SelectedItem=n==0?"Unlimited":rates.Items.Contains(n+" FPS")?n+" FPS":"Custom";
        updatingRate=false;
        RateHint();
    }
    void SetupRates(){
        rates=Find<ComboBox>("rates");
        typedRate=Find<TextBox>("typedRate");
        rates.Items.Add("Custom");
        using(var reader=new StreamReader(Assembly.GetExecutingAssembly().GetManifestResourceStream("display_rates.inc"))){
            foreach(var n in reader.ReadToEnd().Split(','))rates.Items.Add(n.Trim()+" FPS");
        }
        rates.Items.Add("Unlimited");
        rates.SelectionChanged+=(sender,e)=>{
            string item=(string)rates.SelectedItem;
            if(updatingRate || item==null)return;
            if(item=="Custom"){
                typedRate.Focus();typedRate.SelectAll();RateHint();
            }else SetRate(item=="Unlimited"?0:NumericRate(item.Split(' ')[0]));
        };
        typedRate.GotKeyboardFocus+=(sender,e)=>typedRate.SelectAll();
        typedRate.PreviewMouseLeftButtonDown+=(sender,e)=>{
            if(!typedRate.IsKeyboardFocusWithin){typedRate.Focus();e.Handled=true;}
        };
        typedRate.TextChanged+=(sender,e)=>{
            if(updatingRate)return;
            updatingRate=true;
            string label=typedRate.Text+" FPS";
            rates.SelectedItem=rates.Items.Contains(label)?label:"Custom";
            updatingRate=false;
            RateHint();
        };
    }
    void Apply(string[] selected){
        ResetSettings(()=>LoadProfile(selected));
    }
    void LoadProfile(string[] selected){
        foreach(var k in flags)Toggle(k).IsChecked=selected.Contains(k) && Toggle(k).IsEnabled;
        LoadDisplay(selected);
        LoadEditions(selected);
        var saved=selected.FirstOrDefault(k=>k.StartsWith("fps=",StringComparison.Ordinal));
        int rate=saved==null?selected.Contains("original")?30:selected.Contains("fast")?120:60:
            saved=="fps=0"?0:NumericRate(saved.Substring(4));
        SetRate(rate<0?60:rate);
        if(!On("fxaa")&&!On("smaa")&&!On("msaa2")&&!On("msaa4"))Toggle("aaOff").IsChecked=true;
        // Preserve both legacy preferences until the next settings edit.
        if(Toggle("enhanced").IsEnabled && (selected.Contains("hd")||selected.Contains("line")))
            Toggle("enhanced").IsChecked=true;
        if(!On("enhanced"))Toggle("uiOriginal").IsChecked=true;
        LoadControls(selected);
    }
    string Command(){
        string args="-NoLogo -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File \""+Here("play.ps1")+"\" -Width "+OutputWidth+" -Height "+OutputHeight;
        int rate=Rate();
        if(rate==0)args+=" -UnlimitedFPS";
        else if(rate==120)args+=" -Pose120";
        else if(rate==60)args+=" -Pose60";
        else if(rate>30)args+=" -FrameRate "+rate;
        if(On("vrr"))args+=" -VRR";
        if(On("fxaa"))args+=" -AntiAliasing FXAA";
        if(On("smaa"))args+=" -AntiAliasing SMAA";
        if(On("msaa2"))args+=" -AntiAliasing MSAA2x";
        if(On("msaa4"))args+=" -AntiAliasing MSAA4x";
        if(On("fullscreen"))args+=" -Fullscreen";
        if(On("enhanced"))args+=" -Enhanced";
        if(focusMode.SelectedIndex==1)args+=" -NoBlur";
        if(On("shadows"))args+=" -HighShadows";
        if(On("skipIntro"))args+=" -SkipIntro";
        if(On("drops"))args+=" -UnlimitedDrops";
        if(On("boss"))args+=" -BossAssist";
        if(On("smash"))args+=" -BreakOnLanding";
        if(On("burn"))args+=" -PersistentFire";
        if(On("rot"))args+=" -DryDecomposition";
        if(On("protect"))args+=" -InvincibleMottainai";
        if(On("reach"))args+=" -UnlimitedMottainaiReach";
        if(On("xbox"))args+=" -XInputOnly";
        if(On("rumble"))args+=" -Rumble";
        return args;
    }
    async Task<string> RunGameScript(bool check,bool waitForGame=false){
        string shell=Path.Combine(Environment.SystemDirectory,@"WindowsPowerShell\v1.0\powershell.exe");
        if(!File.Exists(shell))
            shell=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),@"PowerShell\7\pwsh.exe");
        if(!File.Exists(shell))throw new FileNotFoundException("Windows PowerShell and PowerShell 7 could not be found.");
        foreach(string f in new[]{"play.ps1","smoke.ps1","av-options.ps1","prepare-shaders.ps1"})
            if(!File.Exists(Here(f)))throw new FileNotFoundException("Missing startup script "+Here(f));
        var info=new ProcessStartInfo(shell,Command()+(check?" -CheckLaunch":"")){
            UseShellExecute=false,WorkingDirectory=root,CreateNoWindow=true,
            RedirectStandardError=true,RedirectStandardOutput=true
        };
        // A launcher opened by PowerShell 7 can inherit that edition's module
        // search order. Windows PowerShell needs its own built-in Utility module.
        // Let the child shell initialize the default path for its own edition.
        info.EnvironmentVariables.Remove("PSModulePath");
        ControlEnvironment(info);
        if(waitForGame)info.EnvironmentVariables["TP_WAIT_FOR_GAME"]="1";
        else info.EnvironmentVariables.Remove("TP_WAIT_FOR_GAME");
        using(var guard=new FileStream(At(@".local\setup.lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None))
        using(var p=Process.Start(info)){
            var log=p.StandardOutput.ReadToEndAsync();
            var err=p.StandardError.ReadToEndAsync();
            await Task.Run((Action)p.WaitForExit).ConfigureAwait(false);
            string msg=await err.ConfigureAwait(false);
            string output=await log.ConfigureAwait(false);
            if(p.ExitCode!=0 || !output.Contains(check?"Ready ":"Running the offline game")){
                string detail=(msg+"\n"+output).Trim();
                if(detail.Length==0)detail="The game script exited without confirming startup.";
                throw new IOException(detail);
            }
            return output;
        }
    }
    async void Launch(){
        var launch=Find<Button>("play");
        var label=Find<TextBlock>("launchText");
        if(!launch.IsEnabled)return;
        if(Rate()<0){Toggle("displayTab").IsChecked=true;typedRate.Focus();typedRate.SelectAll();return;}
        launch.IsEnabled=false;
        label.Text=On("enhanced")?"Preparing artwork…":"Starting…";
        try{
            if(saveError!=null)SaveSettings();
            RefreshFromDisk();
            await RunGameScript(false);
            w.Close();
        }catch(Exception ex){
            string diagnostic=ex.Message;
            try{
                File.WriteAllText(Here(@".local\launcher-error.log"),Command()+"\r\n"+ex);
                diagnostic=diagnostic.Split(new[]{'\r','\n'},StringSplitOptions.RemoveEmptyEntries).FirstOrDefault()
                    +"\n\nDetails in .local\\launcher-error.log";
            }catch(IOException){}catch(UnauthorizedAccessException){}
            MessageBox.Show(w,diagnostic,"Could not start TrashCan",MessageBoxButton.OK,MessageBoxImage.Warning);
            label.Text="Play TrashCan";launch.IsEnabled=true;
        }
    }
    Launcher(string settingsPath,bool setup=false){
        using(var stream=Assembly.GetExecutingAssembly().GetManifestResourceStream("Window.xaml"))
            w=(Window)XamlReader.Load(stream);
        var logo=ReadPicture(Assembly.GetExecutingAssembly().GetManifestResourceStream("trashcan.png"));
        w.Icon=logo;
        Find<Image>("setupLogo").Source=Find<Image>("gameLogo").Source=logo;
        settings=settingsPath;
        Find<Button>("play").Click+=(s,e)=>{if(settingUp)BuildGame();else Launch();};
        Find<Button>("exit").Click+=(s,e)=>w.Close();
        Find<Button>("min").Click+=(s,e)=>w.WindowState=WindowState.Minimized;
        foreach(var k in new[]{"bar","art"})Find<FrameworkElement>(k).MouseLeftButtonDown+=(s,e)=>{
            if(e.ButtonState==MouseButtonState.Pressed)w.DragMove();
        };
        w.KeyDown+=(s,e)=>{if(e.Key==Key.Escape)w.Close();};
        var area=SystemParameters.WorkArea;
        var scale=Math.Min(1,Math.Min((area.Width-12)/w.Width,(area.Height-12)/w.Height));
        w.Width*=scale;w.Height*=scale;
        if(setup)BeginSetup();else ShowGame();
    }
    void ShowGame(){
        settingUp=false;
        w.AllowDrop=false;
        SwitchPage(false);
        Find<Button>("play").IsEnabled=true;
        Find<TextBlock>("launchText").Text="Play TrashCan";
        CheckPack();
        SetupRates();
        InitEditions();
        InitDisplay();
        InitControls();
        InitSaves();
        var defaults=new[]{"size="+DefaultSize,"smooth","fullscreen","shadows","enhanced"};
        diskProfile=ReadDisk();
        Apply(diskProfile.Length==0?defaults:diskProfile);
        EnableAutosave();
        Find<Button>("reset").Click+=(s,e)=>Apply(defaults);
        Find<Button>("compare").Visibility=Visibility.Collapsed;
    }
    void CheckSaved(string edit){
        if(saveError!=null || !File.Exists(settings) || !File.ReadAllLines(settings).SequenceEqual(Profile()))
            throw new Exception("Settings did not persist after "+edit+" "+saveError);
    }
    void TestSoundAndQuit(Action<string> preview,Action<int> resetPage){
        if(quitKey!=0 || (string)Find<Button>("quitKey").Content!="Alt+F4" ||
           masterVolume.Value!=100 || musicVolume.Value!=100 || effectsVolume.Value!=100)
            throw new Exception("Sound or quit defaults");
        Listen(QuitCapture);
        if(AssignKey(112)||AssignKey(119)||AssignKey(hotkey)||AssignKey(keys[0])||!AssignKey(117))
            throw new Exception("Quit hotkey validation");
        CheckSaved("quit hotkey");
        Listen(-1);
        if(AssignKey(117))throw new Exception("Settings accepted the quit hotkey");
        Listen(0);
        if(AssignKey(117))throw new Exception("Keyboard accepted the quit hotkey");
        Listen(QuitCapture);
        if(AssignShortcut(Key.F4,ModifierKeys.Control)||!AssignShortcut(Key.F4,ModifierKeys.Alt)||
           (string)Find<Button>("quitKey").Content!="Alt+F4")
            throw new Exception("Quit hotkey default binding");
        CheckSaved("quit hotkey default");
        Toggle("soundTab").IsChecked=true;
        masterVolume.Value=71;CheckSaved("master volume");
        musicVolume.Value=0;CheckSaved("music mute");
        effectsVolume.Value=48;CheckSaved("sound effects");
        // A game-side update can arrive while a slider is being dragged.
        WriteSettings(ReadDisk().Select(line=>line=="musicVolume=0"?"musicVolume=25":line=="quitKey=0"?"quitKey=117":line).ToArray());
        masterVolume.Value=72;
        var info=new ProcessStartInfo();
        ControlEnvironment(info);
        if(info.EnvironmentVariables["TP_MASTER_VOLUME"]!="72"||info.EnvironmentVariables["TP_MUSIC_VOLUME"]!="25"||
           info.EnvironmentVariables["TP_EFFECTS_VOLUME"]!="48"||info.EnvironmentVariables["TP_QUIT_KEY"]!="117")
            throw new Exception("Concurrent volume and quit settings");
        preview("sound");
        resetPage(Sound);
        if(masterVolume.Value!=100||musicVolume.Value!=100||effectsVolume.Value!=100||quitKey!=117||hotkey!=114)
            throw new Exception("Independent sound reset");
        musicVolume.Value=61;
        Toggle("controlsTab").IsChecked=true;
    }
    void TestSync(){
        Apply(new[]{"size=2880x1800","skipIntro","xbox","fullscreen","fps=120","shadows","enhanced"});
        Toggle("controlsTab").IsChecked=true;
        Toggle("player2").IsChecked=true;
        WatchSettings();
        var probe=new ProcessStartInfo(Here(@".local\test_live_save.exe")){
            UseShellExecute=false,CreateNoWindow=true,WorkingDirectory=root
        };
        probe.EnvironmentVariables["TP_LAUNCHER_INI"]=settings;
        probe.EnvironmentVariables["TP_SMOOTH_FOCUS"]="1";
        using(var child=Process.Start(probe)){
            if(!child.WaitForExit(10000))throw new Exception("Live settings test timed out");
            if(child.ExitCode!=0)throw new Exception("Live settings test failed at line "+child.ExitCode);
        }
        // Let the real file notification reach the WPF thread.
        var frame=new System.Windows.Threading.DispatcherFrame();
        var watch=Stopwatch.StartNew();
        var timer=new System.Windows.Threading.DispatcherTimer{Interval=TimeSpan.FromMilliseconds(20)};
        timer.Tick+=(s,e)=>{if(On("reach")||watch.ElapsedMilliseconds>2000)frame.Continue=false;};
        timer.Start();System.Windows.Threading.Dispatcher.PushFrame(frame);timer.Stop();
        if(!On("reach")||!On("protect")||player!=1||!On("swapFaces")||padStyle.SelectedIndex!=2 ||
           buttons[0]!=3||keys[0]!='J'||hotkey!=116||Rate()!=243||!On("fxaa")||On("fullscreen")||
           On("shadows")||focusMode.SelectedIndex!=1||counter.SelectedIndex!=2||!On("xbox")||
           !On("skipIntro")||OutputSize!="2880x1800")throw new Exception("Open launcher did not follow in-game changes. Player "+player+
                ", UI "+string.Join(" ",Profile())+", file "+string.Join(" ",ReadDisk()));
        // Simulate a game edit before its notification has been dispatched.
        WriteSettings(ReadDisk().Concat(new[]{"boss"}).ToArray());
        Toggle("drops").IsChecked=true;
        if(!On("boss")||!On("drops")||!On("reach"))throw new Exception("Concurrent edit lost");
        var next=new Launcher(settings);
        if(!next.Profile().SequenceEqual(Profile()))throw new Exception("Live settings did not survive reopening");
        var ready=next.RunGameScript(true).GetAwaiter().GetResult();
        if(!ready.Contains("Ready "+GameExecutable) || !ready.Contains("output=2880x1800") ||
           !ready.Contains("controls=0/116/100/24/2/0") || !ready.Contains("player2=1/2/1 focus=2") ||
           !ready.Contains("items=///1/1") || !next.Command().Contains("-FrameRate 243") ||
           !next.Command().Contains("-SkipIntro"))throw new Exception("Next launch lost live settings "+ready);
        next.w.Close();
    }
    static void TestImportChoices(string settings){
        var first=new Launcher(settings,true);
        try{
            var panel=first.Find<Border>("basePanel");
            var hint=first.Find<TextBlock>("variantHint");
            var box=first.Find<UniformGrid>("buildChoice");
            var play=first.Find<Button>("play");
            if(panel.Visibility!=Visibility.Collapsed || hint.Visibility!=Visibility.Visible || play.IsEnabled)
                throw new Exception("A new setup must wait for game files");
            first.sources=MergePaths(new[]{home},new[]{home,At("revision.txt")});
            Action<string> scan=result=>{
                first.UpdateSelection();
                if(panel.Visibility!=Visibility.Collapsed || box.Children.Count!=0)
                    throw new Exception("Stale base selection during scan");
                first.Busy(true,true);
                first.Step("BaseOptions "+result);
                first.validated=first.candidates.Length>0;
                first.Busy(false,true);
            };
            foreach(string result in new[]{"",editions[0]+"=elf",editions[2]+"=incomplete"}){
                scan(result);
                if(play.IsEnabled || first.preferredBuild!=null || panel.Visibility!=Visibility.Collapsed)
                    throw new Exception("Unrecognised or incomplete files cannot offer a base");
            }
            foreach(string id in editions){
                scan(id+"=ready");
                if(!play.IsEnabled || first.preferredBuild!=id || box.Visibility!=Visibility.Collapsed ||
                   box.Children.Count!=0 || panel.Visibility!=Visibility.Visible || hint.Visibility!=Visibility.Visible ||
                   !first.Find<TextBlock>("baseNotice").Text.Contains(regions[Array.IndexOf(editions,id)]))
                    throw new Exception("A single regional variant must be selected automatically");
            }
            scan(string.Join(" ",editions.Reverse().Select(id=>id+"=ready")));
            if(panel.Visibility!=Visibility.Visible || hint.Visibility!=Visibility.Collapsed ||
               box.Visibility!=Visibility.Visible || box.Children.Count!=4 || first.sources.Length!=2 ||
               first.preferredBuild!=null || play.IsEnabled)
                throw new Exception("Multiple edition selection");
            for(int i=0;i<editions.Length;i++){
                ((RadioButton)box.Children[i]).IsChecked=true;
                if(!play.IsEnabled || first.preferredBuild!=editions[i] ||
                    !first.Find<TextBlock>("region").Text.Contains(editions[i]))
                    throw new Exception("Change of build edition");
            }
            scan(editions[1]+"=elf "+editions[2]+"=incomplete "+editions[3]+"=elf");
            if(play.IsEnabled || first.preferredBuild!=null || box.Children.Count!=3 ||
                box.Children.OfType<RadioButton>().Any(option=>option.IsEnabled))
                throw new Exception("Incomplete base editions");
            scan(editions[0]+"=ready "+editions[1]+"=elf");
            if(play.IsEnabled || !box.Children[0].IsEnabled || box.Children[1].IsEnabled)
                throw new Exception("Mixed base editions");
            ((RadioButton)box.Children[0]).IsChecked=true;
            if(!play.IsEnabled || first.preferredBuild!=editions[0])throw new Exception("Select complete base");
            first.Find<Button>("clearSelection").RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
            if(first.sources.Length!=0 || first.validated || first.preferredBuild!=null || play.IsEnabled ||
               panel.Visibility!=Visibility.Collapsed || hint.Visibility!=Visibility.Visible ||
               box.Visibility!=Visibility.Collapsed)throw new Exception("Clear import");
        }finally{first.checking=false;first.w.Close();}
    }
    void Test(bool sync){
        TestImportChoices(settings);
        if(File.Exists(settings))throw new Exception("Startup changed preferences");
        w.ShowActivated=false;w.ShowInTaskbar=false;w.Opacity=0;
        w.WindowStartupLocation=WindowStartupLocation.Manual;w.Left=-16000;w.Top=-16000;
        w.Show();w.UpdateLayout();
        Action<Window,string> render=(window,name)=>{
            window.UpdateLayout();
            var panel=(FrameworkElement)window.Content;
            var bmp=new RenderTargetBitmap((int)panel.ActualWidth,(int)panel.ActualHeight,96,96,PixelFormats.Pbgra32);
            bmp.Render(panel);
            var png=new PngBitmapEncoder();png.Frames.Add(BitmapFrame.Create(bmp));
            using(var file=File.Create(Here(@".local\launcher-"+name+".png")))png.Save(file);
        };
        Action<string> preview=name=>render(w,name);
        Action<int> resetPage=expected=>{
            var button=Find<Button>("resetSection");
            w.UpdateLayout();
            if(section!=expected || !button.IsVisible ||
               button.TranslatePoint(new Point(0,button.ActualHeight),w).Y>=Find<TextBlock>("menuNote").TranslatePoint(new Point(),w).Y)
                throw new Exception("Section reset layout "+expected);
            button.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
            CheckSaved("section reset "+expected);
        };
        preview("preview");
        SwitchPage(true);
        settingUp=true;
        UpdateBuildButton();
        preview("initial-setup");
        var notices=NoticeWindow();
        notices.WindowStartupLocation=WindowStartupLocation.Manual;
        notices.Left=-16000;notices.Top=-16000;notices.ShowActivated=false;notices.Opacity=0;
        try{
            notices.Show();
            render(notices,"notices");
            var body=(FrameworkElement)notices.Content;
            var viewer=(FlowDocumentScrollViewer)body.FindName("noticeText");
            if(viewer.Document.Blocks.Count<3 || !((Button)body.FindName("closeNotices")).IsCancel)
                throw new Exception("Third-party notices are incomplete");
        }finally{notices.Close();}
        sources=new[]{At("original")};
        UpdateSelection();
        validated=true;
        ShowBases(buildEdition+"=ready");
        preview("single-variant");
        UpdateSelection();
        validated=true;
        ShowBases(string.Join(" ",editions.Select(id=>id+"=ready")));
        UpdateBuildButton();
        preview("choose-variant");
        ((RadioButton)Find<UniformGrid>("buildChoice").Children[Array.IndexOf(editions,buildEdition)]).IsChecked=true;
        preview("base-notice");
        Feedback("Add a readable EBOOT.elf for the regional variant you want to build. Other regional variants can supply assets.",true);
        w.UpdateLayout();
        var notice=Find<TextBlock>("buildStatus");
        if(notice.TranslatePoint(new Point(0,notice.ActualHeight),w).Y>=Find<Button>("play").TranslatePoint(new Point(),w).Y)
            throw new Exception("Setup warning overlaps Build");
        settingUp=false;
        SwitchPage(false);
        ShowEdition();
        Find<TextBlock>("launchText").Text="Play TrashCan";
        Toggle("assetsTab").IsChecked=true;
        // The Japanese base already starts in Japanese. Exercise an actual
        // change before checking persistence. Startup must leave no INI.
        if(gameLanguage.SelectedIndex==2){
            gameLanguage.SelectedIndex=0;
            CheckSaved("switch from Japanese");
        }
        gameLanguage.SelectedIndex=2;
        CheckSaved("language");
        var options=new ProcessStartInfo();
        ControlEnvironment(options);
        if(options.EnvironmentVariables["PS3_LANG"]!="ja" || options.EnvironmentVariables["TP_GAME_ASSETS"]!=SelectedEdition)
            throw new Exception("Edition or language selection");
        // Legacy profiles can name a cached executable. Nothing in an
        // imported profile is allowed to change the installed game.
        var legacy=Profile().Concat(new[]{"gameplay="+editions.First(id=>id!=buildEdition)}).ToArray();
        RefreshFields(()=>LoadEditions(legacy));
        ControlEnvironment(options);
        if(options.EnvironmentVariables["TP_BUILD_EDITION"]!=buildEdition ||
           Profile().Any(x=>x.StartsWith("gameplay=")))throw new Exception("Legacy region overrode the installation");
        preview("assets");
        for(int i=0;i<gameAssets.Items.Count;i++){
            gameAssets.SelectedIndex=i;
            CheckSaved("game assets");
            ControlEnvironment(options);
            if(options.EnvironmentVariables["PS3_LANG"]!="ja" || options.EnvironmentVariables["TP_GAME_ASSETS"]!=installedEditions[i] ||
               options.EnvironmentVariables["TP_BUILD_EDITION"]!=buildEdition)throw new Exception("Regional settings changed one another");
            gameLanguage.SelectedIndex=WesternData?3:9;
            CheckSaved("language change");
            if(SelectedEdition!=installedEditions[i])throw new Exception("Language switched the artwork");
            preview("assets-"+SelectedEdition);
            var list=Find<UniformGrid>("editionList");
            if(list.Children.Count!=editions.Count(id=>installedEditions.Contains(id)))throw new Exception("Installed regions");
            for(int lang=0;lang<languageCodes.Length;lang++){
                if(!((ComboBoxItem)gameLanguage.Items[lang]).IsEnabled)continue;
                gameLanguage.SelectedIndex=lang;
                CheckSaved("language "+languageCodes[lang]);
                ControlEnvironment(options);
                if(options.EnvironmentVariables["PS3_LANG"]!=languageCodes[lang] ||
                   options.EnvironmentVariables["TP_GAME_ASSETS"]!=installedEditions[i] ||
                   options.EnvironmentVariables["TP_BUILD_EDITION"]!=buildEdition)
                    throw new Exception("Incorrect regional launch settings");
            }
            var reset=Find<Button>("resetSection");
            if(reset.TranslatePoint(new Point(0,reset.ActualHeight),w).Y>=Find<TextBlock>("menuNote").TranslatePoint(new Point(),w).Y)
                throw new Exception("Regional reset overlaps menu shortcut");
            gameLanguage.SelectedIndex=2;
        }
        if(installedEditions.Count>1){
            gameLanguage.SelectedIndex=WesternData?3:9;
            string choice=SelectedEdition;
            var report=RunGameScript(true).GetAwaiter().GetResult();
            if(!report.Contains("assets="+choice+" language="+(WesternData?"fr":"ko")+" build="+buildEdition))throw new Exception("Regional launch routing");
            RefreshFields(()=>LoadEditions(File.ReadAllLines(settings)));
            if(SelectedEdition!=choice || SelectedLanguage!=(WesternData?"fr":"ko"))throw new Exception("Regional settings on reopen");
        }
        resetPage(Assets);
        if(SelectedEdition!=buildEdition)throw new Exception("Regional reset missed a selector");
        Toggle("displayTab").IsChecked=true;
        if((string)rates.Items[rates.Items.Count-1]!="Unlimited")throw new Exception("Rate order");
        var initial=OutputSize;
        Action<string> step=name=>Find<Button>(name).RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
        if(resolutions.Items.Count!=56 || ModeCount!=resolutions.Items.Count)throw new Exception("Missing output sizes");
        bool initialFullscreen=On("fullscreen");
        Toggle("fullscreen").IsChecked=false;
        SetDisplay(SizeId(ModeCount-1));
        step("resolutionNext");
        if(OutputSize!="960x540"||!((string)resolutions.SelectedItem).Contains("PS3 native"))
            throw new Exception("Native output label");
        CheckSaved("resolution");
        preview("native");
        step("resolutionPrev");
        if(OutputSize!=SizeId(ModeCount-1))throw new Exception("Resolution wrap");
        var framing=Find<TextBlock>("frameHint");
        SetDisplay("3440x1440");
        if(!framing.Text.Contains("sides"))throw new Exception("Ultrawide frame");
        CheckSaved("ultrawide output");
        preview("wide");
        SetDisplay("1600x1200");
        if(!framing.Text.Contains("above and below"))throw new Exception("4:3 frame");
        preview("square");
        SetDisplay("1920x1080");
        if(!framing.Text.Contains("fills"))throw new Exception("16:9 frame");
        SetDisplay("invalid");
        if(OutputSize!=DefaultSize)throw new Exception("Invalid output fallback");
        SetDisplay(SizeId(0));
        for(int i=0;i<ModeCount;i++){
            if(OutputSize!=SizeId(i) || !Profile().Contains("size="+OutputSize) ||
               !Command().Contains(" -Width "+modes[i,0]+" -Height "+modes[i,1]))
                throw new Exception("Resolution selection "+SizeId(i));
            step("resolutionNext");
        }
        if(OutputSize!=SizeId(0))throw new Exception("Resolution cycle");
        Toggle("fullscreen").IsChecked=initialFullscreen;
        SetDisplay(initial);
        rates.SelectedItem="Unlimited";CheckSaved("unlimited FPS");
        typedRate.Text="244";CheckSaved("custom FPS");
        typedRate.Text="12";
        Toggle("skipIntro").IsChecked=true;CheckSaved("unrelated change while typing FPS");
        if(!File.ReadAllLines(settings).Contains("fps=244"))throw new Exception("Incomplete FPS overwrote saved rate");
        Toggle("skipIntro").IsChecked=false;CheckSaved("unchecked switch");
        rates.SelectedItem="120 FPS";CheckSaved("FPS preset");
        Toggle("fxaa").IsChecked=true;CheckSaved("AA");
        Toggle("aaOff").IsChecked=true;CheckSaved("AA off");
        Toggle("controlsTab").IsChecked=true;
        devices=new[]{"Controller 1","Controller 2",null,null};ListDevices();
        if(!device.IsEnabled || device.Items.Count!=2)throw new Exception("Device picker");
        Toggle("swapFaces").IsChecked=false;padStyle.SelectedIndex=2;
        preview("controls");
        Toggle("player2").IsChecked=true;padStyle.SelectedIndex=1;Toggle("swapFaces").IsChecked=true;
        CheckSaved("player 2 profile");
        preview("player2");
        Toggle("player1").IsChecked=true;
        if(On("swapFaces")||padStyle.SelectedIndex!=2)throw new Exception("Independent controllers");
        padStyle.SelectedIndex=1;Page(Pad);preview("buttons");
        if((string)padFields[0].SelectedItem!="A")throw new Exception("Xbox layout");
        padStyle.SelectedIndex=2;
        if((string)padFields[6].SelectedItem!="ZL" || (string)padFields[0].SelectedItem!="B" ||
           (string)padFields[2].SelectedItem!="Y")throw new Exception("Nintendo layout");
        Toggle("swapFaces").IsChecked=true;
        if((string)padFields[0].SelectedItem!="A" || (string)padFields[2].SelectedItem!="X")throw new Exception("Nintendo swap");
        padFields[0].SelectedIndex=6;
        CheckSaved("pad binding");
        if(buttons[6]!=0 || buttons[0]!=6)throw new Exception("Trigger swap");
        Page(KeyboardPage);Listen(0);
        if(!AssignKey(defaultKeys[1]) || keys[1]!=defaultKeys[0])throw new Exception("Keyboard swap");
        CheckSaved("key binding");
        Page(Controls);Listen(-1);
        if(AssignKey(122)||AssignKey(keys[0])||!AssignKey(114))throw new Exception("Menu key validation");
        CheckSaved("settings hotkey");
        TestSoundAndQuit(preview,resetPage);
        strength.Value=60;CheckSaved("vibration strength");
        zone.Value=12;CheckSaved("stick dead zone");
        device.SelectedIndex=1;CheckSaved("controller selection");
        devices[1]=null;ScanPads();
        counter.SelectedIndex=2;CheckSaved("counter");
        if(Setting(File.ReadAllLines(settings),"pad")!="1" || Setting(Profile(true),"pad")!="0")
            throw new Exception("Disconnected controller replaced saved preference");
        devices[1]="Controller 2";ScanPads();
        if(device.SelectedIndex!=1)throw new Exception("Controller preference after reconnect");
        Toggle("boss").IsChecked=true;Toggle("protect").IsChecked=false;
        Toggle("reach").IsChecked=true;CheckSaved("cheat");
        focusMode.SelectedIndex=1;CheckSaved("focus");
        SetDisplay("3440x1440");
        if(!Find<TextBlock>("menuNote").Text.StartsWith("F3 "))throw new Exception("Menu hotkey note");
        var profile=Profile();
        if(!profile.Contains("layout2=1")||!profile.Contains("swapFaces2")||!profile.Contains("pad2=0"))
            throw new Exception("Player 2 persistence");
        resetPage(Controls);
        if(quitKey!=0 || musicVolume.Value!=61)throw new Exception("Controls reset and sound isolation");
        if(OutputSize!="3440x1440")throw new Exception("Controller reset changed output");
        if(On("swapFaces")||padStyle.SelectedIndex!=0||!On("boss")||focusMode.SelectedIndex!=1||hotkey!=112||Slot()!=0||buttons[0]!=0||keys[0]!=90)throw new Exception("Controls reset");
        Apply(profile);
        if(quitKey!=117 || musicVolume.Value!=61)throw new Exception("Quit and sound profile reload");
        Page(Pad);resetPage(Pad);
        if(buttons[0]!=0||buttons[6]!=6||keys[0]!=88||hotkey!=114||padStyle.SelectedIndex!=2)throw new Exception("Button reset");
        Apply(profile);Page(KeyboardPage);resetPage(KeyboardPage);
        if(!keys.SequenceEqual(defaultKeys)||buttons[0]!=6||hotkey!=114||Slot()!=1)throw new Exception("Keyboard reset");
        SetDisplay(DefaultSize);Apply(profile);
        if(OutputSize!="3440x1440")throw new Exception("Output setting did not reload");
        Toggle("displayTab").IsChecked=true;resetPage(Display);
        if(OutputSize!=DefaultSize)throw new Exception("Display resolution reset");
        if(!On("swapFaces")||padStyle.SelectedIndex!=2||!On("boss")||focusMode.SelectedIndex!=0||hotkey!=114||keys[0]!=88||buttons[0]!=6||Slot()!=1||zone.Value!=12||strength.Value!=60||counter.SelectedIndex!=0||!On("shadows")||On("enhanced")!=Toggle("enhanced").IsEnabled)
            throw new Exception("Profile or display reset");
        if(!On("reach") || On("protect"))throw new Exception("Independent Mottainai reach");
        Toggle("savesTab").IsChecked=true;preview("saves");
        Toggle("cheatsTab").IsChecked=true;preview("cheats");resetPage(Cheats);
        if(On("boss")||On("drops")||On("reach")||hotkey!=114||Slot()!=1)throw new Exception("Cheats reset");
        Toggle("displayTab").IsChecked=true;w.Hide();
        Apply(new[]{"high","smooth","fullscreen"});
        if(!On("uiOriginal") || !Command().EndsWith("-Height 2160 -Pose60 -Fullscreen"))throw new Exception("Defaults");
        Apply(new[]{"medium","original","drops","xbox"});
        if(!Command().EndsWith("-Height 1080 -UnlimitedDrops -XInputOnly"))throw new Exception("Drops");
        Apply(new[]{"medium","original","reach"});
        if(!Command().EndsWith("-Height 1080 -UnlimitedMottainaiReach"))throw new Exception("Reach alone");
        Apply(new[]{"low","original","boss","rumble"});
        if(!Command().EndsWith("-Height 540 -BossAssist -Rumble"))throw new Exception("Boss");
        bool installed=Toggle("enhanced").IsEnabled;
        Toggle("enhanced").IsEnabled=false;
        Apply(new[]{"line"});
        if(!On("uiOriginal") || On("enhanced"))throw new Exception("Missing pack fallback");
        Toggle("enhanced").IsEnabled=true;
        Apply(new[]{"high","smooth","fullscreen","hd","drops","boss"});
        if(On("uiOriginal") || !Command().EndsWith("-Height 2160 -Pose60 -Fullscreen -Enhanced -UnlimitedDrops -BossAssist"))
            throw new Exception("Sharpened preference migration");
        Apply(new[]{"medium","original","line","xbox","rumble"});
        if(!Command().EndsWith("-Height 1080 -Enhanced -XInputOnly -Rumble"))throw new Exception("AI preference migration");
        Toggle("enhanced").IsEnabled=installed;
        Apply(new[]{"high","smooth","fullscreen","enhanced","shadows"});
        if(!Command().EndsWith(" -HighShadows"))throw new Exception("Shadow option");
        focusMode.SelectedIndex=1;
        if(!Command().Contains(" -NoBlur"))throw new Exception("Sharp option");
        Apply(new[]{"high","smooth","fullscreen","enhanced","shadows","smaa","focus=1"});
        if(focusMode.SelectedIndex!=0 || !Command().Contains(" -AntiAliasing SMAA") || Command().Contains(" -NoBlur"))throw new Exception("Focus migration or SMAA option");
        Toggle("skipIntro").IsChecked=true;
        if(!Command().EndsWith(" -HighShadows -SkipIntro"))throw new Exception("Skip intro option");
        padStyle.SelectedIndex=2;selectedSlot=1;Toggle("swapFaces").IsChecked=true;hotkey=114;strength.Value=60;zone.Value=12;counter.SelectedIndex=2;
        string output=RunGameScript(true).GetAwaiter().GetResult();
        if(!output.Contains("controls=1/114/60/12/2/2")||!output.Contains("swapFaces=1"))throw new Exception("Control options");
        if(!output.Contains("noBlur=False") || !output.Contains("aa=SMAA"))throw new Exception("Focus or SMAA launch flag");
        if(!output.Contains("skipIntro=True"))throw new Exception("Skip intro launch flag");
        if(!output.Contains("highShadows=True"))throw new Exception("Shadow launch flag");
        if(!output.Contains("Ready "+GameExecutable+" height=2160 pose60=1 fullscreen=1 enhanced="+installed))
            throw new Exception("Normal startup validation failed "+output);
        if(!output.Contains("output=3840x2160 scene=3840x2160"))throw new Exception("Original 4K path");
        Apply(new[]{"size=3440x1440","original","drops"});
        string practice=RunGameScript(true).GetAwaiter().GetResult();
        // The 16:9 canvas is 2560x1440 here. Side bars don't require a 4K scene.
        if(!practice.Contains("output=3440x1440 scene=2880x1620"))
            throw new Exception("Ultrawide 1440p output "+practice);
        if(!practice.Contains("highShadows=False"))throw new Exception("Original shadows default");
        if(!practice.Contains("noBlur=False"))throw new Exception("Default depth of field");
        if(!practice.Contains("skipIntro=False"))throw new Exception("Skip intro default");
        if(!practice.Contains("Ready "+GameExecutable+" height=1440 pose60= fullscreen= enhanced=False"))
            throw new Exception("Practice startup validation failed "+practice);
        Apply(new[]{"size=1920x1200","focus=2","smash","burn","rot","protect","reach","layout2=2","swapFaces2"});
        if(!Command().EndsWith(" -NoBlur -BreakOnLanding -PersistentFire -DryDecomposition -InvincibleMottainai -UnlimitedMottainaiReach"))
            throw new Exception("Item cheat flags");
        var extras=RunGameScript(true).GetAwaiter().GetResult();
        if(!extras.Contains("Ready "+GameExecutable) || !extras.Contains("player2=1/2/1 focus=2") ||
           !extras.Contains("items=1/1/1/1/1") || !extras.Contains("output=1920x1200"))throw new Exception("Extra checks "+extras);
        // Reopen from the same private file without launching. Check that
        // a blocked write preserves the last good settings and can recover.
        step("reset");CheckSaved("reset all");
        var defaults=File.ReadAllLines(settings);
        using(File.Open(settings,FileMode.Open,FileAccess.Read,FileShare.Read)){
            Toggle("drops").IsChecked=true;
            if(saveError==null || !File.ReadAllLines(settings).SequenceEqual(defaults))
                throw new Exception("Save failure handling");
        }
        Toggle("boss").IsChecked=true;CheckSaved("save retry");
        Apply(profile);
        typedRate.Text="244";CheckSaved("before closing");
        if(sync)TestSync();
        var expectedProfile=Profile();
        w.Close();
        var reopened=new Launcher(settings);
        if(!reopened.Profile().SequenceEqual(expectedProfile) || reopened.Rate()!=(sync?243:244))
            throw new Exception("Changed preferences after reopening without Play");
        reopened.w.Close();
        File.WriteAllText(Here(@".local\launcher-check.log"),output+practice+extras);
        File.WriteAllText(Here(@".local\launcher-test.log"),"PASS "+ModeCount+
            " resolutions, multi-edition setup, "+installedEditions.Count+" artwork choices, language, controller profiles, reset actions, autosave, recovery, reopen without Play and launch options."+
            (sync?" In-game changes, launcher refresh, simultaneous edits and next launch passed.":""));
    }
    [STAThread] static int Main(string[] args){
        if(args.Length>0 && (args[0]=="--prepare" || args[0]=="--play"))
            return RunLibraryCommand(args);
        bool sync=args.Length==1 && args[0]=="--test-sync";
        bool testSetup=args.Length==1 && args[0]=="--test-setup";
        bool test=sync || testSetup || (args.Length==1 && args[0]=="--test");
        try{
            var app=new Application();
            if(args.Length>0 && args[0]=="--report")
                return RunReportDialog(app,args);
            string local=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,".local");
            if(test){
                app.ShutdownMode=ShutdownMode.OnExplicitShutdown;
                Directory.CreateDirectory(local);
                string temporary=Path.Combine(local,"launcher-test-"+Guid.NewGuid().ToString("N")+".ini");
                try{
                    if(testSetup)TestImportChoices(temporary);
                    else {
                        if(!sync)TestReportDialog();
                        new Launcher(temporary).Test(sync);
                    }
                }
                finally{File.Delete(temporary);}
                return 0;
            }
            Directory.CreateDirectory(local);
            if(args.Length>=2 && (args[0]=="--setup" || args[0]=="--inspect")){
                int option=Array.IndexOf(args,"--edition");
                string selected=null;
                if(option>=0){
                    if(args[0]!="--setup" || option<2 || option!=args.Length-2 || !editions.Contains(args[option+1]))
                        throw new ArgumentException("Use --setup followed by the input paths and --edition TITLE_ID.");
                    selected=args[option+1];
                }
                Install(args[1],s=>{},args[0]=="--inspect",selected,false,args.Take(option<0?args.Length:option).Skip(2).ToArray());
                return 0;
            }
            app.ShutdownMode=ShutdownMode.OnExplicitShutdown;
            if(args.Length==1 && args[0]=="--check"){
                if(!Ready())throw new IOException("Setup incomplete");
                InstallScripts();
                var check=new Launcher(Path.Combine(local,"launcher.ini"));
                var report=check.RunGameScript(true).GetAwaiter().GetResult();
                File.WriteAllText(Path.Combine(local,"check.log"),report);
                check.w.Close();
                return 0;
            }
            bool setup=args.Contains("--repair") || !Ready();
            app.ShutdownMode=ShutdownMode.OnLastWindowClose;
            var launcher=new Launcher(Path.Combine(local,"launcher.ini"),setup);
            if(!setup)launcher.WatchSettings();
            return app.Run(launcher.w);
        }catch(Exception ex){
            if(test || args.Contains("--inspect") || args.Contains("--setup") || args.Contains("--check"))File.WriteAllText(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,@".local\launcher-test.log"),ex.ToString());
            else MessageBox.Show(ex.Message,"TrashCan");
            return 1;
        }
    }
}
