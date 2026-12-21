#include <wlanapi.h>
#include <bluetoothapis.h>
#include <shellapi.h>
#include <future>
struct DeviceRow{
    string name,detail;
    int flags=0;
    GUID adapter{};
    wstring profile;
    BLUETOOTH_DEVICE_INFO bt{};
};
using Rows=vector<DeviceRow>;
struct WiClient{
    HANDLE h=nullptr;
    WiClient(){DWORD version=0;if(WlanOpenHandle(2,nullptr,&version,&h))throw runtime_error("Wi-Fi indisponível");}
    ~WiClient(){if(h)WlanCloseHandle(h,nullptr);}
};
static string networkName(const DOT11_SSID& s){
    int n=min(32,int(s.uSSIDLength));string label;
    if(n>0&&MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(const char*)s.ucSSID,n,nullptr,0)>0){
        label.assign((const char*)s.ucSSID,n);for(char& ch:label)if((unsigned char)ch<32)ch='?';
    }else for(int i=0;i<n;i++){char tmp[4];snprintf(tmp,sizeof tmp,"%02X",s.ucSSID[i]);label+=tmp;}
    return label.empty()?"SSID":label;
}
static Rows wifiScan(){
    WiClient api;WLAN_INTERFACE_INFO_LIST* adapters=nullptr;
    if(WlanEnumInterfaces(api.h,nullptr,&adapters))throw runtime_error("WLAN");
    unique_ptr<WLAN_INTERFACE_INFO_LIST,decltype(&WlanFreeMemory)> owner(adapters,WlanFreeMemory);
    Rows result;bool scanning=false;
    for(DWORD i=0;i<adapters->dwNumberOfItems;i++)
        if(!WlanScan(api.h,&adapters->InterfaceInfo[i].InterfaceGuid,nullptr,nullptr,nullptr))scanning=true;
    if(scanning)Sleep(2400);
    for(DWORD i=0;i<adapters->dwNumberOfItems;i++){
        auto guid=adapters->InterfaceInfo[i].InterfaceGuid;WLAN_AVAILABLE_NETWORK_LIST* list=nullptr;
        auto rc=WlanGetAvailableNetworkList(api.h,&guid,0,nullptr,&list);
        if(rc==ERROR_ACCESS_DENIED)throw runtime_error("Permita localização no Windows / Allow location access");
        if(rc)continue;
        unique_ptr<WLAN_AVAILABLE_NETWORK_LIST,decltype(&WlanFreeMemory)> freeList(list,WlanFreeMemory);
        for(DWORD j=0;j<list->dwNumberOfItems&&result.size()<128;j++){
            auto& n=list->Network[j];DeviceRow row;row.name=networkName(n.dot11Ssid);
            row.profile=n.strProfileName;row.adapter=guid;
            row.flags=((n.dwFlags&WLAN_AVAILABLE_NETWORK_CONNECTED)?1:0)|(!row.profile.empty()?2:0)|(n.bSecurityEnabled?4:0);
            row.detail=to_string(n.wlanSignalQuality)+"%";result.push_back(row);
        }
    }
    stable_sort(result.begin(),result.end(),[](auto& a,auto& b){return (a.flags&3)>(b.flags&3);});return result;
}
static Rows bluetoothScan(){
    BLUETOOTH_DEVICE_SEARCH_PARAMS q{};q.dwSize=sizeof(q);q.fReturnAuthenticated=q.fReturnRemembered=q.fReturnUnknown=q.fReturnConnected=q.fIssueInquiry=TRUE;q.cTimeoutMultiplier=4;
    BLUETOOTH_DEVICE_INFO d{};d.dwSize=sizeof(d);Rows result;
    auto search=BluetoothFindFirstDevice(&q,&d);if(!search)return result;
    do{
        DeviceRow row;row.bt=d;row.name=fs::path(d.szName).u8string();if(row.name.empty())row.name="Bluetooth";
        row.flags=(d.fConnected?1:0)|((d.fAuthenticated||d.fRemembered)?2:0);
        char tmp[10];snprintf(tmp,sizeof tmp,"%04X",unsigned(d.Address.ullLong&65535));row.detail=tmp;result.push_back(row);
    }while(result.size()<128&&BluetoothFindNextDevice(search,&d));
    BluetoothFindDeviceClose(search);return result;
}
static void radioSettings(int kind){
    const wchar_t* target=kind==0?L"ms-availablenetworks:":kind==1?L"ms-settings:bluetooth":L"ms-settings:sound";
    if((INT_PTR)ShellExecuteW(nullptr,L"open",target,nullptr,nullptr,SW_SHOWNORMAL)<=32)throw runtime_error("Windows Settings");
}
struct Radios{
    Rows rows;future<Rows> work;int kind=-1;
    void process(Packet& a,Packet& b,LinuxAudio& audio){
        int cmd=a.u(),mode=a.u(),index=a.u();
        if(mode<0||mode>2)throw runtime_error("Radio");
        if(cmd==4){radioSettings(mode);return;}
        if(cmd==0){
            if(work.valid()){
                if(work.wait_for(chrono::milliseconds(0))!=future_status::ready)throw runtime_error("Busca em andamento");
                work= future<Rows>{};
            }
            kind=mode;rows.clear();
            if(kind==2){
                rows.push_back({"Default","",0});
                for(int i=0;i<SDL_GetNumAudioDevices(0);++i)if(auto n=SDL_GetAudioDeviceName(i,0))rows.push_back({n,"",0});
            }else work=async(launch::async,kind==0?wifiScan:bluetoothScan);
            return;
        }
        if(mode!=kind)throw runtime_error("Atualize a lista");
        if(cmd==1){
            if(work.valid()){
                if(work.wait_for(chrono::milliseconds(0))!=future_status::ready){b.u(0);return;}
                rows=work.get();
            }
            b.u(1);for(auto& r:rows){b.s(r.name);b.s(r.detail);b.u(r.flags);}return;
        }
        if(index<0||index>=int(rows.size())||work.valid())throw runtime_error("Dispositivo");
        auto row=rows[index];
        if(mode==2){audio.selectOutput(index?row.name.c_str():nullptr);return;}
        if(mode==0){
            if(!(row.flags&3)){radioSettings(0);return;}
            WiClient api;WLAN_CONNECTION_PARAMETERS opts{};opts.wlanConnectionMode=wlan_connection_mode_profile;
            opts.strProfile=row.profile.c_str();opts.dot11BssType=dot11_BSS_type_any;
            if((row.flags&1)?WlanDisconnect(api.h,&row.adapter,nullptr):WlanConnect(api.h,&row.adapter,&opts,nullptr))throw runtime_error("Falha na conexão Wi-Fi");
            work=async(launch::async,wifiScan);
        }else{
            if(row.flags&3){radioSettings(1);return;}
            work=async(launch::async,[row]()mutable{
                auto code=BluetoothAuthenticateDeviceEx(nullptr,nullptr,&row.bt,nullptr,static_cast<AUTHENTICATION_REQUIREMENTS>(BLUETOOTH_MITM_ProtectionNotRequiredBonding));
                if(code!=ERROR_SUCCESS&&code!=ERROR_NO_MORE_ITEMS&&code!=ERROR_CANCELLED)radioSettings(1);
                return bluetoothScan();
            });
        }
    }
};
