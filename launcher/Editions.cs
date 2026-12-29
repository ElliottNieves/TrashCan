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
    static readonly string[] languageCodes={"en","en-gb","ja","fr","de","it","es","nl","pt","ko","zh-t","zh-s"};
    static readonly string[] languageNames={"English (US)","English (UK)","Japanese","French","German","Italian","Spanish","Dutch","Portuguese","Korean","Chinese (Traditional)","Chinese (Simplified)"};
    ComboBox gameAssets,gameLanguage;
    readonly List<string> installedEditions=new List<string>();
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
    static string Artwork(string id){return At(@".local\artwork\"+id+".png");}
    static bool HasEdition(string id){
        var game=At(@"original\"+id);
        return File.Exists(Path.Combine(game,@"USRDIR\EBOOT.elf")) &&
               Directory.Exists(Path.Combine(game,@"USRDIR\DATA_PACK")) &&
               File.Exists(Artwork(id));
    }
    void InitEditions(){
        gameAssets=Find<ComboBox>("gameAssets");
        gameLanguage=Find<ComboBox>("gameLanguage");
        StyleChoice(gameAssets);StyleChoice(gameLanguage);
        foreach(var name in languageNames)gameLanguage.Items.Add(name);
        RefreshEditions();
        gameAssets.SelectionChanged+=(s,e)=>ShowEdition();
        Find<Button>("addEdition").Click+=async (s,e)=>{
            using(var picker=new System.Windows.Forms.FolderBrowserDialog{
                Description="Select an edition or a folder containing several editions",ShowNewFolderButton=false}){
                if(picker.ShowDialog()==System.Windows.Forms.DialogResult.OK)await AddEditions(picker.SelectedPath);
            }
        };
    }
    void RefreshEditions(){
        installedEditions.Clear();gameAssets.Items.Clear();
        for(int i=0;i<editions.Length;i++){
            if(!HasEdition(editions[i]))continue;
            installedEditions.Add(editions[i]);
            gameAssets.Items.Add(regions[i]);
        }
        gameAssets.IsEnabled=installedEditions.Count>1;
        Find<TextBlock>("assetInfo").Text=gameAssets.IsEnabled?"Changes apply on the next launch.":"Add another compatible edition to switch assets.";
    }
    void LoadEditions(string[] profile){
        int index=installedEditions.IndexOf(Setting(profile,"assets"));
        gameAssets.SelectedIndex=Math.Max(0,index);
        gameLanguage.SelectedIndex=Math.Max(0,Array.IndexOf(languageCodes,Setting(profile,"language")));
        ShowEdition();
    }
    void ShowEdition(){
        if(gameAssets.SelectedIndex<0)return;
        var image=ReadPicture(File.OpenRead(Artwork(SelectedEdition)));
        Find<System.Windows.Shapes.Rectangle>("hero").Fill=new ImageBrush(image){Stretch=Stretch.UniformToFill};
        Find<TextBlock>("editionLabel").Text=(string)gameAssets.SelectedItem;
    }
    async Task AddEditions(string path){
        if(checking)return;
        checking=true;
        var button=Find<Button>("addEdition");
        var status=Find<TextBlock>("editionStatus");
        button.IsEnabled=Find<Button>("play").IsEnabled=false;
        status.Text="Checking game files…";
        try{
            await Task.Run(()=>Install(path,s=>{},false,null,true));
            var selected=Profile();
            RefreshFields(()=>{RefreshEditions();LoadEditions(selected);});
            status.Text="Available editions: "+string.Join(", ",gameAssets.Items.Cast<string>());
        }catch(Exception ex){status.Text=ex.Message;status.ToolTip=ex.Message;}
        finally{checking=false;button.IsEnabled=Find<Button>("play").IsEnabled=true;}
    }
}
