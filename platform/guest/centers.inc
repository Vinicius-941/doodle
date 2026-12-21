// 0.9.8c: HOME center, Downloads, first-start assistant and About, laid out as in the design system MVPs.
// Every screen uses the same rule: the d-pad moves focus, A does what the footer says, B goes back.

// ---------- shared row inside a white card or on cream ----------
void menuRow(int x,int y,int w,int h,const string& label,const string& ic,bool on,const string& right=""){
    const int ink=on?c.onSelected:c.ink;
    pill(x,y,w,h,14,on?c.selected:c.shade,on?1:.37);
    int tx=x+18;
    if(!ic.empty()){ fill(x+8,y+h/2-14,28,28,10,0xffffff,1); image(icon(ic),x+22,y+h/2,19,19); tx=x+46; }
    text(label,tx,y+(h-size(19,22))/2-3,size(19,22),ink,0,w-(tx-x)-(right.empty()?14:120));
    if(!right.empty()) text(right,x+w-14,y+(h-size(16,20))/2-2,size(16,20),on?ink:c.detail,2,110);
}

// ---------- HOME center ----------
int centerFocus=0;
Page downloadsBack=Page::Center;
struct CenterItem{const char* pt;const char* en;const char* ic;};
const CenterItem centerItems[]={
    {"Voltar ao início","Back to home","house"},{"Notificações","Notifications","bell"},{"Downloads","Downloads","download-simple"},
    {"Recentes e favoritos","Recent and favorites","clock"},{"Central online","Online center","globe"},
    {"Preferências","Preferences","sliders-horizontal"},{"Energia","Power","power"}};
string downloadStatus(){
    if(job==2) return tr("Instalando","Installing");
    if(job==1) return tr("Atualizando","Refreshing");
    if(dash.state==4) return tr("Sistema","System");
    return finished.empty()?"":tr("Concluídos","Done");
}
void centerInput(int dx,int dy){
    if(down(BTN_B)){ page(Page::Home); return; }
    if(dy||dx){ centerFocus=wrap(centerFocus+dy+dx,7); click(); }
    if(!down(BTN_A)) return;
    accept(); dash.source=Page::Center;
    switch(centerFocus){
    case 0: page(Page::Home); break;
    case 1: page(Page::Messages); break;
    case 2: downloadsBack=Page::Center; page(Page::Downloads); break;
    case 3: storageView=favoritesOnly=false; refreshActivity(); page(Page::Activity); break;
    case 4: dash.focus=0; page(Page::Account); break;
    case 5: dash.focus=0; page(Page::Tools); break;
    default: dash.focus=0; page(Page::Power); break;
    }
}
void centerDraw(){
    wash(0,360,c.shade,c.paper);
    fill(-190,-170,486,486,243,c.accent,.3);
    badge(54,40,who,40); text(player(who),84,27,size(20,24),c.ink,0,180);
    const auto t=localTime();
    text(clockText(),145,92,47,c.ink,1,250);
    text(date(t),145,152,size(18,20),c.detail,1,250);
    fill(40,196,210,74,18,0xffffff,1);
    fill(52,209,22,22,8,c.shade,1); image(icon("user-circle"),63,220,16,16);
    text(dash.username(),82,210,size(16,20),c.ink,0,160);
    fill(52,237,22,22,8,c.shade,1); image(icon("bell"),63,248,16,16);
    text(unread?std::to_string(unread)+(unread==1?tr(" nova"," new"):tr(" novas"," new")):tr("Sem novidades","Nothing new"),82,238,size(16,20),c.ink,0,160);
    fill(275,22,341,288,26,c.ink,.08); fill(275,16,341,288,26,0xffffff,1);
    for(int i=0;i<7;i++){
        string right;
        if(i==1&&unread) right=std::to_string(unread);
        if(i==2) right=downloadStatus();
        menuRow(287,26+i*39,317,34,tr(centerItems[i].pt,centerItems[i].en),centerItems[i].ic,i==centerFocus,right);
    }
    key(32,316,"A",tr("Abrir","Open"),160); key(480,316,"B",tr("Fechar","Close"),160);
}

// ---------- Downloads ----------
int downloadFocus=0;
void downloadsInput(int dx,int dy){
    if(down(BTN_B)){ page(downloadsBack,downloadsBack==Page::Settings?s.category:0); return; }
    if(dy){ downloadFocus=wrap(downloadFocus+dy,2); click(); }
    if(!down(BTN_A)) return;
    accept();
    if(downloadFocus==0){ if(job) page(Page::Online); else enterOnline(); }
    else { dash.source=Page::Downloads; dash.focus=0; page(Page::System); }
}
void downloadsDraw(){
    header("download-simple","Downloads",bytes(2048000000u-std::min(storageUsed,2048000000u))+tr(" livres"," free"));
    struct Job{string title,status,ic;int kind;};
    std::vector<Job> rows;
    rows.push_back(job==2?Job{installing.empty()?tr("Jogo da loja","Store game"):installing,tr("Baixando e instalando","Downloading and installing"),"storefront",1}:
        job==1?Job{tr("Catálogo da loja","Store catalog"),tr("Atualizando a lista de jogos","Refreshing the game list"),"storefront",1}:
        Job{tr("Loja","Store"),tr("Nenhum jogo baixando agora","No game downloading now"),"storefront",0});
    const int st=dash.state;
    rows.push_back({string("Doodle ")+(st==3||st==4||st==7?dash.version:DOODLE_CONSOLE),
        st==4?tr("Baixando atualização do sistema","Downloading system update"):st==3?tr("Atualização disponível","Update available"):
        st==7?tr("Pronta para instalar","Ready to install"):st==1?tr("Verificando…","Checking…"):tr("Sistema atualizado","System up to date"),"gear",st==4||st==1?1:st==3?2:0});
    for(int i=0;i<2;i++){
        const int y=76+i*68; const bool on=i==downloadFocus; const int ink=on?c.onSelected:c.ink;
        pill(28,y,584,62,16,on?c.selected:c.shade,on?1:.37);
        fill(40,y+11,40,40,14,0xffffff,1); image(icon(rows[i].ic),60,y+31,26,26);
        text(rows[i].title,96,y+9,size(18,20),ink,0,320);
        text(rows[i].status,96,y+35,size(16,18),ink,0,320);
        if(rows[i].kind==1){ fill(430,y+29,112,8,4,ink,.18); const double t=cfg.reduce?.5:(std::sin(now*3)+1)/2; fill(430+76*t,y+29,36,8,4,ink,1); }
        if(rows[i].kind==2) text("!",590,y+18,size(22,24),ink,1);
    }
    text(tr("Concluídos","Completed"),28,218,size(16,20),c.detail,0);
    if(finished.empty()) text(tr("Nada por enquanto.","Nothing yet."),28,244,size(17,20),c.detail,0);
    for(int i=0;i<std::min(2,int(finished.size()));i++) text("•  "+finished[i],28,242+i*26,size(17,20),c.ink,0,580);
    text(tr("Os downloads continuam enquanto você joga.","Downloads keep going while you play."),612,218,size(16,20),c.detail,2,360);
    key(32,316,"A",downloadFocus?tr("Abrir Sistema","Open System"):job?tr("Ver na loja","View in store"):tr("Abrir loja","Open store"),240);
    key(480,316,"B",tr("Voltar","Back"),160);
}

// ---------- first-start assistant ----------
int wizStep=0,wizFocus=0;
bool wizNamed=false;
const int wizSteps=6;
std::vector<string> wizRows(){
    switch(wizStep){
    case 0: return {"Português (Brasil)","English"};
    case 1: return {tr("Brasil","Brazil"),tr("Estados Unidos","United States"),"Portugal",tr("Reino Unido","United Kingdom")};
    case 2: if(people[0].exists||wizNamed) return {string(tr("Perfil   •   ","Profile   •   "))+player(0),tr("Continuar","Continue")};
            return {tr("Criar meu perfil","Create my profile"),tr("Pular","Skip")};
    case 3: return {string(tr("Texto maior   •   ","Large text   •   "))+option(cfg.large),string(tr("Alto contraste   •   ","High contrast   •   "))+option(cfg.contrast),
            string(tr("Reduzir movimento   •   ","Reduce motion   •   "))+option(cfg.reduce),tr("Continuar","Continue")};
    case 4: return dash.linked?std::vector<string>{string(tr("Conectado   •   ","Signed in   •   "))+dash.username(),tr("Continuar","Continue")}:
            std::vector<string>{tr("Entrar na conta Doodle","Sign in to Doodle"),tr("Criar conta","Create account"),tr("Agora não","Not now")};
    default: return {tr("Começar a jogar","Start playing")};
    }
}
void wizStart(){ wizStep=wizFocus=0; wizNamed=false; try{fetch();}catch(...){} page(Page::Wizard); s.waitRelease=true; }
void wizNext(){ wizStep++; wizFocus=0; if(wizStep>=wizSteps){ dash.read(18); page(Page::Home); notify("sparkle",tr("Tudo pronto. Bom jogo!","All set. Have fun!")); } }
void wizardInput(int dx,int dy){
    auto rows=wizRows();
    if(down(BTN_B)){ if(wizStep){ wizStep--; wizFocus=0; } return; }
    if(dy||dx){ wizFocus=wrap(wizFocus+dy+dx,int(rows.size())); click(); }
    if(!down(BTN_A)) return;
    accept();
    const int n=wizFocus;
    switch(wizStep){
    case 0: cfg.english=n==1; saveConfig(); wizNext(); break;
    case 1: cfg.region=n; cfg.offset=std::vector<int>{-180,-300,0,0}[n]; saveConfig(); wizNext(); break;
    case 2:
        if(n==0&&!people[0].exists&&!wizNamed){
            kb.glyph="text-aa";
            kb.open(tr("Nome do perfil","Profile name"),"",12,[](const string& v){
                string t=v; while(!t.empty()&&t.back()==' ')t.pop_back(); t.erase(0,t.find_first_not_of(' '));
                if(t.empty()) return;
                bus::Packet p; p.u(12); p.s("00"+t); p.u(0); console::rpc(bus::DeskOp,p);
                try{ fetch(); }catch(...){}
                wizNamed=true; wizFocus=1;
            },false,true);
        }else wizNext();
        break;
    case 3:
        if(n==0) cfg.large=!cfg.large; else if(n==1) cfg.contrast=!cfg.contrast; else if(n==2) cfg.reduce=!cfg.reduce; else { wizNext(); break; }
        saveConfig(); break;
    case 4:
        if(!dash.linked&&n<2){ dash.read(n==0?11:12); break; }
        wizNext(); break;
    default: wizNext(); break;
    }
}
void wizardDraw(){
    wash(0,360,c.shade,c.paper);
    fill(-130,-160,400,400,200,c.accent,.22);
    image("firmware/doodle.png",112,160,140,140);
    text(string(tr("Passo ","Step "))+std::to_string(wizStep+1)+tr(" de "," of ")+std::to_string(wizSteps),240,56,size(16,20),c.detail,0);
    for(int i=0;i<wizSteps;i++) fill(240+i*30,82,24,6,3,i==wizStep?c.ink:c.detail,i==wizStep?1:.26);
    static const char* titles[][4]={{"Olá! Em que idioma","vamos jogar?","Hi! Which language","shall we use?"},{"Onde você está?","","Where are you?",""},
        {"Quem vai jogar?","Crie seu perfil.","Who's playing?","Create your profile."},{"Conforto visual","","Comfort settings",""},
        {"Conecte sua conta","","Connect your account",""},{"Tudo pronto!","","All set!",""}};
    const char* const* tl=titles[wizStep];
    text(cfg.english?tl[2]:tl[0],240,102,size(27,30),c.ink,0,380);
    const string second=cfg.english?tl[3]:tl[1];
    if(!second.empty()) text(second,240,136,size(27,30),c.ink,0,380);
    if(wizStep==4) text(tr("Uma conta para todos os perfis. O cadastro abre no navegador.","One account for every profile. Sign-up opens in the browser."),240,140,size(16,20),c.detail,0,380);
    if(wizStep==5) text(tr("Aperte HOME a qualquer momento para a central.","Press HOME any time for the center."),240,140,size(16,20),c.detail,0,380);
    auto rows=wizRows(); const int n=int(rows.size()), pitch=n<=2?50:n==3?44:40, y0=306-n*pitch;
    for(int i=0;i<n;i++) menuRow(240,y0+i*pitch,370,pitch-6,rows[i],"",i==wizFocus);
    key(32,316,"A",wizStep==3&&wizFocus<3?tr("Alterar","Change"):tr("Continuar","Continue"),200);
    if(wizStep) key(480,316,"B",tr("Voltar","Back"),160);
}

// ---------- About the console: every version in one place ----------
void aboutInput(){ if(down(BTN_B)||down(BTN_A)) page(Page::System); }
void aboutDraw(){
    header("info",tr("Sobre o console","About this console"),"versions.json");
    image("firmware/doodle.png",112,150,130,130);
    text("Doodle " DOODLE_CONSOLE,112,230,size(20,24),c.ink,1,200);
    text("Windows x64",112,260,size(16,20),c.detail,1,200);
    const std::pair<const char*,string> v[]={{tr("Sistema","System"),DOODLE_SYSTEM},{tr("Emulador","Emulator"),DOODLE_EMULATOR},{"SDK",DOODLE_SDK},
        {tr("Linguagem Doo","Doo language"),DOODLE_DOO},{tr("VM e compilador","VM and compiler"),DOODLE_VM},{"API online",DOODLE_API},
        {tr("Memória","Memory"),"32 + 32 MiB"},{tr("Tela","Display"),"640 × 360"}};
    for(int i=0;i<8;i++){
        const int y=76+i*28;
        if(i%2==0) fill(232,y-3,380,27,10,c.shade,.55);
        text(v[i].first,248,y+1,size(16,20),c.detail,0,200); text(v[i].second,598,y,size(17,20),c.ink,2,160);
    }
    key(480,316,"B",tr("Voltar","Back"),160);
}
