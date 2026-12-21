#include "compiler.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cmath>
#include <functional>
#include <cstring>
#include <unordered_set>

// ---------- lexer ----------

struct Token {
    enum Kind { Ident, Num, Str, Punct, End } kind;
    std::string text;
    double num;
    int line;
};

static std::vector<Token> lex(const std::string& s, const std::string& file) {
    static const char* ops[] = {"??", "++", "--", "==", "!=", "<=", ">=", "&&", "||", "+=", "-=", "*=", "/=", "(", ")", "{",
                                "}", "[", "]", ",", ".", ";", "+", "-", "*", "/", "%", "<", ">", "=", "!", "?", ":"};
    std::vector<Token> out;
    int line = 1;
    size_t i = s.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;  // skip UTF-8 BOM
    auto fail = [&](const std::string& m) { return DooError(file + ":" + std::to_string(line) + ": " + m); };
    while (i < s.size()) {
        char c = s[i];
        if (c == '\n') { line++; i++; }
        else if (isspace((unsigned char)c)) i++;
        else if (s.compare(i, 2, "//") == 0) { while (i < s.size() && s[i] != '\n') i++; }
        else if(s.compare(i,2,"/*")==0){
            i+=2;
            while(i<s.size()&&s.compare(i,2,"*/")){if(s[i++]=='\n')++line;}
            if(i>=s.size())throw fail("comentário não terminado");
            i+=2;
        }
        else if(s.compare(i,3,"\"\"\"")==0){
            auto begin=i+3,end=s.find("\"\"\"",begin);
            if(end==std::string::npos)throw fail("texto multilinha não terminado");
            out.push_back({Token::Str,s.substr(begin,end-begin),0,line});
            line+=std::count(s.begin()+begin,s.begin()+end,'\n');i=end+3;
        }
        else if(s.compare(i,2,"$\"")==0){
            i+=2;
            out.push_back({Token::Punct,"(",0,line});
            std::string part;
            while(i<s.size()&&s[i]!='"'){
                if(s[i]=='\n')throw fail("interpolação sem fechamento");
                if(s[i]=='\\'&&i+1<s.size()){char c=s[i+1];part+=c=='n'?'\n':c=='t'?'\t':c;i+=2;continue;}
                if(s[i]!='{'){part+=s[i++];continue;}
                auto end=s.find('}',++i);
                if(end==std::string::npos||end==i||s.find_first_of("\n\"",i)<end)throw fail("expressão de interpolação inválida");
                out.push_back({Token::Str,part,0,line});part.clear();
                out.push_back({Token::Punct,"+",0,line});
                out.push_back({Token::Ident,"string",0,line});
                out.push_back({Token::Punct,"(",0,line});
                auto inner=lex(s.substr(i,end-i),file);inner.pop_back();
                for(auto& tk:inner){tk.line=line;out.push_back(tk);}
                out.push_back({Token::Punct,")",0,line});
                out.push_back({Token::Punct,"+",0,line});i=end+1;
            }
            if(i==s.size())throw fail("interpolação sem fechamento");
            ++i;out.push_back({Token::Str,part,0,line});out.push_back({Token::Punct,")",0,line});
        }
        else if (isdigit((unsigned char)c)) {  // strtod also reads hex colors like 0xFF8800
            char* end;
            double v = strtod(s.c_str() + i, &end);
            if(!std::isfinite(v))throw fail("número fora do intervalo");
            size_t n = end - (s.c_str() + i);
            out.push_back({Token::Num, s.substr(i, n), v, line});
            i += n;
        } else if (isalpha((unsigned char)c) || c == '_') {
            size_t j = i;
            while (j < s.size() && (isalnum((unsigned char)s[j]) || s[j] == '_')) j++;
            out.push_back({Token::Ident, s.substr(i, j - i), 0, line});
            i = j;
        } else if (c == '"') {
            std::string str;
            for (i++; i < s.size() && s[i] != '"' && s[i] != '\n'; i++) {
                if (s[i] == '\\' && i + 1 < s.size()) {
                    char e = s[++i];
                    str += e == 'n' ? '\n' : e == 't' ? '\t' : e;
                } else str += s[i];
            }
            if (i >= s.size() || s[i] != '"') throw fail("string sem aspas de fechamento");
            i++;
            out.push_back({Token::Str, str, 0, line});
        } else {
            const char* op = nullptr;
            for (const char* o : ops) if (s.compare(i, strlen(o), o) == 0) { op = o; break; }
            if (!op) throw fail(std::string("caractere inesperado '") + c + "'");
            out.push_back({Token::Punct, op, 0, line});
            i += strlen(op);
        }
    }
    out.push_back({Token::End, "fim do arquivo", 0, line});
    return out;
}

std::set<std::string> completeD(const VM& vm,const std::string& source){
    size_t cut=source.size();
    while(cut&&(isalnum((unsigned char)source[cut-1])||source[cut-1]=='_'))--cut;
    const auto prefix=source.substr(cut);
    std::set<std::string> result;
    auto add=[&](const std::string& s){if(s.compare(0,prefix.size(),prefix)==0)result.insert(s);};
    for(auto& p:vm.nativeIndex)add(p.first);
    for(auto& p:vm.constants)add(p.first);
    for(auto& p:vm.components)add(p.first);
    for(auto s:{"fn","match","interface","implements","export","enum","extends","var","const","object","function","import","as","use","if","else","for","in","while","break","continue","return","true","false","nil"})add(s);
    std::vector<std::set<std::string>> scopes(1);
    auto tokens=lex(source.substr(0,cut),"complete");
    std::string prev;
    for(auto& t:tokens){
        if(t.kind==Token::Punct&&t.text=="{")scopes.emplace_back();
        if(t.kind==Token::Punct&&t.text=="}"&&scopes.size()>1)scopes.pop_back();
        if(t.kind==Token::Ident&&(prev=="var"||prev=="const"||prev=="function"||prev=="object"||prev=="as"))scopes.back().insert(t.text);
        prev=t.text;
    }
    for(auto& scope:scopes)for(auto& name:scope)add(name);
    return result;
}

// ---------- parser -> AST ----------

enum class K { Lit, Name, Member, Index, Call, Array, Unary, Binary, Var, Assign, If, While, For, ForEach, Return, Block, Expr, With, Break, Continue, Ternary, Struct, Lambda, Unpack, Match };

// Generic AST node. kids layout per kind:
//   Member: [obj] text=member   Index: [arr, i]   Call: [callee, args...]   Unary/Binary: operands, text=op
//   Var: [init?] text=name   Assign: [target, value] text=op   If: [cond, then, else?]   While: [cond, body]
//   For: [init|null, cond|null, step|null, body]   Return: [value?]   Block: stmts   Expr: [expr]   With: [alvo, body]   Ternary: [cond, sim, nao]   Struct: [chave, valor, chave, valor...]
struct Node {
    K kind;
    int line;
    std::string text;
    std::string annotation,argName;
    std::vector<std::string> names,types;
    Value value;  // Lit
    std::vector<std::unique_ptr<Node>> kids;
};
using P = std::unique_ptr<Node>;

struct FuncDecl {
    std::string name;
    std::vector<std::string> params,types;
    std::vector<P> defaults;
    std::string result;
    P body;
    int line = 0;
};

struct FieldDecl {
    std::string name;
    std::string annotation;
    P init;  // null: starts as nil
};

// One parsed .doo file, before its parent (extends) is merged in.
struct Parsed {
    std::string name, parent, file;
    std::map<std::string,int> requirements;
    std::vector<std::string> contracts;
    std::map<std::string,std::map<std::string,int>> interfaces;
    std::map<std::string,double> enumValues;
    bool exported=false;
    std::map<std::string, std::pair<std::string,int>> imports;
    int line = 1;  // of the `object` declaration
    std::vector<std::string> uses;
    std::vector<FieldDecl> fields;
    std::vector<FuncDecl> decls;
};

struct Parser {
    std::vector<Token> t;
    size_t p;
    std::string file;

    const Token& peek() const { return t[p]; }
    bool is(const char* s) const { return (t[p].kind == Token::Punct || t[p].kind == Token::Ident) && t[p].text == s; }
    bool accept(const char* s) { return is(s) ? (p++, true) : false; }
    DooError err(const std::string& m) const { return DooError(file + ":" + std::to_string(t[p].line) + ": " + m); }
    void expect(const char* s) {
        if (!accept(s)) throw err(std::string("esperado '") + s + "', encontrado '" + t[p].text + "'");
    }
    std::string ident() {
        if (t[p].kind != Token::Ident) throw err("esperado um nome, encontrado '" + t[p].text + "'");
        return t[p++].text;
    }
    // Nodes are created right after consuming their first token, so the previous token holds their line.
    P node(K k, std::string text = {}) {
        auto n = std::make_unique<Node>();
        n->kind = k;
        n->line = t[p - 1].line;
        n->text = std::move(text);
        return n;
    }

    std::string typeName(int level=0){
        if(level>12)throw err("tipo aninhado demais");
        auto name=ident();
        static const std::set<std::string> valid={"any","nil","number","bool","string","record","array","fn","vec3","ref"};
        if(!valid.count(name))throw err("tipo desconhecido: "+name);
        if(name=="array"&&accept("<")){name+="<"+typeName(level+1)+">";expect(">");}
        if(accept("?"))name+="?";
        return name;
    }
    std::string annotation(){return accept(":")?typeName():"";}
    P block() {
        expect("{");
        auto n = node(K::Block);
        while (!accept("}")) {
            if (peek().kind == Token::End) throw err("faltou fechar '}'");
            if (!accept(";")) n->kids.push_back(statement());
        }
        return n;
    }

    P statement() {
        if (is("{")) return block();
        if (accept("if")) {
            auto n = node(K::If);
            expect("(");
            n->kids.push_back(expr());
            expect(")");
            n->kids.push_back(statement());
            if (accept("else")) n->kids.push_back(statement());
            return n;
        }
        if (accept("while")) {
            auto n = node(K::While);
            expect("(");
            n->kids.push_back(expr());
            expect(")");
            n->kids.push_back(statement());
            return n;
        }
        if (accept("for")) {
            auto n = node(K::For);
            expect("(");
            // for (item in lista) ou for (indice, item in lista).
            if (peek().kind == Token::Ident && (t[p+1].text == "in" || t[p+1].text == ",")) {
                n->kind = K::ForEach;
                n->text = ident();
                if (accept(",")) {
                    n->kids.push_back(node(K::Name, n->text));
                    n->text = ident();
                    if (n->kids.front()->text == n->text) throw err("índice e item precisam de nomes distintos");
                } else n->kids.push_back(nullptr);
                expect("in");
                n->kids.push_back(expr());
                expect(")");
                n->kids.push_back(statement());
                return n;
            }
            n->kids.push_back(is(";") ? nullptr : simple());
            expect(";");
            n->kids.push_back(is(";") ? nullptr : expr());
            expect(";");
            n->kids.push_back(is(")") ? nullptr : simple());
            expect(")");
            n->kids.push_back(statement());
            return n;
        }
        if (accept("break")) return node(K::Break);
        if (accept("continue")) return node(K::Continue);
        if (accept("with")) {  // with (Inimigo) { hp -= 1 }: o bloco roda como cada um deles, como na GML
            auto n = node(K::With);
            expect("(");
            n->kids.push_back(expr());
            expect(")");
            n->kids.push_back(statement());
            return n;
        }
        if (accept("return")) {
            auto n = node(K::Return);
            if (!is("}") && !is(";")) n->kids.push_back(expr());
            return n;
        }
        return simple();
    }

    // var declaration, assignment, or expression statement (also used in for headers)
    P simple() {
        if (accept("var")||accept("const")) {
            bool fixed=t[p-1].text=="const";
            if(is("[")||is("{")){
                bool array=accept("[");if(!array)expect("{");
                auto n=node(K::Unpack,array?"array":"record");n->value=Value(fixed);
                do n->names.push_back(ident());while(accept(","));
                expect(array?"]":"}");expect("=");n->kids.push_back(expr());return n;
            }
            auto n = node(K::Var, ident());n->value=Value(fixed);n->annotation=annotation();
            if(fixed&&!is("="))throw err("const exige valor inicial");
            if (accept("=")) n->kids.push_back(expr());
            return n;
        }
        if (accept("++") || accept("--")) return increment(expr(), t[p - 1].text);  // ++i
        P e = expr();
        if (accept("++") || accept("--")) return increment(std::move(e), t[p - 1].text);  // i++
        for (const char* op : {"=", "+=", "-=", "*=", "/="}) {
            if (!accept(op)) continue;
            if (e->kind != K::Name && e->kind != K::Index && e->kind != K::Member)
                throw err("só dá pra atribuir a variável, elemento de array ou v.x/.y/.z");
            auto n = node(K::Assign, op);
            n->kids.push_back(std::move(e));
            n->kids.push_back(expr());
            return n;
        }
        auto n = node(K::Expr);
        n->kids.push_back(std::move(e));
        return n;
    }

    // i++ é i += 1 (só como comando: não vale dentro de uma expressão, como a[i++])
    P increment(P alvo, const std::string& op) {
        if (alvo->kind != K::Name && alvo->kind != K::Index && alvo->kind != K::Member)
            throw err("só dá pra usar " + op + " em variável, elemento de array ou membro");
        auto n = node(K::Assign, op == "++" ? "+=" : "-=");
        auto um = node(K::Lit);
        um->value = Value(1.0);
        n->kids.push_back(std::move(alvo));
        n->kids.push_back(std::move(um));
        return n;
    }

    P expr() {  // cond ? sim : nao, com a menor precedência (e da direita para a esquerda)
        P c = binary(0);
        if (!accept("?")) return c;
        auto n = node(K::Ternary);
        n->kids.push_back(std::move(c));
        n->kids.push_back(expr());
        expect(":");
        n->kids.push_back(expr());
        return n;
    }

    P binary(size_t level) {
        static const std::vector<std::vector<const char*>> levels = {
            {"??"}, {"||"}, {"&&"}, {"==", "!="}, {"<", "<=", ">", ">="}, {"+", "-"}, {"*", "/", "%"}};
        if (level == levels.size()) return unary();
        P left = binary(level + 1);
        for (;;) {
            auto op = std::find_if(levels[level].begin(), levels[level].end(), [&](const char* o) { return is(o); });
            if (op == levels[level].end()) return left;
            p++;
            auto n = node(K::Binary, *op);
            n->kids.push_back(std::move(left));
            n->kids.push_back(binary(level + 1));
            left = std::move(n);
        }
    }

    P unary() {
        if (accept("-") || accept("!")) {
            auto n = node(K::Unary, t[p - 1].text);
            n->kids.push_back(unary());
            return n;
        }
        return postfix();
    }

    P postfix() {
        P e = primary();
        for (;;) {
            // '(' and '[' only continue an expression on the same line (no semicolons in Doo)
            bool sameLine = t[p].line == t[p - 1].line;
            if (sameLine && accept("(")) {
                auto n = node(K::Call);
                n->kids.push_back(std::move(e));
                if (!accept(")")) {
                    do {
                        std::string key;
                        if(peek().kind==Token::Ident&&t[p+1].text==":"){key=ident();expect(":");}
                        auto arg=expr();arg->argName=key;n->kids.push_back(std::move(arg));
                    }while(accept(","));
                    expect(")");
                }
                e = std::move(n);
            } else if (sameLine && accept("[")) {
                auto n = node(K::Index);
                n->kids.push_back(std::move(e));
                n->kids.push_back(expr());
                expect("]");
                e = std::move(n);
            } else if (accept(".")) {
                auto n = node(K::Member);
                n->kids.push_back(std::move(e));
                n->text = ident();
                e = std::move(n);
            } else {
                return e;
            }
        }
    }

    P primary() {
        const Token& tk = t[p];
        auto lit = [&](Value v) { p++; auto n = node(K::Lit); n->value = std::move(v); return n; };
        if(is("fn")&&t[p+1].text=="("){
            ++p;auto n=node(K::Lambda);expect("(");
            if(!accept(")")){
                do {n->names.push_back(ident());n->types.push_back(annotation());}while(accept(","));
                expect(")");
            }
            n->annotation=annotation();n->kids.push_back(block());return n;
        }
        if(is("match")&&t[p+1].text=="("){
            ++p;auto n=node(K::Match);expect("(");n->kids.push_back(expr());expect(")");expect("{");
            while(!accept("else")){
                n->kids.push_back(expr());expect(":");n->kids.push_back(expr());expect(",");
            }
            expect(":");n->kids.push_back(expr());expect("}");return n;
        }
        if (tk.kind == Token::Num) return lit(Value(tk.num));
        if (tk.kind == Token::Str) return lit(Value(tk.text));
        if (is("true")) return lit(Value(true));
        if (is("false")) return lit(Value(false));
        if (is("nil")) return lit(Value());
        if (accept("(")) {
            P e = expr();
            expect(")");
            return e;
        }
        if (accept("{")) {  // { hp: 10, "nome completo": "Ana" }: só aparece onde cabe uma expressão
            auto n = node(K::Struct);
            if (!accept("}")) {
                do {
                    auto chave = node(K::Lit);
                    if (t[p].kind != Token::Ident && t[p].kind != Token::Str) throw err("chave do struct: nome ou texto");
                    chave->value = Value(t[p++].text);
                    n->kids.push_back(std::move(chave));
                    expect(":");
                    n->kids.push_back(expr());
                } while (accept(","));
                expect("}");
            }
            return n;
        }
        if (accept("[")) {
            auto n = node(K::Array);
            if (!accept("]")) {
                do n->kids.push_back(expr()); while (accept(","));
                expect("]");
            }
            return n;
        }
        if (tk.kind == Token::Ident) {
            p++;
            return node(K::Name, tk.text);
        }
        throw err("inesperado: '" + tk.text + "'");
    }
};

// ---------- AST -> bytecode ----------

static int binop(const std::string& op) {
    static const std::unordered_map<std::string, int> ops = {
        {"+", OP_ADD}, {"-", OP_SUB}, {"*", OP_MUL}, {"/", OP_DIV}, {"%", OP_MOD}, {"==", OP_EQ},
        {"!=", OP_NE}, {"<", OP_LT}, {"<=", OP_LE}, {">", OP_GT}, {">=", OP_GE}};
    return ops.at(op);
}

struct Codegen {
    ObjectDef& obj;
    const VM& vm;
    bool privileged;
    const std::unordered_set<std::string>& objects;  // object names of the program: spawn(Enemy, ...)
    const std::vector<const Parsed*>& chain;          // base first; the last one is `obj`
    size_t owner = 0;                                 // whose code is being compiled (for super and errors)
    Function* f = nullptr;
    std::vector<std::pair<std::string, int>> scope;  // visible locals -> slot
    int line = 0;
    std::unordered_set<int> immutable;
    int withDepth = 0;  // > 0: dentro de with, onde campos e funções são de quem o bloco está rodando como
    struct Laco {
        std::vector<int> saidas, voltas;  // saltos de break e de continue, ajustados quando o laço termina
        bool with = false;                // sair de um with precisa devolver quem estava rodando
    };
    std::vector<Laco> lacos;

    void apontar(const std::vector<int>& saltos, int destino) {
        for (int slot : saltos) f->code[slot] = destino;
    }

    DooError err(const std::string& m) const { return DooError(chain[owner]->file + ":" + std::to_string(line) + ": " + m); }
    void emit(int x) { f->code.push_back(x); f->lines.push_back(line); }
    void emit(int op, int a) { emit(op); emit(a); }
    int here() const { return (int)f->code.size(); }
    int jump(int op) { emit(op, -1); return here() - 1; }  // returns the operand to patch
    void patch(int slot) { f->code[slot] = here(); }
    int constant(const Value& v) { f->consts.push_back(v); return (int)f->consts.size() - 1; }

    int local(const std::string& n) const {
        for (auto it = scope.rbegin(); it != scope.rend(); ++it) if (it->first == n) return it->second;
        return -1;
    }
    int field(const std::string& n) const {
        auto it = std::find(obj.fields.begin(), obj.fields.end(), n);
        return it == obj.fields.end() ? -1 : (int)(it - obj.fields.begin());
    }
    int declare(const std::string& n) { scope.push_back({n, f->nlocals}); return f->nlocals++; }

    std::map<int,std::string> checks;
    std::string resultType;
    std::string fieldType(const std::string& name)const{
        for(auto a=chain.rbegin();a!=chain.rend();++a)for(auto& d:(*a)->fields)if(d.name==name)return d.annotation;
        return {};
    }
    std::string infer(const Node* e){
        if(!e)return "nil";
        if(e->kind==K::Lit){
            static const char* types[]={"nil","bool","number","string","array","vec3","ref","record"};
            return types[e->value.index()];
        }
        if(e->kind==K::Name){int i=local(e->text);if(i>=0)return checks[i];}
        if(e->kind==K::Array)return "array";
        if(e->kind==K::Struct)return "record";
        if(e->kind==K::Binary){
            auto& op=e->text;
            if(op=="=="||op=="!="||op=="<"||op==">"||op==">="||op=="<=")return "bool";
            if(op=="+"||op=="-"||op=="*"||op=="/"||op=="%"){
                auto l=infer(e->kids[0].get()),r=infer(e->kids[1].get());
                if(l=="number"&&r==l)return l;
                if(op=="+"&&l=="string"&&r==l)return l;
            }
        }
        return {};
    }
    void staticCheck(std::string t,const Node* e){
        if(t.empty()||t=="any")return;
        auto got=infer(e);
        if(got.empty()||got=="any"||got.back()=='?')return;
        if(t.back()=='?'){if(got=="nil")return;t.pop_back();}
        if(t.rfind("array<",0)==0&&got.rfind("array",0)==0){
            if(e&&e->kind==K::Array)for(auto& k:e->kids)staticCheck(t.substr(6,t.size()-7),k.get());
            return;
        }
        if(t=="array"&&got.rfind("array<",0)==0)return;
        if(t=="record"&&got=="fn")return;
        if(t!=got)throw err("tipo esperado: "+t+", recebido: "+got);
    }
    void check(const std::string& t){
        if(!t.empty()&&t!="any"){emit(OP_CONST,constant(Value(t)));native("__typed",2);}
    }
    void function(Function& fn, const std::vector<std::string>& params, const Node* body,const std::vector<std::string>& types,const std::string& result) {
        f = &fn;
        scope.clear();immutable.clear();
        checks.clear();resultType=result;line=body->line;
        for(size_t i=0;i<params.size();++i){
            int slot=declare(params[i]);
            if(!types[i].empty()){
                checks[slot]=types[i];emit(OP_GET_LOCAL,slot);check(types[i]);emit(OP_SET_LOCAL,slot);
            }
        }
        stmt(body);
        emit(OP_NIL);check(resultType);
        emit(OP_RET);
    }

    void stmt(const Node* n) {
        line = n->line;
        switch (n->kind) {
        case K::Block: {
            size_t mark = scope.size();
            for(auto& k:n->kids){stmt(k.get());if(k->kind==K::Return||k->kind==K::Break||k->kind==K::Continue)break;}
            scope.resize(mark);
            break;
        }
        case K::Unpack:{
            expr(n->kids.front().get());
            int temp=f->nlocals++;emit(OP_SET_LOCAL,temp);
            for(size_t i=0;i<n->names.size();++i){
                emit(OP_GET_LOCAL,temp);
                if(n->text=="array"){emit(OP_CONST,constant(Value(double(i))));emit(OP_INDEX);}
                else emit(OP_GET_MEMBER,constant(Value(n->names[i])));
                int slot=declare(n->names[i]);if(std::get<bool>(n->value))immutable.insert(slot);
                emit(OP_SET_LOCAL,slot);
            }
            break;
        }
        case K::Var: {
            if (n->kids.empty()) emit(OP_NIL); else expr(n->kids[0].get());
            staticCheck(n->annotation,n->kids.empty()?nullptr:n->kids[0].get());
            check(n->annotation);int slot=declare(n->text);checks[slot]=n->annotation;if(auto v=std::get_if<bool>(&n->value);v&&*v)immutable.insert(slot);emit(OP_SET_LOCAL,slot);  // declared after the initializer: `var x = x` reads the outer x
            break;
        }
        case K::Assign: assign(n); break;
        case K::Expr: expr(n->kids[0].get()); emit(OP_POP); break;
        case K::With: with(n); break;
        case K::Break:
        case K::Continue: {
            if (lacos.empty()) throw err(std::string(n->kind == K::Break ? "break" : "continue") + " fora de um laço");
            if (lacos.back().with) emit(OP_WITH_RESTORE);
            int salto = jump(OP_JMP);
            (n->kind == K::Break ? lacos.back().saidas : lacos.back().voltas).push_back(salto);
            break;
        }
        case K::If: {
            expr(n->kids[0].get());
            int jf = jump(OP_JF);
            stmt(n->kids[1].get());
            if (n->kids.size() > 2) {
                int end = jump(OP_JMP);
                patch(jf);
                stmt(n->kids[2].get());
                patch(end);
            } else {
                patch(jf);
            }
            break;
        }
        case K::While: {
            int top = here();
            expr(n->kids[0].get());
            int jf = jump(OP_JF);
            lacos.emplace_back();
            stmt(n->kids[1].get());
            Laco l = std::move(lacos.back());
            lacos.pop_back();
            apontar(l.voltas, top);
            emit(OP_JMP, top);
            patch(jf);
            apontar(l.saidas, here());
            break;
        }
        case K::ForEach: {
            size_t mark = scope.size();
            expr(n->kids[1].get());
            int list = declare(" for.list"), cursor = declare(" for.cursor"), count = declare(" for.count");
            emit(OP_SET_LOCAL, list);
            emit(OP_GET_LOCAL, list);
            native("array_length", 1);
            emit(OP_SET_LOCAL, count);
            emit(OP_CONST, constant(Value(0.0)));
            emit(OP_SET_LOCAL, cursor);
            int top = here();
            emit(OP_GET_LOCAL, cursor);
            emit(OP_GET_LOCAL, count);
            emit(OP_LT);
            int end = jump(OP_JF);
            // A remoção de elementos encurta o laço. Inserções não aumentam o limite inicial.
            emit(OP_GET_LOCAL, cursor);
            emit(OP_GET_LOCAL, list);
            native("array_length", 1);
            emit(OP_LT);
            int shortEnd = jump(OP_JF);
            if (n->kids[0]) {
                emit(OP_GET_LOCAL, cursor);
                emit(OP_SET_LOCAL, declare(n->kids[0]->text));
            }
            emit(OP_GET_LOCAL, list);
            emit(OP_GET_LOCAL, cursor);
            emit(OP_INDEX);
            int item = declare(n->text);
            emit(OP_SET_LOCAL, item);
            lacos.emplace_back();
            stmt(n->kids[2].get());
            Laco l = std::move(lacos.back());
            lacos.pop_back();
            apontar(l.voltas, here());
            line = n->line;
            emit(OP_GET_LOCAL, cursor);
            emit(OP_CONST, constant(Value(1.0)));
            emit(OP_ADD);
            emit(OP_SET_LOCAL, cursor);
            emit(OP_JMP, top);
            patch(end);
            patch(shortEnd);
            apontar(l.saidas, here());
            emit(OP_NIL); emit(OP_SET_LOCAL, list);
            emit(OP_NIL); emit(OP_SET_LOCAL, item);
            scope.resize(mark);
            break;
        }
        case K::For: {
            size_t mark = scope.size();
            if (n->kids[0]) stmt(n->kids[0].get());
            int top = here(), jf = -1;
            if (n->kids[1]) { expr(n->kids[1].get()); jf = jump(OP_JF); }
            lacos.emplace_back();
            stmt(n->kids[3].get());
            Laco l = std::move(lacos.back());
            lacos.pop_back();
            apontar(l.voltas, here());  // continue ainda roda o passo (i += 1)
            if (n->kids[2]) stmt(n->kids[2].get());
            emit(OP_JMP, top);
            if (jf >= 0) patch(jf);
            apontar(l.saidas, here());
            scope.resize(mark);
            break;
        }
        case K::Return:
            if (n->kids.empty()) emit(OP_NIL); else expr(n->kids[0].get());
            staticCheck(resultType,n->kids.empty()?nullptr:n->kids[0].get());check(resultType);emit(OP_RET);
            break;
        default: throw err("isso não é um comando");
        }
    }

    // with (alvo) corpo: vira a lista de instâncias (uma foto, tirada na entrada) e um laço que roda o corpo
    // como cada uma. Os locais da função continuam visíveis lá dentro, como na GML.
    void with(const Node* n) {
        expr(n->kids[0].get());
        native("__with_targets", 1);
        size_t mark = scope.size();
        int lista = declare(" with.lista"), i = declare(" with.i");  // com espaço: nenhum código escreve esse nome
        emit(OP_SET_LOCAL, lista);
        emit(OP_CONST, constant(Value(0.0)));
        emit(OP_SET_LOCAL, i);
        int topo = here();
        emit(OP_GET_LOCAL, i);
        emit(OP_GET_LOCAL, lista);
        native("array_length", 1);
        emit(OP_LT);
        int fim = jump(OP_JF);
        emit(OP_GET_LOCAL, lista);
        emit(OP_GET_LOCAL, i);
        emit(OP_INDEX);
        int pula = jump(OP_WITH_SELF);
        lacos.push_back({{}, {}, true});
        withDepth++;
        stmt(n->kids[1].get());
        withDepth--;
        Laco l = std::move(lacos.back());
        lacos.pop_back();
        line = n->line;
        emit(OP_WITH_RESTORE);
        patch(pula);
        apontar(l.voltas, here());  // continue: próximo alvo
        emit(OP_GET_LOCAL, i);
        emit(OP_CONST, constant(Value(1.0)));
        emit(OP_ADD);
        emit(OP_SET_LOCAL, i);
        emit(OP_JMP, topo);
        patch(fim);
        apontar(l.saidas, here());
        scope.resize(mark);
    }


    // Dentro de with o tipo do alvo não é conhecido na compilação, então campo é por nome em quem roda (x/y/z
    // viram position na VM). Membro vazio = o próprio campo (hp -= 1); senão, membro dele (velocity.y = 9).
    void assignSelf(const std::string& base, const std::string& membro, const std::string& op, const Node* valor) {
        int kb = constant(Value(base));
        emit(OP_SELF);
        if (membro.empty()) {
            if (!op.empty()) {
                emit(OP_SELF);
                emit(OP_GET_MEMBER, kb);
            }
        } else {
            emit(OP_SELF);
            emit(OP_GET_MEMBER, kb);
            if (!op.empty()) {
                emit(OP_DUP);
                emit(OP_GET_MEMBER, constant(Value(membro)));
            }
        }
        expr(valor);
        if (!op.empty()) emit(binop(op));
        if (!membro.empty()) emit(OP_SET_MEMBER, constant(Value(membro)));
        emit(OP_SET_MEMBER, kb);
        emit(OP_POP);
    }

    // position.x/y/z quando o objeto não declarou x/y/z: devolve o slot de position, senão -1
    int xyz(const std::string& name) const {
        if (name != "x" && name != "y" && name != "z") return -1;
        return field("position");
    }

    void assign(const Node* n) {
        Node* target = n->kids[0].get();
        if(target->kind==K::Name&&n->text=="="&&local(target->text)>=0)staticCheck(checks[local(target->text)],n->kids[1].get());
        if(target->kind==K::Name&&immutable.count(local(target->text)))throw err("constante não pode ser reatribuída: "+target->text);
        std::string op = n->text.substr(0, n->text.size() - 1);  // "+=" -> "+", "=" -> ""
        const Node* base = target->kind == K::Member ? target->kids[0].get() : target;
        bool baseLivre = base->kind == K::Name && local(base->text) < 0;
        bool refDireta = baseLivre && target->kind == K::Member && (base->text == "self" || base->text == "other");
        if (refDireta) {  // other.pontos += 1: é uma ref, altera a instância direto
            int km = constant(Value(target->text));
            expr(base);
            if (!op.empty()) {
                emit(OP_DUP);
                emit(OP_GET_MEMBER, km);
            }
            expr(n->kids[1].get());
            line = n->line;
            if (!op.empty()) emit(binop(op));
            emit(OP_SET_MEMBER, km);
            return emit(OP_POP);
        }
        if (withDepth > 0 && baseLivre) {
            if (target->kind == K::Name) return assignSelf(target->text, "", op, n->kids[1].get());
            if (target->kind == K::Member) return assignSelf(base->text, target->text, op, n->kids[1].get());
        }
        if (target->kind == K::Name && local(target->text) < 0 && field(target->text) < 0) {
            if (int p = xyz(target->text); p >= 0) {  // x += 5 mexe em position.x
                int k = constant(Value(target->text));
                emit(OP_GET_FIELD, p);
                if (!op.empty()) {
                    emit(OP_GET_FIELD, p);
                    emit(OP_GET_MEMBER, k);
                }
                expr(n->kids[1].get());
                line = n->line;
                if (!op.empty()) emit(binop(op));
                emit(OP_SET_MEMBER, k);
                return emit(OP_SET_FIELD, p);
            }
        }
        if (target->kind == K::Member) {  // v.x = e / enemy.hp = e: set the member, then store v back (vec3 is a copy)
            if (target->kids[0]->kind != K::Name) throw err("só dá pra alterar membro de uma variável (ex.: v.x, inimigo.vida)");
            expr(target->kids[0].get());
        }
        if (target->kind == K::Index) { expr(target->kids[0].get()); expr(target->kids[1].get()); }
        if (!op.empty()) expr(target);  // current value (a[i] is evaluated again: fine for plain expressions)
        expr(n->kids[1].get());
        line = n->line;
        if (!op.empty()) emit(binop(op));
        if (target->kind == K::Index) return emit(OP_SET_INDEX);
        if (target->kind == K::Member) {
            emit(OP_SET_MEMBER, constant(Value(target->text)));
            target = target->kids[0].get();
        }
        int s = local(target->text);
        if (s >= 0) {check(checks[s]);return emit(OP_SET_LOCAL,s);}
        s = field(target->text);
        if (s >= 0) {check(fieldType(target->text));return emit(OP_SET_FIELD,s);}
        throw err("'" + target->text + "' não foi declarada (use 'var')");
    }

    // `ns.name` where ns is not a variable -> "ns.name" (SDK namespace or constant), else ""
    std::string qualified(const Node* m) const {
        if (withDepth > 0) return {};
        Node* base = m->kids[0].get();
        if (base->kind != K::Name || local(base->text) >= 0 || field(base->text) >= 0) return {};
        return base->text + "." + m->text;
    }

    void native(const std::string& name, int argc) {
        auto it = vm.nativeIndex.find(name);
        if (it == vm.nativeIndex.end()) throw err("função desconhecida '" + name + "'");
        int expected = name == "array_sum" || name == "array_reverse" ? 1 :
                       name == "approach" || name == "smoothstep" || name == "wrap" ? 3 : -1;
        if (expected >= 0 && argc != expected)
            throw err(name + "() espera " + std::to_string(expected) + " argumento(s), recebeu " + std::to_string(argc));
        if (!privileged && nativaDoFirmware(name)) throw err("'" + name + "' é exclusiva do firmware");  // jogo não instala jogo
        emit(OP_NATIVE, it->second);
        emit(argc);
    }

    // super.f(args): the version of f from the nearest ancestor of the code's owner
    bool superCall(const Node* n) {
        Node* callee = n->kids[0].get();
        if (callee->kind != K::Member || callee->kids[0]->kind != K::Name || callee->kids[0]->text != "super") return false;
        if (local("super") >= 0 || field("super") >= 0) return false;
        std::string target;
        for (size_t k = owner; k-- > 0 && target.empty();)
            for (auto& d : chain[k]->decls) if (d.name == callee->text) target = chain[k]->name + "." + d.name;
        if (target.empty()) throw err("nenhum objeto pai de " + chain[owner]->name + " define " + callee->text + "()");
        int idx = obj.funcIndex.at(target), argc = (int)n->kids.size() - 1;
        if (obj.funcs[idx].arity != argc)
            throw err(callee->text + "() recebe " + std::to_string(obj.funcs[idx].arity) + " argumento(s), veio " + std::to_string(argc));
        for (size_t i = 1; i < n->kids.size(); i++) expr(n->kids[i].get());
        line = n->line;
        emit(OP_CALL, idx);
        emit(argc);
        return true;
    }

    void call(const Node* n) {
        Node* callee = n->kids[0].get();
        bool chamaSuper = callee->kind == K::Member && callee->kids[0]->kind == K::Name && callee->kids[0]->text == "super";
        if (withDepth > 0 && chamaSuper) throw err("super não funciona dentro de with");
        if (superCall(n)) return;
        int argc = (int)n->kids.size() - 1;
        if(callee->kind==K::Lambda||callee->kind==K::Call||callee->kind==K::Index||
           (callee->kind==K::Name&&(local(callee->text)>=0||field(callee->text)>=0)&&!obj.funcIndex.count(callee->text)&&!vm.nativeIndex.count(callee->text))){
            for(auto& a:n->kids)expr(a.get());
            return native("invoke",argc+1);
        }
        bool named=false;for(size_t i=1;i<n->kids.size();i++)named|=!n->kids[i]->argName.empty();
        if(!withDepth&&callee->kind==K::Name&&obj.funcIndex.count(callee->text)){
            const FuncDecl* def=nullptr;
            for(auto c:chain)for(auto& d:c->decls)if(d.name==callee->text)def=&d;
            if(def&&(named||argc!=int(def->params.size()))){
                std::vector<int> slots(def->params.size(),-1);size_t pos=0;
                for(size_t i=1;i<n->kids.size();++i){
                    auto& a=*n->kids[i];
                    if(!a.argName.empty())pos=std::find(def->params.begin(),def->params.end(),a.argName)-def->params.begin();
                    if(pos>=slots.size()||slots[pos]>=0)throw err("parâmetro inválido ou duplicado em "+def->name);
                    expr(&a);slots[pos]=f->nlocals++;emit(OP_SET_LOCAL,slots[pos++]);
                }
                for(size_t i=0;i<slots.size();++i){
                    if(slots[i]>=0)emit(OP_GET_LOCAL,slots[i]);
                    else if(def->defaults[i])expr(def->defaults[i].get());
                    else throw err("faltou argumento "+def->params[i]);
                }
                emit(OP_CALL,obj.funcIndex.at(def->name));return emit(int(slots.size()));
            }
        }
        if(named)throw err("argumentos nomeados exigem função local declarada");
        bool method = callee->kind == K::Member && qualified(callee).empty();  // enemy.take_damage(10)
        bool deQuemRoda = withDepth > 0 && callee->kind == K::Name && !vm.nativeIndex.count(callee->text);
        if (method) expr(callee->kids[0].get());
        if (deQuemRoda) emit(OP_SELF);
        for (size_t i = 1; i < n->kids.size(); i++) expr(n->kids[i].get());
        line = n->line;
        if (method || deQuemRoda) {
            emit(OP_INVOKE, constant(Value(callee->text)));
            return emit(argc);
        }
        std::string name = callee->kind == K::Name ? callee->text : callee->kind == K::Member ? qualified(callee) : "";
        if (name.empty()) throw err("isso não é uma função");
        auto it = obj.funcIndex.find(name);
        if (it == obj.funcIndex.end()) return native(name, argc);
        int arity = obj.funcs[it->second].arity;
        if (arity != argc) throw err(name + "() recebe " + std::to_string(arity) + " argumento(s), veio " + std::to_string(argc));
        emit(OP_CALL, it->second);
        emit(argc);
    }

    void expr(const Node* n) {
        line = n->line;
        switch (n->kind) {
        case K::Match:{
            expr(n->kids[0].get());int slot=f->nlocals++;emit(OP_SET_LOCAL,slot);
            std::vector<int> exits;
            for(size_t i=1;i+1<n->kids.size();i+=2){
                emit(OP_GET_LOCAL,slot);expr(n->kids[i].get());emit(OP_EQ);
                int skip=jump(OP_JF);expr(n->kids[i+1].get());exits.push_back(jump(OP_JMP));patch(skip);
            }
            expr(n->kids.back().get());apontar(exits,here());break;
        }
        case K::Lambda:{
            size_t caller=size_t(f-obj.funcs.data());
            std::string key="$fn"+std::to_string(obj.funcs.size());
            emit(OP_CONST,constant(Value(key)));
            std::vector<std::string> params,types;
            std::set<std::string> refs;
            std::function<void(const Node*)> scan=[&](const Node* item){
                if(!item)return;
                if(item->kind==K::Name)refs.insert(item->text);
                for(auto& c:item->kids)scan(c.get());
            };
            scan(n->kids[0].get());
            for(auto& item:scope)if(refs.count(item.first)&&local(item.first)==item.second&&std::find(n->names.begin(),n->names.end(),item.first)==n->names.end()){
                params.push_back(item.first);types.push_back(checks[item.second]);emit(OP_GET_LOCAL,item.second);
            }
            native("__closure",1+int(params.size()));
            params.insert(params.end(),n->names.begin(),n->names.end());types.insert(types.end(),n->types.begin(),n->types.end());
            obj.funcIndex[key]=int(obj.funcs.size());obj.funcs.emplace_back();
            auto& fn=obj.funcs.back();fn.file=chain[owner]->file;fn.name=key;fn.arity=int(params.size());
            Codegen nested{obj,vm,privileged,objects,chain};nested.owner=owner;
            nested.function(fn,params,n->kids.front().get(),types,n->annotation);f=&obj.funcs[caller];break;
        }
        case K::Lit:
            if (n->value.index() == 0) emit(OP_NIL); else emit(OP_CONST, constant(n->value));
            break;
        case K::Name: {
            if (n->text == "other" && withDepth > 0) { emit(OP_OTHER); break; }  // quem abriu o with
            int s = local(n->text);
            if (s >= 0) { emit(OP_GET_LOCAL, s); break; }
            if (n->text == "self") { emit(OP_SELF); break; }
            if (withDepth > 0) {  // o que é global primeiro; o resto é campo de quem o bloco roda como
                if (objects.count(n->text)) { emit(OP_CONST, constant(Value(n->text))); break; }
                if (auto c = vm.constants.find(n->text); c != vm.constants.end()) { emit(OP_CONST, constant(c->second)); break; }
                if (vm.nativeIndex.count(n->text)) { native(n->text, 0); break; }
                emit(OP_SELF);
                emit(OP_GET_MEMBER, constant(Value(n->text)));
                break;
            }
            s = field(n->text);
            if (s >= 0) { emit(OP_GET_FIELD, s); break; }
            if (auto dep = chain[owner]->imports.find(n->text); dep != chain[owner]->imports.end()) {
                emit(OP_CONST, constant(Value(dep->second.first))); break;
            }
            if (objects.count(n->text)) { emit(OP_CONST, constant(Value(n->text))); break; }  // object type = its name
            if (auto c = vm.constants.find(n->text); c != vm.constants.end()) {  // pi, btn_a, mesh_cube...
                emit(OP_CONST, constant(c->second));
                break;
            }
            if (vm.nativeIndex.count(n->text)) { native(n->text, 0); break; }  // delta_time e outras sem parênteses
            if (int p = xyz(n->text); p >= 0) {  // x/y/z soltos são position.x/y/z, como na GML
                emit(OP_GET_FIELD, p);
                emit(OP_GET_MEMBER, constant(Value(n->text)));
                break;
            }
            if(obj.funcIndex.count(n->text)){emit(OP_CONST,constant(Value(n->text)));native("__closure",1);break;}
            throw err("'" + n->text + "' não foi declarada");
        }
        case K::Member: {
            std::string q = qualified(n);
            if (q.empty()) {  // v.x on a vec3, enemy.hp on an instance
                expr(n->kids[0].get());
                emit(OP_GET_MEMBER, constant(Value(n->text)));
                break;
            }
            auto en=chain[owner]->enumValues.find(q);
            if(en!=chain[owner]->enumValues.end()){emit(OP_CONST,constant(Value(en->second)));break;}
            auto c = vm.constants.find(q);  // Button.A (constant) or time.delta (SDK property = zero-arg native)
            if (c != vm.constants.end()) emit(OP_CONST, constant(c->second));
            else if (vm.nativeIndex.count(q)) native(q, 0);
            else throw err("'" + q + "' não existe");
            break;
        }
        case K::Index: expr(n->kids[0].get()); expr(n->kids[1].get()); emit(OP_INDEX); break;
        case K::Struct:
            for (auto& k : n->kids) expr(k.get());
            emit(OP_STRUCT, (int)n->kids.size() / 2);
            break;
        case K::Ternary: {
            expr(n->kids[0].get());
            int nao = jump(OP_JF);
            expr(n->kids[1].get());
            int fim = jump(OP_JMP);
            patch(nao);
            expr(n->kids[2].get());
            patch(fim);
            break;
        }
        case K::Array:
            for (auto& k : n->kids) expr(k.get());
            emit(OP_ARRAY, (int)n->kids.size());
            break;
        case K::Unary: expr(n->kids[0].get()); emit(n->text == "-" ? OP_NEG : OP_NOT); break;
        case K::Binary:
            if(n->kids[0]->kind==K::Lit&&n->kids[1]->kind==K::Lit&&
               n->kids[0]->value.index()==2&&n->kids[1]->value.index()==2&&
               (n->text=="+"||n->text=="-"||n->text=="*")){
                double a=std::get<double>(n->kids[0]->value),b=std::get<double>(n->kids[1]->value);
                double v=n->text=="+"?a+b:n->text=="-"?a-b:a*b;
                if(std::isfinite(v)){emit(OP_CONST,constant(Value(v)));break;}
            }
            expr(n->kids[0].get());
            if(n->text=="??"){emit(OP_DUP);emit(OP_NIL);emit(OP_EQ);int skip=jump(OP_JF);emit(OP_POP);expr(n->kids[1].get());patch(skip);break;} if (n->text == "&&" || n->text == "||") {  // short-circuit: the deciding operand is the result
                emit(OP_DUP);
                int j = jump(n->text == "&&" ? OP_JF : OP_JT);
                emit(OP_POP);
                expr(n->kids[1].get());
                patch(j);
            } else {
                expr(n->kids[1].get());
                line = n->line;
                emit(binop(n->text));
            }
            break;
        case K::Call: call(n); break;
        default: throw err("isso não é uma expressão");
        }
    }
};

static Parsed parse(const SourceFile& src, const VM& vm) {
    Parser ps{lex(src.source, src.file), 0, src.file};
    Parsed out;
    out.file = src.file;
    while (ps.accept("import")) {
        const int line = ps.peek().line;
        auto module = ps.ident();
        auto alias = ps.accept("as") ? ps.ident() : module;
        if (!out.imports.emplace(alias, std::make_pair(module,line)).second)
            throw ps.err("importação repetida: " + alias);
        ps.accept(";");
    }
    auto& interfaces=out.interfaces;
    while(ps.accept("interface")){
        auto id=ps.ident();auto& methods=interfaces[id];ps.expect("{");
        while(!ps.accept("}")){
            ps.expect("function");auto method=ps.ident();int count=0;ps.expect("(");
            if(!ps.accept(")")){do{ps.ident();ps.annotation();++count;}while(ps.accept(","));ps.expect(")");}
            ps.annotation();ps.accept(";");methods[method]=count;
        }
    }
    out.exported=ps.accept("export");
    ps.expect("object");
    out.name = ps.ident();
    out.line = ps.t[ps.p - 1].line;
    if (ps.accept("extends")) out.parent = ps.ident();
    if(ps.accept("implements"))do{
        out.contracts.push_back(ps.ident());
    }while(ps.accept(","));

    while (ps.peek().kind != Token::End) {
        if (ps.accept(";")) continue;
        if(ps.accept("enum")){
            auto id=ps.ident();ps.expect("{");int value=0;
            do{auto key=id+"."+ps.ident();
                if(!out.enumValues.emplace(key,value++).second)throw ps.err("enum repetido: "+key);
            }while(ps.accept(","));
            ps.expect("}");continue;
        }
        if (ps.accept("use")) {
            std::string c = ps.ident();
            if (!vm.components.count(c)) throw ps.err("componente desconhecido '" + c + "'");
            out.uses.push_back(c);
        } else if (ps.accept("var")) {
            std::string name = ps.ident();
            auto annotation=ps.annotation();
            for (auto& f : out.fields) if (f.name == name) throw ps.err("'" + name + "' declarada duas vezes");
            P init = ps.accept("=") ? ps.expr() : nullptr;
            out.fields.push_back({name,annotation, std::move(init)});
        } else if (ps.accept("function")) {
            FuncDecl d;
            d.line = ps.t[ps.p - 1].line;
            d.name = ps.ident();
            for (auto& o : out.decls) if (o.name == d.name) throw ps.err("função '" + d.name + "' declarada duas vezes");
            ps.expect("(");
            if (!ps.accept(")")) {
                do {
                    auto param=ps.ident();
                    if(std::find(d.params.begin(),d.params.end(),param)!=d.params.end())throw ps.err("parâmetro repetido: "+param);
                    d.params.push_back(param);d.types.push_back(ps.annotation());
                    auto value=ps.accept("=")?ps.expr():nullptr;
                    if(value&&value->kind!=K::Lit)throw ps.err("use literal no valor padrão");
                    d.defaults.push_back(std::move(value));
                }while(ps.accept(","));
                ps.expect(")");
            }
            d.result=ps.annotation();d.body = ps.block();
            out.decls.push_back(std::move(d));
        } else {
            throw ps.err("esperado 'use', 'var' ou 'function', encontrado '" + ps.peek().text + "'");
        }
    }
    return out;
}

using ParsedByName = std::unordered_map<std::string, const Parsed*>;

static DooError errorAt(const Parsed& p, int line, const std::string& m) {
    return DooError(p.file + ":" + std::to_string(line) + ": " + m);
}

static std::vector<const Parsed*> chainOf(const Parsed& x, const ParsedByName& all) {  // x and its ancestors, base first
    std::vector<const Parsed*> chain{&x};
    while (!chain.back()->parent.empty()) {
        const Parsed& p = *chain.back();
        auto it = all.find(p.parent);
        if (it == all.end()) throw errorAt(p, p.line, "o objeto pai '" + p.parent + "' não existe");
        if (std::count(chain.begin(), chain.end(), it->second)) throw errorAt(x, x.line, "herança em círculo passando por '" + x.name + "'");
        chain.push_back(it->second);
    }
    std::reverse(chain.begin(), chain.end());
    return chain;
}

// The flat ObjectDef of x: fields, components and functions of its whole chain (base first).
// Each object in the chain gets "Name.__init" (its own initializers, run base first so derived values win)
// and "Name.f" per function; plain "f" is the most derived version, so every call is virtual.
static std::shared_ptr<ObjectDef> generate(const Parsed& x, const ParsedByName& all, const VM& vm, bool privileged,
                                           const std::unordered_set<std::string>& objects) {
    auto chain = chainOf(x, all);
    auto obj = std::make_shared<ObjectDef>();
    obj->name = x.name;
    obj->file = x.file;
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) obj->kinds.push_back((*it)->name);

    auto slot = [&](const std::string& n) {
        auto it = std::find(obj->fields.begin(), obj->fields.end(), n);
        if (it != obj->fields.end()) return int(it - obj->fields.begin());
        obj->fields.push_back(n);
        return int(obj->fields.size()) - 1;
    };
    std::vector<std::vector<std::pair<int, const Node*>>> inits(chain.size());  // per object: field slot <- initializer
    std::vector<P> defaults;                                                       // component defaults as literals
    for (size_t k = 0; k < chain.size(); k++) {
        const Parsed& a = *chain[k];
        for (auto& f : a.fields) {
            int s = slot(f.name);
            if (f.init) inits[k].push_back({s, f.init.get()});
        }
        for (auto& c : a.uses) {  // `use Rigidbody` adds velocity..., unless declared already (here or by an ancestor)
            if (!std::count(obj->uses.begin(), obj->uses.end(), c)) obj->uses.push_back(c);
            for (auto& [name, value] : vm.components.at(c)) {
                if (std::count(obj->fields.begin(), obj->fields.end(), name)) continue;
                auto lit = std::make_unique<Node>();
                lit->kind = K::Lit;
                lit->line = a.line;
                lit->value = value;
                inits[k].push_back({slot(name), lit.get()});
                defaults.push_back(std::move(lit));
            }
        }
    }

    if (!std::count(obj->fields.begin(), obj->fields.end(), "alarm")) {  // toda instância tem alarm[0..7], -1 = desligado
        auto arr = std::make_unique<Node>();
        arr->kind = K::Array;
        arr->line = 1;
        for (int i = 0; i < 8; i++) {
            auto lit = std::make_unique<Node>();
            lit->kind = K::Lit;
            lit->line = 1;
            lit->value = Value(-1.0);
            arr->kids.push_back(std::move(lit));
        }
        inits[0].push_back({slot("alarm"), arr.get()});
        defaults.push_back(std::move(arr));
    }

    // Every function slot first (bodies may call functions declared further down), then the code.
    obj->funcs.resize(1);
    obj->funcs[0].name = "__init";
    obj->funcs[0].file = x.file;
    auto add = [&](const std::string& key, const std::string& name, int arity, const std::string& file) {
        obj->funcIndex[key] = (int)obj->funcs.size();
        obj->funcs.emplace_back();
        obj->funcs.back().name = name;
        obj->funcs.back().arity = arity;
        obj->funcs.back().file = file;
        return (int)obj->funcs.size() - 1;
    };
    for (auto a : chain) add(a->name + ".__init", "__init", 0, a->file);
    for (auto a : chain) {
        for (auto& d : a->decls) {
            int arity = (int)d.params.size();
            auto prev = obj->funcIndex.find(d.name);
            if (prev != obj->funcIndex.end() && obj->funcs[prev->second].arity != arity)
                throw errorAt(*a, d.line, d.name + "() substitui a versão do pai, mas com " + std::to_string(arity) +
                                              " parâmetro(s) em vez de " + std::to_string(obj->funcs[prev->second].arity));
            int idx = add(a->name + "." + d.name, d.name, arity, a->file);
            obj->funcIndex[d.name] = idx;
        }
    }

    for(const auto& requirement:x.requirements){
        auto slot=obj->funcIndex.find(requirement.first);
        if(slot==obj->funcIndex.end()||obj->funcs.at(slot->second).arity!=requirement.second)
            throw errorAt(x,x.line,"método exigido pela interface: "+requirement.first);
    }
    Codegen g{*obj, vm, privileged, objects, chain};
    g.owner = chain.size() - 1;
    g.f = &obj->funcs[0];
    for (auto a : chain) {
        g.emit(OP_CALL, obj->funcIndex.at(a->name + ".__init"));
        g.emit(0);
        g.emit(OP_POP);
    }
    g.emit(OP_NIL);
    g.emit(OP_RET);
    for (size_t k = 0; k < chain.size(); k++) {
        g.owner = k;
        g.f = &obj->funcs[obj->funcIndex.at(chain[k]->name + ".__init")];
        g.scope.clear();
        for (auto& [s, init] : inits[k]) {
            g.expr(init);g.check(g.fieldType(obj->fields.at(s)));
            g.emit(OP_SET_FIELD, s);
        }
        g.emit(OP_NIL);
        g.emit(OP_RET);
        for (auto& d : chain[k]->decls)
            g.function(obj->funcs[obj->funcIndex.at(chain[k]->name + "." + d.name)], d.params, d.body.get(),d.types,d.result);
    }
    return obj;
}

std::vector<std::shared_ptr<ObjectDef>> compileAll(const std::vector<SourceFile>& files, const VM& vm, bool privileged,
                                                   const std::vector<SourceFile>& library) {
    std::vector<Parsed> parsed;
    for (auto& f : files) parsed.push_back(parse(f, vm));
    for (auto& f : library) parsed.push_back(parse(f, vm));
    ParsedByName all;  // pointers into `parsed`, which no longer grows
    std::unordered_set<std::string> names;
    for (size_t i = 0; i < parsed.size(); i++) {
        Parsed& p = parsed[i];
        if (all.count(p.name)) {
            if (i < files.size()) throw errorAt(p, p.line, "o objeto '" + p.name + "' já existe em outro arquivo");
            continue;  // the program's own object wins over an SDK prefab with the same name
        }
        all[p.name] = &p;
        names.insert(p.name);
    }
    std::map<std::string,int> mark;
    std::function<void(const Parsed&)> visit=[&](const Parsed& module){
        int& state=mark[module.name];if(state==2)return;
        if(state==1)throw errorAt(module,module.line,"ciclo de importação em "+module.name);
        state=1;
        for(const auto& dep:module.imports){
            auto found=all.find(dep.second.first);
            if(found!=all.end())visit(*found->second);
        }
        state=2;
    };
    for(auto& module:parsed){
        visit(module);
        for(auto& key:module.contracts){
            const Parsed* src=module.interfaces.count(key)?&module:nullptr;
            if(!src)for(auto& pair:module.imports){
                auto it=all.find(pair.second.first);
                if(it==all.end()||!it->second->interfaces.count(key))continue;
                if(src&&src!=it->second)throw errorAt(module,module.line,"interface ambígua: "+key);
                src=it->second;
            }
            if(!src)throw errorAt(module,module.line,"interface desconhecida: "+key);
            for(auto& item:src->interfaces.at(key)){
                auto inserted=module.requirements.emplace(item);
                if(!inserted.second&&inserted.first->second!=item.second)throw errorAt(module,module.line,"assinaturas incompatíveis: "+item.first);
            }
        }
    }
    for (const auto& module : parsed)
        for (const auto& dep : module.imports)
            if (!all.count(dep.second.first))
                throw errorAt(module,dep.second.second,"módulo não encontrado: " + dep.second.first);
    std::vector<std::shared_ptr<ObjectDef>> out;
    for (auto& p : parsed)
        if (all.at(p.name) == &p) out.push_back(generate(p, all, vm, privileged, names));
    return out;
}

std::shared_ptr<ObjectDef> compile(const std::string& source, const std::string& file, const VM& vm, bool privileged) {
    return compileAll({{file, source}}, vm, privileged)[0];
}
