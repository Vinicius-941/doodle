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
void useProfile(){
    request(1,std::to_string(s.row));fetch();console::loadPlayer();s.waitRelease=true;
    page(Page::Home);dock=false;accept();
    if(interrupted){tab=4;openTab();}
}
string pairCode;
void profileInput(int dx,int dy){
    if(editMode==3){
        if(down(BTN_B)){editMode=0;return;}
        if(down(BTN_A)){request(pairCode.empty()?19:16);editMode=0;accept();}
        return;
    }
    if(!editMode&&down(BTN_START)){
        pairCode=request(20).u()?string():request(15).s();editMode=3;return;
    }
    if(editMode==2){
        if(down(BTN_B)||down(BTN_START)){editMode=1;return;}
        letter=wrap(letter/10+dy,4)*10+wrap(letter%10+dx,10);
        if(down(BTN_Y))alphabet=wrap(alphabet+1,3);
        if(down(BTN_X)&&!draft.name.empty()){
            auto j=draft.name.size()-1;while(j&&((unsigned char)draft.name[j]&192)==128)--j;draft.name.erase(j);
        }
        if(down(BTN_A)&&glyphCount(draft.name)<12){draft.name+=letterAt(letter);if(glyphCount(draft.name)==1)alphabet=1;}
        return;
    }
    if(editMode){
        if(down(BTN_B)){editMode=0;return;}
        field=wrap(field+dy,4);bool a=down(BTN_A);
        if(field==0&&a){editMode=2;letter=alphabet=0;return;}
        if(field==1)draft.face=wrap(draft.face+dx+int(a),8);
        if(field==2)draft.tint=wrap(draft.tint+dx+int(a),8);
        if((field==3&&a)||down(BTN_START)){
            while(!draft.name.empty()&&draft.name.back()==' ')draft.name.pop_back();
            draft.name.erase(0,draft.name.find_first_not_of(' '));
            if(draft.name.empty()){editMode=2;field=0;return;}
            bus::Packet p;p.u(12);p.s(std::to_string(draft.face)+std::to_string(draft.tint)+draft.name);p.u(s.row);
            console::rpc(bus::DeskOp,p);editMode=0;fetch();useProfile();
        }
        return;
    }
    if(dx||dy){s.row=wrap(s.row+dx+dy,available());click();}
    if(down(BTN_B)){page(Page::Home);return;}
    if(down(BTN_X)||(down(BTN_A)&&!people[s.row].exists)){
        draft=people[s.row];if(draft.name.empty()&&draft.exists)draft.name=player(s.row);
        editMode=draft.exists?1:2;alphabet=letter=field=0;return;
    }
    if(down(BTN_A))useProfile();
}
void profileDraw(){
    if(editMode==3){
        header("globe",tr("Conta online","Online account"),player(who));
        if(!pairCode.empty()){
            text(tr("No site, abra Vincular console","On the site, choose Link console"),320,95,23,c.ink);
            text(pairCode,320,148,39,c.ink);
            text(tr("Confirme aqui após autorizar no portal.","Confirm here after authorizing online."),320,219,18,c.detail);
        }else text(tr("Desvincular este perfil?","Unlink this profile?"),320,143,27,c.ink);
        key(57,303,"A",tr("Confirmar","Confirm"),204);key(418,303,"B",tr("Cancelar","Cancel"),174);return;
    }
    if(editMode==2){
        header("text-aa",tr("Nome do perfil","Profile name"),std::to_string(glyphCount(draft.name))+" / 12");
        pill(102,65,436,43,20,c.shade);text(draft.name+"_",320,70,22,c.ink,1,412);
        for(int j=0;j<40;j++){
            int x=50+j%10*60,y=120+j/10*44;
            bool on=letter==j;auto str=letterAt(j);
            pill(x-26,y,52,39,12,on?c.selected:c.shade,on?1:.52);
            text(str==" "?tr("Esp.","Space"):str,x,y+4,21,on?c.onSelected:c.ink,1,49);
        }
        key(30,315,"X",tr("Apagar","Erase"),150);key(190,315,"Y","ABC / abc / á",213);key(448,315,"B",tr("Pronto","Done"),156);
    }else if(editMode){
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
        key(31,315,"A",tr("Alterar","Change"),186);key(451,315,"B",tr("Cancelar","Cancel"),174);
    }else{
        header("game-controller",tr("Quem vai jogar?","Who's playing?"),string("Start   •   ")+player(who)+"   /   Online");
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
        key(27,315,"A",people[s.row].exists?tr("Usar","Use"):tr("Criar","Create"),156);
        if(people[s.row].exists)key(244,315,"X",tr("Editar","Edit"),169);
        key(484,315,"B",tr("Voltar","Back"),139);
    }
}