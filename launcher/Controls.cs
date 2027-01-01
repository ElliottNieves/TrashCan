using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Diagnostics;
using System.Text.RegularExpressions;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Input;
using System.Windows.Media;

internal sealed partial class Launcher {
    readonly string[] actions=new string[16],padNames=new string[16];
    readonly int[] defaultKeys=new int[16],keys=new int[16];
    readonly int[][] maps={new int[16],new int[16]};
    readonly int[] layouts={0,0},slots={0,1};
    readonly bool[] swaps={false,false};
    int player;
    int[] buttons {get{return maps[player];}}
    void SavePlayer(){
        layouts[player]=Math.Max(0,padStyle.SelectedIndex);swaps[player]=On("swapFaces");
    }
    void SelectPlayer(int next){
        if(player==next)return;
        SavePlayer();player=next;RefreshFields(ShowPlayer);ScanPads();
    }
    void ShowPlayer(){
        padStyle.SelectedIndex=layouts[player];Toggle("swapFaces").IsChecked=swaps[player];
        FaceLabels();
    }
    readonly ComboBox[] padFields=new ComboBox[16];
    readonly Button[] keyFields=new Button[16];
    readonly string[] panes={"displayPane","controlsPane","cheatsPane","assetsPane","soundPane","bindingPane"};
    const int Display=0,Controls=1,Cheats=2,Assets=3,Sound=4,Pad=5,KeyboardPage=6,Saves=7;
    const int QuitCapture=-3;
    int section,capture=-2,hotkey=112,quitKey;
    bool writing;
    ComboBox counter,padStyle,focusMode;
    static readonly string[] nintendo={"A","B","X","Y","L","R","ZL","ZR","D-pad up","D-pad down","D-pad left","D-pad right","Left stick","Right stick","+","−"};
    string[] ButtonNames(){
        int icon=padStyle.SelectedIndex;
        var names=(string[])(icon==2?nintendo:icon==1?padNames:actions).Clone();
        if((icon==2)!=On("swapFaces")){
            for(int i=0;i<4;i+=2){string t=names[i];names[i]=names[i+1];names[i+1]=t;}
        }
        return names;
    }
    void UpdateKeyHint(){
        Find<TextBlock>("keyHint").Text=capture==-1?"Press an unused letter or function key. Esc cancels.":
            capture==QuitCapture?"Press a key or Alt+F4 for the default. Esc cancels.":
            buttons[15]==15?"Tap Select / View / − on a controller to open Settings.":"Select is rebound for this player. Use the settings hotkey.";
    }
    void FaceLabels(){
        var names=ButtonNames();
        Find<TextBlock>("faceHint").Text="Settings    ·    Confirm  "+names[0]+"     ·     Back  "+names[1]+"     ·     "+
            (On("swapFaces")?"Both pairs swapped":"Original positions");
        UpdateKeyHint();
        if(section==Pad)BuildBindings();
    }
    Slider zone,strength,masterVolume,musicVolume,effectsVolume;
    void StyleChoice(ComboBox c){
        var template=rates??Find<ComboBox>("rates");
        c.Template=template.Template;c.ItemContainerStyle=template.ItemContainerStyle;
        c.Foreground=template.Foreground;c.FontWeight=FontWeights.SemiBold;c.Cursor=Cursors.Hand;
        c.MaxDropDownHeight=330;
    }
    void InitControls(){
        using(var r=new StreamReader(Assembly.GetExecutingAssembly().GetManifestResourceStream("control_layout.inc"))){
            var layout=Regex.Matches(r.ReadToEnd(),@"TP_BIND\(""([^""]+)"",""([^""]+)"",\d+,\d+,(\d+)\)");
            if(layout.Count!=16)throw new InvalidDataException("Incomplete button layout.");
            for(int i=0;i<16;i++){
                actions[i]=layout[i].Groups[1].Value;padNames[i]=layout[i].Groups[2].Value;
                defaultKeys[i]=int.Parse(layout[i].Groups[3].Value);
            }
        }
        focusMode=Find<ComboBox>("focusMode");StyleChoice(focusMode);
        foreach(var name in new[]{"Original","No Blur"})focusMode.Items.Add(name);
        Toggle("player1").Checked+=(s,e)=>SelectPlayer(0);
        Toggle("player2").Checked+=(s,e)=>SelectPlayer(1);
        padStyle=Find<ComboBox>("padStyle");StyleChoice(padStyle);
        foreach(var name in new[]{"PlayStation","Xbox","Nintendo"})padStyle.Items.Add(name);
        padStyle.SelectionChanged+=(s,e)=>FaceLabels();
        Toggle("swapFaces").Checked+=(s,e)=>FaceLabels();
        Toggle("swapFaces").Unchecked+=(s,e)=>FaceLabels();
        SetupDevice();
        counter=Find<ComboBox>("counter");StyleChoice(counter);
        foreach(var name in new[]{"Off","Compact","Detailed"})counter.Items.Add(name);
        strength=Find<Slider>("strength");zone=Find<Slider>("zone");
        masterVolume=Find<Slider>("masterVolume");
        musicVolume=Find<Slider>("musicVolume");
        effectsVolume=Find<Slider>("effectsVolume");
        zone.ValueChanged+=(s,e)=>ShowLevels();strength.ValueChanged+=(s,e)=>ShowLevels();
        Toggle("displayTab").Checked+=(s,e)=>Page(Display);
        Toggle("soundTab").Checked+=(s,e)=>Page(Sound);
        Toggle("controlsTab").Checked+=(s,e)=>Page(Controls);
        Toggle("assetsTab").Checked+=(s,e)=>Page(Assets);
        Toggle("cheatsTab").Checked+=(s,e)=>Page(Cheats);
        Toggle("controlsTab").Click+=(s,e)=>{if(section!=Controls)Page(Controls);};
        Toggle("xbox").Click+=(s,e)=>ScanPads();
        Find<Button>("refreshPads").Click+=(s,e)=>ScanPads();
        Find<Button>("buttonEdit").Click+=(s,e)=>Page(Pad);
        Find<Button>("keyboardEdit").Click+=(s,e)=>Page(KeyboardPage);
        Find<Button>("backControls").Click+=(s,e)=>Page(Controls);
        Find<Button>("resetSection").Click+=(s,e)=>ResetSettings(()=>Defaults(section));
        Find<Button>("menuKey").Click+=(s,e)=>Listen(-1);
        Find<Button>("quitKey").Click+=(s,e)=>Listen(QuitCapture);
        w.PreviewKeyDown+=ReadKey;
        w.Deactivated+=(s,e)=>CancelListen();
        w.PreviewMouseDown+=(s,e)=>CancelListen();
        Page(Display);
    }
    void ShowLevels(){
        Find<TextBlock>("zoneLabel").Text=(int)zone.Value+"%";
        Find<TextBlock>("powerLabel").Text=(int)strength.Value+"%";
    }
    void Page(int page){
        CancelListen();section=page;
        for(int i=0;i<panes.Length;i++)Find<StackPanel>(panes[i]).Visibility=
            page!=Saves && i==Math.Min(page,Pad)?Visibility.Visible:Visibility.Collapsed;
        ShowElement("sectionFooter",page!=Saves);
        ShowElement("savesPane",page==Saves);
        if(page==Saves){ReadSaves();return;}
        var name=new[]{"display","controls","cheats","regional settings","sound","controller buttons","keyboard bindings"}[page];
        Find<Button>("resetSection").Content="Reset "+name+" to defaults";
        if(page>=Pad)BuildBindings();
        if(page==Controls)ScanPads();
    }
    void Defaults(int page){
        CancelListen();
        if(page==Display){
            SetDisplay(DefaultSize);
            Toggle("fullscreen").IsChecked=Toggle("aaOff").IsChecked=Toggle("shadows").IsChecked=true;
            Toggle(Toggle("enhanced").IsEnabled?"enhanced":"uiOriginal").IsChecked=true;
            foreach(var item in new[]{"skipIntro","vrr"})Toggle(item).IsChecked=false;
            SetRate(60);counter.SelectedIndex=0;focusMode.SelectedIndex=0;
        }else if(page==Sound){
            masterVolume.Value=musicVolume.Value=effectsVolume.Value=100;
        }else if(page==Assets){
            LoadEditions(new string[0]);
        }else if(page==Cheats){
            foreach(var name in new[]{"drops","boss","smash","burn","rot","protect","reach"})Toggle(name).IsChecked=false;
        }else{
            if(page==Controls){
                Toggle("xbox").IsChecked=Toggle("rumble").IsChecked=false;
                Toggle("player1").IsChecked=true;
                for(int i=0;i<2;i++){slots[i]=i;layouts[i]=0;swaps[i]=false;for(int j=0;j<16;j++)maps[i][j]=j;}
                ShowPlayer();strength.Value=100;zone.Value=24;hotkey=112;quitKey=0;
            }
            if(page!=Pad){
                Array.Copy(defaultKeys,keys,16);
                if(keys.Contains(hotkey))hotkey=112;
                if(keys.Contains(quitKey))quitKey=0;
            }
            if(page!=KeyboardPage)for(int i=0;i<16;i++)buttons[i]=i;
            UpdateBindings();
            if(page==Controls)ScanPads();
        }
    }
    void BuildBindings(){
        var rows=Find<UniformGrid>("bindingRows");rows.Children.Clear();
        Find<TextBlock>("bindTitle").Text=section==Pad?"Player "+(player+1)+" buttons":"Keyboard bindings";
        for(int j=0;j<16;j++){
            int i=j/2+(j%2)*8;
            var row=new DockPanel{Margin=new Thickness(6,4,6,4),Height=42};
            var name=new TextBlock{Text=actions[i],FontSize=13,Width=77,VerticalAlignment=VerticalAlignment.Center};
            row.Children.Add(name);
            if(section==Pad){
                var box=new ComboBox{FontSize=12};StyleChoice(box);
                box.ItemsSource=ButtonNames();box.SelectedIndex=buttons[i];padFields[i]=box;
                box.SelectionChanged+=(s,e)=>{
                    if(writing||box.SelectedIndex<0)return;
                    Swap(buttons,i,box.SelectedIndex);
                    UpdateBindings();SaveSettings();
                };
                row.Children.Add(box);
            }else{
                var b=new Button{FontSize=13,Background=new SolidColorBrush(Color.FromRgb(25,42,61)),Foreground=rates.Foreground};
                b.Click+=(s,e)=>Listen(i);keyFields[i]=b;
                row.Children.Add(b);
            }
            rows.Children.Add(row);
        }
        UpdateBindings();
    }
    static void Swap(int[] list,int index,int value){
        int old=Array.IndexOf(list,value);
        if(old>=0)list[old]=list[index];
        list[index]=value;
    }
    static string KeyName(int code){
        var key=KeyInterop.KeyFromVirtualKey(code);
        if(code>=48&&code<=57)return ((char)code).ToString();
        if(key==Key.Return)return "Enter";
        if(key==Key.Prior)return "Page Up";
        if(key==Key.Next)return "Page Down";
        return key.ToString();
    }
    static bool Allowed(int v,bool menu){
        if(v==119||v==122)return false;
        if((v>=112&&v<=123)||(v>=65&&v<=90)||(v>=33&&v<=36)||v==45||v==46)return true;
        return !menu && ((v>=48&&v<=57)||(v>=37&&v<=40)||v==13||v==9||v==32||v==8||(v>=96&&v<=105));
    }
    void UpdateBindings(){
        writing=true;
        Find<Button>("menuKey").Content=capture==-1?"Press a key":KeyName(hotkey);
        Find<Button>("quitKey").Content=capture==QuitCapture?"Press a key":quitKey==0?"Alt+F4":KeyName(quitKey);
        UpdateKeyHint();
        Find<TextBlock>("bindHint").Text=section==Pad?
            "Choose a physical button for each PS3 input. Assigning a used button swaps the two actions. Rebinding does not change Settings navigation.":
            capture>=0?"Press a new key. Esc cancels.":"Select an action and press a key. Existing assignments swap places.";
        for(int i=0;i<16;i++){
            if(section==KeyboardPage && keyFields[i]!=null)keyFields[i].Content=capture==i?"Press a key":KeyName(keys[i]);
            if(section==Pad && padFields[i]!=null)padFields[i].SelectedIndex=buttons[i];
        }
        writing=false;RateHint();
    }
    void Listen(int index){capture=index;UpdateBindings();}
    void CancelListen(){if(capture!=-2)Listen(-2);}
    // Zero keeps the system Alt+F4 shortcut. F1 must remain safe as the Settings fallback.
    bool AllowedQuit(int v){
        return v==0 || (Allowed(v,true)&&v!=112&&v!=hotkey&&!keys.Contains(v));
    }
    bool AssignKey(int v){
        if(capture==QuitCapture){
            if(!AllowedQuit(v))return false;
            quitKey=v;
        }else if(capture==-1){
            if(!Allowed(v,true)||v==quitKey||keys.Contains(v))return false;
            hotkey=v;
        }else{
            if(capture<0||v==hotkey||v==quitKey||!Allowed(v,false))return false;
            Swap(keys,capture,v);
        }
        CancelListen();SaveSettings();return true;
    }
    bool AssignShortcut(Key key,ModifierKeys modifiers){
        if(capture==QuitCapture&&modifiers==ModifierKeys.Alt&&key==Key.F4)return AssignKey(0);
        int v=KeyInterop.VirtualKeyFromKey(key);
        return modifiers==ModifierKeys.None&&v!=0&&AssignKey(v);
    }
    void ReadKey(object sender,KeyEventArgs e){
        if(capture==-2){
            if(e.Key==Key.Escape && section>=Pad){e.Handled=true;Page(Controls);}
            return;
        }
        e.Handled=true;
        if(e.IsRepeat)return;
        if(e.Key==Key.Escape){CancelListen();return;}
        Key key=e.Key==Key.System?e.SystemKey:e.Key;
        if(capture==QuitCapture&&(key==Key.LeftAlt||key==Key.RightAlt))return;
        if(!AssignShortcut(key,System.Windows.Input.Keyboard.Modifiers))
            Find<TextBlock>(capture<0?"keyHint":"bindHint").Text="Key unavailable. Choose another key or press Esc to cancel.";
    }
    static string Setting(string[] items,string field){
        string prefix=field+"=";
        string line=items.FirstOrDefault(x=>x.StartsWith(prefix,StringComparison.Ordinal));
        return line==null?"":line.Substring(prefix.Length);
    }
    static int Number(string[] items,string field,int low,int high,int fallback){
        int n;return int.TryParse(Setting(items,field),out n)&&n>=low&&n<=high?n:fallback;
    }
    void LoadControls(string[] items){
        CancelListen();
        Toggle("player1").IsChecked=true;
        for(int j=0;j<2;j++){
            string suffix=j==0?"":"2";
            layouts[j]=Number(items,"layout"+suffix,0,2,0);
            swaps[j]=items.Contains("swapFaces"+suffix);
            slots[j]=Number(items,"pad"+suffix,0,3,j);
            string pad=Setting(items,"buttons"+suffix);
            bool ok=Regex.IsMatch(pad,"^[A-F0-9]{16}$")&&pad.Distinct().Count()==16;
            for(int i=0;i<16;i++)maps[j][i]=ok?Convert.ToInt32(pad.Substring(i,1),16):i;
        }
        if(slots[1]==slots[0])slots[1]=slots[0]==1?0:1;
        ShowPlayer();
        // Old focus=1 and the legacy lens flag both revert to Original.
        focusMode.SelectedIndex=Number(items,"focus",0,2,0)==2?1:0;
        counter.SelectedIndex=Number(items,"counter",0,2,0);
        strength.Value=10*(Number(items,"strength",10,100,100)/10);
        masterVolume.Value=Number(items,"masterVolume",0,100,100);
        musicVolume.Value=Number(items,"musicVolume",0,100,100);
        effectsVolume.Value=Number(items,"effectsVolume",0,100,100);
        zone.Value=2*(Number(items,"zone",0,50,24)/2);
        ShowLevels();
        string kb=Setting(items,"keyboard");
        if(Regex.IsMatch(kb,"^[A-F0-9]{32}$")){
            for(int i=0;i<16;i++)keys[i]=Convert.ToInt32(kb.Substring(i*2,2),16);
        }else Array.Copy(defaultKeys,keys,16);
        if(keys.Distinct().Count()!=16||keys.Any(v=>!Allowed(v,false)))Array.Copy(defaultKeys,keys,16);
        hotkey=Number(items,"menuKey",1,255,112);
        if(!Allowed(hotkey,true)||keys.Contains(hotkey))hotkey=112;
        if(keys.Contains(hotkey))Array.Copy(defaultKeys,keys,16);
        quitKey=Number(items,"quitKey",0,255,0);
        if(!AllowedQuit(quitKey))quitKey=0;
        UpdateBindings();ScanPads();
    }
    string[] Profile(bool forLaunch=false){
        SavePlayer();
        var padSlots=forLaunch?ActiveSlots():slots;
        var extra=new[]{"size="+OutputSize,"fps="+lastValidRate,"counter="+counter.SelectedIndex,"menuKey="+hotkey,"focus="+(focusMode.SelectedIndex==1?2:0),
            "zone="+(int)zone.Value,"strength="+(int)strength.Value,
            "masterVolume="+(int)masterVolume.Value,"musicVolume="+(int)musicVolume.Value,
            "effectsVolume="+(int)effectsVolume.Value,"quitKey="+quitKey,
            "keyboard="+string.Concat(keys.Select(i=>i.ToString("X2")))}.ToList();
        extra.Add("assets="+SelectedEdition);
        extra.Add("language="+SelectedLanguage);
        for(int j=0;j<2;j++){
            string suffix=j==0?"":"2";
            extra.Add("pad"+suffix+"="+padSlots[j]);extra.Add("layout"+suffix+"="+layouts[j]);
            if(swaps[j])extra.Add("swapFaces"+suffix);
            extra.Add("buttons"+suffix+"="+string.Concat(maps[j].Select(i=>i.ToString("X"))));
        }
        return flags.Where(On).Concat(extra).ToArray();
    }
    void ControlEnvironment(ProcessStartInfo info){
        var ini=Profile(true);
        info.EnvironmentVariables["TP_BUILD_EDITION"]=buildEdition;
        info.EnvironmentVariables["TP_GAME_ASSETS"]=SelectedEdition;
        info.EnvironmentVariables["PS3_LANG"]=SelectedLanguage;
        info.EnvironmentVariables["TP_SWAP_FACES"]=swaps[0]?"1":"0";
        info.EnvironmentVariables["TP_SWAP_FACES2"]=swaps[1]?"1":"0";
        var names=new[]{"PAD_SLOT","PAD_ZONE","PAD_STRENGTH","PAD_MAP","KEY_MAP","MENU_KEY","FPS_COUNTER","PAD_STYLE","PAD_SLOT2","PAD_STYLE2","PAD_MAP2",
            "MASTER_VOLUME","MUSIC_VOLUME","EFFECTS_VOLUME","QUIT_KEY"};
        var fields=new[]{"pad","zone","strength","buttons","keyboard","menuKey","counter","layout","pad2","layout2","buttons2",
            "masterVolume","musicVolume","effectsVolume","quitKey"};
        for(int i=0;i<names.Length;i++)info.EnvironmentVariables["TP_"+names[i]]=Setting(ini,fields[i]);
    }
}
