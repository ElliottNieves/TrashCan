using System;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Markup;
using System.Windows.Media;

internal sealed partial class Launcher {
    // Use the launcher's styles without opening setup or touching the user's profile.
    const string ReportView = @"
<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
        xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
        BorderBrush='#354760' BorderThickness='1' Padding='24,16,24,22'>
  <DockPanel>
    <DockPanel DockPanel.Dock='Top' x:Name='heading' Background='Transparent' Margin='0,0,0,15'>
      <Button DockPanel.Dock='Right' x:Name='exitReport' Content='×' FontSize='21' Width='34'
              AutomationProperties.Name='Close report'/>
      <TextBlock Text='TrashCan' FontWeight='Bold' FontSize='17' Foreground='#FFB338' VerticalAlignment='Center'/>
    </DockPanel>
    <StackPanel DockPanel.Dock='Bottom' Margin='0,14,0,0'>
      <TextBlock x:Name='status' TextWrapping='Wrap' Foreground='#B6C4D6' Margin='0,0,0,12'/>
      <DockPanel Height='44'>
        <Button DockPanel.Dock='Right' x:Name='send' IsEnabled='False' Content='Send report' MinWidth='160'
                Foreground='#10141C' FontWeight='Bold' FontSize='15' Background='#FFB338'/>
        <Button x:Name='cancel' Content='Cancel' Background='#192330' FontWeight='SemiBold'
                HorizontalAlignment='Left' Width='108'/>
      </DockPanel>
    </StackPanel>
    <ScrollViewer VerticalScrollBarVisibility='Auto' HorizontalScrollBarVisibility='Disabled' Focusable='False'>
      <StackPanel>
        <TextBlock Text='Report a bug or performance issue' TextWrapping='Wrap' FontWeight='Bold' FontSize='23'/>
        <UniformGrid Columns='2' Margin='-4,16,-4,16'>
          <RadioButton Content='Performance' x:Name='performance' IsChecked='True'/>
          <RadioButton Content='Bug' x:Name='bug'/>
        </UniformGrid>
        <DockPanel Margin='0,0,0,7'>
          <TextBlock DockPanel.Dock='Right' x:Name='count' Text='0 / 600' Foreground='#A9B9CE'/>
          <TextBlock FontWeight='SemiBold' Text='What happened?   (optional)'/>
        </DockPanel>
        <TextBox x:Name='note' MaxLength='600' AcceptsReturn='True' TextWrapping='Wrap' Height='94' Padding='9,7'
                 VerticalScrollBarVisibility='Auto' Background='#152131' Foreground='White' CaretBrush='White'
                 BorderBrush='#354760' AutomationProperties.Name='What happened? Optional'/>
        <TextBlock Text='Diagnostics' FontWeight='SemiBold' Margin='0,16,0,7'/>
        <TextBox x:Name='preview' Text='Reading this session…' IsReadOnly='True' TextWrapping='Wrap'
                 VerticalScrollBarVisibility='Auto' Height='134' Padding='9,7' FontSize='13'
                 FontFamily='Consolas' Foreground='#C5D8EB' Background='#111B29' BorderBrush='#354760'
                 AutomationProperties.Name='Diagnostics to send'/>
        <TextBlock Margin='0,14,0,0' Foreground='#FFD38A' TextWrapping='Wrap'
             Text='TrashCan sends this note and the diagnostics above to its reporting service for a public GitHub issue. Leave out personal details. No account needed.'/>
      </StackPanel>
    </ScrollViewer>
  </DockPanel>
</Border>";

    static Window ReportWindow(){
        Window window;
        using(var stream=Assembly.GetExecutingAssembly().GetManifestResourceStream("Window.xaml"))
            window=(Window)XamlReader.Load(stream);
        window.Title="TrashCan · Report a bug or performance issue";
        window.Icon=ReadPicture(Assembly.GetExecutingAssembly().GetManifestResourceStream("trashcan.png"));
        window.Width=Math.Min(542,SystemParameters.WorkArea.Width-12);
        window.Height=Math.Min(680,SystemParameters.WorkArea.Height-12);
        window.Content=XamlReader.Parse(ReportView);
        return window;
    }

    static byte[] ReportBody(bool bug,string note,string diagnostics){
        var data=new {category=bug?"bug":"performance",note=note,diagnostics=diagnostics};
        return Encoding.UTF8.GetBytes(new JavaScriptSerializer().Serialize(data));
    }

    // The command line carries only a validated process ID and numeric readings.
    // Even multiline Unicode player notes travel through a private pipe.
    static async Task<string> RunReportTool(string preview,byte[] body){
        string root=AppDomain.CurrentDomain.BaseDirectory;
        bool sending=body!=null;
        var info=new ProcessStartInfo{
            FileName=Path.Combine(root,@".tools\python\python.exe"),
            Arguments=@"-I -B -X utf8 kit\report_issue.py "+(sending?"send":preview),
            WorkingDirectory=root,CreateNoWindow=true,UseShellExecute=false,
            RedirectStandardInput=sending,RedirectStandardOutput=true,RedirectStandardError=true,
            StandardOutputEncoding=Encoding.UTF8,StandardErrorEncoding=Encoding.UTF8
        };
        using(var p=Process.Start(info)){
            var output=p.StandardOutput.ReadToEndAsync();
            var errors=p.StandardError.ReadToEndAsync();
            if(sending){
                using(var pipe=p.StandardInput.BaseStream)
                    await pipe.WriteAsync(body,0,body.Length).ConfigureAwait(false);
            }
            if(!await Task.Run(()=>p.WaitForExit(30000)).ConfigureAwait(false)){
                try{p.Kill();}catch(InvalidOperationException){}
                throw new TimeoutException();
            }
            string result=await output.ConfigureAwait(false);
            await errors.ConfigureAwait(false);
            if(p.ExitCode!=0 || String.IsNullOrWhiteSpace(result)){
                if(sending && result.Trim().Length>0 && result.Length<=300)
                    throw new ReportFailure(result.Trim());
                throw new IOException();
            }
            return result;
        }
    }

    sealed class ReportFailure : Exception {
        public ReportFailure(string message):base(message){}
    }

    static int RunReportDialog(Application app,string[] args){
        if(args.Length!=3 || !Regex.IsMatch(args[1],@"\A[1-9][0-9]{0,9}\z") ||
            !Regex.IsMatch(args[2],@"\A[0-9]{1,10}(,[0-9]{1,10}){12}\z"))return 2;
        var window=ReportWindow();
        var view=(FrameworkElement)window.Content;
        var note=(TextBox)view.FindName("note");
        var category=(RadioButton)view.FindName("bug");
        var performance=(RadioButton)view.FindName("performance");
        var preview=(TextBox)view.FindName("preview");
        var status=(TextBlock)view.FindName("status");
        var send=(Button)view.FindName("send");
        var cancel=(Button)view.FindName("cancel");
        var exit=(Button)view.FindName("exitReport");
        var count=(TextBlock)view.FindName("count");
        var heading=(DockPanel)view.FindName("heading");
        bool busy=false,done=false;
        string diagnostics=null;
        note.TextChanged+=(s,e)=>count.Text=note.Text.Length+" / 600";
        heading.MouseLeftButtonDown+=(s,e)=>window.DragMove();
        window.Closing+=(s,e)=>e.Cancel=busy;
        cancel.Click+=(s,e)=>window.Close();
        exit.Click+=(s,e)=>window.Close();
        window.PreviewKeyDown+=(s,e)=>{if(e.Key==Key.Escape && !busy)window.Close();};
        window.ContentRendered+=async (s,e)=>{
            window.Activate();
            note.Focus();
            try{
                diagnostics=await RunReportTool("preview "+args[1]+" "+args[2],null);
                preview.Text=diagnostics;
                send.IsEnabled=true;
            }catch{
                preview.Text="Diagnostics unavailable.";
                status.Text="Couldn’t read this session. Close this window and reopen the report from Settings.";
            }
        };
        send.Click+=async (s,e)=>{
            if(done || busy || diagnostics==null)return;
            busy=true;
            send.IsEnabled=cancel.IsEnabled=exit.IsEnabled=category.IsEnabled=performance.IsEnabled=false;
            note.IsReadOnly=true;
            status.Text="Sending report…";
            try{
                string receipt=await RunReportTool(null,ReportBody(category.IsChecked==true,note.Text,diagnostics));
                done=true;
                status.Text=receipt.Trim();
                status.Foreground=Brushes.LightGreen;
                send.Visibility=Visibility.Collapsed;
                cancel.Content="Close";
            }catch(ReportFailure ex){
                status.Text=ex.Message;
            }catch{
                status.Text="Couldn’t confirm delivery. Check your connection before trying again.";
            }finally{
                busy=false;
                cancel.IsEnabled=exit.IsEnabled=true;
                if(!done){
                    note.IsReadOnly=false;
                    send.IsEnabled=category.IsEnabled=performance.IsEnabled=true;
                    note.Focus();
                }
            }
        };
        window.Topmost=true;
        window.Deactivated+=(s,e)=>window.Topmost=false;
        return app.Run(window);
    }

    static void TestReportDialog(){
        var window=ReportWindow();
        var view=(FrameworkElement)window.Content;
        var send=(Button)view.FindName("send");
        var note=(TextBox)view.FindName("note");
        var preview=(TextBox)view.FindName("preview");
        if(send.IsEnabled || send.IsDefault || !preview.IsReadOnly || note.MaxLength!=600 ||
           ((RadioButton)view.FindName("performance")).IsChecked!=true)
            throw new Exception("Report defaults");
        foreach(string text in new[]{"","雪\n\"bin\"\\\r\n"}){
            var json=Encoding.UTF8.GetString(ReportBody(false,text,"A\nB"));
            var data=new JavaScriptSerializer().Deserialize<System.Collections.Generic.Dictionary<string,string>>(json);
            if(data.Count!=3 || data["category"]!="performance" || data["note"]!=text || data["diagnostics"]!="A\nB")
                throw new Exception("Report encoding");
        }
        window.Close();
    }
}
