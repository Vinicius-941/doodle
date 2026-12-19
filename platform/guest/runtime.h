#pragma once
#include "ui.h"
#include "bus.h"
#include "ram/game_ram.h"

namespace console {
using namespace std;
using namespace bus;
extern int channel;
extern bool debugging;
extern string requestGame;
extern Packet* screen;
extern unsigned released, pads;
extern bool monitor;
extern int freeKb;
extern string active;
Packet rpc(Request op, const Packet& payload={});
Packet query(Request op, const string& value);
void logLine(const string& s);
void listAll();
void startServices();
void present();
void runGame(const string& id);
void runDoo();
void draw(const Draw& item,const string& label={});
void tick();
double clockNow();
extern double logicMs,drawMs,pauseSeconds;
extern bool paused;
}
