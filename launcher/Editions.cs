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
    ComboBox gameAssets,gameLanguage;
    readonly List<string> installedEditions=new List<string>();
    string buildEdition;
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
        return HasEdition(id)?source:At(@".local\editions\"+id+@"\ICON0.PNG");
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
        if(!File.Exists(marker))return editions.FirstOrDefault(HasEdition);
        var id=File.ReadAllText(marker).Trim();
        return editions.Contains(id) && HasEdition(id)?id:null;
    }
    void InitEditions(){
        gameAssets=Find<ComboBox>("gameAssets");
        gameLanguage=Find<ComboBox>("gameLanguage");
        StyleChoice(gameAssets);StyleChoice(gameLanguage);
        foreach(var name in languageNames)gameLanguage.Items.Add(name);
        buildEdition=BuildEdition();
        RefreshEditions();
        gameAssets.SelectionChanged+=(s,e)=>ShowEdition();
        gameLanguage.SelectionChanged+=(s,e)=>{
            if(gameLanguage.SelectedIndex<0)return;
            Find<TextBlock>("languageInfo").Text=SelectedLanguage=="ko" || SelectedLanguage=="zh-t"?
                "Includes descriptions and manual pages. Many prompts remain in English.":
                "Applies on the next launch. Missing translations use the game’s original text.";
        };
        Find<Button>("addEdition").Click+=async (s,e)=>{
            using(var picker=new System.Windows.Forms.FolderBrowserDialog{
                Description="Select an edition or a folder containing several editions",ShowNewFolderButton=false}){
                if(picker.ShowDialog()==System.Windows.Forms.DialogResult.OK)await AddEditions(picker.SelectedPath);
            }
        };
        Find<Button>("addArchives").Click+=async (s,e)=>{
            var picker=new Microsoft.Win32.OpenFileDialog{Filter="Game archives|*.zip",CheckFileExists=true,Multiselect=true};
            if(picker.ShowDialog(w)==true)await AddEditions(picker.FileNames);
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
        Find<TextBlock>("buildLabel").Text="Installed game   ·   "+regions[Array.IndexOf(editions,buildEdition)]+"   /   "+buildEdition;
    }
    void LoadEditions(string[] profile){
        int index=installedEditions.IndexOf(Setting(profile,"assets"));
        gameAssets.SelectedIndex=index<0?installedEditions.IndexOf(buildEdition):index;
        string saved=Setting(profile,"language");
        int language=Array.IndexOf(languageCodes,saved);
        gameLanguage.SelectedIndex=language>=0?language:(buildEdition=="NPJA00042"?2:buildEdition=="NPEA00122"?1:0);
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
            HasEdition(id.Split('-')[0])?"Uses the selected edition’s game files and title art.":"Title artwork only. Other game files come from the installed game.";
    }
    async Task AddEditions(params string[] paths){
        if(checking || !Find<Button>("play").IsEnabled)return;
        checking=true;
        var status=Find<TextBlock>("editionStatus");
        Find<Button>("addArchives").IsEnabled=Find<Button>("addEdition").IsEnabled=Find<Button>("play").IsEnabled=false;
        status.Text="Checking game files…";
        status.ToolTip=null;
        try{
            await Task.Run(()=>Install(paths[0],s=>{},false,null,true,paths.Skip(1).ToArray()));
            var selected=Profile();
            RefreshFields(()=>{RefreshEditions();LoadEditions(selected);});
            status.Text=gameAssets.IsEnabled?gameAssets.Items.Count+" artwork options available. Choose one above to preview it.":
                "This edition is already installed.";
        }catch(Exception ex){status.Text=ex.Message;status.ToolTip=ex.Message;}
        finally{checking=false;Find<Button>("addArchives").IsEnabled=Find<Button>("addEdition").IsEnabled=Find<Button>("play").IsEnabled=true;}
    }
}
