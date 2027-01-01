// Window thread only. Launch a separate copy of the installed launcher so
// typing and networking cannot block the game's timing or controller code.
// No paths from a save, profile, or command line select the executable.
inline std::wstring reportSnapshot(){
    const auto &s=state();
    const unsigned cheats=unsigned(s.drops) | unsigned(s.boss)<<1 | unsigned(s.smash)<<2 |
        unsigned(s.burn)<<3 | unsigned(s.rot)<<4 | unsigned(s.protect)<<5 | unsigned(s.reach)<<6;
    std::wstring result;
    for(unsigned value : {unsigned(s.outputWidth),unsigned(s.outputHeight),unsigned(s.rate),
        unsigned(s.aa),unsigned(s.vrr),unsigned(s.shadows),unsigned(s.lens),cheats,
        s.reportStage.load(),s.reportFlip.load(),s.reportFps.load(),s.reportSource.load(),s.reportPeak.load()}){
        if(!result.empty())result+=L',';
        result+=std::to_wstring(value);
    }
    return result;
}
inline BOOL CALLBACK focusReport(HWND w,LPARAM target){
    DWORD pid=0;
    GetWindowThreadProcessId(w,&pid);
    if(pid!=DWORD(target) || !IsWindowVisible(w))return TRUE;
    if(IsIconic(w))ShowWindowAsync(w,SW_RESTORE);
    SetForegroundWindow(w);
    return FALSE;
}
inline bool openReport(){
    struct Reporter {
        HANDLE process=nullptr;
        ~Reporter(){if(process)CloseHandle(process);}
    };
    static Reporter reporter;
    if(reporter.process){
        if(WaitForSingleObject(reporter.process,0)==WAIT_TIMEOUT){
            EnumWindows(focusReport,LPARAM(GetProcessId(reporter.process)));
            return true;
        }
        CloseHandle(reporter.process);
        reporter.process=nullptr;
    }
    std::wstring root(32768,0);
    const DWORD length=GetModuleFileNameW(nullptr,root.data(),DWORD(root.size()));
    const wchar_t suffix[]=L"\\build-probe\\TrashCan.exe";
    constexpr size_t size=sizeof(suffix)/sizeof(wchar_t)-1;
    if(length>=root.size() || length<=size || _wcsicmp(root.c_str()+length-size,suffix))return false;
    root.resize(length-size);
    const auto exe=root+L"\\TrashCanLauncher.exe";
    auto command=L"\""+exe+L"\" --report "+std::to_wstring(GetCurrentProcessId())+L" "+reportSnapshot();
    STARTUPINFOW startup{};
    startup.cb=sizeof(startup);
    PROCESS_INFORMATION process{};
    std::fflush(stderr);
    if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                       nullptr,root.c_str(),&startup,&process))return false;
    CloseHandle(process.hThread);
    reporter.process=process.hProcess;
    AllowSetForegroundWindow(process.dwProcessId);
    return true;
}
