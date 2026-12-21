// Doodle design system (0.9.8c): shared pieces drawn with the shell primitives.
// Matches the MVPs of the design system artifact: modal sheets, toasts, L/R tabs, progress
// bars, the universal on-screen keyboard and the notification inbox.
#include <functional>

// ---------- sounds: one short tone per meaning ----------
void backTone(){ if(!muteUI&&cfg.volume[0]&&cfg.volume[3]) tone(520,28); }
void errorTone(){ if(!muteUI&&cfg.volume[0]&&cfg.volume[3]) tone(330,110); }
void noticeTone(){ if(!muteUI&&cfg.volume[0]&&cfg.volume[3]) tone(988,55); }

// ---------- downloads shared with the store ----------
std::vector<string> finished;   // completed downloads, newest first
string installing;              // title of the game being installed

// ---------- toast and notification inbox ----------
struct Note{ string icon, text, when; };
std::vector<Note> inbox;
int unread=0;
string toastText, toastIcon;
double toastEnd=0;
bool quietMode();
string clockText();
void showToast(const string& msg,const string& ic=""){ toastText=msg; toastIcon=ic; toastEnd=now+2.4; }
void notify(const string& ic,const string& msg){
    inbox.insert(inbox.begin(),{ic,msg,clockText()});
    if(inbox.size()>30) inbox.pop_back();
    ++unread;
    if(!quietMode()){ showToast(msg,ic); noticeTone(); }
}
void drawToast(){
    if(now>=toastEnd||toastText.empty()) return;
    const int font=size(18,20), pad=toastIcon.empty()?48:76;
    const int w=std::min(580,int(glyphs(toastText)*font*.56)+pad), x=320-w/2;
    fill(x,256,w,44,22,c.ink,1);
    if(!toastIcon.empty()){ fill(x+10,264,28,28,14,c.selected,1); image(icon(toastIcon),x+24,278,18,18); }
    text(toastText,x+(toastIcon.empty()?24:48),266,font,c.paper,0,w-pad);
}

// ---------- multi-letter keycaps (L, R) ----------
void smallKey(int x,int y,const string& letter){
    const int w=letter.size()>1?int(letter.size())*9+14:24;
    fill(x,y,w,24,10,c.selected,1);
    text(letter,x+w/2,y+(letter.size()>1?4:1),letter.size()>1?13:17,c.onSelected,1,w);
}

// ---------- modal sheet: title, body lines and its own keys, over the scrim ----------
void modal(const string& title,const std::vector<string>& body,const std::vector<std::pair<string,string>>& keys,const string& ic=""){
    footer.clear();
    const int h=28+(ic.empty()?0:56)+38+26*int(body.size())+30+24+26, y=(360-h)/2-8;
    scrim(); fill(96,y+6,448,h,26,c.ink,.12); fill(96,y,448,h,26,c.paper,1);
    int ty=y+28;
    if(!ic.empty()){ fill(296,ty-6,48,48,18,0xffffff,1); image(icon(ic),320,ty+18,32,32); ty+=56; }
    text(title,320,ty,size(24,28),c.ink,1,400); ty+=38;
    for(auto& b:body){ text(b,320,ty,size(17,20),c.detail,1,400); ty+=26; }
    int total=0; for(auto& k:keys) total+=keyWidth({k.first,k.second,400});
    int x=320-(total+40*(int(keys.size())-1))/2;
    for(auto& k:keys){ int w=keyWidth({k.first,k.second,400}); keycap(x,y+h-44,k.first,k.second,w+6); x+=w+40; }
}

// ---------- segmented tabs switched with L / R (left and right also work) ----------
void tabs(const std::vector<string>& list,int active,int y=74){
    const int x0=28,x1=612,lw=24,inner=x1-x0-2*lw-24,bx=x0+lw+12;
    smallKey(x0,y+4,"L"); smallKey(x1-lw,y+4,"R");
    fill(bx,y,inner,32,16,c.shade,1);
    const double w=double(inner)/list.size();
    for(int i=0;i<int(list.size());i++){
        if(i==active) fill(bx+i*w+3,y+3,w-6,26,13,c.selected,1);
        text(list[i],int(bx+i*w+w/2),y+6,size(17,20),i==active?c.onSelected:c.detail,1,int(w-14));
    }
}
int tabStep(){ return down(BTN_R)-down(BTN_L); }

// ---------- determinate progress bar ----------
void progress(int x,int y,int w,double v,const string& label=""){
    fill(x,y,w,8,4,c.shade,1);
    if(v>0){ fill(x-1,y-1,std::max(10.,w*v+2),10,5,c.ink,1); fill(x,y,std::max(8.,w*v),8,4,c.accent,1); }
    if(!label.empty()) text(label,x+w,y-24,size(16,20),c.detail,2,w);
}
// indeterminate variant: a honey segment sliding on the track
void busyBar(int x,int y,int w){
    fill(x,y,w,8,4,c.shade,1);
    const int seg=w/3; const double t=cfg.reduce?.5:(std::sin(now*3)+1)/2;
    fill(x+(w-seg)*t,y,seg,8,4,c.accent,1);
}

// ---------- universal on-screen keyboard (names, search, account fields) ----------
string utf8At(const string& str,int i){
    int k=0;
    for(size_t j=0;j<str.size();){
        size_t start=j++; while(j<str.size()&&((unsigned char)str[j]&192)==128)++j;
        if(k++==i) return str.substr(start,j-start);
    }
    return "";
}
void popGlyph(string& v){
    if(v.empty()) return;
    auto j=v.size()-1; while(j&&((unsigned char)v[j]&192)==128)--j; v.erase(j);
}
struct VKeyboard{
    bool active=false,secret=false,upper=false,capFirst=false;
    int mode=0,row=1,col=0,limit=24;
    string title,value,glyph="keyboard";
    std::function<void(const string&)> done;
    const int bx[5]={24,120,216,408,504}, bw[5]={88,88,184,88,112};
    void open(const string& t,const string& initial,int max,std::function<void(const string&)> cb,bool password=false,bool capitalize=false){
        title=t; value=initial; limit=max; done=cb; secret=password; capFirst=capitalize;
        active=true; mode=0; upper=capitalize&&initial.empty(); row=1; col=0; s.waitRelease=true;
    }
    string line(int r) const{
        static const char* lower[]={"1234567890","qwertyuiop","asdfghjklç","zxcvbnm,.-"};
        static const char* caps[]={"1234567890","QWERTYUIOP","ASDFGHJKLÇ","ZXCVBNM;:_"};
        static const char* accents[]={"áàâãäéèêëí","óòôõöúùûüç","ÁÀÂÃÉÊÍÓÔÕ","ÚÜÇñÑ¿¡ºª°"};
        static const char* symbols[]={"!@#$%&*()?","-_=+/\\|~^`","[]{}<>'\";:","€£¥§¬¹²³.,"};
        return (mode==1?accents:mode==2?symbols:upper?caps:lower)[r];
    }
    string actionLabel() const{
        if(row<4) return tr("Digitar","Type");
        const char* names[]={tr("Maiúsculas","Shift"),mode==0?tr("Acentos","Accents"):mode==1?tr("Símbolos","Symbols"):tr("Letras","Letters"),tr("Espaço","Space"),tr("Apagar","Backspace"),tr("Concluir","Done")};
        return names[col];
    }
    void input(int dx,int dy){
        if(down(BTN_B)){ active=false; backTone(); return; }
        if(dy){
            const int before=row; row=wrap(row+dy,5);
            if(row==4&&before!=4){ const int x=50+col*60; col=0; for(int i=0;i<5;i++) if(x>=bx[i]) col=i; }
            else if(before==4&&row!=4) col=std::clamp((bx[col]+bw[col]/2-24)/60,0,9);
            click();
        }
        if(dx){ col=wrap(col+dx,row==4?5:10); click(); }
        if(!down(BTN_A)) return;
        if(row<4){
            if(glyphs(value)<limit){ value+=utf8At(line(row),col); if(capFirst&&upper&&mode==0) upper=false; accept(); }
            else errorTone();
            return;
        }
        if(col==0){ upper=!upper; mode=0; }
        if(col==1) mode=wrap(mode+1,3);
        if(col==2&&glyphs(value)<limit) value+=" ";
        if(col==3) popGlyph(value);
        if(col==4){ active=false; accept(); if(done) done(value); return; }
        click();
    }
    void draw(){
        header(glyph.c_str(),title,std::to_string(glyphs(value))+" / "+std::to_string(limit));
        fill(26,70,588,44,22,c.ink,1); fill(28,72,584,40,20,0xffffff,1);
        string shown=value; if(secret){ shown.clear(); for(int i=0;i<glyphs(value);i++) shown+="•"; }
        text(shown+(std::fmod(now,1.)<.55?"_":" "),48,79,size(20,24),c.ink,0,548);
        for(int r=0;r<4;r++) for(int i=0;i<10;i++){
            const int x=50+i*60, y=122+r*38; const bool on=row==r&&col==i;
            pill(x-26,y,52,34,10,on?c.selected:c.shade,on?1:.52);
            text(utf8At(line(r),i),x,y+5,size(20,22),on?c.onSelected:c.ink,1,49);
        }
        const string labels[5]={upper?"ABC":"abc",mode==0?"áé":mode==1?"#&":"abc",tr("Espaço","Space"),tr("Apagar","Delete"),"OK"};
        for(int i=0;i<5;i++){
            const bool on=row==4&&col==i, ok=i==4;
            pill(bx[i],274,bw[i],34,10,on?c.selected:ok?c.ink:c.shade,on||ok?1:.52);
            text(labels[i],bx[i]+bw[i]/2,279,size(18,20),on?c.onSelected:ok?c.paper:c.ink,1,bw[i]-8);
        }
        key(32,316,"A",actionLabel(),220); key(480,316,"B",tr("Cancelar","Cancel"),160);
    }
} kb;

// ---------- notification center ----------
void messagesInput(int,int dy,std::function<void()> leave){
    if(down(BTN_B)){ leave(); return; }
    if(dy&&!inbox.empty()){ s.row=wrap(s.row+dy,int(inbox.size())); click(); }
    if(down(BTN_A)&&!inbox.empty()){ inbox.clear(); s.row=0; accept(); }
}
void messagesDraw(){
    header("bell",tr("Notificações","Notifications"),inbox.empty()?"":std::to_string(inbox.size()));
    unread=0;
    if(inbox.empty()){
        image("firmware/doodle.png",320,150,96,96);
        text(tr("Tudo em dia por aqui.","You're all caught up."),320,212,size(20,24),c.detail);
    }
    const int count=int(inbox.size()), first=std::clamp(s.row-2,0,std::max(0,count-5));
    for(int i=first;i<std::min(count,first+5);i++){
        const int y=74+(i-first)*46; const bool on=i==s.row; const int ink=on?c.onSelected:c.ink;
        pill(28,y,584,40,14,on?c.selected:c.shade,on?1:.37);
        fill(36,y+5,30,30,12,0xffffff,1); image(icon(inbox[i].icon.empty()?"bell":inbox[i].icon),51,y+20,21,21);
        text(inbox[i].text,78,y+9,size(18,20),ink,0,440);
        text(inbox[i].when,598,y+10,size(16,20),on?ink:c.detail,2,90);
    }
    if(count>5){ fill(616,74,3,226,0,c.shade,1); fill(616,74+226*first/count,3,226*5/count,0,c.ink,1); }
    if(count) key(32,316,"A",tr("Limpar tudo","Clear all"),200);
    key(480,316,"B",tr("Voltar","Back"),160);
}
