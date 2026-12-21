struct RadioRow{string name,detail;unsigned flags;};
std::vector<RadioRow> radios;
bool searching=false,choice=false;
int mode=0;
double retry=0;
bus::Packet radio(unsigned op){
    bus::Packet p;p.u(op);p.u(mode);p.u(s.row);
    return console::rpc(bus::RadioOp,p);
}
void scanRadio(int kind){
    mode=kind;choice=false;searching=false;radios.clear();page(Page::Devices);
    try{radio(0);searching=true;retry=0;}catch(const std::exception& e){error=e.what();}
}
string radioAction(){
    if(radios.empty())return tr("Buscar","Search");
    auto f=radios[s.row].flags;
    if(mode==2)return tr("Usar esta saída","Use this output");
    if(mode==1)return f&3?tr("Gerenciar no Windows","Manage in Windows"):tr("Parear","Pair");
    if(f&1)return tr("Desconectar","Disconnect");
    return f&2?tr("Conectar","Connect"):tr("Abrir redes do Windows","Open Windows networks");
}
int radioFocus=0;
void radioInput(int dx,int dy){
    try{
        if(down(BTN_B)){
            if(choice){choice=false;return;}
            if(mode==2)scanRadio(1);else page(Page::Settings,s.category);
            return;
        }
        if(dx&&!choice&&!searching){radioFocus=wrap(radioFocus+dx,mode==1?4:3);click();return;}
        if(searching){
            if(now<retry)return;retry=now+.15;
            auto result=radio(1);if(!result.u())return;
            radios.clear();
            while(result.at<result.bytes.size()){
                RadioRow row;row.name=result.s();row.detail=result.s();row.flags=result.u();
                if(mode==2&&radios.empty())row.name=tr("Padrão do Windows","Windows default");
                radios.push_back(row);
            }
            s.row=0;searching=false;return;
        }
        if(!choice){
            if(mode==1&&radioFocus==3&&down(BTN_A)){scanRadio(2);return;}
            if(radioFocus==2&&down(BTN_A)){radio(4);return;}
            if((radioFocus==1||radios.empty())&&down(BTN_A)){scanRadio(mode);return;}
            if(radios.empty())return;
            if(dy){s.row=wrap(s.row+dy,int(radios.size()));click();}
            if(down(BTN_A)){choice=true;accept();}
        }else if(down(BTN_A)){
            choice=false;
            auto f=radios.at(s.row).flags;
            radio(2);
            if(mode==2){toast(tr("Saída selecionada","Output selected"));accept();}
            else if((mode==1&&!(f&3))||(!mode&&(f&3))){searching=true;retry=now+.3;}
            else toast(tr("Atualize a lista ao voltar","Refresh when you return"));
        }
    }catch(const std::exception& e){searching=choice=false;error=e.what();}
}
void radioDraw(){
    string name=mode==0?"Wi-Fi":mode==1?"Bluetooth":tr("Saída de áudio","Audio output");
    header(mode==0?"globe":mode==1?"game-controller":"speaker-high",name,"Windows");
    if(choice&&!radios.empty()){
        text(radios[s.row].name,320,98,size(24,28),c.ink,1,550);
        text(radioAction()+"?",320,156,size(21,25),c.detail,1,560);
        text(tr("Esta ação usa o dispositivo do PC.","This action uses the PC device."),320,203,17,c.detail);
        key(98,294,"A",tr("Confirmar","Confirm"),188);key(372,294,"B",tr("Cancelar","Cancel"),188);return;
    }
    if(searching||radios.empty()){
        text(searching?tr("Procurando…","Searching…"):tr("Nada encontrado","Nothing found"),320,136,25,c.ink);
        if(searching)pill(cfg.reduce?269:269+90*std::sin(now*3),204,102,8,4,c.accent);
        else text(tr("Confira o adaptador e as permissões do Windows.","Check adapter and Windows permissions."),320,194,size(17,20),c.detail,1,577);
    }else{
        int count=int(radios.size()),first=std::clamp(s.row-2,0,std::max(0,count-5));
        for(int i=first;i<std::min(count,first+5);i++){
            auto& r=radios[i];bool on=i==s.row;
            int y=69+43*(i-first),color=on?c.onSelected:c.ink;
            pill(27,y,583,39,14,on?c.selected:c.shade,on?1:.43);
            string status=r.flags&1?tr("Conectado","Connected"):r.flags&2?(mode?tr("Pareado","Paired"):tr("Salva","Saved")):r.flags&4?tr("Protegida","Secured"):"";
            text(r.name,42,y+6,size(18,21),color,0,mode==2?552:331);
            text(status,509,y+7,size(16,18),color,2,125);
            text(r.detail,593,y+7,size(16,18),color,2,75);
        }
    }
    if(now<noteUntil)text(note,320,280,16,c.detail);
    if(!searching){
        if(mode!=1&&radioFocus==3)radioFocus=0;
        auto action=std::vector<string>{radioAction(),tr("Buscar","Scan"),"Windows",tr("Áudio","Audio")}[radioFocus];
        key(22,315,"A",action,278);
        text("<  "+action+"  >",360,314,17,c.ink,1,230);
    }
    key(492,315,"B",tr("Voltar","Back"),127);
}
