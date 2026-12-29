using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;

internal sealed partial class Launcher {
    static readonly string[] editions={"NPUA80247","NPEA00122","NPJA00042","NPHA80058"};
    static readonly string[] regions={"USA","Europe / Australia","Japan","Asia"};
    static readonly string[] languageCodes={"en","en-gb","ja","fr","de","it","es","nl","pt","ko","zh-t","ru","fi","sv","da","no"};
    static readonly string[] languageNames={"English (US)","English (UK)","Japanese","French","German","Italian","Spanish","Dutch","Portuguese","Korean (partial)","Chinese (Traditional, partial)","Russian","Finnish","Swedish","Danish","Norwegian"};
    ComboBox gameplay,gameAssets,gameLanguage;
    readonly List<string> players=new List<string>();
    string SelectedGameplay {get{return gameplay.SelectedIndex<0?buildEdition:players[gameplay.SelectedIndex];}}
    bool HasPlayer(string id){
        if(id==buildEdition)return true;
        string dir=At(@"build-probe\players\"+id);
        string marker=Path.Combine(dir,"ready.txt");
        return File.Exists(marker) && File.ReadAllText(marker).Trim()==id+" "+Revision &&
            new[]{"TrashCanPlayer.exe","libdeflate.dll","SDL3.dll"}.All(f=>File.Exists(Path.Combine(dir,f)));
    }
    void ShowGameplay(){
        if(gameplay.SelectedIndex<0)return;
        bool cached=HasPlayer(SelectedGameplay);
        Find<TextBlock>("gameplayInfo").Text=players.Count==1?
            "Add a complete edition with its own executable to enable switching.":
            cached?"Uses this region’s rules, audio and saves.":
            "Builds once from your local files. Each region has separate saves.";
        if(Find<Button>("play").IsEnabled)Find<TextBlock>("launchText").Text=cached?"Play TrashCan":"Build and play";
        ShowEdition();
    }
    async Task PrepareGameplay(){
        string id=SelectedGameplay;
        if(HasPlayer(id))return;
        var label=Find<TextBlock>("launchText");
        checking=true;
        var panel=(FrameworkElement)w.Content;
        panel.IsEnabled=false;
        try{
            label.Text="Preparing player…";
            Action<string> report=line=>{
                if(line.StartsWith("Compiling ") && line.Contains("/"))
                    w.Dispatcher.BeginInvoke(new Action(()=>{if(checking)label.Text=line;}));
            };
            await Task.Run(()=>Install(At(@"original\"+id),report,false,id,false,null,true));
            if(!HasPlayer(id))throw new IOException("The regional player is incomplete. Check the setup log.");
            if(SelectedGameplay!=id)throw new IOException("Gameplay changed during the build. Launch again with your current settings.");
            label.Text="Starting…";
        }finally{panel.IsEnabled=true;checking=false;}
    }
    readonly List<string> installedEditions=new List<string>();
    string buildEdition;
    static bool Experimental(string id){return id=="NPJA00042" || id=="NPHA80058";}
    string SelectedEdition {get{return installedEditions[gameAssets.SelectedIndex];}}
    string SelectedLanguage {get{return languageCodes[gameLanguage.SelectedIndex];}}

    static BitmapImage ReadPicture(Stream stream){
        using(stream){
            var image=new BitmapImage();
            image.BeginInit();
            image.CacheOption=BitmapCacheOption.OnLoad;
            image.StreamSource=stream;
            image.EndInit();
            image.Freeze();
            return image;
        }
    }
    static string Artwork(string id){
        if(id=="NPHA80058-ko" || id=="NPHA80058-zh-t"){
            string icon=id=="NPHA80058-ko"?"ICON0_09.PNG":"ICON0_10.PNG";
            var file=At(@"original\NPHA80058\"+icon);
            return File.Exists(file)?file:At(@".local\editions\NPHA80058\"+icon);
        }
        var source=At(@"original\"+id+@"\ICON0.PNG");
        return File.Exists(source)?source:At(@".local\editions\"+id+@"\ICON0.PNG");
    }
    static bool WesternData {
        get{return editions.Take(2).Any(id=>File.Exists(At(@"original\"+id+@"\USRDIR\DATA_PACK\__Comp__\CommonTexture_Tex.sdat")));}
    }
    static bool HasEdition(string id){
        var game=At(@"original\"+id);
        return File.Exists(Path.Combine(game,@"USRDIR\EBOOT.elf")) &&
               Directory.Exists(Path.Combine(game,@"USRDIR\DATA_PACK")) &&
               File.Exists(Path.Combine(game,"PARAM.SFO")) && File.Exists(Path.Combine(game,"ICON0.PNG"));
    }
    static string BuildEdition(){
        var marker=At(@".local\build-edition.txt");
        // Only installations predating the marker need a default.
        if(!File.Exists(marker))return HasEdition(editions[0])?editions[0]:null;
        var id=File.ReadAllText(marker).Trim();
        return editions.Contains(id) && HasEdition(id)?id:null;
    }
    void InitEditions(){
        gameplay=Find<ComboBox>("gameplay");
        StyleChoice(gameplay);
        gameAssets=Find<ComboBox>("gameAssets");
        gameLanguage=Find<ComboBox>("gameLanguage");
        StyleChoice(gameAssets);StyleChoice(gameLanguage);
        buildEdition=BuildEdition();
        RefreshEditions();
        gameplay.SelectionChanged+=(s,e)=>ShowGameplay();
        gameAssets.SelectionChanged+=(s,e)=>ShowEdition();
        gameLanguage.SelectionChanged+=(s,e)=>{
            if(gameLanguage.SelectedIndex<0)return;
            Find<TextBlock>("languageInfo").Text=!WesternData?
                "Add US or European data for more languages. Some text stays in the original language.":
                SelectedLanguage=="ko" || SelectedLanguage=="zh-t"?
                "Includes descriptions and manual pages. Some prompts keep their original text.":
                "System prompts and agreements may follow the gameplay region.";
        };
        Find<Button>("openSetup").Click+=delegate{
            if(checking || !Find<Button>("play").IsEnabled)return;
            try{
                if(System.Diagnostics.Process.GetProcessesByName("TrashCanPlayer").Length!=0)
                    throw new IOException("Close the running game before opening setup.");
                var setup=new Launcher(settings,true);
                setup.w.Show();
                Application.Current.MainWindow=setup.w;
                w.Close();
            }catch(Exception ex){
                Find<TextBlock>("editionStatus").Text=ex.Message;
            }
        };
        Find<Button>("addEdition").Click+=async (s,e)=>{
            using(var picker=new System.Windows.Forms.FolderBrowserDialog{
                Description="Select an edition or a folder containing several editions",ShowNewFolderButton=false}){
                if(picker.ShowDialog()==System.Windows.Forms.DialogResult.OK)await AddEditions(picker.SelectedPath);
            }
        };
        Find<Button>("addArchives").Click+=async (s,e)=>{
            var files=PickGameFiles();
            if(files.Length!=0)await AddEditions(files);
        };
        Find<Button>("clearAdditions").Click+=delegate{
            pending=new string[0];
            ShowElement("clearAdditions",false);
            var text=Find<TextBlock>("editionStatus");
            text.Text="Drop files, folders or ZIPs here. You can add more in stages.";
            text.ToolTip=null;
        };
        var pane=Find<StackPanel>("assetsPane");
        pane.AllowDrop=true;
        pane.DragOver+=(s,e)=>{
            e.Effects=!checking && e.Data.GetDataPresent(DataFormats.FileDrop)?DragDropEffects.Copy:DragDropEffects.None;
            e.Handled=true;
        };
        pane.Drop+=async (s,e)=>{
            e.Handled=true;
            var items=e.Data.GetData(DataFormats.FileDrop) as string[];
            if(!checking && items!=null && items.Length!=0)await AddEditions(items);
        };
        w.Closing+=(s,e)=>{if(checking)e.Cancel=true;};
    }
    void RefreshEditions(){
        gameLanguage.Items.Clear();
        bool western=WesternData;
        for(int i=0;i<languageCodes.Length;i++){
            string code=languageCodes[i];
            bool supported=western || code=="en" || code=="ja" || code=="ko" || code=="zh-t";
            gameLanguage.Items.Add(new ComboBoxItem{Content=languageNames[i],IsEnabled=supported,
                Visibility=supported?Visibility.Visible:Visibility.Collapsed});
        }
        gameplay.Items.Clear();
        players.Clear();
        for(int i=0;i<editions.Length;i++){
            if(!HasEdition(editions[i]))continue;
            players.Add(editions[i]);
            gameplay.Items.Add(regions[i]+(Experimental(editions[i])?" · Experimental":""));
        }
        gameplay.IsEnabled=players.Count>1;
        gameAssets.Items.Clear();
        installedEditions.Clear();
        for(int i=0;i<editions.Length;i++){
            string id=editions[i];
            if(!File.Exists(Artwork(id)))continue;
            installedEditions.Add(id);
            gameAssets.Items.Add(regions[i]);
        }
        if(installedEditions.Contains("NPHA80058")){
            foreach(var code in new[]{"ko","zh-t"}){
                string choice="NPHA80058-"+code;
                if(!File.Exists(Artwork(choice)))continue;
                installedEditions.Add(choice);
                gameAssets.Items.Add(code=="ko"?"Asia · Korean logo":"Asia · Traditional Chinese logo");
            }
        }
        gameAssets.IsEnabled=installedEditions.Count>1;
        Find<TextBlock>("buildLabel").Text="Default player   ·   "+regions[Array.IndexOf(editions,buildEdition)]+"   /   "+buildEdition;
    }
    void LoadEditions(string[] profile){
        int player=players.IndexOf(Setting(profile,"gameplay"));
        gameplay.SelectedIndex=player<0?players.IndexOf(buildEdition):player;
        int index=installedEditions.IndexOf(Setting(profile,"assets"));
        gameAssets.SelectedIndex=index<0?installedEditions.IndexOf(buildEdition):index;
        string saved=Setting(profile,"language");
        int language=Array.IndexOf(languageCodes,saved);
        gameLanguage.SelectedIndex=language>=0 && ((ComboBoxItem)gameLanguage.Items[language]).IsEnabled?language:(buildEdition=="NPJA00042"?2:buildEdition=="NPEA00122"?1:0);
        ShowEdition();
    }
    // Keep the centre of the retail icon intact. Extend its star field into
    // the portrait panel with side strips that contain no lettering.
    void PaintEdition(string id,string path){
        BitmapImage image;
        try{image=ReadPicture(File.OpenRead(path));}
        catch(Exception ex){
            if(!(ex is IOException || ex is UnauthorizedAccessException || ex is NotSupportedException || ex is FileFormatException))throw;
            Find<System.Windows.Shapes.Rectangle>("cover").Fill=null;
            Find<System.Windows.Shapes.Rectangle>("hero").Fill=null;
            Find<TextBlock>("editionLabel").Text="Artwork unavailable · Add the edition again";
            return;
        }
        var stars=new ImageBrush(image){Viewbox=new Rect(0.01,0,.26,1),Stretch=Stretch.UniformToFill};
        Find<System.Windows.Shapes.Rectangle>("hero").Fill=stars;
        Find<System.Windows.Shapes.Rectangle>("cover").Fill=new ImageBrush(image){Stretch=Stretch.UniformToFill};
        string title=id.Split('-')[0];
        Find<TextBlock>("editionLabel").Text=regions[Array.IndexOf(editions,title)]+"   /   "+title;
    }
    void ShowEdition(){
        if(gameAssets.SelectedIndex<0)return;
        var id=SelectedEdition;
        PaintEdition(id,Artwork(id));
        Find<TextBlock>("assetInfo").Text=!gameAssets.IsEnabled?"Add another edition to unlock the artwork selector.":
            Experimental(SelectedGameplay) && editions.Take(2).Contains(id) && !WesternData?
            "Launcher artwork only. Add US or European data for the in-game title.":
            Directory.Exists(At(@"original\"+id.Split('-')[0]+@"\USRDIR\DATA_PACK"))?
            "Changes the title and compatible object artwork.":
            "Changes the preview and available title art. Add game data for object artwork.";
    }
    string[] pending=new string[0];
    async Task AddEditions(params string[] paths){
        if(checking || !Find<Button>("play").IsEnabled)return;
        pending=MergePaths(pending,paths);
        if(pending.Length==0)return;
        checking=true;
        ShowElement("clearAdditions",false);
        var status=Find<TextBlock>("editionStatus");
        Find<Button>("addArchives").IsEnabled=Find<Button>("addEdition").IsEnabled=Find<Button>("play").IsEnabled=false;
        status.Text="Checking game files…";
        status.ToolTip=null;
        try{
            await Task.Run(()=>Install(pending[0],s=>{},false,null,true,pending.Skip(1).ToArray()));
            pending=new string[0];
            var selected=Profile();
            RefreshFields(()=>{RefreshEditions();LoadEditions(selected);});
            status.Text=gameAssets.IsEnabled?gameAssets.Items.Count+" artwork options available. Choose one above to preview it.":
                "This edition is already installed.";
        }catch(Exception ex){status.Text=ex.Message;status.ToolTip=ex.Message;}
        finally{ShowElement("clearAdditions",pending.Length!=0);checking=false;Find<Button>("addArchives").IsEnabled=Find<Button>("addEdition").IsEnabled=Find<Button>("play").IsEnabled=true;ShowGameplay();}
    }
}
