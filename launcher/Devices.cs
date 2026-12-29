using System;
using System.Runtime.InteropServices;
using System.Text;
using System.Linq;
using System.Windows.Controls;

internal sealed partial class Launcher {
    // Use the same local SDL3 build as the game. Discovery is read-only,
    // on the WPF thread, with no device opened or motor command sent.
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]
    static extern IntPtr LoadLibraryEx(string path,IntPtr file,uint flags);
    [DllImport("kernel32.dll",CharSet=CharSet.Ansi,ExactSpelling=true)]
    static extern IntPtr GetProcAddress(IntPtr module,string entry);
    IntPtr gamepadLibrary;
    [DllImport("xinput1_4.dll")] static extern uint XInputGetState(uint slot,IntPtr state);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate byte Init(uint flags);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate void Quit(uint flags);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate IntPtr Enumerate(out int count);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate IntPtr NameForId(uint id);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate void Release(IntPtr list);
    static T Fn<T>(IntPtr dll,string name) where T:class {
        var entry=GetProcAddress(dll,name);
        if(entry==IntPtr.Zero)throw new EntryPointNotFoundException(name);
        return (T)(object)Marshal.GetDelegateForFunctionPointer(entry,typeof(T));
    }
    static string ReadName(IntPtr p){
        if(p==IntPtr.Zero)return "Gamepad";
        int len=0;while(len<256&&Marshal.ReadByte(p,len)!=0)++len;
        byte[] data=new byte[len];Marshal.Copy(p,data,0,len);
        return Encoding.UTF8.GetString(data);
    }
    string[] devices=new string[4];
    int selectedSlot{get{return slots[player];}set{
        if(value==slots[1-player])slots[1-player]=slots[player];
        slots[player]=value;
    }}
    ComboBox device;
    int Slot(){return selectedSlot;}
    void SetupDevice(){
        device=Find<ComboBox>("device");StyleChoice(device);
        device.SelectionChanged+=(s,e)=>{
            var item=device.SelectedItem as ComboBoxItem;
            if(!refreshing && item!=null && item.Tag!=null)selectedSlot=(int)item.Tag;
        };
    }
    // A fallback pad is for this session. Refreshing while a preferred
    // device is unplugged must not change the slots saved by the next edit.
    int[] ActiveSlots(){
        var connected=Enumerable.Range(0,devices.Length).Where(i=>!String.IsNullOrEmpty(devices[i])).ToArray();
        if(connected.Length==0)return slots;
        if(connected.Length==1){
            int only=connected[0];
            return new[]{only,only==slots[1]?slots[0]:slots[1]};
        }
        int first=connected.Contains(slots[0])?slots[0]:connected.First(i=>i!=slots[1]);
        int second=connected.Contains(slots[1])?slots[1]:connected.First(i=>i!=first);
        return new[]{first,second};
    }
    void ListDevices(){RefreshFields(FillDevices);}
    void FillDevices(){
        device.Items.Clear();
        int current=ActiveSlots()[player];
        for(int i=0;i<devices.Length;i++){
            if(String.IsNullOrEmpty(devices[i]))continue;
            string label=(i+1)+"  ·  "+devices[i];
            var item=new ComboBoxItem{Content=label,Tag=i,ToolTip=label};
            device.Items.Add(item);
            if(i==current)device.SelectedItem=item;
        }
        device.IsEnabled=device.Items.Count>1;
        if(device.SelectedIndex<0){
            device.Items.Add(device.Items.Count==0?"No controller connected":"Connect a second controller");
            device.SelectedIndex=device.Items.Count-1;
        }
    }
    bool SdlNames(){
        const uint gamepad=0x2000;
        // Keep the native module mapped between refreshes. Only the
        // gamepad subsystem is started and stopped for each enumeration.
        if(gamepadLibrary==IntPtr.Zero)gamepadLibrary=LoadLibraryEx(Here(@"build-probe\SDL3.dll"),IntPtr.Zero,0x900);
        var dll=gamepadLibrary;
        if(dll==IntPtr.Zero)return false;
        {
            var start=Fn<Init>(dll,"SDL_InitSubSystem");
            var quit=Fn<Quit>(dll,"SDL_QuitSubSystem");
            var list=Fn<Enumerate>(dll,"SDL_GetGamepads");
            var name=Fn<NameForId>(dll,"SDL_GetGamepadNameForID");
            var release=Fn<Release>(dll,"SDL_free");
            if(start(gamepad)==0)return false;
            try{
                int count;var ids=list(out count);
                if(ids==IntPtr.Zero)return false;
                try{
                    for(int i=0;i<Math.Min(count,4);i++)
                        devices[i]=ReadName(name((uint)Marshal.ReadInt32(ids,i*4)));
                }finally{release(ids);}
            }finally{quit(gamepad);}
            return true;
        }
    }
    void ScanPads(){
        if(section!=Controls)return;
        if(Environment.GetCommandLineArgs().Any(a=>a=="--test" || a=="--test-sync")){
            ListDevices();
            return;
        }
        devices=new string[4];
        try{
            if(On("xbox")||!SdlNames()){
                var scratch=Marshal.AllocHGlobal(16);
                try{
                    for(uint i=0;i<4;i++)if(XInputGetState(i,scratch)==0)devices[i]="XInput controller "+(i+1);
                }finally{Marshal.FreeHGlobal(scratch);}
            }
        }catch(DllNotFoundException){}catch(EntryPointNotFoundException){}
        ListDevices();
    }
}
