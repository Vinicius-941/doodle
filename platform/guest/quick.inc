void initDesk(){
    fetch();
    if(interrupted){tab=4;openTab();}
}
bool quickMenu(){
    using namespace console;
    int selected=0;bool asleep=false,exitPrompt=false;
    c=colors();pressed=0;toastText.clear();footer.clear();
    auto send=[](int code){bus::Packet p;p.u(code);rpc(bus::QuickOp,p);};
    auto menu=[&](){
        clear(c.paper);wash(0,360,c.shade,c.paper);
        pill(-190,-170,486,486,243,c.accent,.3);
        text(tr("Em pausa","Paused"),145,40,size(27,31),c.ink,1,235);
        text(clockText(),145,82,size(18,20),c.detail,1,235);
        image("firmware/doodle.png",145,180,120,120);
        const bool showing=now<toastEnd&&!toastText.empty();
        badge(70,286,who,28);text(showing?toastText:player(who),90,276,size(18,20),c.ink,0,170);
        fill(275,32,341,288,26,c.ink,.08);pill(275,26,341,288,26,0xffffff);
        string labels[]={tr("Continuar","Resume"),tr("Capturar tela","Take screenshot"),
            string(tr("Monitor (F3)","Monitor (F3)")),tr("Suspender","Suspend"),tr("Sair do jogo","End game")};
        const char* icons[]={"game-controller","image","sliders-horizontal","moon","power"};
        for(int i=0;i<5;i++){
            int y=40+i*53+(i==4?6:0);const bool on=i==selected;
            if(i==4)fill(300,y-8,291,1,0,c.ink,.15);
            if(on)pill(290,y,311,46,18,c.selected);
            fill(300,y+9,28,28,10,on?0xffffff:c.shade,1);image(icon(icons[i]),314,y+23,19,19);
            text(labels[i],340,y+10,size(20,22),on?c.onSelected:c.ink,0,190);
            if(i==2)text(option(monitor),588,y+13,size(16,18),on?c.onSelected:c.detail,2,80);
            if(on&&i!=2)keycap(566,y+11,"A","",24);
        }
    };
    while(paused&&!closing){
        if(asleep){
            if(pressed){asleep=false;pressed=0;}
            clear(0x120e09);
            text(clockText(),320,108,47,0xffdf78);
            text(tr("Suspenso em memória","Suspended in memory"),320,183,21,0xfff2c7);
            text(tr("Mantenha o console aberto","Keep the console open"),320,222,16,0xe6c781);
            text(tr("Pressione qualquer botão","Press any button"),320,306,16,0xe6c781);
        }else if(exitPrompt){
            if(down(BTN_A)){rpc(bus::CheckpointWrite,bus::Packet{});return false;}
            if(down(BTN_B)||down(BTN_HOME))exitPrompt=false;
            menu();
            modal(tr("Sair da partida?","End the session?"),{tr("O progresso não salvo será perdido.","Unsaved progress will be lost.")},
                {{"A",tr("Sair","Quit")},{"B",tr("Voltar ao jogo","Back to game")}},"power");
        }else{
            if(down(BTN_UP)||down(BTN_DOWN)){selected=wrap(selected+(down(BTN_UP)?-1:1),5);click();}
            bool resume=down(BTN_HOME)||down(BTN_B)||(down(BTN_A)&&!selected);
            if(resume){send(0);paused=false;break;}
            if(down(BTN_A)){
                accept();
                if(selected==1){try{send(2);showToast(tr("Captura salva","Saved to gallery"));}catch(...){showToast(tr("Falha na captura","Capture failed"));}}
                if(selected==2)send(3);
                if(selected==3)asleep=true;
                if(selected==4)exitPrompt=true;
            }
            menu();
        }
        usleep(asleep?80000:16000);tick();present();
    }
    return !closing;
}