using System;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;

internal sealed partial class Launcher {
    // The displayed ratio groups standard monitor modes, including the small
    // differences between nominal 21:9 and actual ultrawide panel dimensions.
    sealed class Aspect {
        public readonly string Label;
        readonly int[,] modes;
        public Aspect(string label,int[,] sizes){Label=label;modes=sizes;}
        public int Count {get{return modes.GetLength(0);}}
        public int Width(int i){return modes[i,0];}
        public int Height(int i){return modes[i,1];}
        public string Id(int i){return Width(i)+"x"+Height(i);}
        public int Nearest(int h){
            return Enumerable.Range(0,Count).OrderBy(i=>Math.Abs(Height(i)-h)).First();
        }
    }
    readonly Aspect[] ratios={
        new Aspect("16:9",new[,]{{960,540},{1280,720},{1366,768},{1600,900},{1920,1080},{2560,1440},{3200,1800},{3840,2160}}),
        new Aspect("16:10",new[,]{{1280,800},{1440,900},{1680,1050},{1920,1200},{2240,1400},{2304,1440},{2560,1600},{2880,1800},{3072,1920},{3200,2000},{3456,2160},{3840,2400}}),
        new Aspect("21:9",new[,]{{2560,1080},{3440,1440},{3840,1600},{5120,2160}}),
        new Aspect("32:9",new[,]{{3840,1080},{5120,1440},{7680,2160}}),
        new Aspect("4:3",new[,]{{1024,768},{1152,864},{1280,960},{1400,1050},{1600,1200},{1920,1440},{2048,1536},{2560,1920},{2880,2160}}),
        new Aspect("5:4",new[,]{{1280,1024},{1600,1280},{2560,2048}}),
        new Aspect("3:2",new[,]{{1440,960},{1920,1280},{2160,1440},{2256,1504},{2496,1664},{3000,2000},{3240,2160}}),
        new Aspect("18:9",new[,]{{1440,720},{1920,960},{2160,1080},{2560,1280},{2880,1440},{3840,1920},{4320,2160}}),
        new Aspect("32:10",new[,]{{2880,900},{3840,1200},{5120,1600}})
    };
    const string DefaultSize="3840x2160";
    int aspectIndex,modeIndex,preferredHeight;
    int[] lastMode;
    Aspect Ratio {get{return ratios[aspectIndex];}}
    string OutputSize {get{return Ratio.Id(modeIndex);}}
    void InitDisplay(){
        lastMode=new int[ratios.Length];
        SetupArrows("aspect",StepAspect);
        SetupArrows("resolution",StepResolution);
        Toggle("fullscreen").Checked+=(s,e)=>ShowFrameHint();
        Toggle("fullscreen").Unchecked+=(s,e)=>ShowFrameHint();
    }
    void SetupArrows(string name,Action<int> step){
        Find<Button>(name+"Prev").Click+=(s,e)=>step(-1);
        Find<Button>(name+"Next").Click+=(s,e)=>step(1);
        Find<Border>(name+"Picker").PreviewKeyDown+=(s,e)=>{
            if(e.Key!=Key.Left && e.Key!=Key.Right)return;
            step(e.Key==Key.Left?-1:1);e.Handled=true;
        };
    }
    void ShowDisplay(){
        lastMode[aspectIndex]=modeIndex;
        Find<TextBlock>("aspectValue").Text=Ratio.Label;
        Find<TextBlock>("resolutionValue").Text=Ratio.Width(modeIndex)+" × "+Ratio.Height(modeIndex)
            +(OutputSize=="960x540"?"  ·  PS3 native":"");
        ShowFrameHint();
    }
    void ShowFrameHint(){
        double monitor=SystemParameters.PrimaryScreenWidth/SystemParameters.PrimaryScreenHeight;
        double ratio=(double)Ratio.Width(modeIndex)/Ratio.Height(modeIndex);
        var actual=On("fullscreen")?monitor:ratio;
        string fit=Math.Abs(actual-16.0/9)<.002?"Full picture":actual>16.0/9?"Side bars":"Bars above and below";
        Find<TextBlock>("frameHint").Text="Original 16:9 camera   ·   "+fit+(On("fullscreen")?" in fullscreen":" in window");
    }
    void SetDisplay(string size){
        for(int a=0;a<ratios.Length;a++)lastMode[a]=-1;
        for(int a=0;a<ratios.Length;a++){
            for(int i=0;i<ratios[a].Count;i++){
                if(ratios[a].Id(i)!=size)continue;
                aspectIndex=a;modeIndex=i;preferredHeight=Ratio.Height(i);ShowDisplay();return;
            }
        }
        aspectIndex=0;preferredHeight=2160;modeIndex=Ratio.Nearest(preferredHeight);ShowDisplay();
    }
    void StepAspect(int direction){
        // Cycling through a ratio without this height must not change the
        // requested height for the next ratio.
        aspectIndex=(aspectIndex+direction+ratios.Length)%ratios.Length;
        modeIndex=lastMode[aspectIndex]<0?Ratio.Nearest(preferredHeight):lastMode[aspectIndex];
        ShowDisplay();SaveSettings();
    }
    void StepResolution(int direction){
        modeIndex=(modeIndex+direction+Ratio.Count)%Ratio.Count;
        preferredHeight=Ratio.Height(modeIndex);
        ShowDisplay();SaveSettings();
    }
    void LoadDisplay(string[] selected){
        var size=Setting(selected,"size");
        if(size.Length==0)size=selected.Contains("low")?"960x540":selected.Contains("medium")?"1920x1080":DefaultSize;
        SetDisplay(size);
    }
}
