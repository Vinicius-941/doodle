// Compiler + VM self-check: one Doo object exercising the language subset.
#include <cmath>
#include <cstdio>
#include <fstream>
#include <unordered_map>
#include "bytecode.h"
#include "compiler.h"
#include "obj.h"
#include "physics.h"
#include "frame_clock.h"
#include "input.h"
#include "save.h"
#include "texto.h"
#include "wav.h"

#define CHECK(c) if (!(c)) { printf("FAIL linha %d: %s\n", __LINE__, #c); return 1; }

static const char* src = R"(
object T

var n = 0
var hex = 0xFF

function create() {
    n = fib(10)   // calls a function declared below
}

function fib(k) {
    if (k < 2) { return k }
    return fib(k - 1) + fib(k - 2)
}

function loops() {
    var s = 0
    for (var i = 0; i < 5; i += 1) { s += i }
    var j = 0
    while (j < 3) { j += 1 }
    return s * 10 + j
}

function logic() {
    var a = [1, 2, 3]
    a[1] += 5
    return (a[1] == 7 && !false) || explode()   // short-circuit: explode() never runs
}

function explode() {
    var a = []
    return a[5]
}

function strings() { return "n=" + n + " " + array_length([1, 2]) + " " + (2 % 3 - 0.5) }

var pos = vec3(1, 2, 3)

function vectors() {
    pos.y += 10                        // component write-back into a field
    var v = pos + vec3(1, 1, 1) * 2
    v.x = -v.x / 3
    return v
}

function mathy() { return floor(sqrt(16.5)) + abs(-1) }

function arrays() {
    var a = []
    array_push(a, 3)
    array_push(a, 4)
    return array_length(a) + a[1] + max(2, 7) + min(2, 7)
}
)";

// Objects of one program talking through refs: spawn, method calls, fields, type().
static const SourceFile levelSrc = {"level.doo", R"(
object Level
var e
function create() {
    e = instance_create(Enemy, vec3(1, 2, 3))
    e.take_damage(30)
    e.hp -= 5
}
function report() { return object_name(e) + " " + e.hp + " " + e.position.y }
)"};
static const SourceFile enemySrc = {"enemy.doo", R"(
object Enemy
use SphereCollider
var hp = 100
function take_damage(n) { hp -= n }
)"};

// with (a GML): o bloco roda como cada alvo, vê os locais de quem chamou, e other é quem abriu o with.
static const SourceFile chefeSrc = {"chefe.doo", R"(
object Chefe
var golpes = 0
var ultimo = ""
function bate() {
    var dano = 3
    with (Lacaio) {
        hp -= dano
        x += 1
        other.golpes += 1
        other.ultimo = grita()
    }
    return golpes
}
function somaHp() {
    var total = 0
    with (Lacaio) { total += hp }
    return total
}
function derruba() {
    with (instance_find(Lacaio, 0)) { instance_destroy() }
    return instance_number(Lacaio)
}
function perto() { return instance_nearest(10, 0, 0, Lacaio).x }
function euMesmo() { return self == self && object_name(self) == "Chefe" }
)"};
// break, continue, ++/-- e o ternário, inclusive saindo de dentro de um with
static const SourceFile lacoSrc = {"laco.doo", R"(
object Laco
function quebra() {
    var s = 0
    for (var i = 0; i < 100; i++) {
        if (i == 5) { break }
        if (i % 2 == 0) { continue }
        s += i
    }
    var j = 10
    while (true) {
        j--
        if (j < 7) { break }
    }
    return s * 100 + j
}
function incrementa() {
    var a = [1, 2]
    a[1]++
    var v = vec3(0, 0, 0)
    v.x++
    var k = 0
    ++k
    --k
    k++
    return a[1] * 100 + v.x * 10 + k
}
function sinal(n) { return n > 0 ? "positivo" : n < 0 ? "negativo" : "zero" }
function primeiroSo() {
    var vistos = 0
    with (Lacaio) {
        vistos++
        break
    }
    return vistos * 10 + (object_name(self) == "Laco" ? 1 : 0)
}
function pulaPrimeiro() {
    var n = 0
    var primeiro = true
    with (Lacaio) {
        if (primeiro) { primeiro = false continue }
        n++
    }
    return n * 10 + (object_name(self) == "Laco" ? 1 : 0)
}
)"};

// Structs (os dicionários da GML): literal, membro, [texto], compartilhados como array, e as struct_*
static const SourceFile dicSrc = {"dic.doo", R"(
object Dic
function cria() {
    var s = { hp: 10, "nome completo": "Ana", itens: [1, 2] }
    s.hp -= 3
    s["mana"] = 5
    s.nivel = 2
    array_push(s.itens, 3)
    return s.hp * 1000 + s["mana"] * 100 + array_length(s.itens) * 10 + s.nivel
}
function funcoes() {
    var s = {}
    struct_set(s, "a", 1)
    struct_set(s, "b", 2)
    struct_remove(s, "a")
    var nomes = struct_get_names(s)
    return string(struct_exists(s, "a")) + string(struct_get(s, "zz")) + nomes[0] + array_length(nomes) + string(s)
}
function compartilhado() {
    var a = { n: 1 }
    var b = a
    b.n = 9
    return a.n + object_name(a)
}
function falta() {
    var s = { a: 1 }
    return s.b
}
)"};

static const SourceFile lacaioSrc = {"lacaio.doo", R"(
object Lacaio
use SphereCollider
var hp = 10
function grita() { return "ai" + hp }
)"};

// Physics: a ball dropped on a floor comes to rest on top of it and reports the contact.
static const SourceFile ballSrc = {"ball.doo", R"(
object Ball
use Rigidbody
use SphereCollider
var hits = 0
function collision(other) { if (object_name(other) == Floor) { hits += 1 } }
)"};
static const SourceFile floorSrc = {"floor.doo", "object Floor\nuse BoxCollider\n"};
static const SourceFile logSrc = {"log.doo", "object Log\nuse CapsuleCollider\n"};
static const SourceFile hillSrc = {"hill.doo", "object Hill\nuse TerrainCollider\n"};

// Inheritance: merged fields/functions, derived initializers win, virtual calls, super, errors in the parent's file.
static const SourceFile animalSrc = {"animal.doo", R"doo(object Animal
var sound = "..."
var legs = 4
function name() { return "animal" }
function speak() { return name() + " diz " + sound }
function describe() { return speak() + " (" + legs + " patas)" }
function boom() { var a = []
 return a[1] }
)doo"};
static const SourceFile birdSrc = {"bird.doo", R"doo(object Bird extends Animal
var sound = "piu"
var legs = 2
var wings = 2
function name() { return "pássaro" }
function describe() { return super.describe() + " e " + wings + " asas" }
)doo"};

// Biblioteca padrao estilo GML: nomes soltos, texto contado a partir de 1, array a partir de 0.
static const SourceFile gmlSrc = {"gml.doo", R"doo(object Gml
function numeros() {
    return clamp(9, 0, 5) + lerp(0, 10, 0.5) + sign(-3) + sqr(3) + round(2.5) + floor(1.9) + power(2, 5)
}
function graus() { return dcos(60) * 2 + point_direction(0, 0, 0, -4) + angle_difference(10, 350) }
function distancia() { return point_distance(0, 0, 3, 4) + point_distance_3d(0, 0, 0, 1, 2, 2) }
function sorteio() {
    var v = irandom(3)
    return v >= 0 && v <= 3 && choose(7, 7) == 7 && random(1) < 1
}
function texto() {
    var s = "Doodle"
    return string_upper(string_char_at(s, 1)) + string_copy(s, 2, 2) + string_pos("dle", s) + string_length(s)
}
function lista() {
    var a = array_create(2, 5)
    array_push(a, 9)
    array_insert(a, 0, 1)
    array_delete(a, 1, 1)
    return array_length(a) * 100 + array_pop(a) * 10 + a[0]
}
)doo"};

// Alarmes e x/y/z: o vocabulario da GML sobre o objeto (alarm[i] conta quadros, x/y/z sao position)
static const SourceFile alarmSrc = {"alvo.doo", R"doo(object Alvo
use BoxCollider
var toques = 0
function create() { alarm[1] = 2 }
function alarm1() { toques += 1 alarm[1] = 3 }
function anda() {
    x += 3
    y = 5
    z -= 1
    return x * 100 + y * 10 + z
}
)doo"};

static bool loadFails(const std::string& data, const VM& vm, bool privileged, const char* motivo) {
    try { loadBytecode(data, vm, privileged, "jogo.doobc"); }
    catch (const DooError& e) { return std::string(e.what()).find(motivo) != std::string::npos; }
    return false;
}

static bool throws(const char* code, const VM& vm, const char* expectedPrefix) {
    try { compile(code, "x.doo", vm, false); }
    catch (const DooError& e) { return std::string(e.what()).rfind(expectedPrefix, 0) == 0; }
    return false;
}

static std::string readPrefab(const std::string& name) {  // the real SDK prefab sources
    std::ifstream f(std::string(DOODLE_ROOT "/sdk/prefabs/") + name + ".doo", std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

static bool throwsAll(const std::vector<SourceFile>& files, const std::vector<SourceFile>& library, const VM& vm, const char* prefix) {
    try { compileAll(files, vm, false, library); }
    catch (const DooError& e) { return std::string(e.what()).rfind(prefix, 0) == 0; }
    return false;
}

static int run();

int main() {
    try {
        return run();
    } catch (const std::exception& e) {  // sem isto, um erro de compilacao vira um crash mudo
        printf("EXCECAO: %s\n", e.what());
        return 1;
    }
}

static int run() {
    using FrameClockTime = FrameClock::Clock;
    const auto t0 = FrameClockTime::time_point{};
    FrameClock clock(t0);
    CHECK(std::fabs(clock.advance(t0 + std::chrono::milliseconds(16)) - 0.016) < 1e-9);
    CHECK(clock.advance(t0 + std::chrono::milliseconds(216)) == 0.1);  // long stalls keep the old cap
    CHECK(clock.advance(t0 + std::chrono::milliseconds(200)) == 0);    // never return negative elapsed time
    CHECK(std::fabs(clock.advance(t0 + std::chrono::milliseconds(500), std::nullopt) - 0.3) < 1e-9);

    DigitalInputState input;
    input.set(BTN_A, true);
    CHECK(input.held(BTN_A) && input.justPressed(BTN_A));
    input.beginFrame();
    CHECK(input.held(BTN_A) && !input.justPressed(BTN_A));
    input.set(BTN_A, false);
    input.beginFrame();
    CHECK(!input.held(BTN_A) && !input.justPressed(BTN_A));

    VM vm;
    registerPhysics(vm);
    vm.addNative("system_launch", [](Instance&, std::vector<Value>&) { return Value(); });
    vm.addNative("store_install", [](Instance&, std::vector<Value>&) { return Value(); });
    std::unordered_map<std::string, std::shared_ptr<ObjectDef>> defs;
    std::vector<std::shared_ptr<Instance>> scene;
    vm.scene = &scene;  // with e instance_* procuram nesta cena
    auto spawn = [&](const std::string& name, Vec3 pos) {  // same contract as the simulator's spawn()
        auto inst = vm.instantiate(defs.at(name));
        if (Value* p = inst->field("position")) *p = Value(pos);
        scene.push_back(inst);
        vm.call(*inst, "create");
        return inst;
    };
    vm.addNative("instance_create", [&](Instance&, std::vector<Value>& a) {
        return Value(Ref{spawn(std::get<std::string>(a[0]), a.size() > 1 ? argVec(a, 1) : Vec3{})});
    });

    auto t = vm.instantiate(compile(src, "t.doo", vm, false));
    vm.call(*t, "create");
    CHECK(std::get<double>(t->fields[0]) == 55);
    CHECK(std::get<double>(t->fields[1]) == 255);
    CHECK(std::get<double>(vm.call(*t, "loops")) == 103);
    CHECK(std::get<bool>(vm.call(*t, "logic")) == true);
    CHECK(std::get<std::string>(vm.call(*t, "strings")) == "n=55 2 1.5");
    CHECK((std::get<Vec3>(vm.call(*t, "vectors")) == Vec3{-1, 14, 5}));
    CHECK((std::get<Vec3>(t->fields[2]) == Vec3{1, 12, 3}));
    CHECK(std::get<double>(vm.call(*t, "mathy")) == 5);
    CHECK(std::get<double>(vm.call(*t, "arrays")) == 15);

    try { vm.call(*t, "explode"); CHECK(false); }
    catch (const DooError& e) { CHECK(std::string(e.what()).rfind("t.doo:32:", 0) == 0); }  // runtime errors carry file:line

    CHECK(throws("object X\nfunction f() {\n y = 1 }", vm, "x.doo:3:"));                  // undeclared variable
    CHECK(throws("object X\nfunction f() { g(1) }\nfunction g() {}", vm, "x.doo:2:"));    // wrong arity
    CHECK(throws("object X\nfunction f() { system_launch(\"a\") }", vm, "x.doo:2:"));     // firmware-only API
    CHECK(throws("object X\nuse Foo", vm, "x.doo:2:"));                                   // unknown component
    CHECK(throws("object X\nfunction f() { store_install(\"a\") }", vm, "x.doo:2:"));      // jogo não instala jogo
    CHECK(compile("object X\nfunction f() { system_launch(\"a\") }", "fw.doo", vm, true)); // ...allowed when privileged

    auto gml = vm.instantiate(compileAll({gmlSrc}, vm, false)[0]);
    CHECK(std::get<double>(vm.call(*gml, "numeros")) == 5 + 5 - 1 + 9 + 2 + 1 + 32);
    CHECK(std::fabs(std::get<double>(vm.call(*gml, "graus")) - (1 + 90 + 20)) < 1e-9);   // dcos(60)*2 = 1, 0,-4 = 90 graus
    CHECK(std::get<double>(vm.call(*gml, "distancia")) == 5 + 3);
    CHECK(std::get<bool>(vm.call(*gml, "sorteio")) == true);
    CHECK(std::get<std::string>(vm.call(*gml, "texto")) == "Doo46");                     // "D" + "oo" + posicao 4 + tamanho 6
    CHECK(std::get<double>(vm.call(*gml, "lista")) == 3 * 100 + 9 * 10 + 1);

    auto alvo = vm.instantiate(compileAll({alarmSrc}, vm, false)[0]);
    std::vector<std::shared_ptr<Instance>> alarmScene = {alvo};
    vm.call(*alvo, "create");   // quem arma o alarm[1] = 2
    CHECK(std::get<double>(vm.call(*alvo, "anda")) == 3 * 100 + 5 * 10 - 1);   // x/y/z escrevem em position
    CHECK((std::get<Vec3>(*alvo->field("position")) == Vec3{3, 5, -1}));
    tickAlarms(vm, alarmScene);
    CHECK(std::get<double>(*alvo->field("toques")) == 0);                       // alarm[1] = 2: ainda nao
    tickAlarms(vm, alarmScene);
    CHECK(std::get<double>(*alvo->field("toques")) == 1);                       // disparou e se rearmou com 3
    for (int i = 0; i < 3; i++) tickAlarms(vm, alarmScene);
    CHECK(std::get<double>(*alvo->field("toques")) == 2);

    auto dic = vm.instantiate(compileAll({dicSrc}, vm, false)[0]);
    CHECK(std::get<double>(vm.call(*dic, "cria")) == 7 * 1000 + 5 * 100 + 3 * 10 + 2);
    CHECK(std::get<std::string>(vm.call(*dic, "funcoes")) == "falsenilb1{b: 2}");
    CHECK(std::get<std::string>(vm.call(*dic, "compartilhado")) == "9struct");  // b = a aponta para o mesmo
    try { vm.call(*dic, "falta"); CHECK(false); }
    catch (const DooError& e) { CHECK(std::string(e.what()).find("não tem 'b'") != std::string::npos); }

    // Bytecode em arquivo: ida e volta dá o mesmo resultado, com herança, with, struct e nativas ligadas por nome
    {
        auto originais = compileAll({birdSrc, gmlSrc, dicSrc}, vm, false, {animalSrc});
        std::string bc = saveBytecode(originais, vm);
        auto lidos = loadBytecode(bc, vm, false, "jogo.doobc");
        CHECK(lidos.size() == originais.size() && lidos[0]->name == "Bird" && lidos[0]->kinds == originais[0]->kinds);
        auto ave = vm.instantiate(lidos[0]);
        CHECK(std::get<std::string>(vm.call(*ave, "describe")) == std::get<std::string>(vm.call(*vm.instantiate(originais[0]), "describe")));
        auto gml2 = vm.instantiate(lidos[1]);
        CHECK(std::get<std::string>(vm.call(*gml2, "texto")) == "Doo46");
        auto dic2 = vm.instantiate(lidos[2]);
        CHECK(std::get<double>(vm.call(*dic2, "cria")) == 7532);
        CHECK(saveBytecode(lidos, vm) == bc);  // salvar de novo o que foi lido dá os mesmos bytes

        // Arquivo de fora não é confiável: cortado, adulterado, de outra versão, pedindo firmware
        CHECK(loadFails(bc.substr(0, bc.size() / 2), vm, false, "cortado"));
        CHECK(loadFails("DOOBC", vm, false, "cortado"));
        CHECK(loadFails(std::string("OUTRO!") + bc.substr(6), vm, false, "não é um arquivo"));
        std::string outraVersao = bc;
        outraVersao[6] = 99;
        CHECK(loadFails(outraVersao, vm, false, "versão 99"));
        std::string sobra = bc + "x";
        CHECK(loadFails(sobra, vm, false, "sobrou"));
        auto fw = compileAll({{"fw.doo", "object Fw\nfunction f() { system_launch(\"a\") }"}}, vm, true);
        CHECK(loadFails(saveBytecode(fw, vm), vm, false, "exclusiva do firmware"));
        CHECK(loadBytecode(saveBytecode(fw, vm), vm, true, "fw.doobc").size() == 1);  // o firmware pode

        // um salto apontando para o meio de uma instrução: a carga recusa em vez de a VM executar lixo
        auto um = compileAll({{"s.doo", "object S\nfunction f(n) { while (n > 0) { n -= 1 } return n }"}}, vm, false);
        Function& f = um[0]->funcs[um[0]->funcIndex.at("f")];
        CHECK(f.code[0] == OP_GET_LOCAL && f.code[5] == OP_JF);  // n > 0 abre o laço: GET_LOCAL, CONST, GT, JF
        f.code[6] = 1;                                          // o JF agora cai no meio do GET_LOCAL
        CHECK(loadFails(saveBytecode(um, vm), vm, false, "operando inválido"));
        f.code[6] = 0;
        f.code.back() = OP_POP;                                 // sem o RET final, a VM andaria para fora do código
        CHECK(loadFails(saveBytecode(um, vm), vm, false, "termina sem return"));
    }

    auto birds = compileAll({birdSrc}, vm, false, {animalSrc});  // Animal comes from the library, like an SDK prefab
    CHECK(birds.size() == 2 && birds[0]->name == "Bird");
    auto bird = vm.instantiate(birds[0]);
    CHECK(std::get<std::string>(vm.call(*bird, "describe")) == "pássaro diz piu (2 patas) e 2 asas");
    std::vector<Value> isArgs = {Value(Ref{bird}), Value(std::string("Animal"))};
    CHECK(std::get<bool>(vm.natives[vm.nativeIndex.at("object_is")](*bird, isArgs)));
    try { vm.call(*bird, "boom"); CHECK(false); }
    catch (const DooError& e) { CHECK(std::string(e.what()).rfind("animal.doo:8:", 0) == 0); }  // inherited code: parent's file
    auto own = compileAll({{"meu.doo", "object Animal\nfunction name() { return \"meu\" }"}}, vm, false, {animalSrc});
    CHECK(own.size() == 1 && std::get<std::string>(vm.call(*vm.instantiate(own[0]), "name")) == "meu");  // program beats library
    SourceFile a = {"a.doo", "object A\nfunction name() { return 1 }"};
    CHECK(throwsAll({{"b.doo", "object B extends A\nfunction name(x) { return x }"}}, {a}, vm, "b.doo:2:"));  // override arity
    CHECK(throwsAll({{"c.doo", "object C extends Nada"}}, {}, vm, "c.doo:1:"));                                // unknown parent
    CHECK(throwsAll({{"d.doo", "object D extends A\nfunction f() { return super.f() }"}}, {a}, vm, "d.doo:2:"));  // nothing to super
    std::vector<Value> none;
    double r = std::get<double>(vm.natives[vm.nativeIndex.at("random")](*bird, none));
    CHECK(r >= 0 && r < 1);

    // SDK prefab ParticleSystem (the real file): a burst draws each live particle, then it removes itself
    int meshes = 0;
    vm.constants["mesh_cube"] = Value(0.0);
    vm.addNative("draw_mesh", [&](Instance&, std::vector<Value>&) { meshes++; return Value(); });
    vm.addNative("delta_time", [](Instance&, std::vector<Value>&) { return Value(0.1); });
    auto fx = vm.instantiate(compile(readPrefab("ParticleSystem"), "ParticleSystem.doo", vm, false));
    vm.call(*fx, "create");
    vm.call(*fx, "burst", {Value(16.0)});
    vm.call(*fx, "step");
    vm.call(*fx, "draw");
    CHECK(meshes == 16 && fx->alive);
    for (int i = 0; i < 9; i++) vm.call(*fx, "step");  // past the 0.8 s lifetime
    CHECK(!fx->alive);                                   // auto_destroy

    // SDK prefab AnimatedModel (arquivo real): anda nos quadros-chave e mistura um no outro
    std::string qa, qb;
    double mistura = -1;
    vm.addNative("draw_mesh_mix", [&](Instance&, std::vector<Value>& a) {
        qa = std::get<std::string>(a[0]);
        qb = std::get<std::string>(a[1]);
        mistura = std::get<double>(a[2]);
        return Value();
    });
    auto bicho = vm.instantiate(compile(readPrefab("AnimatedModel"), "AnimatedModel.doo", vm, false));
    auto lista = std::make_shared<Array>(Array{Value(std::string("a.obj")), Value(std::string("b.obj")), Value(std::string("c.obj"))});
    vm.call(*bicho, "play", {Value(lista), Value(10.0)});  // 10 quadros/s com delta_time 0.1 = 1 quadro por step
    vm.call(*bicho, "draw");
    CHECK(qa == "a.obj" && qb == "b.obj" && mistura == 0);
    vm.call(*bicho, "step");
    vm.call(*bicho, "step");
    vm.call(*bicho, "draw");
    CHECK(qa == "c.obj" && qb == "a.obj" && mistura == 0);   // o último mistura de volta no primeiro
    *bicho->field("fps") = Value(5.0);                       // meio quadro por step: cai no meio da mistura
    vm.call(*bicho, "step");
    vm.call(*bicho, "draw");
    CHECK(qa == "c.obj" && qb == "a.obj" && std::fabs(mistura - 0.5) < 1e-9);  // meio caminho entre os dois
    *bicho->field("smooth") = Value(false);
    vm.call(*bicho, "draw");
    CHECK(mistura == 0);                                     // troca seca: sem meio termo
    *bicho->field("loop") = Value(false);
    for (int i = 0; i < 20; i++) vm.call(*bicho, "step");
    CHECK(std::get<double>(*bicho->field("frame")) == 2 && !std::get<bool>(*bicho->field("playing")));

    // SDK UI prefabs (real files): the Canvas moves focus spatially, A clicks, left/right adjust a slider
    int pressed = -1;
    const char* buttons[] = {"btn_up", "btn_down", "btn_left", "btn_right", "btn_a", "btn_b", "btn_x", "btn_y", "btn_start"};
    for (int i = 0; i < 9; i++) vm.constants[buttons[i]] = Value(double(i));
    vm.addNative("button_check_pressed", [&](Instance&, std::vector<Value>& a) { return Value((int)argNum(a, 0) == pressed); });
    for (const char* n : {"draw_text", "draw_rectangle", "audio_play_sound", "audio_play_tone"}) vm.addNative(n, [](Instance&, std::vector<Value>&) { return Value(); });
    vm.addNative("string_width", [](Instance&, std::vector<Value>&) { return Value(0.0); });
    // medir texto é do simulador; aqui os prefabs só precisam que as funções existam
    vm.addNative("string_shorten", [](Instance&, std::vector<Value>& a) { return a.empty() ? Value() : a[0]; });
    vm.addNative("string_wrap", [](Instance&, std::vector<Value>& a) {
        auto l = std::make_shared<Array>();
        if (!a.empty()) l->push_back(a[0]);
        return Value(l);
    });
    vm.addNative("draw_sprite", [](Instance&, std::vector<Value>&) { return Value(false); });
    vm.addNative("delta_time_real", [](Instance&, std::vector<Value>&) { return Value(0.016); });
    std::vector<SourceFile> ui;
    for (const char* n : {"UIElement", "Text", "Image", "Button", "Slider", "TextField", "List", "Canvas"})
        ui.push_back({n, readPrefab(n)});
    const char* uiTest = "object UITest\nvar menu\nvar b1\nvar b2\nvar s\nfunction create() {\n menu = instance_create(Canvas)\n"
                         " b1 = menu.button(\"Um\", 100, 100, 200, 40)\n b2 = menu.button(\"Dois\", 100, 160, 200, 40)\n"
                         " s = menu.slider(\"Vol\", 100, 220, 200, 0, 100, 50)\n}";
    for (auto& d : compileAll({{"ui.doo", uiTest}}, vm, false, ui)) defs[d->name] = d;
    auto ut = spawn("UITest", {});
    auto canvas = std::get<Ref>(*ut->field("menu")).p.lock();
    auto step = [&](int button) { pressed = button; vm.call(*canvas, "step"); };
    auto uiField = [&](const char* ref, const char* f) { return *std::get<Ref>(*ut->field(ref)).p.lock()->field(f); };
    step(-1);          // nothing pressed: focus goes to the first button
    CHECK(std::get<double>(*canvas->field("focus")) == 0);
    step(1);           // down, down: the slider
    step(1);
    CHECK(std::get<double>(*canvas->field("focus")) == 2);
    step(3);           // right on the slider: 50 -> 60
    CHECK(std::get<double>(uiField("s", "value")) == 60 && std::get<bool>(uiField("s", "changed")));
    step(0);           // up to "Dois", then A
    step(4);
    CHECK(std::get<bool>(uiField("b2", "clicked")) && !std::get<bool>(uiField("b1", "clicked")));

    // TextField: o teclado na tela digita, apaga e devolve o texto de antes no B (e conta acento como 1 letra)
    auto campo = vm.instantiate(compileAll({{"TextField.doo", readPrefab("TextField")}}, vm, false, ui)[0]);
    vm.call(*campo, "activate");
    CHECK(std::get<bool>(vm.call(*campo, "holding")));
    auto tecla = [&](int b) { pressed = b; vm.call(*campo, "input"); pressed = -1; };
    tecla(4);                                        // A no "1" (canto do teclado)
    CHECK(std::get<std::string>(*campo->field("value")) == "1");
    for (int i = 0; i < 4; i++) tecla(1);            // desce até a linha dos acentos
    tecla(4);                                        // digita "á"
    CHECK(std::get<std::string>(*campo->field("value")) == "1á");
    std::vector<Value> umTexto = {*campo->field("value")};
    CHECK(std::get<double>(vm.natives[vm.nativeIndex.at("string_length")](*campo, umTexto)) == 2);  // 2 letras, 3 bytes
    tecla(6);                                        // X apaga uma letra inteira, não meio acento
    CHECK(std::get<std::string>(*campo->field("value")) == "1");
    tecla(5);                                        // B cancela: volta ao texto de antes e fecha
    CHECK(std::get<std::string>(*campo->field("value")) == "" && !std::get<bool>(vm.call(*campo, "holding")));

    // List: o direcional anda nas linhas e, na ponta, deixa o foco sair
    auto listaUi = vm.instantiate(compileAll({{"List.doo", readPrefab("List")}}, vm, false, ui)[0]);
    *listaUi->field("items") = Value(std::make_shared<Array>(Array{Value(std::string("um")), Value(std::string("dois")),
                                                                 Value(std::string("tres"))}));
    CHECK(!std::get<bool>(vm.call(*listaUi, "navigate", {Value(0.0), Value(-1.0)})));  // já está na primeira
    CHECK(std::get<bool>(vm.call(*listaUi, "navigate", {Value(0.0), Value(1.0)})));
    CHECK(std::get<bool>(vm.call(*listaUi, "navigate", {Value(0.0), Value(1.0)})));
    CHECK(std::get<double>(*listaUi->field("index")) == 2);
    CHECK(!std::get<bool>(vm.call(*listaUi, "navigate", {Value(0.0), Value(1.0)})));  // acabou: o foco sai


    for (auto& d : compileAll({levelSrc, enemySrc, ballSrc, floorSrc, hillSrc, chefeSrc, lacaioSrc, lacoSrc, logSrc}, vm, false)) defs[d->name] = d;
    auto level = spawn("Level", {});
    CHECK(std::get<std::string>(vm.call(*level, "report")) == "Enemy 65 2");

    auto chefe = spawn("Chefe", {});
    for (int i = 0; i < 3; i++) spawn("Lacaio", {double(i) * 5, 0, 0});
    CHECK(std::get<double>(vm.call(*chefe, "bate")) == 3);           // other.golpes contou os três
    CHECK(std::get<double>(vm.call(*chefe, "somaHp")) == 3 * 7);     // local total somado de dentro do with
    CHECK(std::get<std::string>(*chefe->field("ultimo")) == "ai7");  // grita() é a função do lacaio
    CHECK(std::get<double>(vm.call(*chefe, "perto")) == 11);         // o de x = 10 andou 1
    CHECK(std::get<double>(vm.call(*chefe, "derruba")) == 2);        // instance_destroy() dentro do with é do alvo
    CHECK(chefe->alive && std::get<bool>(vm.call(*chefe, "euMesmo")));
    CHECK(throws("object X\nfunction f() { with (X) { super.g() } }", vm, "x.doo:2:"));

    auto laco = spawn("Laco", {});
    CHECK(std::get<double>(vm.call(*laco, "quebra")) == (1 + 3) * 100 + 6);   // continue ainda roda o i++
    CHECK(std::get<double>(vm.call(*laco, "incrementa")) == 3 * 100 + 1 * 10 + 1);
    CHECK(std::get<std::string>(vm.call(*laco, "sinal", {Value(-2.0)})) == "negativo");
    CHECK(std::get<std::string>(vm.call(*laco, "sinal", {Value(0.0)})) == "zero");
    CHECK(std::get<double>(vm.call(*laco, "primeiroSo")) == 11);    // break no with devolve quem estava rodando
    CHECK(std::get<double>(vm.call(*laco, "pulaPrimeiro")) == 11);  // 2 lacaios vivos, pulou 1
    CHECK(throws("object X\nfunction f() {\n break }", vm, "x.doo:3:"));              // break fora de laço
    CHECK(throws("object X\nfunction f() { var a = [1]\n var b = a[0++] }", vm, "x.doo:3:"));  // ++ só como comando

    auto ball = spawn("Ball", {0, 3, 0});
    auto ground = spawn("Floor", {0, -0.5, 0});
    *ground->field("size") = Value(Vec3{10, 1, 10});
    for (int i = 0; i < 120; i++) physicsStep(vm, scene, 1.0 / 60);
    Vec3 p = std::get<Vec3>(*ball->field("position"));
    CHECK(std::fabs(p.y - 0.5) < 0.01 && p.x == 0);  // resting on the floor (radius 0.5)
    CHECK(std::get<bool>(*ball->field("grounded")));
    CHECK(std::get<double>(*ball->field("hits")) > 0);

    auto roller = spawn("Ball", {3, 0.5, 0});  // rolling into a wall stops at its face
    *roller->field("velocity") = Value(Vec3{5, 0, 0});
    auto wall = spawn("Floor", {4.5, 2, 0});
    *wall->field("size") = Value(Vec3{1, 4, 10});
    for (int i = 0; i < 60; i++) physicsStep(vm, scene, 1.0 / 60);
    CHECK(std::fabs(std::get<Vec3>(*roller->field("position")).x - 3.5) < 0.01);

    // Dois Rigidbody se empurram: nascem sobrepostos e se afastam até só encostar
    auto e1 = spawn("Ball", {200, 0.5, 0});
    auto e2 = spawn("Ball", {200.6, 0.5, 0});
    for (int i = 0; i < 40; i++) physicsStep(vm, scene, 1.0 / 60);
    double dx = std::get<Vec3>(*e2->field("position")).x - std::get<Vec3>(*e1->field("position")).x;
    CHECK(dx > 0.99 && dx < 1.02);  // raio 0.5 + raio 0.5

    // Caixa girada 30 graus em Z é uma rampa: dá pra ficar parado nela (30 < slope_limit 45), sem escorregar
    auto rampa = spawn("Floor", {300, 0, 0});
    *rampa->field("size") = Value(Vec3{10, 1, 4});
    *rampa->field("rotation") = Value(Vec3{0, 0, 30});
    auto naRampa = spawn("Ball", {300, 5, 0});
    for (int i = 0; i < 120; i++) physicsStep(vm, scene, 1.0 / 60);
    Vec3 pr = std::get<Vec3>(*naRampa->field("position"));
    CHECK(std::fabs(pr.x - 300) < 1e-6 && std::fabs(pr.y - 1 / std::cos(3.14159265358979 / 6)) < 0.01);  // topo + raio
    CHECK(std::get<bool>(*naRampa->field("grounded")));

    // A 60 graus é íngreme: escorrega ladeira abaixo e não conta como chão
    auto ladeira = spawn("Floor", {400, 0, 0});
    *ladeira->field("size") = Value(Vec3{20, 1, 4});
    *ladeira->field("rotation") = Value(Vec3{0, 0, 60});
    auto escorrega = spawn("Ball", {400, 5, 0});
    for (int i = 0; i < 60; i++) physicsStep(vm, scene, 1.0 / 60);  // cai (uns 33 quadros) e escorrega
    CHECK(std::get<Vec3>(*escorrega->field("position")).x < 399.5 && !std::get<bool>(*escorrega->field("grounded")));

    // Parede girada 45 graus em Y: bater nela de frente desvia para o lado, em vez de parar reto
    auto parede = spawn("Floor", {600, 0.5, 0});
    *parede->field("size") = Value(Vec3{1, 3, 10});
    *parede->field("rotation") = Value(Vec3{0, 45, 0});
    auto batedor = spawn("Ball", {597, 0.5, 0});
    *batedor->field("gravity") = Value(0.0);
    *batedor->field("velocity") = Value(Vec3{4, 0, 0});
    for (int i = 0; i < 60; i++) physicsStep(vm, scene, 1.0 / 60);
    CHECK(std::fabs(std::get<Vec3>(*batedor->field("position")).z) > 0.3);

    // Terreno íngreme (63 graus): também escorrega, enquanto a rampa suave abaixo segura parado
    auto morro = spawn("Hill", {500, 0, 0});
    auto subida = std::make_shared<Array>();
    for (int r = 0; r < 2; r++) subida->push_back(Value(std::make_shared<Array>(Array{Value(0.0), Value(1.0)})));
    *morro->field("heights") = Value(subida);
    *morro->field("size") = Value(Vec3{10, 20, 10});
    auto noMorro = spawn("Ball", {502, 25, 0});
    for (int i = 0; i < 120; i++) physicsStep(vm, scene, 1.0 / 60);  // cai (uns 61 quadros) e escorrega
    CHECK(std::get<Vec3>(*noMorro->field("position")).x < 501);

    // Massa: o mais pesado cede menos no empurrão, e massa 0 não sai do lugar
    auto leve = spawn("Ball", {800, 0.5, 0});
    auto pesada = spawn("Ball", {800.6, 0.5, 0});
    *pesada->field("mass") = Value(3.0);
    for (int i = 0; i < 40; i++) physicsStep(vm, scene, 1.0 / 60);
    double andouLeve = 800 - std::get<Vec3>(*leve->field("position")).x;
    double andouPesada = std::get<Vec3>(*pesada->field("position")).x - 800.6;
    CHECK(andouLeve > 0.28 && std::fabs(andouLeve - 3 * andouPesada) < 0.01);  // 3x mais leve, 3x mais empurrada

    auto fixa = spawn("Ball", {850, 0.5, 0});
    *fixa->field("mass") = Value(0.0);
    *fixa->field("gravity") = Value(0.0);
    auto bate = spawn("Ball", {849.4, 0.5, 0});
    *bate->field("gravity") = Value(0.0);
    for (int i = 0; i < 40; i++) physicsStep(vm, scene, 1.0 / 60);
    CHECK(std::get<Vec3>(*fixa->field("position")).x == 850);                        // não saiu do lugar
    CHECK(std::get<Vec3>(*bate->field("position")).x < 849.05);                       // cedeu sozinha

    // Cápsula deitada: girada 90 graus em Z, o topo dela fica no raio, não na metade da altura
    auto tronco = spawn("Log", {700, 0, 0});
    *tronco->field("height") = Value(4.0);
    *tronco->field("radius") = Value(0.5);
    *tronco->field("rotation") = Value(Vec3{0, 0, 90});
    auto emCima = spawn("Ball", {700.8, 5, 0});
    for (int i = 0; i < 120; i++) physicsStep(vm, scene, 1.0 / 60);
    CHECK(std::fabs(std::get<Vec3>(*emCima->field("position")).y - 1.0) < 0.02);      // 0,5 do tronco + 0,5 da bola

    // Terrain: a 2x2 heightmap ramp (0 -> 4 along x) far from the rest; the ball rests on the triangle's surface
    auto hill = spawn("Hill", {100, 0, 0});
    auto ramp = std::make_shared<Array>();
    for (int r = 0; r < 2; r++) ramp->push_back(Value(std::make_shared<Array>(Array{Value(0.0), Value(1.0)})));
    *hill->field("heights") = Value(ramp);
    *hill->field("size") = Value(Vec3{10, 4, 10});
    auto onHill = spawn("Ball", {100, 5, 0});
    auto offHill = spawn("Ball", {120, 5, 0});  // outside the terrain: nothing under it
    for (int i = 0; i < 90; i++) physicsStep(vm, scene, 1.0 / 60);
    CHECK(std::fabs(std::get<Vec3>(*onHill->field("position")).y - 2.5) < 0.01);  // ground 2.0 at the middle + radius
    CHECK(std::get<bool>(*onHill->field("grounded")) && std::get<Vec3>(*offHill->field("position")).y < 0);
    std::vector<Value> xz = {Value(102.5), Value(-2.5)};  // 75% along the ramp (x) -> height 0.75 * 4
    CHECK(std::get<double>(vm.natives[vm.nativeIndex.at("terrain_height")](*hill, xz)) == 3);

    // .obj: a quad (with a relative -1 index) fanned into 2 triangles, flat normal, material from the .mtl
    auto parts = parseObj("mtllib m.mtl\nv 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvt 0 0\nvt 1 1\nusemtl tijolo\nf 1/1 2/1 3/2 -1/2\n",
                          [](const std::string& f) { return f == "m.mtl" ? "newmtl tijolo\nKd 1 0.5 0\nmap_Kd tijolo.png\n" : ""; });
    CHECK(parts.size() == 1 && parts[0].tris.size() == 6);
    CHECK(parts[0].texture == "tijolo.png" && parts[0].color.y == 0.5);
    CHECK((parts[0].tris[0].normal == Vec3{0, 0, 1}));
    CHECK((parts[0].tris[5].pos == Vec3{0, 1, 0}) && parts[0].tris[5].u == 1);

    // .wav: a 16-byte PCM fmt, then an odd-sized chunk (padded to even) before the data
    auto le32 = [](uint32_t v) { return std::string(reinterpret_cast<const char*>(&v), 4); };
    Wav w = parseWav("RIFF" + le32(0) + "WAVE" + "fmt " + le32(16) + std::string(16, '\x01') + "LIST" + le32(3) + "abc" +
                     '\0' + "data" + le32(4) + "wxyz");
    CHECK(w.format.size() == 18 && w.format[17] == 0 && w.format[0] == 1);
    CHECK(std::string(w.data.begin(), w.data.end()) == "wxyz");

    // save data round-trip: exact numbers, strings with escapes, bools
    std::map<std::string, Value> save = {{"x", Value(0.1 + 0.2)}, {"nome", Value(std::string("a\\b\n\tc\""))}, {"ok", Value(true)}};
    auto back = decodeSave(encodeSave(save));
    CHECK(back.size() == 3 && std::get<double>(back["x"]) == 0.1 + 0.2);
    CHECK(std::get<std::string>(back["nome"]) == "a\\b\n\tc\"" && std::get<bool>(back["ok"]));

    // texto na tela: quebra de linha e "..." com um medidor falso de 10 px por caractere UTF-8
    MedeTexto mede = [](const std::string& t) {
        double n = 0;
        for (size_t i = 0; i < t.size(); i++) n += ((unsigned char)t[i] & 0xC0) != 0x80;  // conta caracteres
        return n * 10;
    };
    auto linhas = quebraLinhas("um dois tres quatro", 100, mede);   // "um dois" = 70, com "tres" passaria de 100
    CHECK(linhas.size() == 3 && linhas[0] == "um dois" && linhas[1] == "tres" && linhas[2] == "quatro");
    CHECK(quebraLinhas("palavramuitolonga", 50, mede).size() == 1);  // não pica palavra: vaza numa linha só
    CHECK(quebraLinhas("   ", 50, mede).empty());
    CHECK(encurtaTexto("curto", 100, mede) == "curto");              // já cabe: sai igual
    CHECK(encurtaTexto("abcdefgh", 60, mede) == "abc...");            // 6 caracteres = 60
    CHECK(encurtaTexto("ação!!!!", 60, mede) == "açã...");             // corta caractere inteiro: o "ç" sai vivo

    puts("doo_test: ok");
    return 0;
}
