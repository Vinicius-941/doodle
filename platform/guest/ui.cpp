#include "doodle_versions.h"
// Graphical shell. All navigation and calendar state live in the Linux guest.
#include "runtime.h"
#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>
#include <sstream>
#include <map>

namespace ui {
namespace {
enum class Page { Home, Store, Details, Delete, Settings, Clock, Calendar, Sound, Controls, Access, Activity, Hub, Online, Devices };
struct Usage {
    uint64_t milliseconds=0, order=0, sessions=0, longest=0;
    bool favorite=false;
};
std::map<string,Usage> usage;
uint64_t sequence=0;
bool storageView=false,favoritesOnly=false;
std::vector<string> recent;
string duration(uint64_t ms) {
    auto sec=ms/1000;
    if(sec<60) return std::to_string(sec)+" s";
    return (sec>=3600 ? std::to_string(sec/3600)+" h " : "")+std::to_string(sec/60%60)+" min";
}
void refreshActivity() {
    recent.clear();
    for(const auto& g:library) {
        auto it=usage.find(g.id);
        if(storageView){recent.push_back(g.id);continue;} if(it!=usage.end() && (favoritesOnly?it->second.favorite:it->second.order!=0))
            recent.push_back(g.id);
    }
    std::stable_sort(recent.begin(),recent.end(),[](const string& a,const string& b){
        if(storageView)return a<b;return usage.at(a).order>usage.at(b).order;
    });
}
struct State {
    Page page = Page::Home;
    bool boot = true, fromStore = false, waitRelease = false;
    double since = -1, visual = 0, repeatAt = 0, holdHome = -1;
    int home = 0, store = 0, row = 0, category = 0, repeat = -1, dateField = 0;
    std::tm edit{};
    string detailId;
} s;

struct Colors { int paper, ink, detail, accent, shade, selected, onSelected; };
Colors colors() {
    if (cfg.contrast) return {0xffffff,0x251900,0x493000,0xffd120,0xf5e8c3,0x332200,0xffffff};
    switch (cfg.vision) {
    case 1: return {0xfffdf4,0x162c55,0x234672,0xffcd36,0xffedac,0xffd952,0x142955};
    case 2: return {0xfafdff,0x163052,0x325278,0xffc349,0xdbe7f6,0xffd671,0x162e4b};
    case 3: return {0xfffdf9,0x4b2426,0x69363b,0xfa9873,0xfee5d7,0xffb299,0x421d22};
    default:return {0xfffdf6,0x382510,0x755123,0xffc321,0xffefc0,0xffd24a,0x382510};
    }
}
Colors c{};
const char* tr(const char* pt, const char* en) { return cfg.english ? en : pt; }
int size(int normal, int large) { return cfg.large ? large : normal; }
bool down(int b) { return (pressed & (1u << b)) != 0; }
int wrap(int n, int count) { return (n % count + count) % count; }
void click() { if (cfg.volume[0] && cfg.volume[3]) tone(624, 20); }
void accept() { if (cfg.volume[0] && cfg.volume[3]) tone(832, 37); }
string icon(const string& name) { return "firmware/icons/" + name + ".png"; }
string cover(const Game& g, bool shop) { return (shop ? "catalog/" : "games/") + g.id + "/icon.png"; }
string title(const Game& g) { return g.title.empty() ? g.id : g.title; }
string option(bool on) { return on ? tr("Sim","On") : tr("Não","Off"); }
const Game* findGame(const std::vector<Game>& items, const string& id) {
    for (const auto& g : items) if (g.id == id) return &g;
    return nullptr;
}
void page(Page next, int row=0) {
    s.page = next;
    s.row = row;
    s.repeat = -1;
    if (next == Page::Home || next == Page::Store)
        s.visual = next == Page::Home ? s.home : s.store;
}

// Round only the outer corners of keycaps and focus marks. Covers keep their
// native aspect ratio; all text is measured and drawn by the same renderer.
void pill(double x,double y,double w,double h,int r,int rgb,double opacity=1){
    bus::Draw d{bus::Round};d.x=x;d.y=y;d.w=w;d.h=h;d.other=r;d.color=rgb;d.alpha=opacity;console::draw(d);
}
void wash(int y,int h,int from,int to){
    bus::Draw d{bus::Gradient};d.y=y;d.w=640;d.h=h;d.color=from;d.other=to;console::draw(d);
}
void tile(int x, int y, int w, int h, int rgb, double opacity=1) {
    pill(x,y,w,h,10,rgb,opacity);
}
void key(int x, int y, string letter, string label, int width) {
    const int h = size(24,28);
    tile(x,y,h,h,c.selected);
    text(letter,x+h/2,y,size(17,20),c.onSelected,1,h-2);
    text(label,x+h+8,y-1,size(17,20),c.ink,0,width-h-8);
}
void header(const char* symbol, string name, string right={}) {
    wash(0,66,c.shade,c.paper);pill(24,11,44,44,18,0xffffff);
    image(icon(symbol),46,33,29,29);
    text(name,76,size(13,10),size(27,31),c.ink,0,right.empty()?536:292);
    if (!right.empty()) text(right,610,21,size(16,19),c.detail,2,232);
}
string bytes(uint32_t n) {
    char tmp[40];
    if (n < 1000) std::snprintf(tmp,sizeof tmp,"%u B",n);
    else if (n < 1000000) std::snprintf(tmp,sizeof tmp,"%u kB",n/1000);
    else std::snprintf(tmp,sizeof tmp,"%u%c%u MB",n/1000000,cfg.english?'.':',',n/100000%10);
    return tmp;
}
string metadata(const Game& g) {
    string version = g.version;
    if (!version.empty() && version.front()!='v' && version.front()!='V') version.insert(0,"v");
    if (g.bytes) version += (version.empty() ? "" : "   ·   ") + bytes(g.bytes);
    return version;
}
void welcome(double elapsed) {
    double t = std::clamp(elapsed / 1.05,0.,1.);
    const double grow = 1-(1-t)*(1-t)*(1-t);
    const double shrink = std::clamp((elapsed-.83)/.54,0.,1.);
    const double ease = shrink*shrink*(3-2*shrink);
    const double width = 122+130*grow-78*ease;
    image("firmware/doodle.png",320,179,width,width,1-ease);
}
int navigation() {
    for (int b : {BTN_UP,BTN_DOWN,BTN_LEFT,BTN_RIGHT}) {
        if (down(b)) { s.repeat = b; s.repeatAt = now+.43; return b; }
    }
    if (s.repeat >= 0 && (held & (1u<<s.repeat))) {
        if (now >= s.repeatAt) { s.repeatAt = now+.125; return s.repeat; }
    } else s.repeat = -1;
    return -1;
}
const char* action(const Game& g) {
    auto* installed = findGame(library,g.id);
    if (!installed) return tr("Instalar","Install");
    if (!g.version.empty() && g.version != installed->version) return tr("Atualizar","Update");
    return tr("Jogar","Play");
}
void openOrInstall(const Game& game) {
    const auto* installed = findGame(library,game.id);
    const string id = game.id; // Installation refreshes both lists.
    if (installed && (game.version.empty() || game.version == installed->version)) {
        launch(id);
        return;
    }
    if (install(id)) {
        s.home = int(library.size()) + 1;
        for (int i=0;i<int(catalog.size());++i) if (catalog[i].id==id) s.store=i;
        s.visual=s.store;
        accept();
    }
}
void lines(string,int,int,int,int);
bus::Packet request(unsigned,string);
#include "shop.inc"
void carouselInput(bool shop, int horizontal) {
    if(shop&&down(BTN_X)){enterOnline();return;}
    if (!shop && down(BTN_SELECT)) {storageView=false;
        favoritesOnly=false;
        refreshActivity();
        page(Page::Activity);
        click();
        return;
    }
    const int count = shop ? int(catalog.size()) : int(library.size())+2;
    if (shop && down(BTN_B)) { page(Page::Home); return; }
    if (!count) return;
    int& cursor = shop ? s.store : s.home;
    cursor = wrap(cursor,count);
    if (horizontal && count>1) {
        int next = cursor + horizontal;
        cursor = wrap(next,count);
        s.visual += cursor - next;
        click();
    }
    const bool isGame = shop || cursor < int(library.size());
    if (isGame && down(BTN_Y)) {
        s.detailId = (shop ? catalog : library)[cursor].id;
        s.fromStore = shop;
        page(Page::Details);
    } else if (down(BTN_A)) {
        accept();
        if (shop) openOrInstall(catalog[cursor]);
        else if (isGame) launch(library[cursor].id);
        else if (cursor == int(library.size())) page(Page::Settings,s.category);
        else page(Page::Store);
    }
}
#include "desk.inc"
void carousel(bool shop) {
    const int games = int(library.size());
    const int count = shop ? int(catalog.size()) : games+2;
    if (shop) {
        constexpr uint32_t capacity = 2048000000u;
        const uint32_t used = std::min(storageUsed,capacity);
        header("storefront",tr("Loja","Store"),bytes(capacity-used)+tr(" livres"," free"));
        pill(347,53,263,6,3,c.shade);
        if(used)pill(347,53,std::max(6.,263.*used/capacity),6,3,c.accent);
        key(401,66,"X",tr("Loja online","Online store"),214);
        pill(31,63,168,28,14,c.shade);
        text(tr("Catálogo local","Local catalog"),115,65,size(16,18),c.detail,1,152);
        if (!count) {
            image(icon("storefront"),320,178,88,88);
            text(tr("Catálogo vazio","Empty catalog"),320,235,size(24,29),c.ink);
            key(32,316,"B",tr("Voltar","Back"),200);
            return;
        }
    }
    if(!shop)homeTop();
    const int selected = wrap(shop ? s.store : s.home,count);
    if (cfg.reduce || std::abs(selected-s.visual)<.002) s.visual=selected;
    else s.visual += (selected-s.visual)*(1-std::exp(-16.*std::clamp(dt,.001,.2)));
    const int nearest = int(std::floor(s.visual+.5));
    const int focused = wrap(nearest,count);
    const int centerY = shop ? 168 : 145;
    const double distance = shop ? 230. : 251.;
    // Draw the focus last so it remains legible during a rapid reversal.
    for (int delta : {-2,2,-1,1,0}) {
        if (count == 1 && delta) continue;
        const double shift = nearest + delta - s.visual;
        if (std::abs(shift)>1.75) continue;
        const int index = wrap(nearest+delta,count);
        const int x = int(std::lround(320+shift*distance));
        double k = std::max(0.,1.-std::abs(shift));
        k = k*k*(3-2*k);
        const double alpha = (cfg.contrast?.61:.42)+(cfg.contrast?.39:.58)*k;
        const int width = int(std::lround(shop ? 132+86*k : 166+128*k));
        const int height = int(std::lround(width*.5625));
        const int l=x-width/2, t=centerY-height/2;
        pill(l-7,t-2,width+14,height+14,16,c.ink,alpha*.13);
        pill(l-8,t-8,width+16,height+16,17,c.accent,alpha*k*(dock&&!shop?.18:1));
        pill(l-5,t-5,width+10,height+10,14,0xffffff,alpha);
        if (shop || index<games) {
            const Game& g = (shop ? catalog : library)[index];
            image(cover(g,shop),x,centerY,width,height,alpha);
        } else {
            const int side=int(height*.66);pill(x-height*.43,centerY-height*.43,height*.86,height*.86,height/2,c.shade,alpha);
            image(icon(index==games?"gear":"storefront"),x,centerY,side,side,alpha);
        }
    }
    const string name = shop ? title(catalog[focused]) :
        focused<games ? title(library[focused]) : focused==games ?
        tr("Configurações","Settings") : tr("Loja","Store");
    if(shop)text(name,320,239,size(23,27),c.ink,1,565);
    else homeBottom(name,focused,count);
    if (shop) {
        const auto& g = catalog[focused];
        text(metadata(g),320,273,size(16,19),c.detail,1,570);
        key(32,316,"A",action(g),194);
        key(245,316,"Y",tr("Detalhes","Details"),200);
        key(493,316,"B",tr("Voltar","Back"),133);
    }
}

void activityInput(int dx,int dy) {
    if(down(BTN_B)) { page(Page::Home); return; }
    if(dx || down(BTN_SELECT)) {
        int view=wrap((storageView?2:favoritesOnly?1:0)+(dx?dx:1),3);storageView=view==2;favoritesOnly=view==1;
        refreshActivity();
        s.row=0;
        click();
        return;
    }
    if(recent.empty())return;
    if(dy){s.row=wrap(s.row+dy,int(recent.size()));click();}
    if(down(BTN_A)) {
        const auto& id=recent[s.row];
        for(int i=0;i<int(library.size());++i)if(library[i].id==id)s.home=i;
        page(Page::Home);
        launch(id);
    }
}
void activity() {
    header("clock",storageView?tr("Armazenamento","Storage"):favoritesOnly?tr("Favoritos","Favorites"):tr("Recentes","Recent"),
        storageView?bytes(2048000000u-std::min(2048000000u,storageUsed))+tr(" livres"," free"):tr("Tempo de jogo","Time played"));
    const int count=int(recent.size());
    if(!count)text(favoritesOnly?tr("Use Y na ficha para favoritar.","Press Y in details to add favorites."):
        tr("Abra um jogo para começar.","Launch a game to get started."),320,159,size(20,24),c.detail);
    const int first=std::clamp(s.row-2,0,std::max(0,count-5));
    for(int i=first;i<std::min(count,first+5);++i){
        const auto& id=recent[i];
        auto* g=findGame(library,id);
        if(!g)continue;
        int y=66+(i-first)*47;
        if(i==s.row)tile(28,y,584,44,c.selected);
        int color=i==s.row?c.onSelected:c.ink;
        image(cover(*g,false),71,y+22,64,36);
        text(title(*g),116,y+6,size(19,22),color,0,333);
        text(storageView?bytes(g->bytes):duration(usage.at(id).milliseconds),600,y+7,size(18,21),color,2,143);
    }
    if(count)key(32,316,"A",tr("Jogar","Play"),150);
    text("<   "+string(tr("Alternar lista","Switch list"))+"   >",320,315,size(18,21),c.ink);
    key(493,316,"B",tr("Voltar","Back"),133);
}
void lines(string value, int y, int limit, int rows, int font) {
    for (auto& ch : value) if (ch=='\n'||ch=='\r'||ch=='\t') ch=' ';
    for (int row=0;row<rows && !value.empty();++row) {
        std::size_t end=0;
        for (int n=0;n<limit && end<value.size();++n) {
            ++end;
            while (end<value.size() && (static_cast<unsigned char>(value[end]) & 0xc0)==0x80) ++end;
        }
        if (end<value.size()) {
            auto space = value.rfind(' ',end);
            if (space!=string::npos && space>0) end=space;
        }
        string line = value.substr(0,end);
        value.erase(0,end);
        while (!value.empty() && value.front()==' ') value.erase(0,1);
        if (row==rows-1 && !value.empty()) line+="…";
        text(line,320,y+row*(font+6),font,c.detail,1,562);
    }
}
void detailsInput() {
    const auto* game = findGame(s.fromStore ? catalog : library,s.detailId);
    const bool installed = findGame(library,s.detailId)!=nullptr;
    const auto back = s.fromStore ? Page::Store : Page::Home;
    if (!game) { page(back); return; }
    if (s.page==Page::Delete) {
        if (down(BTN_B)) { page(Page::Details); return; }
        if (down(BTN_A)) {
            if (removeGame(s.detailId)) {
                s.home = s.fromStore ? int(library.size())+1 : std::min(s.home,int(library.size()));
                page(back);
            } else page(Page::Details);
            return;
        }
        return;
    }
    if (down(BTN_B)) { page(back); return; }
    if (down(BTN_Y) && installed) {
        auto& item=usage[s.detailId];
        item.favorite=!item.favorite;
        saveConfig();
        accept();
        return;
    }
    if (down(BTN_X) && installed) { page(Page::Delete); return; }
    if (down(BTN_A)) {
        if (s.fromStore) openOrInstall(*game);
        else launch(s.detailId);
        return;
    }
}
void details() {
    const auto* game = findGame(s.fromStore ? catalog : library,s.detailId);
    if (!game) { page(s.fromStore ? Page::Store : Page::Home); return; }
    const bool installed = findGame(library,s.detailId)!=nullptr;
    if (s.page==Page::Delete) {
        image(cover(*game,s.fromStore),320,80,180,99);
        text(tr("Remover o jogo?","Remove this game?"),320,154,size(26,31),c.ink);
        text(title(*game),320,200,size(21,24),c.ink,1,570);
        text(tr("Seus dados salvos serão mantidos.","Your saves will be kept."),320,242,size(18,21),c.detail);
        key(119,302,"A",tr("Remover","Remove"),192);
        key(368,302,"B",tr("Cancelar","Cancel"),192);
        return;
    }
    wash(0,180,c.shade,c.paper);
    pill(-44,-140,305,305,150,c.accent,.24);
    pill(24,25,236,138,19,c.ink,.10);
    pill(24,18,236,138,19,0xffffff);
    image(cover(*game,s.fromStore),142,87,218,123);
    text(title(*game),279,35,size(26,30),c.ink,0,336);
    string info=metadata(*game);
    auto it=usage.find(game->id);
    if(it!=usage.end()&&it->second.order)
        text(string(tr("Tempo de jogo","Time played"))+"  "+duration(it->second.milliseconds),280,114,size(16,19),c.detail,0,328);
    text(info,280,82,size(17,20),c.detail,0,325);
    lines(game->description,177,size(57,48),3,size(18,21));
    if(installed) {
        bool fav=it!=usage.end()&&it->second.favorite;
        key(32,278,"Y",fav?tr("Desfavoritar","Unfavorite"):tr("Favoritar","Favorite"),219);
        text(tr("Select na tela inicial para recentes","Select on Home for recent games"),608,279,size(16,19),c.detail,2,350);
    }
    key(32,316,"A",s.fromStore ? action(*game) : tr("Jogar","Play"),194);
    if (installed) key(245,316,"X",tr("Remover","Remove"),210);
    key(493,316,"B",tr("Voltar","Back"),133);
}

std::tm localTime() {
    const auto stamp = static_cast<std::time_t>(utc+cfg.offset*60+(cfg.manual?cfg.correction:0));
    std::tm result{};
#ifdef _WIN32
    gmtime_s(&result,&stamp);
#else
    gmtime_r(&stamp,&result);
#endif
    return result;
}
string date(const std::tm& value) {
    char out[48];
    if (cfg.region==1)
        std::snprintf(out,sizeof out,"%02d/%02d/%04d",value.tm_mon+1,value.tm_mday,value.tm_year+1900);
    else std::snprintf(out,sizeof out,"%02d/%02d/%04d",value.tm_mday,value.tm_mon+1,value.tm_year+1900);
    return out;
}
string timeOfDay(const std::tm& value) {
    char out[48];
    const int hour = cfg.twelve ? (value.tm_hour+11)%12+1 : value.tm_hour;
    std::snprintf(out,sizeof out,"%02d:%02d:%02d%s",hour,value.tm_min,value.tm_sec,
                  cfg.twelve?(value.tm_hour<12?" AM":" PM"):"");
    return out;
}
string zone() {
    const int n=std::abs(cfg.offset);
    char out[32];
    std::snprintf(out,sizeof out,"UTC%c%02d:%02d",cfg.offset<0?'-':'+',n/60,n%60);
    return out;
}
int monthLength(int year,int month) {
    constexpr int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    return days[month]+(month==1 && year%4==0 && (year%100!=0 || year%400==0));
}
void editCalendar(int dx,int dy) {
    if (down(BTN_B)) { page(Page::Clock,s.dateField);return; }
    if (down(BTN_A)) {
        auto tm = s.edit;
#ifdef _WIN32
        auto stamp = _mkgmtime(&tm);
#else
        auto stamp = timegm(&tm);
#endif
        if (stamp<0) { error=tr("Data inválida","Invalid date"); return; }
        cfg.correction = int64_t(stamp)-utc-cfg.offset*60;
        cfg.manual=true;
        saveConfig();
        page(Page::Clock,s.dateField);
        return;
    }
    if (dy) { s.row=wrap(s.row+dy,6);click(); }
    if (dx) {
        auto& a=s.edit;
        if (s.row==0) a.tm_mday=1+wrap(a.tm_mday-1+dx,monthLength(a.tm_year+1900,a.tm_mon));
        if (s.row==1) a.tm_mon=wrap(a.tm_mon+dx,12);
        if (s.row==2) a.tm_year=std::clamp(a.tm_year+dx,100,199);
        if (s.row==3) a.tm_hour=wrap(a.tm_hour+dx,24);
        if (s.row==4) a.tm_min=wrap(a.tm_min+dx,60);
        if (s.row==5) a.tm_sec=wrap(a.tm_sec+dx,60);
        a.tm_mday=std::min(a.tm_mday,monthLength(a.tm_year+1900,a.tm_mon));
        click();
    }
}
const char* button(int b) {
    static const char* names[]={"A","B","X","Y","L2","R2","Start","Select","HOME"};
    if (b==BTN_UP) return tr("Cima","Up");
    if (b==BTN_DOWN) return tr("Baixo","Down");
    if (b==BTN_LEFT) return tr("Esquerda","Left");
    if (b==BTN_RIGHT) return tr("Direita","Right");
    return b>=BTN_A && b<NBUTTONS ? names[b-BTN_A] : "?";
}
void restoreKeys() {
    for (int k=0;k<NBUTTONS;++k) cfg.keys[k]=k;
    s.waitRelease=true;
    saveConfig();
    accept();
}
int rowCount() {
    switch (s.page) {
    case Page::Controls:return BTN_HOME;
    case Page::Clock:return 5;
    case Page::Calendar:return 6;
    case Page::Settings:return 8;
    default:return 4;
    }
}
#include "radios.inc"
void settingsInput(int dx,int dy) {
    if(s.page==Page::Devices){radioInput(dy);return;}
    if (s.page==Page::Calendar) { editCalendar(dx,dy);return; }
    if (down(BTN_B)) {
        if (s.page==Page::Settings) page(Page::Home);
        else page(Page::Settings,s.category);
        return;
    }
    if (dy) {
        s.row=wrap(s.row+dy,rowCount());
        if (s.page==Page::Settings) s.category=s.row;
        click();
    }
    if (s.page==Page::Controls && down(BTN_X)) { restoreKeys();return; }
    if (!dx && !down(BTN_A)) return;
    if (!dx) dx=1;
    switch (s.page) {
    case Page::Settings:
        if (s.row==0) cfg.english=!cfg.english;
        else if (s.row==1) cfg.region=wrap(cfg.region+dx,4);
        else {
            if (dx<0) return;
            const Page dest[]={Page::Clock,Page::Sound,Page::Controls,Page::Access};
            s.category=s.row;
            if(s.row>=6){scanRadio(s.row-6);return;}
            page(dest[s.row-2]);
            accept();
            return;
        }
        break;
    case Page::Sound:
        cfg.volume[s.row]=std::clamp(cfg.volume[s.row]+dx*5,0,100);
        break;
    case Page::Clock:
        if (s.row==0) cfg.manual=!cfg.manual;
        else if (s.row==1) cfg.offset=std::clamp(cfg.offset+15*dx,-720,840);
        else if (s.row==2) cfg.twelve=!cfg.twelve;
        else {
            s.edit=localTime();
            s.dateField=s.row;
            page(Page::Calendar,s.row==3 ? 0 : 3);
            accept();
            return;
        }
        break;
    case Page::Access:
        if (s.row==0) cfg.large=!cfg.large;
        if (s.row==1) cfg.contrast=!cfg.contrast;
        if (s.row==2) cfg.vision=wrap(cfg.vision+dx,4);
        if (s.row==3) cfg.reduce=!cfg.reduce;
        break;
    case Page::Controls: {
        const int physical=wrap(cfg.keys[s.row]+dx,BTN_HOME);
        for (int j=0;j<BTN_HOME;++j) if (cfg.keys[j]==physical) {
            std::swap(cfg.keys[j],cfg.keys[s.row]);break;
        }
        s.waitRelease=true;
        break;
    }
    default:return;
    }
    saveConfig();
    click();
}
struct Option {string label, value; bool opens=false;};
Option setting(int i) {
    switch (s.page) {
    case Page::Settings: {
        const char* regions[]={tr("Brasil","Brazil"),tr("Estados Unidos","United States"),"Portugal",tr("Reino Unido","United Kingdom")};
        if (i==0) return {tr("Idioma","Language"),cfg.english?"English":"Português (Brasil)"};
        if (i==1) return {tr("Região","Region"),regions[cfg.region]};
        const char* names[]={tr("Data e hora","Date and time"),tr("Áudio","Audio"),tr("Controles","Controls"),tr("Acessibilidade","Accessibility"),"Wi-Fi","Bluetooth"};
        return {names[i-2],"",true};
    }
    case Page::Clock:
        if (i==0) return {tr("Ajuste","Mode"),cfg.manual?"Manual":tr("Automático","Automatic")};
        if (i==1) return {tr("Fuso horário","Time zone"),zone()};
        if (i==2) return {tr("Formato","Time format"),cfg.twelve?"12 h":"24 h"};
        if (i==3) return {tr("Data","Date"),date(localTime()),true};
        return {tr("Hora","Time"),timeOfDay(localTime()),true};
    case Page::Calendar: {
        const char* names[]={tr("Dia","Day"),tr("Mês","Month"),tr("Ano","Year"),tr("Hora","Hour"),tr("Minuto","Minute"),tr("Segundo","Second")};
        int fields[]={s.edit.tm_mday,s.edit.tm_mon+1,s.edit.tm_year+1900,s.edit.tm_hour,s.edit.tm_min,s.edit.tm_sec};
        return {names[i],(fields[i]<10?"0":"")+std::to_string(fields[i])};
    }
    case Page::Sound: {
        const char* names[]={tr("Geral","Master"),tr("Música","Music"),tr("Efeitos","Effects"),tr("Sistema","System")};
        return {names[i],std::to_string(cfg.volume[i])+"%"};
    }
    case Page::Controls:return {button(i),button(cfg.keys[i])};
    case Page::Access: {
        const char* modes[]={tr("Padrão","Default"),tr("Deuteranopia","Deuteranopia"),tr("Protanopia","Protanopia"),tr("Tritanopia","Tritanopia")};
        if (i==0) return {tr("Texto maior","Large text"),option(cfg.large)};
        if (i==1) return {tr("Alto contraste","High contrast"),option(cfg.contrast)};
        if (i==2) return {tr("Visão de cores","Color vision"),modes[cfg.vision]};
        return {tr("Reduzir movimento","Reduce motion"),option(cfg.reduce)};
    }
    default:return {};
    }
}
void settings() {
    switch (s.page) {
    case Page::Settings:header("gear",tr("Configurações","Settings"),"Sistema " DOODLE_SYSTEM);break;
    case Page::Clock:header("clock",tr("Data e hora","Date and time"));break;
    case Page::Calendar:header("clock",tr("Ajuste manual","Set manually"),date(s.edit)+"  "+timeOfDay(s.edit));break;
    case Page::Sound:header("speaker-high",tr("Áudio","Audio"));break;
    case Page::Controls:header("game-controller",tr("Controles","Controls"),tr("Ação / botão físico","Action / physical button"));break;
    case Page::Access:header("text-aa",tr("Acessibilidade","Accessibility"));break;
    default:break;
    }
    const int count=rowCount();
    const int visible=std::min(count,size(6,5));
    const int first=std::clamp(s.row-visible/2,0,count-visible);
    const int pitch = visible==4 ? 55 : visible==5 ? 47 : 40;
    const int font=size(20,24);
    const int start=66+(240-visible*pitch)/2;
    for (int j=0;j<visible;++j) {
        const int i=first+j;
        const bool focus=i==s.row;
        const int y=start+j*pitch;
        const int top=y+(pitch-font-9)/2;
        auto item=setting(i);
        const int color=focus?c.onSelected:c.ink;
        pill(27,y,582,pitch-4,14,focus?c.selected:c.shade,focus?1:.37);
        if(s.page==Page::Settings){
            const char* symbols[]={"text-aa","globe","clock","speaker-high","game-controller","palette","globe","speaker-high"};
            pill(35,y+(pitch-4)/2-15,30,30,12,0xffffff);
            image(icon(symbols[i]),50,y+(pitch-4)/2,21,21);
        }else if(focus)pill(37,y+(pitch-17)/2,4,14,2,color);
        text(item.label,s.page==Page::Settings?76:54,top,font,color,0,253);
        if (item.opens) {
            text(">",583,top,font,color,1,22);
            if (!item.value.empty()) text(item.value,552,top,font,color,2,226);
        } else {
            if (focus) {
                text("<",346,top,font,color,1,23);
                text(">",583,top,font,color,1,23);
            }
            if (s.page==Page::Sound) {
                rect(368,y+pitch/2-4,116,6,color,.21);
                if (cfg.volume[i]) rect(368,y+pitch/2-4,1.16*cfg.volume[i],6,color);
                text(item.value,558,top,font,color,2,70);
            } else text(item.value,465,top,font,focus?color:c.detail,1,216);
        }
    }
    if (visible<count) {
        rect(616,start,3,pitch*visible-3,c.shade);
        rect(616,start+(pitch*visible-3)*first/count,3,(pitch*visible-3)*visible/count,c.ink);
    }
    if (s.page==Page::Controls) key(32,316,"X",tr("Restaurar padrões","Restore defaults"),281);
    else key(32,316,"A",s.page==Page::Calendar ? tr("Salvar","Save") :
             setting(s.row).opens ? tr("Abrir","Open") : tr("Alterar","Change"),220);
    key(470,316,"B",s.page==Page::Calendar?tr("Cancelar","Cancel"):tr("Voltar","Back"),160);
}
} // namespace

// The original v3 settings prefix remains readable by earlier firmware.
void loadActivity(const string& suffix) {
    usage.clear();sequence=0;recent.clear();favoritesOnly=false;
    if(suffix.empty())return;
    std::istringstream in(suffix);
    string tag,id;
    if(!(in>>tag)||(tag!="PLAY1"&&tag!="PLAY2"))return;
    Usage item;
    while(in>>id>>item.milliseconds>>item.order>>item.favorite){
        if(tag=="PLAY2"&&!(in>>item.sessions>>item.longest))break;
        if(id.size()>128 || item.order>1000000000000ULL || item.milliseconds>1000000000000000ULL)continue;
        sequence=std::max(sequence,item.order);
        usage[id]=item;
    }
}
string saveActivity() {
    std::ostringstream out;
    out<<"PLAY2\n";
    for(const auto& p:usage)if(p.second.order||p.second.favorite)
        out<<p.first<<' '<<p.second.milliseconds<<' '<<p.second.order<<' '<<p.second.favorite<<' '<<p.second.sessions<<' '<<p.second.longest<<'\n';
    return out.str();
}
void recordPlay(const string& id,double seconds) {
    if(id.empty()||!std::isfinite(seconds)||seconds<0)return;
    auto& item=usage[id];
    item.milliseconds+=uint64_t(seconds*1000);
    ++item.sessions;item.longest=std::max(item.longest,uint64_t(seconds*1000));
    item.order=++sequence;
    saveConfig();
}
#include "quick.inc"
void frame() {
    if (s.since<0) s.since=now;
    if (s.boot && !cfg.reduce && !pressed && now-s.since<1.37) {
        clear(colors().paper);
        wash(0,360,colors().paper,colors().shade);
        welcome(now-s.since);
        return;
    }
    s.boot=false;
    if (s.waitRelease && !held) s.waitRelease=false;
    if (!error.empty()) {
        if (down(BTN_B)||down(BTN_A)||down(BTN_HOME)) error.clear();
    } else if(s.page==Page::Online&&job){onlineInput(0,0);
    } else if (down(BTN_HOME)) {
        dock=false;s.holdHome=now;
        page(Page::Home);
    } else if (s.holdHome>=0 && (held & (1u<<BTN_HOME))) {
        if (now-s.holdHome>=2.5) { restoreKeys();s.holdHome=-1; }
    } else if (!s.waitRelease) {
        s.holdHome=-1;
        const int b=navigation();
        const int dx=(b==BTN_RIGHT)-(b==BTN_LEFT);
        const int dy=(b==BTN_DOWN)-(b==BTN_UP);
        if(s.page==Page::Online)onlineInput(dx,dy);
        else if(s.page==Page::Hub)hubInput(dx,dy);
        else if(s.page==Page::Home&&(dock||dy||down(BTN_START)))dockInput(dx,dy);
        else if (s.page==Page::Home || s.page==Page::Store) carouselInput(s.page==Page::Store,dx);
        else if (s.page==Page::Activity) activityInput(dx,dy);
        else if (s.page==Page::Details || s.page==Page::Delete) detailsInput();
        else settingsInput(dx,dy);
    }
    c=colors();
    if (!error.empty()) {
        clear(c.paper);
        image("firmware/doodle.png",320,64,93,93);
        text(tr("Atenção","Notice"),320,123,size(28,33),c.ink);
        lines(error,181,size(54,43),4,size(18,22));
        key(249,309,"A",tr("Entendi","Dismiss"),174);
        return;
    }
    clear(c.paper);
    if (s.page==Page::Home || s.page==Page::Store) carousel(s.page==Page::Store);
    else if(s.page==Page::Online)onlineDraw();
    else if(s.page==Page::Hub)hubDraw();
    else if (s.page==Page::Activity) activity();
    else if (s.page==Page::Details || s.page==Page::Delete) details();
    else if(s.page==Page::Devices)radioDraw();
    else settings();
}
} // namespace ui
