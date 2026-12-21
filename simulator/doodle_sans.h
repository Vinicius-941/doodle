#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// Doodle Sans: handmade 5x7 pixel alphabet. Each 35-character string is seven
// rows of five binary pixels. It is embedded in the executable and uses no OS font.
namespace doodle::font {
struct Pixel { int x, y; };
struct Shape { std::array<std::uint8_t, 7> rows{}; int width=5; int offsetX=0; int mark=0; };

inline Shape glyph(std::uint32_t cp) {
    int mark = 0;
    const bool uppercaseAccent=cp>=0x00C0&&cp<=0x00DE&&cp!=0x00D7;
    auto accent = [&](char base, int m) { if(uppercaseAccent)base=static_cast<char>(base-'a'+'A'); cp=static_cast<std::uint32_t>(base); mark=m; };
    if(cp==0x00BA) { Shape ordinal; ordinal.rows={0b01110,0b10001,0b01110,0,0,0,0}; ordinal.width=3; ordinal.offsetX=1; return ordinal; }
    if(cp==0x00AA) { Shape ordinal; ordinal.rows={0b01110,0b10001,0b01111,0b10001,0b01111,0,0}; ordinal.width=4; ordinal.offsetX=0; return ordinal; }
    switch(cp) {
    case 0x00C0: case 0x00E0: accent('a',1); break; case 0x00C1: case 0x00E1: accent('a',2); break;
    case 0x00C2: case 0x00E2: accent('a',3); break; case 0x00C3: case 0x00E3: accent('a',4); break;
    case 0x00C4: case 0x00E4: accent('a',5); break; case 0x00C8: case 0x00E8: accent('e',1); break;
    case 0x00C9: case 0x00E9: accent('e',2); break; case 0x00CA: case 0x00EA: accent('e',3); break;
    case 0x00CB: case 0x00EB: accent('e',5); break; case 0x00CC: case 0x00EC: accent('i',1); break;
    case 0x00CD: case 0x00ED: accent('i',2); break; case 0x00CE: case 0x00EE: accent('i',3); break;
    case 0x00CF: case 0x00EF: accent('i',5); break; case 0x00D2: case 0x00F2: accent('o',1); break;
    case 0x00D3: case 0x00F3: accent('o',2); break; case 0x00D4: case 0x00F4: accent('o',3); break;
    case 0x00D5: case 0x00F5: accent('o',4); break; case 0x00D6: case 0x00F6: accent('o',5); break;
    case 0x00D9: case 0x00F9: accent('u',1); break; case 0x00DA: case 0x00FA: accent('u',2); break;
    case 0x00DB: case 0x00FB: accent('u',3); break; case 0x00DC: case 0x00FC: accent('u',5); break;
    case 0x00C7: case 0x00E7: accent('c',6); break; case 0x00D1: case 0x00F1: accent('n',4); break;
    default: break;
    }
    static const std::pair<char,std::array<const char*,7>> forms[] = {
        {'A',{"01110","10001","10001","11111","10001","10001","10001"}},{'B',{"11110","10001","10001","11110","10001","10001","11110"}},{'C',{"01111","10000","10000","10000","10000","10000","01111"}},{'D',{"11110","10001","10001","10001","10001","10001","11110"}},
        {'E',{"11111","10000","10000","11110","10000","10000","11111"}},{'F',{"11111","10000","10000","11110","10000","10000","10000"}},{'G',{ "01111","10000","10000","10111","10001","10001","01111"}},{'H',{ "10001","10001","10001","11111","10001","10001","10001"}},
        {'I',{ "11111","00100","00100","00100","00100","00100","11111"}},{'J',{ "00111","00010","00010","00010","10010","10010","01100"}},{'K',{ "10001","10010","10100","11000","10100","10010","10001"}},{'L',{ "10000","10000","10000","10000","10000","10000","11111"}},
        {'M',{ "10001","11011","10101","10101","10001","10001","10001"}},{'N',{ "10001","11001","10101","10011","10001","10001","10001"}},{'O',{ "01110","10001","10001","10001","10001","10001","01110"}},{'P',{ "11110","10001","10001","11110","10000","10000","10000"}},
        {'Q',{ "01110","10001","10001","10001","10101","10010","01101"}},{'R',{ "11110","10001","10001","11110","10100","10010","10001"}},{'S',{ "01111","10000","10000","01110","00001","00001","11110"}},{'T',{ "11111","00100","00100","00100","00100","00100","00100"}},
        {'U',{ "10001","10001","10001","10001","10001","10001","01110"}},{'V',{ "10001","10001","10001","10001","10001","01010","00100"}},{'W',{ "10001","10001","10001","10101","10101","10101","01010"}},{'X',{ "10001","10001","01010","00100","01010","10001","10001"}},
        {'Y',{ "10001","10001","01010","00100","00100","00100","00100"}},{'Z',{ "11111","00001","00010","00100","01000","10000","11111"}},
        {'a',{ "00000","00000","01110","00001","01111","10001","01111"}},{'b',{ "10000","10000","10110","11001","10001","10001","11110"}},{'c',{ "00000","00000","01111","10000","10000","10000","01111"}},{'d',{ "00001","00001","01101","10011","10001","10001","01111"}},
        {'e',{ "00000","00000","01110","10001","11111","10000","01111"}},{'f',{ "00110","01001","01000","11100","01000","01000","01000"}},{'g',{ "00000","01111","10001","10001","01111","00001","01110"}},{'h',{ "10000","10000","10110","11001","10001","10001","10001"}},
        {'i',{ "00100","00000","01100","00100","00100","00100","01110"}},{'j',{ "00010","00000","00110","00010","00010","10010","01100"}},{'k',{ "10000","10000","10010","10100","11000","10100","10010"}},{'l',{ "01100","00100","00100","00100","00100","00100","01110"}},
        {'m',{ "00000","00000","11010","10101","10101","10101","10101"}},{'n',{ "00000","00000","10110","11001","10001","10001","10001"}},{'o',{ "00000","00000","01110","10001","10001","10001","01110"}},{'p',{ "00000","11110","10001","10001","11110","10000","10000"}},
        {'q',{ "00000","01111","10001","10001","01111","00001","00001"}},{'r',{ "00000","00000","10110","11001","10000","10000","10000"}},{'s',{ "00000","00000","01111","10000","01110","00001","11110"}},{'t',{ "01000","01000","11100","01000","01000","01001","00110"}},
        {'u',{ "00000","00000","10001","10001","10001","10011","01101"}},{'v',{ "00000","00000","10001","10001","10001","01010","00100"}},{'w',{ "00000","00000","10001","10001","10101","10101","01010"}},{'x',{ "00000","00000","10001","01010","00100","01010","10001"}},
        {'y',{ "00000","10001","10001","10001","01111","00001","01110"}},{'z',{ "00000","00000","11111","00010","00100","01000","11111"}},
        {'0',{ "01110","10001","10011","10101","11001","10001","01110"}},{'1',{ "00100","01100","00100","00100","00100","00100","01110"}},{'2',{ "01110","10001","00001","00010","00100","01000","11111"}},{'3',{ "11110","00001","00001","01110","00001","00001","11110"}},
        {'4',{ "00010","00110","01010","10010","11111","00010","00010"}},{'5',{ "11111","10000","10000","11110","00001","00001","11110"}},{'6',{ "01110","10000","10000","11110","10001","10001","01110"}},{'7',{ "11111","00001","00010","00100","01000","01000","01000"}},
        {'8',{ "01110","10001","10001","01110","10001","10001","01110"}},{'9',{ "01110","10001","10001","01111","00001","00001","01110"}},
        {'.',{ "00000","00000","00000","00000","00000","00110","00110"}},{',',{ "00000","00000","00000","00000","00110","00110","00100"}},{':',{ "00000","00110","00110","00000","00110","00110","00000"}},{';',{ "00000","00110","00110","00000","00110","00110","00100"}},
        {'!',{ "00100","00100","00100","00100","00100","00000","00100"}},{'?',{ "01110","10001","00001","00010","00100","00000","00100"}},{'-',{ "00000","00000","00000","11111","00000","00000","00000"}},{'+',{ "00000","00100","00100","11111","00100","00100","00000"}},
        {'/',{ "00001","00010","00010","00100","01000","01000","10000"}},{'\\',{ "10000","01000","01000","00100","00010","00010","00001"}},{'(',{ "00010","00100","01000","01000","01000","00100","00010"}},{')',{ "01000","00100","00010","00010","00010","00100","01000"}},
        {'[',{ "01110","01000","01000","01000","01000","01000","01110"}},{']',{ "01110","00010","00010","00010","00010","00010","01110"}},{'=',{ "00000","11111","00000","11111","00000","00000","00000"}},{'%',{ "11001","11010","00100","01000","10110","00110","00000"}},
        {'&',{ "01100","10010","10100","01000","10101","10010","01101"}},{'_',{ "00000","00000","00000","00000","00000","00000","11111"}},{' ',{ "00000","00000","00000","00000","00000","00000","00000"}},
        {'"',{ "01010","01010","00000","00000","00000","00000","00000"}},{'\'',{ "00100","00100","00000","00000","00000","00000","00000"}},{'#',{ "01010","11111","01010","01010","11111","01010","00000"}},{'*',{ "00000","10101","01110","11111","01110","10101","00000"}}
    };
    for (const auto& item : forms) if (item.first == static_cast<char>(cp)) {
        Shape s; s.mark=mark;
        for(int y=0;y<7;++y) for(int x=0;x<5;++x) if(item.second[y][x]=='1')s.rows[y]|=std::uint8_t(1u<<(4-x));
        int left=5,right=-1;
        for(int y=0;y<7;++y)for(int x=0;x<5;++x)if(s.rows[y]&(1u<<(4-x))){left=std::min(left,x);right=std::max(right,x);}
        if(right<left){left=0;right=2;}
        s.offsetX=left;s.width=right-left+1;
        // Numerals and percent signs keep a stable five-pixel advance.
        if(cp>='0'&&cp<='9') { s.offsetX=0; s.width=5; }
        if(cp=='%') { s.offsetX=0; s.width=5; }
        return s;
    }
    Shape fallback; fallback.rows={31,17,21,21,17,17,31}; fallback.mark=mark; return fallback;
}

inline std::vector<std::uint32_t> decode(const std::string& s) {
    std::vector<std::uint32_t> out;
    auto compose = [](std::uint32_t base, std::uint32_t mark) -> std::uint32_t {
        struct Entry { std::uint32_t base, mark, result; };
        static constexpr Entry entries[] = {
            {'a',0x300,0x00E0},{'a',0x301,0x00E1},{'a',0x302,0x00E2},{'a',0x303,0x00E3},{'a',0x308,0x00E4},
            {'e',0x300,0x00E8},{'e',0x301,0x00E9},{'e',0x302,0x00EA},{'e',0x308,0x00EB},
            {'i',0x300,0x00EC},{'i',0x301,0x00ED},{'i',0x302,0x00EE},{'i',0x308,0x00EF},
            {'o',0x300,0x00F2},{'o',0x301,0x00F3},{'o',0x302,0x00F4},{'o',0x303,0x00F5},{'o',0x308,0x00F6},
            {'u',0x300,0x00F9},{'u',0x301,0x00FA},{'u',0x302,0x00FB},{'u',0x308,0x00FC},
            {'c',0x327,0x00E7},{'n',0x303,0x00F1}
        };
        for(const auto& e:entries) if(e.base==base&&e.mark==mark) return e.result;
        if(base>='A'&&base<='Z') for(const auto& e:entries) if(e.base==base-'A'+'a'&&e.mark==mark) return e.result-0x20;
        return 0;
    };
    for(std::size_t i=0;i<s.size();) {
        unsigned char c=static_cast<unsigned char>(s[i++]); std::uint32_t cp=c;
        if(c>=0xF0&&i+2<s.size()){cp=(c&7)<<18;cp|=(static_cast<unsigned char>(s[i++])&63)<<12;cp|=(static_cast<unsigned char>(s[i++])&63)<<6;cp|=static_cast<unsigned char>(s[i++])&63;}
        else if(c>=0xE0&&i+1<s.size()){cp=(c&15)<<12;cp|=(static_cast<unsigned char>(s[i++])&63)<<6;cp|=static_cast<unsigned char>(s[i++])&63;}
        else if(c>=0xC0&&i<s.size()){cp=(c&31)<<6;cp|=static_cast<unsigned char>(s[i++])&63;}
        // Firmware/catalog strings may carry a UTF-8 BOM or line endings. Never
        // turn those invisible control bytes into the font's fallback box.
        if(cp==0xFEFF || cp=='\r' || cp=='\n') continue;
        if(cp=='\t') cp=' ';
        // Small set of UI symbols used by the firmware, rendered consistently
        // by this self-contained bitmap font instead of a missing-glyph square.
        if(cp==0x00D7 || cp==0x00F7) cp='x';       // × ÷
        else if(cp==0x2022 || cp==0x00B7) cp='.'; // • ·
        else if(cp==0x2013 || cp==0x2014 || cp==0x2212) cp='-';
        else if(cp==0x2018 || cp==0x2019 || cp==0x201C || cp==0x201D) cp='\'';
        if(cp==0x0300||cp==0x0301||cp==0x0302||cp==0x0303||cp==0x0308||cp==0x0327) {
            if(!out.empty()) { const auto composed=compose(out.back(),cp); if(composed) { out.back()=composed; continue; } }
            continue;
        }
        out.push_back(cp);
    }
    return out;
}

inline int scaleFor(double pixels) { return pixels<=12?1:(pixels<=16?2:3); }
inline int widthFor(const Shape& g,double pixels) {
    const int scale=scaleFor(pixels);
    if(scale>1)return g.width*scale;
    return std::max(1,g.width);
}
inline int gapFor(double pixels) { return scaleFor(pixels)==1?2:scaleFor(pixels); }
inline int heightFor(double pixels) {
    if(pixels<=10) return 10;
    if(pixels<=12) return 12;
    if(pixels<=14) return 14;
    if(pixels<=16) return 16;
    return 20;
}
inline double measure(const std::string& text,double pixels) {
    const int gap=gapFor(pixels);
    double w=0; const auto cps=decode(text);
    for(auto cp:cps) { const auto g=glyph(cp); w+=widthFor(g,pixels)+gap; }
    return std::max(0.0,w-(cps.empty()?0:gap));
}
}
