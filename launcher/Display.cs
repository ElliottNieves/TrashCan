using System;
using System.Linq;
using System.Windows.Controls;
using System.Windows.Input;

internal sealed partial class Launcher {
    // These are output dimensions. The scene and HUD always share one 16:9 frame.
    // Keep every previously saved size, sorted by width and then height.
    static readonly int[,] modes={
        {960,540},{1024,768},{1152,864},{1280,720},{1280,800},{1280,960},
        {1280,1024},{1366,768},{1400,1050},{1440,720},{1440,900},{1440,960},
        {1600,900},{1600,1200},{1600,1280},{1680,1050},{1920,960},{1920,1080},
        {1920,1200},{1920,1280},{1920,1440},{2048,1536},{2160,1080},{2160,1440},
        {2240,1400},{2256,1504},{2304,1440},{2496,1664},{2560,1080},{2560,1280},
        {2560,1440},{2560,1600},{2560,1920},{2560,2048},{2880,900},{2880,1440},
        {2880,1800},{2880,2160},{3000,2000},{3072,1920},{3200,1800},{3200,2000},
        {3240,2160},{3440,1440},{3456,2160},{3840,1080},{3840,1200},{3840,1600},
        {3840,1920},{3840,2160},{3840,2400},{4320,2160},{5120,1440},{5120,1600},
        {5120,2160},{7680,2160}
    };
    const string DefaultSize="3840x2160";
    ComboBox resolutions;
    static int ModeCount {get{return modes.GetLength(0);}}
    static string SizeId(int i){return modes[i,0]+"x"+modes[i,1];}
    int OutputWidth {get{return modes[resolutions.SelectedIndex,0];}}
    int OutputHeight {get{return modes[resolutions.SelectedIndex,1];}}
    string OutputSize {get{return SizeId(resolutions.SelectedIndex);}}
    void InitDisplay(){
        resolutions=Find<ComboBox>("resolutions");
        StyleChoice(resolutions);
        for(int i=0;i<ModeCount;i++)
            resolutions.Items.Add(modes[i,0]+" × "+modes[i,1]+(SizeId(i)=="960x540"?"  ·  PS3 native":""));
        SetDisplay(DefaultSize);
        resolutions.SelectionChanged+=(s,e)=>ShowFrameHint();
        Find<Button>("resolutionPrev").Click+=(s,e)=>StepResolution(-1);
        Find<Button>("resolutionNext").Click+=(s,e)=>StepResolution(1);
        Find<Grid>("resolutionPicker").PreviewKeyDown+=(s,e)=>{
            if(e.Key!=Key.Left && e.Key!=Key.Right)return;
            StepResolution(e.Key==Key.Left?-1:1);e.Handled=true;
        };
        Toggle("fullscreen").Checked+=(s,e)=>ShowFrameHint();
        Toggle("fullscreen").Unchecked+=(s,e)=>ShowFrameHint();
        ShowFrameHint();
    }
    void ShowFrameHint(){
        var hint=Find<TextBlock>("frameHint");
        if(On("fullscreen")){
            hint.Text="The 16:9 picture fits your screen without stretching.";
            return;
        }
        int delta=OutputWidth*9-OutputHeight*16;
        hint.Text=Math.Abs(delta)<9?"The 16:9 picture fills the window.":
            delta>0?"The 16:9 picture fits with black bars on the sides.":
            "The 16:9 picture fits with black bars above and below.";
    }
    void SetDisplay(string size){
        for(int i=0;i<ModeCount;i++){
            if(SizeId(i)==size){resolutions.SelectedIndex=i;return;}
        }
        resolutions.SelectedIndex=Enumerable.Range(0,ModeCount).First(i=>SizeId(i)==DefaultSize);
    }
    void StepResolution(int direction){
        resolutions.SelectedIndex=(resolutions.SelectedIndex+direction+ModeCount)%ModeCount;
    }
    void LoadDisplay(string[] selected){
        var size=Setting(selected,"size");
        if(size.Length==0)size=selected.Contains("low")?"960x540":selected.Contains("medium")?"1920x1080":DefaultSize;
        SetDisplay(size);
    }
}
