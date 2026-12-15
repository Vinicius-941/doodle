#include "local_catalog.h"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <fstream>
#include <set>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace doodle::catalog {
namespace fs = std::filesystem;
static bool validId(const std::string& s) {
    return !s.empty() && s.size() <= 80 && std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    });
}
static bool validPath(const std::string& s) {
    if (s.empty() || s.front() == '/' || s.find('\\') != s.npos || s.find(':') != s.npos) return false;
    std::size_t at = 0;
    while (at < s.size()) {
        auto end = s.find('/', at); if (end == s.npos) end = s.size();
        auto part = s.substr(at, end - at);
        if (part.empty() || part == "." || part == "..") return false;
        at = end + 1;
    }
    return true;
}
static std::pair<std::string,std::string> split(const std::string& s) {
    auto p=s.find('\t'); if(p==s.npos) return {s,{}}; return {s.substr(0,p),s.substr(p+1)};
}
std::vector<Package> parse(const std::string& text) {
    if (text.size() > 1024*1024) throw std::runtime_error("catalogo.txt passou de 1 MiB");
    std::vector<Package> out; std::set<std::string> ids; Package* cur=nullptr;
    std::size_t at=0;
    while(at<text.size()) {
        auto e=text.find('\n',at); if(e==text.npos)e=text.size(); auto line=text.substr(at,e-at); if(!line.empty()&&line.back()=='\r')line.pop_back(); at=e+1;
        auto [key,val]=split(line); if(key.empty()||val.empty())continue;
        if(key=="jogo") { if(!validId(val)||!ids.insert(val).second) throw std::runtime_error("id inválido ou repetido: "+val); out.push_back({val,val,{},{},0});cur=&out.back();continue; }
        if(!cur)continue;
        if(key=="titulo"){cur->title=val;continue;} if(key=="info"){cur->info=val;continue;}
        if(key=="arquivo") {
            auto [name,sz]=split(val); std::uint64_t n=0;
            if(!validPath(name)||sz.empty())throw std::runtime_error("caminho de arquivo inválido");
            auto r=std::from_chars(sz.data(),sz.data()+sz.size(),n);
            if(r.ec!=std::errc{}||r.ptr!=sz.data()+sz.size()||n>64ull*1024*1024)throw std::runtime_error("tamanho de arquivo inválido");
            if(std::any_of(cur->files.begin(),cur->files.end(),[&](auto& f){return f.path==name;}))throw std::runtime_error("arquivo repetido: "+name);
            cur->files.push_back({name,n});cur->size+=n;
        }
    }
    for(auto& p:out) if(p.files.empty() || (std::none_of(p.files.begin(),p.files.end(),[](auto& f){return f.path=="main.doo"||f.path=="jogo.doobc";}))) throw std::runtime_error("pacote sem arquivos executáveis: "+p.id);
    return out;
}
std::vector<Package> read(const fs::path& root) {
    auto p=root/"catalogo.txt"; if(fs::file_size(p)>1024*1024)throw std::runtime_error("catalogo.txt passou de 1 MiB");
    std::ifstream in(p,std::ios::binary);if(!in)throw std::runtime_error("não foi possível abrir catalogo.txt");
    return parse(std::string((std::istreambuf_iterator<char>(in)),{}));
}
void install(const fs::path& root,const fs::path& games,const Package& p) {
    if(!validId(p.id)||p.files.empty())throw std::runtime_error("pacote inválido");
    fs::create_directories(games); auto final=games/p.id;
    if(fs::exists(final))throw std::runtime_error("instalação já existe; não será substituída");
    auto stage=games/(p.id+".staging-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directory(stage);
    try {
        auto packageRoot=fs::weakly_canonical(root/p.id);
        for(auto& f:p.files) {
            if(!validPath(f.path))throw std::runtime_error("caminho relativo inseguro");
            auto src=root/p.id/fs::path(f.path); auto status=fs::symlink_status(src);
            if(!fs::is_regular_file(status))throw std::runtime_error("origem não é arquivo regular: "+f.path);
            auto resolved=fs::weakly_canonical(src); auto rel=resolved.lexically_relative(packageRoot);
            if(rel.empty()||*rel.begin()=="..")throw std::runtime_error("arquivo escapa do pacote");
            if(fs::file_size(src)!=f.size)throw std::runtime_error("tamanho divergente: "+f.path);
            auto dst=stage/fs::path(f.path);fs::create_directories(dst.parent_path());fs::copy_file(src,dst,fs::copy_options::none);
        }
        {std::ofstream marker(stage/".loja",std::ios::binary);marker<<"catalogo local\n";if(!marker)throw std::runtime_error("falha ao gravar marcador");}
        fs::rename(stage,final);
    } catch(...) {std::error_code ec;fs::remove_all(stage,ec);throw;}
}

LocalCatalog::LocalCatalog(fs::path catalogRoot, fs::path gamesRoot)
    : catalogRoot_(std::move(catalogRoot)), gamesRoot_(std::move(gamesRoot)) {}

bool LocalCatalog::refresh() {
    packages_.clear();
    std::error_code ec;
    if (!fs::is_regular_file(catalogRoot_ / "catalogo.txt", ec) || ec) return false;
    packages_ = read(catalogRoot_);
    return true;
}

const Package* LocalCatalog::find(const std::string& id) const {
    if (!validId(id)) return nullptr;
    auto it = std::find_if(packages_.begin(), packages_.end(), [&](const Package& p) { return p.id == id; });
    return it == packages_.end() ? nullptr : &*it;
}

bool LocalCatalog::installed(const std::string& id) const {
    if (!validId(id)) return false;
    std::error_code ec;
    return fs::is_directory(gamesRoot_ / id, ec) && !ec;
}

bool LocalCatalog::canUninstall(const std::string& id) const {
    if (!validId(id)) return false;
    std::error_code ec;
    return fs::is_regular_file(gamesRoot_ / id / ".loja", ec) && !ec;
}

bool LocalCatalog::install(const std::string& id) const {
    const auto* package = find(id);
    if (!package) return false;
    doodle::catalog::install(catalogRoot_, gamesRoot_, *package);
    return true;
}

bool LocalCatalog::uninstall(const std::string& id) const {
    if (!canUninstall(id)) return false;
    std::error_code ec;
    fs::remove_all(gamesRoot_ / id, ec);
    return !ec;
}

std::uint64_t LocalCatalog::installedBytes(const std::string& id) const {
    if (!installed(id)) return 0;
    std::uint64_t bytes = 0;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(gamesRoot_ / id, fs::directory_options::skip_permission_denied, ec), end;
         it != end; it.increment(ec)) {
        if (ec) { ec.clear(); continue; }
        const auto status = it->symlink_status(ec);
        if (ec) { ec.clear(); continue; }
        if (!fs::is_regular_file(status)) continue;
        const auto size = it->file_size(ec);
        if (ec) { ec.clear(); continue; }
        if (size > UINT64_MAX - bytes) return UINT64_MAX;
        bytes += size;
    }
    return bytes;
}
}
