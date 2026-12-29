using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows;
using System.Windows.Controls;
using Forms = System.Windows.Forms;

internal sealed partial class Launcher {
    bool updatingSlots;
    ComboBox saveList,exportRegion;
    TextBox slotName;
    TextBlock saveFeedback;

    string SaveCommand(params string[] parts){
        // Pass the arguments directly to the embedded interpreter. Never start a shell.
        var args=new[]{Here(@"kit\saves.py"),buildEdition}.Concat(parts);
        var quoted=args.Select(s=>{
            if(s==null || s.Contains("\"") || s.Contains("\r") || s.Contains("\n"))
                throw new ArgumentException("Check the save name or path.");
            return "\""+s+(s.EndsWith("\\")?"\\":"")+"\"";
        });
        var start=new ProcessStartInfo(Here(@".tools\python\python.exe"),"-B -X utf8 "+string.Join(" ",quoted)){
            WorkingDirectory=root,UseShellExecute=false,CreateNoWindow=true,
            RedirectStandardOutput=true,RedirectStandardError=true,
            StandardOutputEncoding=Encoding.UTF8,StandardErrorEncoding=Encoding.UTF8
        };
        using(var p=Process.Start(start)){
            var err=p.StandardError.ReadToEndAsync();
            string output=p.StandardOutput.ReadToEnd();
            p.WaitForExit();
            if(p.ExitCode!=0)throw new IOException(err.Result.Trim());
            return output;
        }
    }

    void ReadSaves(){
        updatingSlots=true;
        try{
            var rows=SaveCommand("list").Split(new[]{'\n','\r'},StringSplitOptions.RemoveEmptyEntries);
            if(rows.Length<3)throw new IOException("Could not read your saves.");
            saveList.ItemsSource=rows.Skip(2).ToArray();
            saveList.SelectedItem=rows[0];
            Find<TextBlock>("saveStatus").Text=rows[1];
            bool canCopy=rows[1].StartsWith("Last saved");
            Find<Button>("backupSave").IsEnabled=Find<Button>("exportRecord").IsEnabled=canCopy;
        }catch(Exception ex){saveFeedback.Text=ex.Message;}
        finally{updatingSlots=false;}
    }

    void ChangeSave(string message,params string[] command){
        try{
            using(var guard=new FileStream(Here(@".local\setup.lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None)){
                if(GameRunning())throw new IOException("Close the game before managing saves.");
                SaveCommand(command);
            }
            saveFeedback.Text=message;
            if(command[0]=="new" || command[0]=="restore")slotName.Clear();
        }catch(Exception ex){saveFeedback.Text=ex.Message;}
        ReadSaves();
    }

    void InitSaves(){
        saveList=Find<ComboBox>("saveList");
        exportRegion=Find<ComboBox>("exportRegion");
        slotName=Find<TextBox>("slotName");
        saveFeedback=Find<TextBlock>("saveFeedback");
        for(int i=0;i<regions.Length;i++)exportRegion.Items.Add(regions[i]+"  /  "+editions[i]);
        exportRegion.SelectedIndex=Math.Max(0,Array.IndexOf(editions,buildEdition));
        Toggle("savesTab").Checked+=(s,e)=>Page(Saves);
        saveList.SelectionChanged+=(s,e)=>{
            if(!updatingSlots && saveList.SelectedItem!=null)
                ChangeSave("Active save changed.","use",(string)saveList.SelectedItem);
        };
        slotName.PreviewKeyDown+=(s,e)=>{
            if(e.Key==System.Windows.Input.Key.Enter){
                e.Handled=true;ChangeSave("New slot selected.","new",slotName.Text.Trim());
            }
        };
        Find<Button>("createSave").Click+=(s,e)=>ChangeSave("New slot selected.","new",slotName.Text.Trim());
        Find<Button>("openSaves").Click+=(s,e)=>{
            try{Process.Start(new ProcessStartInfo(Here("saves")){UseShellExecute=true});}
            catch(Exception ex){saveFeedback.Text=ex.Message;}
        };
        Find<Button>("backupSave").Click+=(s,e)=>{
            var pick=new Microsoft.Win32.SaveFileDialog{Filter="TrashCan backup (*.zip)|*.zip",
                FileName="TrashCan "+saveList.SelectedItem+" "+DateTime.Now.ToString("yyyy-MM-dd HH-mm-ss")+".zip"};
            if(pick.ShowDialog(w)==true)ChangeSave("PC backup created.","backup",pick.FileName);
        };
        Find<Button>("restoreSave").Click+=(s,e)=>{
            if(string.IsNullOrWhiteSpace(slotName.Text)){
                saveFeedback.Text="Enter a new slot name first.";slotName.Focus();return;
            }
            var pick=new Microsoft.Win32.OpenFileDialog{Filter="TrashCan backup (*.zip)|*.zip"};
            if(pick.ShowDialog(w)==true)ChangeSave("Backup restored to a new slot.","restore",slotName.Text.Trim(),pick.FileName);
        };
        Find<Button>("exportRecord").Click+=(s,e)=>{
            using(var pick=new Forms.FolderBrowserDialog{Description="Choose a folder for the raw regional record"}){
                if(pick.ShowDialog()==Forms.DialogResult.OK)
                    ChangeSave("Raw record exported. Keep your PC backup.","export",pick.SelectedPath,editions[exportRegion.SelectedIndex]);
            }
        };
    }
}
