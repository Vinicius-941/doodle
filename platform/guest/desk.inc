std::tm localTime();
string timeOfDay(const std::tm&);
string date(const std::tm&);
bool dock=false,confirm=false,full=false,ready=false,interrupted=false;
int tab=0,who=0,slot=1,op=0;
unsigned liveSize=0,slotSize=0;
std::vector<string> items;
string note;
double noteUntil=0;
string tabName(int i){
    const char* names[]={tr("Perfil","Profile"),tr("Progresso","Saves"),tr("Galeria","Gallery"),tr("Estatísticas","Statistics"),tr("Sistema","System")};
    return names[i];
}
bus::Packet request(unsigned cmd,string id=""){
    bus::Packet p;p.u(cmd);p.s(id);p.u(slot);
    auto reply=console::rpc(bus::DeskOp,p);
    if((cmd<15||cmd>19)&&cmd!=24&&cmd!=26)return reply;
    bus::Packet poll;poll.u(23);poll.s("");
    for(;;){
        clear(c.paper);image(icon("globe"),320,121,80,80);
        text(cmd==17?tr("Enviando progresso","Uploading save"):cmd==18?tr("Baixando progresso","Downloading save"):tr("Conectando ao portal","Connecting to portal"),320,190,23,c.ink);
        pill(166,251,308,8,4,c.shade);pill(cfg.reduce?273:273+104*std::sin(now*3),251,94,8,4,c.accent);
        console::present();usleep(40000);console::tick();
        auto status=console::rpc(bus::DeskOp,poll);
        if(status.u()){pressed=0;s.waitRelease=true;return status;}
    }
}
void toast(string n){note=n;noteUntil=now+2.2;}
void openTab();
#include "identity.inc"
#include "panels.inc"
int saveAction=0;
const int saveOps[]={8,9,10,13,14,17,18};
string saveLabel(){return std::vector<string>{tr("Copiar","Copy"),tr("Restaurar","Restore"),tr("Arquivar","Archive"),tr("Exportar","Export"),tr("Importar","Import"),tr("Enviar","Upload"),tr("Baixar","Download")}[saveAction-2];}
void glyph(int i,int x,int y,int ink,int bg){
    if(!i){badge(x,y,who,30);return;}
    if(i==1){
        pill(x-11,y-11,22,22,5,ink);rect(x-6,y-11,12,7,bg);rect(x+1,y-10,3,5,ink);
        pill(x-7,y,14,9,2,bg);rect(x-4,y+3,8,2,ink);
    }else if(i==2){
        pill(x-13,y-9,26,19,5,ink);pill(x-6,y-12,12,6,2,ink);
        pill(x-6,y-6,12,12,6,bg);pill(x-3,y-3,6,6,3,ink);
    }else if(i==3){
        for(int j=-1;j<=1;j++)pill(x+j*9-3,y-5-j*5,6,15+j*5,3,ink);
    }else{
        pill(x-12,y-12,24,24,12,ink);pill(x-9,y-9,18,18,9,bg);
        rect(x-1,y-5,3,11,ink);for(int j=0;j<5;j++)rect(x-j,y-6+j,2*j+2,1,ink);
    }
}
void homeTop(){
    wash(0,275,c.shade,c.paper);
    pill(-125,-265,480,480,240,cfg.contrast?c.accent:tints[people[who].tint],.27);
    pill(442,-186,370,370,185,c.accent,.16);
    pill(479,-149,296,296,148,c.paper,.56);
    badge(37,27,who,36);
    text(player(who),65,13,size(18,21),c.ink,0,133);
    text("doodle",320,6,size(26,29),c.ink);
    auto t=timeOfDay(localTime());t.erase(5,3);
    text(t,614,12,size(19,22),c.ink,2,145);
}
void homeBottom(string name,int focused,int count){
    text(name,320,237,size(24,28),c.ink,1,546);
    int n=std::min(count,9),first=std::clamp(focused-n/2,0,count-n),x=320-(n*11+11)/2;
    for(int i=0;i<n;++i){bool sel=i+first==focused;int w=sel?17:6;
        pill(x,275,w,6,3,sel?c.ink:c.detail,sel?1:.26);x+=w+5;}
    pill(16,297,608,53,25,c.shade);
    for(int i=0;i<5;i++){
        bool on=dock&&i==tab;int mid=78+121*i;
        if(on)pill(mid-58,300,116,47,22,c.selected);
        int ink=on?c.onSelected:c.ink;
        glyph(i,mid-39,323,ink,on?c.selected:c.shade);
        text(tabName(i),mid+15,311,size(16,19),ink,1,77);
    }
}
void listFiles(int cmd){
    items.clear();auto d=request(cmd);
    while(d.at<d.bytes.size())items.push_back(d.s());
}
void sizes(){
    if(items.empty())return;
    auto b=request(7,items[s.row]);liveSize=b.u();slotSize=b.u();
}
void openTab(){
    saveAction=0;editMode=0;confirm=full=false;slot=1;items.clear();note.clear();page(Page::Hub);
    if(tab==0)s.row=who;
    if(tab==1){listFiles(6);for(auto& g:library)if(std::find(items.begin(),items.end(),g.id)==items.end())items.push_back(g.id);sizes();}
    if(tab==2)listFiles(2);
    if(tab==3){
        for(auto& e:usage)if(e.second.order)items.push_back(e.first);
        std::stable_sort(items.begin(),items.end(),[](const string& a,const string& b){return usage.at(a).milliseconds>usage.at(b).milliseconds;});
    }
    if(tab==4&&!interrupted){dash.go(Page::System);dash.source=Page::Home;}
}
void dockInput(int dx,int dy){
    if(!dock){dock=true;click();return;}
    if(dy||down(BTN_B)){dock=false;click();return;}
    if(dx){tab=wrap(tab+dx,5);click();}
    if(down(BTN_A)){try{openTab();accept();}catch(const std::exception& e){error=e.what();page(Page::Home);}}
}
string actionLabel(int cmd){
    if(cmd==17)return tr("Substituir o save na nuvem?","Replace cloud save?");
    if(cmd==18)return tr("Baixar e substituir o save local?","Replace local save from cloud?");
    if(cmd==13)return tr("Exportar o progresso em uso?","Export active progress?");
    if(cmd==14)return tr("Importar sobre o progresso atual?","Replace active progress?");
    if(cmd==8)return tr("Copiar progresso para o slot?","Copy progress to this slot?");
    if(cmd==9)return tr("Substituir o progresso atual?","Replace current progress?");
    if(cmd==10)return tr("Arquivar esta cópia?","Archive this copy?");
    return tr("Instalar a atualização?","Install update?");
}
void hubInput(int dx,int dy){
    try{
        if(!tab){profileInput(dx,dy);return;}
        if(down(BTN_B)){
            if(confirm)confirm=false;else if(full)full=false;else page(Page::Home);
            return;
        }
        if(confirm){
            if(down(BTN_A)){
                confirm=false;
                if(tab==4){request(4);ready=false;full=true;}
                else {request(op,items.at(s.row));sizes();toast(tr("Progresso atualizado","Progress updated"));}
                accept();
            }
            return;
        }
        if(tab==4){
            if(dy&&interrupted){s.row=1-s.row;click();return;}
            if(down(BTN_A)){
                if(interrupted){request(5);fetch();if(s.row){tab=1;openTab();}else page(Page::Home);return;}
                ready=request(3).u();if(!ready){request(26);ready=request(3).u();}if(ready){op=4;confirm=true;}else toast(tr("Nenhuma atualização","Up to date"));
            }
            return;
        }
        if(items.empty())return;
        int step=tab==1?(saveAction==0?dx:0):dx+dy;
        if(step){s.row=wrap(s.row+step,int(items.size()));click();if(tab==1)sizes();}
        if(tab==1){
            if(dy){saveAction=wrap(saveAction+dy,9);click();}
            if(saveAction==1&&dx){slot=1+wrap(slot-1+dx,3);sizes();click();}
            if(down(BTN_A)){
                if(saveAction<2){saveAction++;return;}
                op=saveOps[saveAction-2];
                if(((op==8||op==13||op==17)&&!liveSize)||((op==9||op==10)&&!slotSize)){
                    op=0;toast(tr("Sem dados neste espaço","No data here"));return;
                }
                confirm=true;
            }
        }
        if(tab==2&&down(BTN_A))full=!full;
        if(tab==3&&down(BTN_A)&&findGame(library,items[s.row]))launch(items[s.row]);
    }catch(const std::exception& e){error=e.what();confirm=false;}
}
void hubDraw(){
    if(!tab){profileDraw();return;}
    if(tab==2&&full&&!items.empty()){clear(0x20180f);image(items[s.row],320,180,640,360);return;}
    const char* symbols[]={"game-controller","game-controller","image","clock","gear"};
    string right=items.empty()?player(who):std::to_string(s.row+1)+"   /   "+std::to_string(items.size());
    header(symbols[tab],tabName(tab),right);
    if(confirm){
        text(actionLabel(op),320,104,size(25,29),c.ink,1,580);
        text(op==13||op==14?"transfer/"+items.at(s.row)+".dsave":op==4?tr("Use somente um ZIP de origem confiável.","Only use a trusted ZIP."):tr("A versão anterior fica guardada.","The previous version is kept."),320,162,size(18,22),c.detail,1,574);
        if(op==4)text(tr("A cópia atual permanece nesta pasta.","This installation stays here."),320,198,17,c.detail);
        key(104,275,"A",tr("Confirmar","Confirm"),180);key(385,275,"B",tr("Cancelar","Cancel"),192);return;
    }
    key(488,316,"B",tr("Voltar","Back"),136);
if(tab==4){
        image("firmware/doodle.png",106,166,125,125);
        string title=interrupted?tr("Sessão interrompida","Session interrupted"):full?tr("Cópia instalada","Copy installed"):tr("Atualizações","Updates");
        text(title,192,92,size(25,29),c.ink,0,421);
        auto line=[](string v,int y){text(v,192,y,size(17,20),c.detail,0,419);};
        if(interrupted){
            line(tr("A partida anterior terminou antes de sair.","The last session ended unexpectedly."),143);
            line(tr("Confira o progresso antes de continuar.","Check your saves before continuing."),175);
            pill(188,216,398,41,16,c.selected);text(s.row?tr("Ver progresso","Open saves"):tr("Continuar","Continue"),385,224,19,c.onSelected);
        }else if(full){
            line(tr("Abra a nova pasta dentro de updates.","Open the new folder inside updates."),143);
            line(tr("O caminho está em installed.txt.","See installed.txt for the path."),175);
        }else{
            line("Doodle " DOODLE_CONSOLE "   /   OS " DOODLE_SYSTEM,132);
            line("Emulador " DOODLE_EMULATOR "    VM " DOODLE_VM,155);
            line(tr("Procure uma versão assinada online.","Check for a signed release online."),186);
            line("Doodle.zip   +   Doodle.manifest",209);
        }
        if(!full)key(32,316,"A",interrupted?s.row?tr("Abrir","Open"):tr("Continuar","Continue"):ready?tr("Instalar","Install"):tr("Procurar","Check"),177);
    }else if(items.empty()){
        image(icon(symbols[tab]),320,137,75,75);
        text(tab==2?tr("F12 captura a tela","Press F12 to capture"):tr("Jogue para começar","Play to get started"),320,213,size(23,28),c.ink);
    }else if(tab==2){
        auto file=items[s.row];pill(119,65,402,229,14,c.shade);image(file,320,179,390,219);
        text("<",65,151,36,c.detail);text(">",575,151,36,c.detail);
        key(32,316,"A",tr("Tela cheia","Full screen"),190);
    }else{
        string id=items[s.row];auto g=findGame(library,id);if(!g)g=findGame(catalog,id);
        text("<",39,72,24,c.detail);text(">",601,72,24,c.detail);
        text(g?title(*g):id,320,71,size(23,27),c.ink,1,490);
        pill(28,123,251,144,17,c.shade);
        image(g?cover(*g,!findGame(library,id)):"firmware/doodle.png",153,195,238,134);
        if(tab==1){
            text(tr("Em uso","Active"),304,128,18,c.detail,0,128);
            text(liveSize?bytes(liveSize):"—",596,128,18,c.ink,2,144);
            pill(293,165,316,42,17,saveAction==1?c.selected:c.shade);
            text("<  Slot "+std::to_string(slot)+"  >",312,172,19,c.ink,0,160);
            text(slotSize?bytes(slotSize):tr("Vazio","Empty"),590,172,18,c.ink,2,108);
            string action=saveAction<2?tr("Selecionar","Select"):saveLabel();
            pill(293,216,316,49,18,saveAction>=2?c.selected:c.shade);
            text(saveAction>=2?action:tr("Ações","Actions"),450,226,20,c.ink,1,286);
            text(std::to_string(saveAction+1)+" / 9",320,273,16,c.detail);
            key(28,316,"A",action,320);
        }else{
            auto& u=usage.at(id);uint64_t total=0;for(auto& e:usage)total+=e.second.milliseconds;
            text(duration(u.milliseconds),307,117,size(30,34),c.ink,0,298);
            pill(307,170,291,10,5,c.shade);
            if(total)pill(307,170,std::max(10.,291.*u.milliseconds/total),10,5,c.accent);
            text(std::to_string(u.sessions)+tr(" sessões   ·   Maior  "," sessions   ·   Best  ")+duration(u.longest),307,196,size(17,20),c.detail,0,298);
            text(tr("Total do perfil   ","Profile total   ")+duration(total),307,232,size(17,20),c.detail,0,298);
            if(findGame(library,id))key(32,316,"A",tr("Jogar","Play"),185);
        }
    }
    if(now<noteUntil&&!note.empty()){pill(124,261,392,43,21,c.ink);text(note,320,268,18,c.paper,1,365);}
}