#pragma once
#include <windows.h>
#include <psapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <map>
#include <vector>
#include <fstream>
#include <string>
#include <algorithm>
#include <cstdio>
struct Load {
    PDH_HQUERY query{};
    PDH_HCOUNTER gpu{};
    HANDLE peer;
    DWORD clientPid;
    std::ofstream file;
    struct Times{Id idle=0,system=0,host=0,viewer=0;} prev;
    static Id value(FILETIME t){return (Id(t.dwHighDateTime)<<32)+t.dwLowDateTime;}
    static Id cpu(HANDLE h){
        FILETIME start{},exit{},k{},u{};
        GetProcessTimes(h,&start,&exit,&k,&u);return value(k)+value(u);
    }
    static Id ram(HANDLE h){
        PROCESS_MEMORY_COUNTERS m{sizeof(m)};
        GetProcessMemoryInfo(h,&m,sizeof m);return m.WorkingSetSize;
    }
    Times times(){
        FILETIME idle{},k{},u{};
        GetSystemTimes(&idle,&k,&u);
        return {value(idle),value(k)+value(u),cpu(GetCurrentProcess()),cpu(peer)};
    }
    Load(DWORD pid,std::string name):clientPid(pid),file(name){
        peer=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ,FALSE,pid);
        if(!peer)throw std::runtime_error("cannot sample viewer");
        file<<"us,total_cpu,host_cpu,viewer_cpu,host_rss,viewer_rss,total_used,total_gpu,host_gpu,viewer_gpu\n";
        if(!PdhOpenQueryW(nullptr,0,&query) &&
           !PdhAddEnglishCounterW(query,L"\\GPU Engine(*)\\Utilization Percentage",0,&gpu))
            PdhCollectQueryData(query);
        prev=times();
    }
    ~Load(){if(query)PdhCloseQuery(query);CloseHandle(peer);}
    void sample(){
        auto t=times();
        double scale=100./std::max<Id>(1,t.system-prev.system);
        MEMORYSTATUSEX ramInfo{sizeof(ramInfo)};GlobalMemoryStatusEx(&ramInfo);
        file<<nowUs()<<','<<100-(t.idle-prev.idle)*scale<<','<<(t.host-prev.host)*scale<<','<<(t.viewer-prev.viewer)*scale
            <<','<<ram(GetCurrentProcess())<<','<<ram(peer)<<','<<ramInfo.ullTotalPhys-ramInfo.ullAvailPhys;
        prev=t;
        double busy[3]={-1,-1,-1};
        DWORD bytes=0,n=0;
        if(gpu && !PdhCollectQueryData(query) && PdhGetFormattedCounterArrayW(gpu,PDH_FMT_DOUBLE,&bytes,&n,nullptr)==PDH_MORE_DATA){
            std::vector<char> buffer(bytes);
            auto items=reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
            if(!PdhGetFormattedCounterArrayW(gpu,PDH_FMT_DOUBLE,&bytes,&n,items)){
                std::map<std::wstring,double> engines[3];
                for(DWORD i=0;i<n;++i){
                    std::wstring name=items[i].szName;
                    auto pos=name.find(L"_luid_");
                    if(pos==std::wstring::npos || items[i].FmtValue.CStatus>1)continue;
                    auto pid=wcstoul(name.c_str()+4,nullptr,10);
                    auto key=name.substr(pos);
                    auto v=items[i].FmtValue.doubleValue;
                    engines[0][key]+=v;
                    if(pid==GetCurrentProcessId())engines[1][key]+=v;
                    if(pid==clientPid)engines[2][key]+=v;
                }
                if(!engines[0].empty())for(int j=0;j<3;++j){
                    busy[j]=0;
                    for(auto& entry:engines[j])busy[j]=std::max(busy[j],entry.second);
                }
            }
        }
        for(auto v:busy)file<<','<<v;
        file<<std::endl;
    }
};

