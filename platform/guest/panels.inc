// Firmware-only panels. Navigation always moves focus before committing an action.
struct Dashboard {
    int state=0,scheduled=0,modal=0,focus=0;
    bool automatic=false,offer=false,browser=false,quiet=false,dev=false,dim=false,setup=false,sync=false,linked=false;
    double next=0;
    string version,checked,account;
    Page source=Page::Home;
    void read(int action=0){
        bus::Packet req;req.u(action);
        auto p=console::rpc(bus::SystemOp,req);
        state=p.u();version=p.s();checked=p.s();automatic=p.u();offer=p.u();scheduled=p.u();
        browser=p.u();quiet=p.u();dev=p.u();dim=p.u();setup=p.u();muteUI=p.u();sync=p.u();
        account=p.s();linked=p.u();next=now+.5;
    }
    string username()const{
        if(!linked)return tr("Sem conta","Signed out");
        if(account=="!expired")return tr("Entre novamente","Sign in again");
        if(account=="!offline")return "Offline";
        return account.empty()?tr("Conectando…","Connecting…"):account.substr(0,account.find('|'));
    }
    void go(Page target){
        source=s.page;modal=focus=0;dock=false;page(target);
    }
    void back(){modal=focus=0;page(source,source==Page::Settings?s.category:0);}
    void choose(int n){modal=n;focus=0;accept();}
    bool panel(){
        return s.page==Page::Account||s.page==Page::System||s.page==Page::Power||s.page==Page::Tools||s.page==Page::Browser;
    }
    void update(){
        if(now>=next){
            bool wasBrowser=browser,wasLinked=linked;int before=state;
            read();
            if(state==3&&before!=3)notify("arrows-clockwise",string(tr("Atualização disponível: ","Update available: "))+version);
            if(linked&&!wasLinked&&before)notify("user-circle",tr("Conta conectada","Account connected"));
            if(wasBrowser&&!browser){read(21);s.waitRelease=true;}
            if(state==3&&(offer||before==1)&&!scheduled&&(s.page==Page::System||s.page==Page::Home)){
                if(s.page!=Page::System)go(Page::System);
                read(8);choose(1);
            }
            if(!quiet&&before==1&&(state==2||state==3))accept();
        }
    }
    std::vector<string> rows(){
        if(modal==1)return {tr("Atualizar agora","Update now"),tr("Agendar atualização","Schedule update"),tr("Mais tarde","Later")};
        if(modal==2)return {tr("Ao reiniciar","Next launch"),tr("Daqui a 1 hora","In one hour"),tr("Daqui a 24 horas","In 24 hours")};
        if(modal==3)return {tr("Manter conta","Stay signed in"),tr("Sair da conta","Sign out")};
        if(modal==4)return {tr("Confirmar vínculo","Confirm link"),tr("Cancelar","Cancel")};
        if(modal==5)return {tr("Continuar","Continue"),tr("Fechar Doodle","Close Doodle")};
        switch(s.page){
        case Page::Wizard:return {tr("Idioma   •   Português","Language   •   English"),string(tr("Região","Region"))+"   •   "+std::vector<string>{"BR","US","PT","GB"}[cfg.region],tr("Entrar ou criar conta","Sign in or register"),tr("Continuar","Continue")};
        case Page::Account:if(linked)return {tr("Minha conta e segurança","My account and security"),tr("Amigos, conquistas e avisos","Friends, achievements and notices"),string(tr("Sincronizar saves   •   ","Sync saves   •   "))+option(sync),tr("Atualizar conexão","Refresh connection"),tr("Sair da conta","Sign out")};
            return {tr("Entrar","Sign in"),tr("Criar conta","Create account"),tr("Usar código de vínculo","Use link code"),tr("Recuperar senha","Recover password")};
        case Page::System:return {tr("Verificar atualizações","Check for updates"),string(tr("Verificar ao iniciar   •   ","Check at startup   •   "))+option(automatic),scheduled?tr("Cancelar agendamento","Cancel schedule"):tr("Sobre o console","About this console")};
        case Page::Power:return {tr("Voltar ao menu","Return home"),tr("Fechar Doodle","Close Doodle")};
        case Page::Browser:return {tr("Abrir navegador","Open browser"),tr("Conta Doodle","Doodle Account")};
        case Page::Downloads:return {job?tr("Acompanhar na Loja","View in Store"):tr("Abrir Loja","Open Store"),tr("Atualizações do sistema","System updates")};
        case Page::Tools:return {string(tr("Reduzir brilho   •   ","Dim display   •   "))+option(dim),string(tr("Não perturbe   •   ","Do not disturb   •   "))+option(quiet),string(tr("Sons dos menus   •   ","Menu audio   •   "))+option(!muteUI),string(tr("Monitor nos jogos   •   ","Game monitor   •   "))+option(dev)};
        default:return {tr("Continuar","Resume"),tr("Recentes e favoritos","Recent and favorite games"),tr("Central online","Online center"),"Downloads",tr("Preferências","Preferences"),tr("Energia","Power")};
        }
    }
    void input(int dx,int dy){
        if(browser)return;
        auto choices=rows();if(focus>=int(choices.size()))focus=0;
        if(down(BTN_B)){
            if(modal){modal=modal==2?1:0;focus=0;return;}
            if(s.page==Page::Wizard){read(18);page(Page::Home);return;}
            back();return;
        }
        if(dx||dy){focus=wrap(focus+dx+dy,choices.size());click();}
        if(!down(BTN_A))return;
        int n=focus;
        if(modal==1){if(n==0){read(2);choose(0);}else choose(n==1?2:0);return;}
        if(modal==2){read(3+n);choose(0);return;}
        if(modal==3){if(n){request(19);read();}choose(0);return;}
        if(modal==4){if(!n){request(16);read();}choose(0);return;}
        if(modal==5){if(n)read(9);choose(0);return;}
        switch(s.page){
        case Page::Wizard:
            if(n==0)cfg.english=!cfg.english;
            if(n==1)cfg.region=wrap(cfg.region+1,4);
            if(n==2)read(11);
            if(n==3){read(18);page(Page::Home);}
            saveConfig();break;
        case Page::Account:
            if(linked){
                if(n==0)read(13);
                if(n==1){openOnline();tab=0;page(Page::Hub,who);}
                if(n==2)read(20);
                if(n==3)read(21);
                if(n==4)choose(3);
            }else{
                if(n==2){pairCode=request(15).s();choose(4);}
                else read(n==3?14:11+n);
            }break;
        case Page::System:
            if(n==0){if(state==3||state==8){if(state==8)read(7);choose(1);}else if(state!=1&&state!=4)read(1);}
            if(n==1)read(6);
            if(n==2){if(scheduled)read(7);else{page(Page::About);return;}}
            break;
        case Page::Tools:read(std::vector<int>{17,15,19,16}[n]);break;
        case Page::Center:
            if(n==0)back();
            if(n==1){storageView=favoritesOnly=false;refreshActivity();page(Page::Activity);}
            if(n==2){source=Page::Home;focus=0;page(Page::Account);}
            if(n>2){source=Page::Home;focus=0;page(n==3?Page::Downloads:n==4?Page::Tools:Page::Power);}
            break;
        case Page::Power:if(n)choose(5);else page(Page::Home);break;
        case Page::Browser:if(n){focus=0;page(Page::Account);}else read(10);break;
        case Page::Downloads:if(n){focus=0;page(Page::System);}else if(job)page(Page::Online);else enterOnline();break;
        default:break;
        }
        accept();
    }
    bool info=false,nested=false;
    void draw(){
        if(modal&&!nested){
            // Design system: the page stays visible under the scrim while a sheet asks the question.
            const int m=modal,f=focus;modal=0;focus=-1;nested=true;ringOff=true;
            draw();
            nested=false;ringOff=false;modal=m;focus=f;footer.clear();
        }
        auto options=rows();
        bool sys=s.page==Page::System,acc=s.page==Page::Account;
        string name=sys?tr("Sistema","System"):acc?tr("Conta Doodle","Doodle Account"):s.page==Page::Wizard?tr("Boas-vindas","Welcome"):s.page==Page::Browser?tr("Navegador","Browser"):s.page==Page::Power?tr("Energia","Power"):s.page==Page::Downloads?"Downloads":s.page==Page::Tools?tr("Preferências","Preferences"):tr("Acesso rápido","Quick access");
        header(sys?"gear":acc?"user-circle":s.page==Page::Browser?"globe":s.page==Page::Power?"power":s.page==Page::Tools?"sliders-horizontal":"game-controller",name,sys?DOODLE_CONSOLE:username());
        string detail;
        if(sys){
            detail=state==1?tr("Verificando…","Checking…"):state==4?tr("Baixando atualização…","Downloading update…"):
            state==7?tr("Reiniciando…","Restarting…"):state==5?tr("Sem conexão. Tente novamente.","Offline. Try again."):
            state==6?tr("Falha na instalação. Tente novamente.","Install failed. Try again."):
            scheduled==1?tr("Agendada para o próximo início","Scheduled for next launch"):scheduled?tr("Atualização agendada","Update scheduled"):
            state==3?string(tr("Disponível   ","Available   "))+version:state==2?tr("Sistema atualizado","Up to date"):tr("Atualizações do sistema","System updates");
            if(info)detail="OS " DOODLE_SYSTEM "    VM " DOODLE_VM "    SDK " DOODLE_SDK;
        }else if(acc){
            detail=linked?username():tr("Uma conta para todos os perfis","One account for all profiles");
            if(linked&&account.find('|')!=string::npos){auto d=account.substr(account.find('|')+1);std::replace(d.begin(),d.end(),'|',' ');detail+="   "+d;}
        }else if(s.page==Page::Downloads)detail=job?tr("Transferência em andamento","Transfer in progress"):tr("Sem transferências","Nothing downloading");
        if(modal==4)detail=pairCode;
        if(modal==1)detail=tr("Nova versão   •   ","New release   •   ")+version;
        if(modal==2)detail=tr("Quando atualizar?","When to update?");
        if(modal==3)detail=tr("Desconectar todos os perfis?","Sign out all profiles?");
        if(modal==5)detail=tr("Fechar o console?","Close console?");
        if(modal){
            scrim();fill(96,62,448,236,26,c.ink,.12);fill(96,56,448,236,26,c.paper,1);
            text(detail,320,74,size(24,28),c.ink,1,400);
            if(modal==4)text(tr("Use Vincular console no portal","Open Link console on the website"),320,110,size(16,20),c.detail,1,400);
        }else if(!detail.empty()){
            text(detail,320,76,size(22,25),c.ink,1,562);
            if(sys)text(checked.empty()?tr("Sem verificação recente","Not checked yet"):tr("Última verificação   ","Last check   ")+checked,320,112,17,c.detail);
        }
        int n=int(options.size()),pitch=n>5?38:n>4?39:n==4?50:46;
        int y=modal?(n==2?160:128):sys?150:detail.empty()?63+(235-pitch*n)/2:110+(194-pitch*n)/2;
        for(int i=0;i<n;i++){
            bool on=focus==i;int x=modal?116:43;
            pill(x,y,640-2*x,pitch-4,15,on?c.selected:c.shade,on?1:modal?.6:.69);
            text(options[i],320,y+(pitch-4-size(19,22))/2-3,size(19,22),on?c.onSelected:c.ink,1,607-2*x);
            y+=pitch;
        }
        string action=tr("Selecionar","Select");
        if(focus>=0&&focus<n){
            if(modal||acc||s.page==Page::Browser||s.page==Page::Power)action=options[focus];
            if(sys&&!modal)action=!focus?tr("Verificar","Check"):focus==1?tr("Alterar","Change"):scheduled?tr("Cancelar","Cancel"):tr("Abrir","Open");
            if(sys&&!modal&&!focus&&(state==3||state==8))action=tr("Atualizar","Update");
            if(s.page==Page::Tools||(acc&&!modal&&linked&&focus==2))action=tr("Alterar","Change");
        }
        key(27,315,"A",action,386);key(454,315,"B",modal?tr("Cancelar","Cancel"):tr("Voltar","Back"),164);
    }
} dash;
