// Included in tp_live after the menu row definitions. Only the window thread
// records user edits. Never serialize device discovery, startup overrides,
// frame timing or other application state as a user preference.
struct ProfileEdits {
    std::map<std::string,std::string> pending;
    void flag(const char* key,bool enabled){pending[key]=enabled?key:"";}
    void number(const char* key,int value){pending[key]=std::string(key)+"="+std::to_string(value);}
    void bindings(bool second){
        const char* key=second?"buttons2":"buttons";
        auto &p=tp_controls::profile();
        const auto map=(second?p.bindings2:p.bindings).load();
        std::string digits;
        for(int i=0;i<16;i++)digits+="0123456789ABCDEF"[tp_controls::at(map,i)];
        pending[key]=std::string(key)+"="+digits;
    }
    void keyboard(){
        // Launcher order is the order of control_layout.inc, not PS3 bit order.
        std::string keys="keyboard=";
        for(auto action:tp_controls::layout){
            unsigned key=tp_controls::profile().keyboard[action.guest];
            keys+="0123456789ABCDEF"[(key>>4)&15];
            keys+="0123456789ABCDEF"[key&15];
        }
        pending["keyboard"]=keys;
    }
    void record(int row,bool second){
        auto &s=state();auto &p=tp_controls::profile();
        switch(row){
            case Counter:number("counter",s.counter);break;
            case Rate:
                for(auto key:{"fast","smooth","original"})flag(key,false);
                number("fps",s.rate);break;
            case Sync:flag("vrr",s.vrr);break;
            case Fullscreen:flag("fullscreen",s.fullscreen);break;
            case AA:flag("fxaa",s.aa==1);flag("smaa",s.aa==3);flag("msaa2",s.aa==2);flag("msaa4",s.aa==4);break;
            case Shadows:flag("shadows",s.shadows);break;
            case Lens:flag("lens",false);number("focus",s.lens);break;
            case MasterVolume:number("masterVolume",s.master);break;
            case MusicVolume:number("musicVolume",s.music);break;
            case EffectsVolume:number("effectsVolume",s.effects);break;
            case Shortcut:number("menuKey",p.hotkey);break;
            case QuitShortcut:number("quitKey",p.quitKey);break;
            case Device:number("pad",p.slot);number("pad2",p.slot2);break;
            case Layout:number(second?"layout2":"layout",second?p.style2:p.style);break;
            case SwapFaces:flag(second?"swapFaces2":"swapFaces",second?p.swap2:p.swap);break;
            case Deadzone:number("zone",p.dead);break;
            case Rumble:flag("rumble",s.motors);break;
            case Strength:number("strength",p.strength);break;
            case PadMap:bindings(second);break;
            case KeyMap:keyboard();break;
            case Drops:flag("drops",s.drops);break;
            case Boss:flag("boss",s.boss);break;
            case Smash:flag("smash",s.smash);break;
            case Burn:flag("burn",s.burn);break;
            case Rot:flag("rot",s.rot);break;
            case Protect:flag("protect",s.protect);break;
            case Reach:flag("reach",s.reach);break;
        }
    }
    // Merge with the latest file under the same lock as the launcher. Keep
    // fields absent from this menu, including resolution, artwork and driver.
    bool write(const wchar_t* path){
        std::string data;
        HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,
                                OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE){
            if(GetLastError()!=ERROR_FILE_NOT_FOUND)return false;
            data="size=3840x2160\nfps=60\nfullscreen\nshadows\nenhanced\n";
        }else{
            LARGE_INTEGER size{};
            bool ok=GetFileSizeEx(file,&size) && size.QuadPart>=0 && size.QuadPart<=65536;
            if(ok){
                data.resize(size_t(size.QuadPart));
                DWORD read=0;
                ok=ReadFile(file,data.data(),DWORD(data.size()),&read,nullptr) && read==data.size();
            }
            CloseHandle(file);
            if(!ok || data.find('\0')!=std::string::npos)return false;
        }
        std::string output;
        size_t start=data.compare(0,3,"\xef\xbb\xbf")==0?3:0;
        while(start<data.size()){
            size_t end=data.find('\n',start);
            auto line=data.substr(start,end-start);
            if(!line.empty() && line.back()=='\r')line.pop_back();
            if(!line.empty() && !pending.count(line.substr(0,line.find('='))))output+=line+"\r\n";
            if(end==std::string::npos)break;
            start=end+1;
        }
        for(const auto &edit:pending)if(!edit.second.empty())output+=edit.second+"\r\n";
        if(data==output)return true;
        const std::wstring temp=std::wstring(path)+L".game."+std::to_wstring(GetCurrentProcessId())+L".tmp";
        file=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return false;
        DWORD written=0;
        bool ok=WriteFile(file,output.data(),DWORD(output.size()),&written,nullptr) && written==output.size();
        ok=CloseHandle(file) && ok;
        if(ok && MoveFileExW(temp.c_str(),path,MOVEFILE_REPLACE_EXISTING))return true;
        DeleteFileW(temp.c_str());
        return false;
    }
    enum class Result { Saved, Busy, Failed };
    Result publish(const wchar_t* path,bool closing){
        HANDLE lock=CreateMutexW(nullptr,FALSE,L"Local\\TrashCan.LauncherSettings");
        if(!lock)return Result::Failed;
        DWORD wait=WaitForSingleObject(lock,closing?150:0);
        bool ok=false;
        if(wait==WAIT_OBJECT_0 || wait==WAIT_ABANDONED){
            ok=write(path);
            ReleaseMutex(lock);
        }
        CloseHandle(lock);
        if(ok)pending.clear();
        return ok?Result::Saved:wait==WAIT_TIMEOUT?Result::Busy:Result::Failed;
    }
};
// Timer and pending edits are owned by the window thread. The first key
// press saves immediately. Autorepeat updates the mixer on every step but
// publishes the final value on key release, focus loss, close or timeout.
constexpr UINT_PTR saveTimer=0x54504353;
struct SettingsTimer {
    HWND window=nullptr;
    int retries=0;
    bool request(UINT delay){
        HWND w=state().window;
        if(!w || !SetTimer(w,saveTimer,delay,nullptr))return false;
        window=w;
        return true;
    }
    void cancel(){
        if(window)KillTimer(window,saveTimer);
        window=nullptr;
    }
};
inline SettingsTimer& settingsTimer(){static SettingsTimer timer;return timer;}
inline void saveEdit(int row,int resetPage=-1,bool resetKey=false,bool resetQuit=false,
                     bool repeat=false,bool closing=false){
    auto &s=state();
    if(!interactive() || !s.ready)return;
    const wchar_t* path=_wgetenv(L"TP_LAUNCHER_INI");
    if(!path || !*path)return;
    static ProfileEdits file;
    if(resetPage==Buttons)file.record(PadMap,s.player);
    else if(resetPage==Keyboard){
        file.record(KeyMap,false);
        if(resetKey)file.record(Shortcut,false);
        if(resetQuit)file.record(QuitShortcut,false);
    }else if(resetPage>=0){
        for(int i=0;i<rows(resetPage);i++)file.record(action(resetPage,i),false);
        if(resetPage==Controls)for(int r:{Layout,SwapFaces,PadMap})file.record(r,true);
    }else file.record(row,s.player);
    if(file.pending.empty())return;
    auto &timer=settingsTimer();
    if(repeat && timer.request(100))return;
    timer.cancel();
    const auto result=file.publish(path,closing);
    if(result==ProfileEdits::Result::Busy && !closing && timer.retries++<6 && timer.request(50))return;
    timer.retries=0;
    bool failed=result!=ProfileEdits::Result::Saved;
    if(failed && !s.saveError)std::fprintf(stderr,"[settings] Write failed, will retry pending edits\n");
    if(s.saveError.exchange(failed)!=failed)++s.revision;
}
