void initDesk(){
    fetch();
    if(interrupted){tab=4;openTab();}
}
bool quickMenu(){
    using namespace console;
    int selected=0;bool asleep=false,exitPrompt=false;
    c=colors();pressed=0;note.clear();
    auto send=[](int code){bus::Packet p;p.u(code);rpc(bus::QuickOp,p);};
    while(paused&&!closing){
        if(asleep){
            if(pressed){asleep=false;pressed=0;}
            clear(0x120e09);
            auto tm=localTime();string clock=timeOfDay(tm);clock.erase(5,3);
            text(clock,320,108,47,0xffdf78);
            text(tr("Suspenso em memória","Suspended in memory"),320,183,21,0xfff2c7);
            text(tr("Mantenha o console aberto","Keep the console open"),320,222,16,0xe6c781);
        }else if(exitPrompt){
            if(down(BTN_A)){rpc(bus::CheckpointWrite,bus::Packet{});return false;}
            if(down(BTN_B)||down(BTN_HOME))exitPrompt=false;
            clear(c.paper);
            text(tr("Sair da partida?","End the session?"),320,102,size(30,34),c.ink);
            text(tr("O progresso não salvo será perdido.","Unsaved progress will be lost."),320,159,size(19,23),c.detail);
            key(122,251,"A",tr("Encerrar","End game"),180);key(364,251,"B",tr("Voltar","Back"),181);
        }else{
            if(down(BTN_UP)||down(BTN_DOWN))selected=wrap(selected+(down(BTN_UP)?-1:1),5);
            bool resume=down(BTN_HOME)||down(BTN_B)||(down(BTN_A)&&!selected);
            if(resume){send(0);paused=false;break;}
            if(down(BTN_A)){
                if(selected==1){try{send(2);toast(tr("Captura salva","Saved to gallery"));}catch(...){toast(tr("Falha na captura","Capture failed"));}}
                if(selected==2)send(3);
                if(selected==3)asleep=true;
                if(selected==4)exitPrompt=true;
            }
            clear(c.paper);wash(0,360,c.shade,c.paper);
            pill(-190,-170,486,486,243,c.accent,.3);
            text(tr("Em pausa","Paused"),145,51,size(28,33),c.ink,1,235);
            text(timeOfDay(localTime()),145,105,18,c.detail);
            image("firmware/doodle.png",145,198,132,132);
            text(now<noteUntil?note:player(who),145,281,18,c.ink,1,246);
            pill(275,26,341,308,26,0xffffff);
            string labels[]={tr("Continuar","Resume"),tr("Capturar tela","Take screenshot"),
                string("F3   ")+tr("Monitor","Monitor")+"   "+option(monitor),
                tr("Suspender","Suspend"),tr("Sair do jogo","End game")};
            for(int i=0;i<5;i++){
                int y=44+i*56;
                if(i==selected)pill(290,y,311,50,18,c.selected);
                text(labels[i],310,y+9,size(21,24),i==selected?c.onSelected:c.ink,0,252);
                if(i==selected)text("A",574,y+10,19,c.onSelected);
            }
        }
        usleep(asleep?80000:16000);tick();present();
    }
    return !closing;
}