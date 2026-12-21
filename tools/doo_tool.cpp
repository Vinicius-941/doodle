#include "../platform/doodle_versions.h"
#include "compiler.h"
#include "bytecode.h"
#include "physics.h"
#include "input.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
#include <vector>

namespace fs = std::filesystem;

#ifndef DOODLE_ROOT
#define DOODLE_ROOT "."
#endif

static std::string readText(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("não foi possível abrir " + path.u8string());
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

static std::vector<SourceFile> sourceFiles(const fs::path& dir) {
    std::vector<SourceFile> files;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if(it->is_symlink(ec))throw std::runtime_error("link recusado no projeto");
        if (it->is_regular_file(ec) && (it->path().extension() == ".doo"))
            files.push_back({it->path().filename().u8string(), readText(it->path())});
    }
    if (ec) throw std::runtime_error("não foi possível listar " + dir.u8string());
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.file < b.file; });
    auto modules=dir/"modules";
    if(fs::exists(modules)){
        if(fs::is_symlink(modules)||!fs::is_directory(modules))throw std::runtime_error("pasta de módulos inválida");
        for(auto& entry:fs::recursive_directory_iterator(modules)){
            if(entry.is_symlink())throw std::runtime_error("link recusado em modules");
            if(!entry.is_regular_file()||entry.path().extension()!=".doo")continue;
            auto source=readText(entry.path());
            if(source.find("export object")==std::string::npos)throw std::runtime_error("use export object no módulo "+entry.path().u8string());
            files.push_back({entry.path().lexically_relative(dir).generic_u8string(),source});
        }
        std::sort(files.begin(),files.end(),[](auto& a,auto& b){return a.file<b.file;});
    }
    auto main = std::find_if(files.begin(), files.end(), [](const auto& f) { return f.file == "main.doo"; });
    if (main != files.end()) std::iter_swap(files.begin(), main);
    if (files.empty()) throw std::runtime_error("nenhum arquivo .doo em " + dir.u8string());
    return files;
}

static std::vector<SourceFile> prefabs(const fs::path& root) {
    return sourceFiles(root / "sdk" / "prefabs");
}

static void registerCompileEnvironment(VM& vm) {
    for (int i = 0; i < NBUTTONS; ++i) {
        std::string name = "btn_" + std::string(buttonNames[i]);
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        vm.constants[name] = Value(double(i));
    }
    vm.constants["btn_action_1"] = Value(double(BTN_ACTION_1));
    vm.constants["btn_action_2"] = Value(double(BTN_ACTION_2));
    vm.constants["btn_action_3"] = Value(double(BTN_ACTION_3));
    vm.constants["btn_action_4"] = Value(double(BTN_ACTION_4));
    vm.constants["btn_l2"] = Value(double(BTN_L));
    vm.constants["btn_r2"] = Value(double(BTN_R));
    vm.constants["btn_l"] = Value(double(BTN_L));
    vm.constants["btn_r"] = Value(double(BTN_R));
    const char* meshes[] = {"cube", "sphere", "cylinder", "capsule", "plane"};
    for (int i = 0; i < 5; ++i) vm.constants[std::string("mesh_") + meshes[i]] = Value(double(i));
    vm.constants["lt_directional"] = Value(0.0); vm.constants["lt_point"] = Value(1.0); vm.constants["lt_spot"] = Value(2.0);
    registerPhysics(vm);
    vm.components["AudioSource"] = {{"position", Value(Vec3{})}, {"sound", Value(std::string())},
                                     {"volume", Value(1.0)}, {"loop", Value(false)}, {"range", Value(20.0)}};

    const char* hostNatives[] = {
        "online_connect","online_connected","online_username","achievement_unlock","achievement_progress","leaderboard_submit","leaderboard_read","room_create","room_join","room_match","room_leave","room_list","room_id","network_send","network_receive","network_ping","network_latency","arena_state", "language", "region", "audio_environment","cpu_last_frame","cpu_rate","ram_used", "ram_limit", "ram_largest_free", "input_unit", "ram_peak", "asset_read", "music_stream", "music_fade", "music_stop", "physics_alpha", "physics_rate", "frame_rate",
        "button_check_released", "direction_x", "direction_y", "audio_listener", "audio_play_at", "audio_stop_sound",
        "audio_play_loop", "audio_play_sound", "audio_play_tone", "audio_source_play", "audio_source_stop", "centered",
        "button_check", "button_check_pressed", "button_key", "button_name", "camera_set", "camera_set_ortho",
        "clock_date", "clock_time", "delta_time", "delta_time_real", "draw_tilemap", "draw_frame", "voxel_column", "draw_voxels", "fog_set", "draw_mesh", "draw_mesh_mix", "draw_terrain",
        "draw_clear", "draw_gradient", "draw_rectangle", "draw_sprite", "draw_text", "game_info", "game_installed",
        "game_list", "game_save_data", "game_size", "game_title", "heightmap_read", "instance_create",
        "light_ambient", "light_directional", "light_point", "light_spot", "look_x", "look_y", "make_color_rgb",
        "pad_connected", "pad_vibrate", "save_get", "save_set", "save_batch", "save_indexed", "shader_set", "stick_x", "stick_y", "string_shorten",
        "string_width", "string_wrap", "store_available", "store_busy",
        "store_can_uninstall", "store_error", "store_icon", "store_info", "store_install", "store_progress",
        "store_ready", "store_refresh", "store_set_url", "store_default_url", "store_size", "store_title", "store_uninstall",
        "store_storage_free", "store_storage_used",
        "system_clock_config", "system_clock_offset", "system_delete_save", "system_fullscreen", "system_home", "system_text_large",
        "system_launch", "system_volume", "time_scale", "time_set_scale", "trigger_l", "trigger_r"
    };
    for (const char* name : hostNatives) {
        if (vm.nativeIndex.count(name)) continue;
        vm.addNative(name, [name](Instance&, std::vector<Value>&)->Value { throw std::runtime_error(std::string(name)+": esta função requer o console"); });
    }
}

static int check(const fs::path& root) {
    auto library = prefabs(root);
    auto compileProgram = [&](const fs::path& dir, bool privileged) {
        auto files = sourceFiles(dir);
        VM vm;
        registerCompileEnvironment(vm);
        auto defs = compileAll(files, vm, privileged, library);
        if (defs.empty()) throw std::runtime_error("programa sem objetos: " + dir.u8string());
    };
    try { compileProgram(root / "firmware", true); std::cout << "ok    firmware\n"; }
    catch (const std::exception& e) { std::cerr << "ERRO  firmware: " << e.what() << '\n'; return 1; }
    std::vector<fs::path> games;
    const fs::path gameRoot = fs::exists(root / "games") ? root / "games" : root / "templates";
    std::error_code ec;
    for (fs::directory_iterator it(gameRoot, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_directory(ec)) games.push_back(it->path());
    if (ec) { std::cerr << "ERRO  projetos: não foi possível listar " << gameRoot.u8string() << "/\n"; return 1; }
    std::sort(games.begin(), games.end());
    for (const auto& game : games) {
        if (!fs::exists(game / "main.doo", ec)) continue;
        try { compileProgram(game, false); std::cout << "ok    " << (gameRoot.filename() == "templates" ? "modelo " : "jogo ") << game.filename().u8string() << '\n'; }
        catch (const std::exception& e) { std::cerr << "ERRO  " << game.filename().u8string() << ": " << e.what() << '\n'; return 1; }
    }
    return 0;
}

static int build(const fs::path& dir, const fs::path& output, const fs::path& root,bool release=false) {
    auto files = sourceFiles(dir);
    VM vm;
    auto library = prefabs(root);
    registerCompileEnvironment(vm);
    auto defs = compileAll(files, vm, false, library);
    if(release)for(auto& def:defs)for(auto& fn:def->funcs)std::fill(fn.lines.begin(),fn.lines.end(),0);
    auto bytes = saveBytecode(defs, vm);
    (void)loadBytecode(bytes, vm, false, output.u8string());
    fs::create_directories(output.parent_path().empty() ? fs::current_path() : output.parent_path());
    auto temp = output; temp += ".tmp";
    { std::ofstream out(temp, std::ios::binary | std::ios::trunc); out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
      if (!out) { std::error_code ec; fs::remove(temp, ec); throw std::runtime_error("falha ao gravar bytecode temporário"); } }
    std::error_code ec;
    fs::rename(temp, output, ec);
    if (ec && fs::exists(output)) {
        auto backup = output; backup += ".bak";
        std::error_code backupError;
        fs::remove(backup, backupError);
        backupError.clear();
        fs::rename(output, backup, backupError);
        if (!backupError) {
            ec.clear();
            fs::rename(temp, output, ec);
            if (ec) {
                std::error_code restoreError;
                fs::rename(backup, output, restoreError);
            } else {
                fs::remove(backup, backupError);
            }
        }
    }
    if (ec) { std::error_code cleanup; fs::remove(temp, cleanup); throw std::runtime_error("não foi possível publicar o arquivo de saída"); }
    std::cout << "ok    " << output.u8string() << " (" << bytes.size() << " bytes)\n";
    return 0;
}

static int runDooTool(int argc, char** argv) {
    try {
        const fs::path root = fs::u8path(DOODLE_ROOT);
        if (argc == 1 || std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h") {
            std::cout << "doo-tool --check [raiz] | --build <pasta-do-jogo> <saida.doobc> [raiz] | --help\n";
            return 0;
        }
        const std::string command = argv[1];
        if(command=="--complete"&&argc==5){
            auto src=readText(fs::u8path(argv[2]));
            int line=std::stoi(argv[3]),col=std::stoi(argv[4]);
            if(line<1||col<1)throw std::runtime_error("linha e coluna começam em 1");
            size_t pos=0;
            while(--line){auto next=src.find('\n',pos);if(next==std::string::npos)throw std::runtime_error("linha inexistente");pos=next+1;}
            while(--col&&pos<src.size()&&src[pos]!='\n'){
                ++pos;while(pos<src.size()&&(src[pos]&0xc0)==0x80)++pos;
            }
            VM vm;registerCompileEnvironment(vm);
            for(auto& s:completeD(vm,src.substr(0,pos)))std::cout<<s<<"\n";
            return 0;
        }
        if(command=="--api"){
            VM vm;registerCompileEnvironment(vm);
            for(auto& s:completeD(vm,""))std::cout<<s<<"\n";
            return 0;
        }
        if(command=="--test"&&argc==4){
            VM vm;registerCompileEnvironment(vm);
            auto defs=compileAll(sourceFiles(fs::u8path(argv[2])),vm,false,prefabs(fs::u8path(argv[3])));
            int count=0;
            for(auto& d:defs)for(auto& fn:d->funcIndex)if(fn.first.rfind("test_",0)==0&&fn.first.find('.')==std::string::npos){
                auto instance=vm.instantiate(d);vm.call(*instance,fn.first);
                std::cout<<"ok "<<d->name<<"."<<fn.first<<"\n";++count;
            }
            if(!count)throw std::runtime_error("nenhuma função test_ encontrada");
            return 0;
        }
        if (command == "--version") { std::cout << "Doo " DOODLE_DOO " | Compiler " DOODLE_COMPILER " | VM " DOODLE_VM " | SDK " DOODLE_SDK "\n"; return 0; }
        if (command == "--check") return check(argc > 2 ? fs::u8path(argv[2]) : root);
        if (command == "--build" && (argc == 4 || argc == 5 || (argc==6 && std::string(argv[5])=="--release")))
            return build(fs::u8path(argv[2]), fs::u8path(argv[3]), argc >= 5 ? fs::u8path(argv[4]) : root,argc==6);
        std::cerr << "uso inválido; execute doo-tool --help\n";
        return 2;
    } catch (const std::exception& e) {
        std::cerr << "erro: " << e.what() << '\n';
        return 1;
    }
}

#ifdef _WIN32
int wmain(int argc, wchar_t** wideArgv) {
    std::vector<std::string> utf8(argc);
    std::vector<char*> argv(argc);
    for (int i = 0; i < argc; ++i) {
        const int size = WideCharToMultiByte(CP_UTF8, 0, wideArgv[i], -1, nullptr, 0, nullptr, nullptr);
        if (size > 0) {
            utf8[i].resize(size);
            WideCharToMultiByte(CP_UTF8, 0, wideArgv[i], -1, utf8[i].data(), size, nullptr, nullptr);
            utf8[i].resize(size - 1);
        }
        argv[i] = utf8[i].data();
    }
    return runDooTool(argc, argv.data());
}
#else
int main(int argc, char** argv) { return runDooTool(argc, argv); }
#endif
