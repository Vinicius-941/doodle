struct Offer{Game game;string author;};
std::vector<Offer> offers;
std::vector<int> filtered;
int job=0,filter=0,shopFocus=1;
string query;bool onSearch=false;
string folded(string v){for(auto& ch:v)ch=char(std::tolower((unsigned char)ch));return v;}
bool automatic=false,connected=false,askInstall=false,shopInfo=false;
double pollAt=0;
string feedback;
bus::Packet storeRequest(int cmd,string id=""){
    bus::Packet p;p.u(cmd);p.s(id);return console::rpc(bus::ShopOp,p);
}
bool changed(const Game& g){auto old=findGame(library,g.id);return old&&old->version!=g.version;}
void selectOffers(){
    filtered.clear();
    for(int i=0;i<int(offers.size());i++){
        auto& g=offers[i].game;auto old=findGame(library,g.id);
        if(!query.empty()&&folded(g.title+" "+g.id).find(folded(query))==string::npos)continue;
        if(!filter||(filter==1&&!old)||(filter==2&&changed(g))||(filter==3&&old))filtered.push_back(i);
    }
    s.row=std::clamp(s.row,0,std::max(0,int(filtered.size())-1));
}
void loadOffers(){
    auto data=storeRequest(0);connected=data.u();offers.clear();
    while(data.at<data.bytes.size()){
        Offer o;o.game.id=data.s();o.game.title=data.s();o.game.version=data.s();o.author=data.s();
        o.game.description=data.s();o.game.bytes=data.u();offers.push_back(o);
    }
    selectOffers();
}
void enterOnline(){
    try{page(Page::Online);shopFocus=1;if(job)return;automatic=request(21,"").u();filter=0;askInstall=shopInfo=false;feedback.clear();loadOffers();if(connected&&offers.empty()&&!job){storeRequest(1);job=1;pollAt=0;}}
    catch(const std::exception& e){error=e.what();page(Page::Home);}
}
void onlineInput(int dx,int dy){
    try{
        if(job){
            if(s.page==Page::Online&&down(BTN_B)){page(Page::Home);return;}
            if(now<pollAt)return;
            pollAt=now+.25;
            auto done=storeRequest(3).u();if(!done)return;
            int prev=job;job=0;
            if(done==2){feedback=tr("Sem conexão. Tente sincronizar.","Offline. Try again.");notify("warning-circle",tr("Download interrompido: sem conexão","Download stopped: offline"));return;}
            if(prev==2){finished.insert(finished.begin(),installing+"   ·   "+clockText());if(finished.size()>8)finished.pop_back();notify("download-simple",installing+tr(" instalado"," installed"));}
            if(prev==2||automatic){console::listAll();if(s.page==Page::Online)s.home=int(library.size())+2;feedback=tr("Biblioteca atualizada","Library updated");}
            else feedback=tr("Catálogo atualizado","Catalog refreshed");
            loadOffers();accept();return;
        }
        if(down(BTN_B)){
            if(askInstall)askInstall=false;else if(shopInfo)shopInfo=false;else page(Page::Home);return;
        }
        if(askInstall){
            if(down(BTN_A)){auto& pick=offers.at(filtered.at(s.row)).game;installing=title(pick);storeRequest(2,pick.id);askInstall=false;job=2;pollAt=0;showToast(tr("Download iniciado. Pode continuar navegando.","Download started. Keep browsing."),"download-simple");}
            return;
        }
        if(shopInfo){if(down(BTN_A))shopInfo=false;return;}
        if(dy){shopFocus=wrap(shopFocus+dy,5);click();}
        if(shopFocus==0&&(dx||down(BTN_A))){
            int cur=onSearch?4:filter;
            if(dx){cur=wrap(cur+dx,5);onSearch=cur==4;if(!onSearch)filter=cur;}
            else if(onSearch){kb.glyph="magnifying-glass";kb.open(tr("Buscar na loja","Search the store"),query,24,[](const string& v){query=v;s.row=0;selectOffers();});return;}
            else filter=wrap(filter+1,4);
            s.row=0;selectOffers();feedback.clear();click();return;
        }
        if(shopFocus==4&&down(BTN_A)){automatic=request(22,"").u();return;}
        if(shopFocus==3&&down(BTN_A)){
            loadOffers();
            if(connected){storeRequest(1);job=1;pollAt=0;}
            return;
        }
        if(filtered.empty())return;
        if(dx){s.row=wrap(s.row+dx,int(filtered.size()));click();feedback.clear();}
        auto& g=offers[filtered[s.row]].game;
        if(shopFocus==2&&down(BTN_A)){shopInfo=true;return;}
        if(shopFocus==1&&down(BTN_A)){
            if(findGame(library,g.id)&&!changed(g)){launch(g.id);return;}
            if(connected)askInstall=true;
        }
    }catch(const std::exception& e){job=0;error=e.what();}
}
void onlineDraw(){
    const char* filters[]={tr("Todos","All"),tr("Novos","New"),tr("Atualizações","Updates"),tr("Instalados","Installed")};
    header("storefront",tr("Loja","Store"),bytes(2048000000u-std::min(storageUsed,2048000000u))+tr(" livres"," free"));
    if(job){
        image(icon(job==1?"globe":"storefront"),320,137,94,94);
        text(job==1?tr("Buscando jogos","Fetching games"):tr("Baixando e instalando","Downloading and installing"),320,204,24,c.ink);
        pill(180,261,280,8,4,c.shade);pill(cfg.reduce?275:274+94*std::sin(now*3),261,91,8,4,c.accent);
        return;
    }
    if(shopInfo&&!filtered.empty()){
        auto& o=offers[filtered[s.row]];
        text(o.game.title,320,80,size(25,30),c.ink,1,570);
        text(o.author,320,122,18,c.detail);
        lines(o.game.description.empty()?metadata(o.game):o.game.description,163,53,5,18);
        key(481,313,"B",tr("Voltar","Back"),146);return;
    }
    if(!connected&&offers.empty()){
        image(icon("globe"),107,164,126,126);
        text(tr("Conecte um catálogo","Connect a catalog"),196,98,25,c.ink,0,415);
        text(tr("Salve o endereço HTTPS em","Save the HTTPS address in"),196,146,19,c.detail,0,410);
        text("shop/url.txt",196,174,23,c.ink,0,410);
        text(tr("B para voltar à biblioteca.","B to return to your library."),196,220,17,c.detail,0,412);
    }else{
        int xs[]={25,124,214,354};int widths[]={94,85,135,110};
        for(int i=0;i<4;i++){
            if(i==filter)pill(xs[i],65,widths[i],33,16,shopFocus==0&&!onSearch?c.selected:c.shade);
            text(filters[i],xs[i]+widths[i]/2,69,size(17,20),i==filter?c.onSelected:c.detail,1,widths[i]-12);
        }
        const bool searching=shopFocus==0&&onSearch;
        pill(472,65,143,33,16,searching?c.selected:0xffffff);
        image(icon("magnifying-glass"),490,81,16,16);
        text(query.empty()?tr("Buscar","Search"):query,504,69,size(17,20),searching?c.onSelected:query.empty()?c.detail:c.ink,0,104);
        if(filtered.empty())text(tr("Nenhum jogo nesta seleção","No games in this view"),320,172,23,c.ink);
        else{
            auto& o=offers[filtered[s.row]];auto& g=o.game;
            pill(26,116,268,154,19,c.shade);
            image("shop/current/"+g.id+".png",160,193,251,141);
            text(g.title,314,117,size(23,26),c.ink,0,294);
            text(o.author.empty()?g.id:o.author,314,156,17,c.detail,0,294);
            text(metadata(g),314,185,17,c.detail,0,294);
            pill(313,220,191,42,20,shopFocus==1?c.selected:c.shade);
            text(string(action(g)),408,227,18,c.onSelected,1,178);
            text(std::to_string(s.row+1)+" / "+std::to_string(filtered.size()),609,228,17,c.detail,2,95);
        }
    }
    string labels[]={tr("Filtrar","Filter"),filtered.empty()?tr("Selecionar","Select"):string(action(offers[filtered[s.row]].game)),tr("Detalhes","Details"),tr("Sincronizar","Sync"),tr("Automático","Automatic")+string("  ")+option(automatic)};
    for(int i=2;i<=4;++i){
        int x=24+(i-2)*198;
        pill(x,273,192,32,14,shopFocus==i?c.selected:c.shade);
        text(labels[i],x+96,277,16,shopFocus==i?c.onSelected:c.detail,1,180);
    }
    key(25,315,"A",shopFocus==0&&onSearch?tr("Digitar","Type"):shopFocus==4?tr("Alterar","Change"):labels[shopFocus],205);
    if(!feedback.empty())text(feedback,344,316,16,c.detail,1,264);
    key(484,315,"B",tr("Voltar","Back"),146);
    if(askInstall&&!filtered.empty()){
        auto& g=offers[filtered[s.row]].game;
        modal(g.title,{metadata(g),changed(g)?tr("Substituir a edição instalada?","Replace installed edition?"):tr("Adicionar à biblioteca?","Add to library?"),
            tr("Instale apenas de uma fonte confiável.","Only install from a trusted source.")},{{"A",action(g)},{"B",tr("Cancelar","Cancel")}},"storefront");
    }
}
