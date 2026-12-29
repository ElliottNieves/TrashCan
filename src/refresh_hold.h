#pragma once
#include <atomic>
#include <windows.h>

// On a 120 Hz screen, one retrace of jitter can turn two regular 60 Hz
// submits into a visible 25 ms / 8 ms pair. Only request a two-refresh
// hold for the paired gameplay stream on a verified 120 Hz output.
namespace tp_refresh {
inline std::atomic<HMONITOR> pairedMonitor{nullptr};
inline bool compatible(UINT32 n,UINT32 d){
    // Do not back up the swap chain on 119.88 Hz or a slower mode.
    return d && 120ull*d<=n && 100ull*n<=12005ull*d;
}
inline bool supports(HMONITOR monitor){
    MONITORINFOEXW info{};
    info.cbSize=sizeof(info);
    if(!monitor || !GetMonitorInfoW(monitor,&info))return false;
    // Only queried on fullscreen entry. An unknown or very large
    // topology, a clone at a different rate or a changing mode opts out.
    DISPLAYCONFIG_PATH_INFO paths[16]{};
    DISPLAYCONFIG_MODE_INFO modes[48]{};
    UINT32 count=16,modeCount=48;
    if(QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS,&count,paths,&modeCount,modes,nullptr)!=ERROR_SUCCESS)return false;
    bool found=false;
    for(UINT32 i=0;i<count;i++){
        const auto &path=paths[i];
        DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
        name.header.type=DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
        name.header.size=sizeof(name);
        name.header.adapterId=path.sourceInfo.adapterId;
        name.header.id=path.sourceInfo.id;
        if(DisplayConfigGetDeviceInfo(&name.header)!=ERROR_SUCCESS)return false;
        if(lstrcmpiW(info.szDevice,name.viewGdiDeviceName))continue;
        const auto &r=path.targetInfo.refreshRate;
        if(!compatible(r.Numerator,r.Denominator) ||
           path.targetInfo.scanLineOrdering>DISPLAYCONFIG_SCANLINE_ORDERING_PROGRESSIVE)return false;
        found=true;
    }
    return found;
}
inline void fullscreen(HWND window,bool enabled){
    HMONITOR m=enabled?MonitorFromWindow(window,MONITOR_DEFAULTTONULL):nullptr;
    pairedMonitor.store(m && supports(m) ? m : nullptr,std::memory_order_release);
}
inline void changed(HWND window,UINT msg){
    if(msg!=WM_DISPLAYCHANGE && msg!=WM_WINDOWPOSCHANGED)return;
    HMONITOR m=pairedMonitor.load(std::memory_order_acquire);
    if(m && (msg==WM_DISPLAYCHANGE || m!=MonitorFromWindow(window,MONITOR_DEFAULTTONULL)))
        pairedMonitor.store(nullptr,std::memory_order_release);
}
inline UINT interval(bool gameplay,bool regular,unsigned backlog){
    return gameplay && regular && backlog<2 &&
           pairedMonitor.load(std::memory_order_acquire) ? 2u : 1u;
}
}
