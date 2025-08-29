#include <windows.h>
#include <iostream>
#include <vector>
#include <string>
#include <algorithm>
#include <cctype>

using namespace std;

struct ModeInfo {
    int width{};
    int height{};
    int freq{};
    int bits{};
};

static void toLower(string &s){
    transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return (char)tolower(c); });
}

static void printUsage(){
    cout << "rr-switcher - change (only) the display refresh rate" << endl;
    cout << "Usage:" << endl;
    cout << "  rr-switcher <rate>            Set refresh rate on primary display" << endl;
    cout << "  rr-switcher <rate> --display N  Set refresh rate on display N (1-based)" << endl;
    cout << "  rr-switcher --list              List modes (all displays)" << endl;
    cout << "  rr-switcher --list --display N  List modes for display N" << endl;
    cout << "  rr-switcher --help              Show help" << endl;
    cout << "Options:" << endl;
    cout << "  --permanent  Persist change (updates registry)" << endl;
}

static vector<string> splitCmd(int argc, char** argv){
    vector<string> out; out.reserve(argc);
    for(int i=0;i<argc;++i) out.emplace_back(argv[i]);
    return out;
}

static bool enumerateDisplayDevices(vector<DISPLAY_DEVICE>& devices){
    devices.clear();
    for(DWORD i=0;;++i){
        DISPLAY_DEVICE dd{}; dd.cb = sizeof(dd);
        if(!EnumDisplayDevices(nullptr, i, &dd, 0)) break;
        if(!(dd.StateFlags & DISPLAY_DEVICE_ACTIVE)) continue;
        devices.push_back(dd);
    }
    return !devices.empty();
}

static bool listModes(const DISPLAY_DEVICE& dd){
    cout << dd.DeviceName << " : " << dd.DeviceString << endl;
    DEVMODE dm{}; dm.dmSize = sizeof(dm);
    int i=0;
    vector<ModeInfo> modes;
    while(EnumDisplaySettingsEx(dd.DeviceName, i, &dm, 0)){
        ModeInfo mi { (int)dm.dmPelsWidth, (int)dm.dmPelsHeight, (int)dm.dmDisplayFrequency, (int)dm.dmBitsPerPel };
        modes.push_back(mi);
        ++i;
    }
    sort(modes.begin(), modes.end(), [](const ModeInfo&a, const ModeInfo&b){
        if(a.width!=b.width) return a.width<b.width;
        if(a.height!=b.height) return a.height<b.height;
        if(a.bits!=b.bits) return a.bits<b.bits;
        return a.freq<b.freq;
    });
    modes.erase(unique(modes.begin(), modes.end(), [](const ModeInfo&a, const ModeInfo&b){
        return a.width==b.width && a.height==b.height && a.bits==b.bits && a.freq==b.freq; }), modes.end());

    cout << "  Width  Height  BPP  Hz" << endl;
    for(auto &m: modes){
        cout << "  " << m.width << "\t" << m.height << "\t" << m.bits << "\t" << m.freq << endl;
    }
    return true;
}

static bool setRefreshRate(const DISPLAY_DEVICE& dd, int desiredHz, bool permanent){
    // Get current settings
    DEVMODE current{}; current.dmSize = sizeof(current);
    if(!EnumDisplaySettingsEx(dd.DeviceName, ENUM_CURRENT_SETTINGS, &current, 0)){
        cerr << "Failed to get current settings" << endl;
        return false;
    }
    if(current.dmDisplayFrequency == (DWORD)desiredHz){
        cout << "Already at " << desiredHz << " Hz" << endl;
        return true;
    }

    // Verify desired frequency exists for current resolution/bit depth
    bool supported = false;
    DEVMODE dm{}; dm.dmSize = sizeof(dm);
    for(int i=0; EnumDisplaySettingsEx(dd.DeviceName, i, &dm, 0); ++i){
        if((int)dm.dmPelsWidth == (int)current.dmPelsWidth &&
           (int)dm.dmPelsHeight == (int)current.dmPelsHeight &&
           (int)dm.dmBitsPerPel == (int)current.dmBitsPerPel &&
           (int)dm.dmDisplayFrequency == desiredHz){
            supported = true; break;
        }
    }
    if(!supported){
        cerr << "Requested refresh rate " << desiredHz << " Hz not available for current mode." << endl;
        return false;
    }

    DEVMODE newMode = current;
    newMode.dmFields |= DM_DISPLAYFREQUENCY;
    newMode.dmDisplayFrequency = desiredHz;

    DWORD flags = permanent ? CDS_UPDATEREGISTRY : 0;
    LONG res = ChangeDisplaySettingsEx(dd.DeviceName, &newMode, nullptr, flags, nullptr);
    if(res == DISP_CHANGE_SUCCESSFUL){
        cout << "Changed refresh rate to " << desiredHz << " Hz" << (permanent?" (permanent)":" (temporary)") << endl;
        return true;
    }
    cerr << "ChangeDisplaySettingsEx failed: " << res << endl;
    switch(res){
        case DISP_CHANGE_BADMODE: cerr << "Mode not supported." << endl; break;
        case DISP_CHANGE_RESTART: cerr << "System restart required." << endl; break;
        default: break;
    }
    return false;
}

int main(int argc, char** argv){
    auto args = splitCmd(argc, argv);
    if(args.size() <= 1){
        printUsage();
        return 1;
    }
    bool list = false;
    bool permanent = false;
    int displayIndex = 1; // 1-based
    int desiredHz = -1;

    for(size_t i=1;i<args.size();++i){
        string a = args[i];
        toLower(a);
        if(a == "--help" || a == "-h" || a=="/h" || a=="/help"){
            printUsage();
            return 0;
        } else if(a == "--list" || a=="/list") {
            list = true;
        } else if(a == "--permanent" || a=="/permanent") {
            permanent = true;
        } else if(a == "--display" || a=="/display") {
            if(i+1 >= args.size()){ cerr << "Missing display index" << endl; return 2; }
            displayIndex = stoi(args[++i]);
            if(displayIndex <= 0){ cerr << "Display index must be >= 1" << endl; return 2; }
        } else if(a.rfind("-r=",0)==0 || a.rfind("/r=",0)==0){
            desiredHz = stoi(args[i].substr(3));
        } else if(a.find_first_not_of("0123456789") == string::npos){
            // plain number -> frequency
            desiredHz = stoi(a);
        } else {
            cerr << "Unknown argument: " << args[i] << endl;
            return 2;
        }
    }

    vector<DISPLAY_DEVICE> devices;
    if(!enumerateDisplayDevices(devices)){
        cerr << "No active displays found." << endl;
        return 3;
    }
    if(displayIndex > (int)devices.size()){
        cerr << "Display index out of range. Found " << devices.size() << endl;
        return 4;
    }
    const DISPLAY_DEVICE & target = devices[displayIndex-1];

    if(list){
        if(desiredHz != -1) cerr << "Warning: frequency argument ignored in list mode" << endl;
        if(args.end() != find_if(args.begin(), args.end(), [](const string& s){ return s=="--display" || s=="/display"; })){
            // listing only target
            listModes(target);
        } else {
            // list all
            for(auto &dd: devices) listModes(dd);
        }
        return 0;
    }

    if(desiredHz <= 0){
        cerr << "No refresh rate specified." << endl;
        printUsage();
        return 5;
    }

    if(!setRefreshRate(target, desiredHz, permanent)) return 6;
    return 0;
}
