#include "disk.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
int main(){
    namespace fs=std::filesystem;
    Disk d;
    auto before=d.used();
    std::ofstream("games/quota-pad.bin").close();
    auto add=d.list(true).front();
    if(add.installed)throw std::runtime_error("use a clean package");
    auto pad=uint64_t(Disk::capacity)-before-add.bytes;
    fs::resize_file("games/quota-pad.bin",pad+1);
    bool refused=false;
    try{d.install(add.id);}catch(const std::exception&e){std::cout<<e.what()<<"\n";refused=true;}
    if(!refused)return 1;
    fs::resize_file("games/quota-pad.bin",pad);
    d.install(add.id);d.install(add.id);
    std::cout<<"after install and update "<<d.used()<<"\n";
    if(d.used()!=Disk::capacity)return 2;
    d.remove(add.id);
    fs::remove("games/quota-pad.bin");
    std::cout<<"after remove and fixture cleanup "<<d.used()<<" baseline "<<before<<"\n";
    return d.used()!=before;
}
