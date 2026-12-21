struct Identity{string name;int face=0,tint=0;bool exists=false;};
Identity people[8],draft;
int editMode=0,field=0,letter=0,alphabet=0;
int tints[]={0xffd234,0xffb568,0xbfc4ff,0x94dfc6,0xfdaebc,0x9cdbff,0xdee991,0xdeb5f4};
string player(int n){
    const char* names[]={tr("Sol","Sun"),tr("Mel","Honey"),tr("Lua","Moon"),tr("Pingo","Pip"),"5","6","7","8"};
    return people[n].name.empty()?names[n]:people[n].name;
}
void fetch(){
    auto data=request(0);who=data.u();interrupted=data.u();
    auto ids=request(11);
    for(int i=0;i<8;i++){
        auto item=ids.s();auto& p=people[i];p.exists=ids.u();
        p.name=item.empty()?"":item.substr(2);p.face=item.empty()?0:item[0]-'0';p.tint=item.empty()?i:item[1]-'0';
    }
}
void avatar(int x,int y,const Identity& p,int side){
    const char* pictures[]={"","game-controller","palette","speaker-high","globe","image","clock","gear"};
    pill(x-side/2,y-side/2,side,side,side/2,tints[p.tint]);
    double width=side*(p.face?.59:.84);
    image(p.face?icon(pictures[p.face]):"firmware/doodle.png",x,y,width,width);
}
void badge(int x,int y,int n,int side){avatar(x,y,people[n],side);}
int available(){
    int n=0;for(int i=0;i<8;i++)if(people[i].exists)n=i+1;
    return std::min(n+1,8);
}
int glyphCount(const string& str){
    int n=0;for(unsigned char b:str)if((b&192)!=128)++n;return n;
}
string letterAt(int i){
    const char* table[]={"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_. ","abcdefghijklmnopqrstuvwxyz0123456789-_. ","áàâãéêíóôõúüçÁÀÂÃÉÊÍÓÔÕÚÜÇ0123456789-_. "};
    string str=table[alphabet];int k=0;
    for(size_t j=0;j<str.size();){
        size_t start=j++;while(j<str.size()&&((unsigned char)str[j]&192)==128)++j;
        if(k++==i)return str.substr(start,j-start);
    }
    return " ";
}
void editName(){
    editMode=1;kb.glyph="text-aa";
    kb.open(tr("Nome do perfil","Profile name"),draft.name,12,[](const string& v){
        string t=v;while(!t.empty()&&t.back()==' ')t.pop_back();t.erase(0,t.find_first_not_of(' '));draft.name=t;
    },false,true);
}
void useProfile(){
    request(1,std::to_string(s.row));fetch();console::loadPlayer();s.waitRelease=true;
    page(Page::Home);dock=false;accept();
    if(interrupted){tab=4;openTab();}
}
string pairCode;
int profileAction=0;
std::vector<string> onlineRows[4];
int onlinePage=0,onlineIndex=0;bool autoSync=false;
void openOnline(){
    auto data=request(24);autoSync=data.u();
    for(auto& rows:onlineRows)rows.clear();
    for(;;){auto line=data.s();if(line.empty())break;if(line[0]>='0'&&line[0]<='3')onlineRows[line[0]-'0'].push_back(line.substr(1));}
    onlineIndex=0;editMode=4;
}
void profileInput(int dx,int dy){

    if(editMode==4){
        if(down(BTN_B)){editMode=0;page(Page::Account);return;}
        if(dx){onlinePage=wrap(onlinePage+dx,4);onlineIndex=0;}
        if(dy&&!onlineRows[onlinePage].empty())onlineIndex=wrap(onlineIndex+dy,onlineRows[onlinePage].size());
        if(down(BTN_A))openOnline();
        return;
    }
    if(editMode){
        if(down(BTN_B)){editMode=0;return;}
        field=wrap(field+dy,4);bool a=down(BTN_A);
        if(field==0&&a){editName();return;}
        if(field==1)draft.face=wrap(draft.face+dx+int(a),8);
        if(field==2)draft.tint=wrap(draft.tint+dx+int(a),8);
        if(field==3&&a){
            while(!draft.name.empty()&&draft.name.back()==' ')draft.name.pop_back();
            draft.name.erase(0,draft.name.find_first_not_of(' '));
            if(draft.name.empty()){field=0;editName();return;}
            bus::Packet p;p.u(12);p.s(std::to_string(draft.face)+std::to_string(draft.tint)+draft.name);p.u(s.row);
            console::rpc(bus::DeskOp,p);editMode=0;fetch();useProfile();
        }
        return;
    }
    if(dx){s.row=wrap(s.row+dx,available());profileAction=0;click();}
    if(dy&&people[s.row].exists){profileAction=1-profileAction;click();}
    if(down(BTN_B)){page(Page::Home);return;}
    if(down(BTN_A)&&(profileAction||!people[s.row].exists)){
        draft=people[s.row];if(draft.name.empty()&&draft.exists)draft.name=player(s.row);
        field=0;if(draft.exists)editMode=1;else editName();return;
    }
    if(down(BTN_A))useProfile();
}
void profileDraw(){
    if(editMode==4){
        const char* titles[]={tr("Amigos","Friends"),tr("Conquistas","Achievements"),tr("Avisos","Notices"),tr("Conflitos","Conflicts")};
        header("globe",titles[onlinePage],autoSync?"Sync ON":"Sync OFF");
        auto& rows=onlineRows[onlinePage];
        if(rows.empty())text(tr("Sem registros","No entries"),320,148,22,c.detail);
        int start=onlineIndex/5*5;
        for(int i=start;i<int(rows.size())&&i<start+5;i++){
            int y=74+(i-start)*40;bool on=i==onlineIndex;
            if(on)pill(39,y-3,562,37,17,c.selected);
            text(rows[i],58,y,19,on?c.onSelected:c.ink,0,524);
        }
        if(onlinePage==3)text(tr("Em Progresso, exporte antes de enviar ou baixar.","Export in Saves before uploading or downloading."),320,277,16,c.detail);
        key(25,315,"A",tr("Atualizar","Refresh"),230);key(460,315,"B",tr("Voltar","Back"),156);return;
    }
    if(editMode){
        header("palette",tr("Meu perfil","My profile"));
        pill(26,82,214,209,27,c.shade);avatar(133,166,draft,124);
        text(draft.name,133,240,size(21,24),c.ink,1,188);
        for(int i=0;i<4;i++){
            int y=82+i*54,ink=i==field?c.onSelected:c.ink;
            pill(255,y,359,48,17,i==field?c.selected:c.shade,i==field?1:.48);
            string labels[]={tr("Nome","Name"),"Avatar",tr("Cor","Color"),tr("Salvar e usar","Save and use")};
            text(labels[i],274,y+9,size(20,23),ink,0,207);
            if(i==1||i==2){
                text("<",490,y+9,20,ink);text(">",588,y+9,20,ink);
                if(i==2)pill(524,y+9,30,30,15,tints[draft.tint]);else avatar(539,y+24,draft,36);
            }else if(!i)text(draft.name,590,y+10,18,ink,2,206);
        }
        key(31,315,"A",field==3?tr("Salvar","Save"):tr("Alterar","Change"),186);key(451,315,"B",tr("Cancelar","Cancel"),174);
    }else{
        header("game-controller",tr("Quem vai jogar?","Who's playing?"),player(who));
        for(int shift=-1;shift<=1;shift++){
            int i=wrap(s.row+shift,available()),x=320+shift*204,y=shift?101:76,w=shift?162:211,h=shift?162:211;
            bool on=shift==0;
            pill(x-w/2,y+5,w,h,28,c.ink,.08);
            pill(x-w/2,y,w,h,28,on?c.selected:c.shade);
            int ink=on?c.onSelected:c.ink;
            if(people[i].exists)badge(x,y+(on?81:66),i,on?114:88);
            else text("+",x,y+15,on?87:70,ink);
            text(people[i].exists?player(i):tr("Criar perfil","New profile"),x,y+(on?145:114),on?size(23,27):size(18,21),ink,1,w-18);
            if(i==who)pill(x-17,y+h-15,34,5,2,ink);
        }
        string act=!people[s.row].exists?tr("Criar","Create"):profileAction?tr("Editar","Edit"):tr("Usar","Use");
        key(27,315,"A",act,176);
        key(484,315,"B",tr("Voltar","Back"),139);
    }
}