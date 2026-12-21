#pragma once
#include "input.h"
#include <cstdint>
#include <string>
#include <vector>
#include <ctime>
namespace ui {
using std::string;
struct Game {
    string id, title, description, version;
    bool installed=false;
    uint32_t bytes=0;
};
struct Config {
    bool english=false, large=false, contrast=false, reduce=false, manual=false, twelve=false;
    int vision=0, region=0, offset=0; // 0 normal 1 deutan 2 protan 3 tritan, 0 BR 1 US 2 PT 3 GB, UTC minutes
    int volume[4]={75,80,90,70}; // master, music, fx, system
    int keys[NBUTTONS]={0,1,2,3,4,5,6,7,8,9,10,11,12}; // logical -> physical slot
    int64_t correction=0; // add to UTC in manual mode
};
extern Config cfg;
extern std::vector<Game> library,catalog;
extern uint32_t storageUsed;
extern double now,dt; // monotonic seconds
extern int64_t utc; // current unadjusted Unix time
extern unsigned pressed,held; // bit 1u << BTN_*
extern string error; // show once, clear when dismissed
void clear(int rgb);
void rect(double x,double y,double w,double h,int rgb,double alpha=1);
void image(string path,double cx,double cy,double w,double h,double alpha=1); // centered, contain. firmware/doodle.png, firmware/icons/*.png, games/ID/icon.png, catalog/ID/icon.png
void text(string label,double x,double top,int size,int rgb,int align=1,int maxWidth=620,double alpha=1); // align 0 left 1 center 2 right. size TTF px
void tone(int hz,int ms);
void saveConfig(); // also update applied settings
void loadActivity(const string& suffix);
string saveActivity();
void recordPlay(const string& id,double seconds);
void launch(string id);
bool install(string id);
bool removeGame(string id);
bool quickMenu();
void initDesk();
void frame(); // guest UI renders one frame, implemented by UI agent
}
