// ui/gen_layout.py が ui/mock.html から作る。手で直さない。
#pragma once

#include <cstdint>

namespace rpf::gui::layout {

struct Color {
    std::uint8_t r, g, b;
};
struct Rect {
    double x, y, w, h;
};
enum class Align { Left, Center, Right };
enum class LampKind { Stray, Slot, Track };

// param の実値が is か。isEveryTrack なら、param は下 3 桁で、3 トラックとも is か。
struct Condition {
    int param;
    int is;
    bool isEveryTrack;
};
struct When {
    const Condition* conditions = nullptr;
    int count = 0;
    constexpr const Condition* begin() const { return conditions; }
    constexpr const Condition* end() const { return conditions + count; }
};
// どの部品にもある項目。
struct Part {
    int track;      // 1〜3。全体の部品は 0
    bool isDetail;  // 詳細の部品か
    When dim;       // どれか 1 つでも当たれば薄く描く
    When show;      // 全部当たる時だけ出す
};

inline constexpr double kWidth = 1072;
inline constexpr double kHeight = 776;
inline constexpr double kLowerY = 742;
inline constexpr char kFont[] = "Tahoma";
inline constexpr char kMonoFont[] = "Consolas";
inline constexpr double kEntryTextSize = 12;

// 音色の一覧の寸法と文。
namespace voice_list {
inline constexpr int rows = 16;
inline constexpr double rowH = 20;
inline constexpr double headH = 24;
inline constexpr double footH = 24;
inline constexpr double backH = 26;
inline constexpr double pad = 8;
inline constexpr double presetW = 128;
inline constexpr double userW = 86;
inline constexpr double storeW = 0;
inline constexpr char presetHead[] = "VOICES  1-64";
inline constexpr char userHead[] = "YOUR VOICES  65-128";
inline constexpr char storeHead[] = "STORE TO  65-128";
inline constexpr char legend[] = "gray: still the first voice (E.Piano)";
}  // namespace voice_list

namespace color {
inline constexpr Color body{0xd8, 0xd0, 0xc0};
inline constexpr Color bodyLight{0xeb, 0xe5, 0xd9};
inline constexpr Color bodyShade{0xa3, 0x9b, 0x8c};
inline constexpr Color panel{0xcb, 0xc3, 0xb4};
inline constexpr Color lower{0xbc, 0xb8, 0xb0};
inline constexpr Color groove{0x5a, 0x55, 0x4d};
inline constexpr Color print{0x3a, 0x41, 0x56};
inline constexpr Color printSoft{0x66, 0x6c, 0x7c};
inline constexpr Color dimText{0x7f, 0x78, 0x6b};
inline constexpr Color faded{0xa1, 0x9a, 0x8d};
inline constexpr Color knob{0x4a, 0x4d, 0x55};
inline constexpr Color knobEdge{0x2f, 0x32, 0x39};
inline constexpr Color knobOff{0xb8, 0xb1, 0xa3};
inline constexpr Color knobOffEdge{0xaa, 0xa3, 0x95};
inline constexpr Color pointer{0xf2, 0xed, 0xe2};
inline constexpr Color button{0xb8, 0x9c, 0x70};
inline constexpr Color buttonShade{0x8d, 0x75, 0x50};
inline constexpr Color buttonLight{0xd3, 0xbb, 0x93};
inline constexpr Color buttonText{0x22, 0x25, 0x2f};
inline constexpr Color slot{0x26, 0x28, 0x2e};
inline constexpr Color slotText{0xe6, 0xdc, 0xc6};
inline constexpr Color ledOff{0x5b, 0x3a, 0x35};
inline constexpr Color ledOn{0xff, 0x4a, 0x30};
inline constexpr Color screen{0x0c, 0x1a, 0x1e};
inline constexpr Color screenCell{0x17, 0x29, 0x2f};
inline constexpr Color screenText{0xf3, 0xf0, 0xdc};
inline constexpr Color screenHead{0x79, 0xc7, 0xc9};
inline constexpr Color screenSoft{0x9d, 0xb3, 0xb6};
inline constexpr Color screenFaded{0x5f, 0x76, 0x7b};
inline constexpr Color accent{0xe7, 0xa8, 0x3b};
inline constexpr Color accentText{0x1a, 0x14, 0x05};
inline constexpr Color screenBox{0x2c, 0x45, 0x4d};
inline constexpr Color screenWell{0x11, 0x1f, 0x24};
inline constexpr Color sound{0xff, 0xb4, 0x3c};
}  // namespace color

inline constexpr Condition kWhen0[] = {{100, 1, false}};
inline constexpr Condition kWhen1[] = {{100, 1, false}, {40, 0, true}};
inline constexpr Condition kWhen2[] = {{100, 1, false}, {110, 0, false}};
inline constexpr Condition kWhen3[] = {{60, 0, true}};
inline constexpr Condition kWhen4[] = {{150, 0, false}};
inline constexpr Condition kWhen5[] = {{100, 1, false}, {1040, 0, false}};
inline constexpr Condition kWhen6[] = {{100, 1, false}, {2040, 0, false}};
inline constexpr Condition kWhen7[] = {{100, 1, false}, {3040, 0, false}};
inline constexpr Condition kWhen8[] = {{100, 1, false}, {110, 1, false}};
inline constexpr Condition kWhen9[] = {{171, 1, false}};
inline constexpr Condition kWhen10[] = {{1100, 7, false}};
inline constexpr Condition kWhen11[] = {{1020, 0, false}};
inline constexpr Condition kWhen12[] = {{1030, 0, false}};
inline constexpr Condition kWhen13[] = {{1060, 0, false}};
inline constexpr Condition kWhen14[] = {{100, 1, false}, {2100, 7, false}};
inline constexpr Condition kWhen15[] = {{100, 1, false}, {2020, 0, false}};
inline constexpr Condition kWhen16[] = {{100, 1, false}, {2030, 0, false}};
inline constexpr Condition kWhen17[] = {{100, 1, false}, {2060, 0, false}};
inline constexpr Condition kWhen18[] = {{100, 1, false}, {3100, 7, false}};
inline constexpr Condition kWhen19[] = {{100, 1, false}, {3020, 0, false}};
inline constexpr Condition kWhen20[] = {{100, 1, false}, {3030, 0, false}};
inline constexpr Condition kWhen21[] = {{100, 1, false}, {3060, 0, false}};

struct Title {
    Part part;
    double x;
    double y;
    double size;
    const char* solid;
    const char* striped;
};
inline constexpr Title kTitle[] = {
    {{0, false, {}, {}}, 16, 41, 26, "Retro-PC-", "FM"},
};

struct Louver {
    Part part;
    double x;
    double y;
    double w;
    int lines;
    double pitch;
};
inline constexpr Louver kLouver[] = {
    {{0, false, {}, {}}, 564, 15, 492, 6, 6},
};

struct Panel {
    Part part;
    double x;
    double y;
    double w;
    double h;
};
inline constexpr Panel kPanel[] = {
    {{0, false, {}, {}}, 838, 60, 218, 512},
    {{1, false, {}, {}}, 16, 60, 266, 512},
    {{2, false, {kWhen0, 1}, {}}, 290, 60, 266, 512},
    {{3, false, {kWhen0, 1}, {}}, 564, 60, 266, 512},
};

struct Rule {
    Part part;
    double x;
    double y;
    double w;
};
inline constexpr Rule kRule[] = {
    {{0, false, {}, {}}, 848, 119, 198},
    {{0, false, {}, {}}, 848, 207, 198},
    {{0, false, {}, {}}, 848, 353, 198},
    {{0, false, {}, {}}, 848, 404, 198},
    {{0, false, {}, {}}, 848, 464, 198},
    {{1, false, {}, {}}, 26, 171, 246},
    {{1, false, {}, {}}, 26, 346, 246},
    {{1, false, {}, {}}, 26, 525, 246},
    {{2, false, {kWhen0, 1}, {}}, 300, 171, 246},
    {{2, false, {kWhen0, 1}, {}}, 300, 346, 246},
    {{2, false, {kWhen0, 1}, {}}, 300, 525, 246},
    {{3, false, {kWhen0, 1}, {}}, 574, 171, 246},
    {{3, false, {kWhen0, 1}, {}}, 574, 346, 246},
    {{3, false, {kWhen0, 1}, {}}, 574, 525, 246},
};

struct Screen {
    Part part;
    double x;
    double y;
    double w;
    double h;
};
inline constexpr Screen kScreen[] = {
    {{1, true, {}, {}}, 16, 580, 1040, 154},
    {{2, true, {}, {}}, 16, 580, 1040, 154},
    {{3, true, {}, {}}, 16, 580, 1040, 154},
};

struct Hint {
    Part part;
    double x;
    double y;
    double size;
    const char* text;
};
inline constexpr Hint kHint[] = {
    {{0, false, {}, {}}, 536, 763, 11, "Drag / Wheel: adjust     Shift: fine     Double-click: reset     Right-click: type a value"},
};

struct Text {
    Part part;
    double x;
    double y;
    double size;
    const char* text;
    Color color;
    Align align;
    bool isBold;
    Color dimColor;
};
inline constexpr Text kText[] = {
    {{0, false, {}, {}}, 848, 80, 12, "MODE", color::print, Align::Left, true, color::dimText},
    {{0, false, {}, {}}, 1046, 80, 12, "CH 4-16", color::print, Align::Right, false, color::dimText},
    {{0, false, {}, {}}, 848, 146, 11, "Track: ch 1-3, 1 note each", color::print, Align::Left, false, color::dimText},
    {{0, false, {}, {}}, 848, 162, 11, "Poly: chords with Track 1", color::print, Align::Left, false, color::dimText},
    {{0, false, {kWhen1, 2}, {}}, 848, 228, 12, "ARP SPEED", color::print, Align::Left, true, color::dimText},
    {{0, false, {kWhen2, 2}, {}}, 848, 309, 12, "Sync", color::print, Align::Left, false, color::dimText},
    {{0, false, {}, {}}, 848, 372, 12, "BEND RANGE", color::print, Align::Left, true, color::dimText},
    {{0, false, {kWhen3, 1}, {}}, 848, 425, 12, "ECHO", color::print, Align::Left, true, color::dimText},
    {{0, false, {}, {}}, 848, 482, 12, "VELOCITY", color::print, Align::Left, true, color::dimText},
    {{0, false, {kWhen4, 1}, {}}, 848, 530, 12, "VOLUME STEPS", color::print, Align::Left, true, color::dimText},
    {{0, false, {kWhen4, 1}, {}}, 1046, 530, 11, "almost same on FM", color::print, Align::Right, false, color::dimText},
    {{1, false, {}, {}}, 26, 155, 12, "Volume", color::print, Align::Left, false, color::dimText},
    {{1, false, {}, {}}, 26, 195, 12, "TONE ±", color::print, Align::Left, true, color::dimText},
    {{1, false, {}, {}}, 272, 195, 11, "0 = as the voice", color::printSoft, Align::Right, false, color::dimText},
    {{1, false, {kWhen5, 2}, {}}, 98, 551, 12, "Speed", color::print, Align::Left, false, color::dimText},
    {{2, false, {kWhen0, 1}, {}}, 300, 155, 12, "Volume", color::print, Align::Left, false, color::dimText},
    {{2, false, {kWhen0, 1}, {}}, 300, 195, 12, "TONE ±", color::print, Align::Left, true, color::dimText},
    {{2, false, {kWhen0, 1}, {}}, 546, 195, 11, "0 = as the voice", color::printSoft, Align::Right, false, color::dimText},
    {{2, false, {kWhen6, 2}, {}}, 372, 551, 12, "Speed", color::print, Align::Left, false, color::dimText},
    {{3, false, {kWhen0, 1}, {}}, 695, 87, 11, "SLOT DT", color::print, Align::Left, false, color::dimText},
    {{3, false, {kWhen0, 1}, {}}, 574, 155, 12, "Volume", color::print, Align::Left, false, color::dimText},
    {{3, false, {kWhen0, 1}, {}}, 574, 195, 12, "TONE ±", color::print, Align::Left, true, color::dimText},
    {{3, false, {kWhen0, 1}, {}}, 820, 195, 11, "0 = as the voice", color::printSoft, Align::Right, false, color::dimText},
    {{3, false, {kWhen7, 2}, {}}, 646, 551, 12, "Speed", color::print, Align::Left, false, color::dimText},
    {{1, true, {}, {}}, 27, 644, 12, "ALG", color::screenHead, Align::Left, true, color::dimText},
    {{1, true, {}, {}}, 27, 678, 12, "FB", color::screenHead, Align::Left, true, color::dimText},
    {{1, true, {}, {}}, 318.5, 600, 11, "AR", color::screenHead, Align::Center, true, color::dimText},
    {{1, true, {}, {}}, 373.5, 600, 11, "DR", color::screenHead, Align::Center, true, color::dimText},
    {{1, true, {}, {}}, 428.5, 600, 11, "SR", color::screenHead, Align::Center, true, color::dimText},
    {{1, true, {}, {}}, 483.5, 600, 11, "RR", color::screenHead, Align::Center, true, color::dimText},
    {{1, true, {}, {}}, 532.5, 600, 11, "SL", color::screenHead, Align::Center, true, color::dimText},
    {{1, true, {}, {}}, 589.5, 600, 11, "TL", color::screenHead, Align::Center, true, color::dimText},
    {{1, true, {}, {}}, 644.5, 600, 11, "KS", color::screenHead, Align::Center, true, color::dimText},
    {{1, true, {}, {}}, 685.5, 600, 11, "ML", color::screenHead, Align::Center, true, color::dimText},
    {{1, true, {}, {}}, 728.5, 600, 11, "DT", color::screenHead, Align::Center, true, color::dimText},
    {{1, true, {}, {}}, 783.5, 600, 11, "SSG-EG", color::screenHead, Align::Center, true, color::dimText},
    {{1, true, {}, {}}, 937, 640, 11, "Small number:", color::screenSoft, Align::Left, false, color::dimText},
    {{1, true, {}, {}}, 899, 655, 11, "what sounds, after", color::screenSoft, Align::Left, false, color::dimText},
    {{1, true, {}, {}}, 899, 670, 11, "Volume and TONE ±", color::screenSoft, Align::Left, false, color::dimText},
    {{1, true, {}, {}}, 915, 696, 11, "OP heard directly", color::screenSoft, Align::Left, false, color::dimText},
    {{1, true, {}, {}}, 915, 711, 11, "(carrier)", color::screenSoft, Align::Left, false, color::dimText},
    {{2, true, {}, {}}, 27, 644, 12, "ALG", color::screenHead, Align::Left, true, color::dimText},
    {{2, true, {}, {}}, 27, 678, 12, "FB", color::screenHead, Align::Left, true, color::dimText},
    {{2, true, {}, {}}, 318.5, 600, 11, "AR", color::screenHead, Align::Center, true, color::dimText},
    {{2, true, {}, {}}, 373.5, 600, 11, "DR", color::screenHead, Align::Center, true, color::dimText},
    {{2, true, {}, {}}, 428.5, 600, 11, "SR", color::screenHead, Align::Center, true, color::dimText},
    {{2, true, {}, {}}, 483.5, 600, 11, "RR", color::screenHead, Align::Center, true, color::dimText},
    {{2, true, {}, {}}, 532.5, 600, 11, "SL", color::screenHead, Align::Center, true, color::dimText},
    {{2, true, {}, {}}, 589.5, 600, 11, "TL", color::screenHead, Align::Center, true, color::dimText},
    {{2, true, {}, {}}, 644.5, 600, 11, "KS", color::screenHead, Align::Center, true, color::dimText},
    {{2, true, {}, {}}, 685.5, 600, 11, "ML", color::screenHead, Align::Center, true, color::dimText},
    {{2, true, {}, {}}, 728.5, 600, 11, "DT", color::screenHead, Align::Center, true, color::dimText},
    {{2, true, {}, {}}, 783.5, 600, 11, "SSG-EG", color::screenHead, Align::Center, true, color::dimText},
    {{2, true, {}, {}}, 937, 640, 11, "Small number:", color::screenSoft, Align::Left, false, color::dimText},
    {{2, true, {}, {}}, 899, 655, 11, "what sounds, after", color::screenSoft, Align::Left, false, color::dimText},
    {{2, true, {}, {}}, 899, 670, 11, "Volume and TONE ±", color::screenSoft, Align::Left, false, color::dimText},
    {{2, true, {}, {}}, 915, 696, 11, "OP heard directly", color::screenSoft, Align::Left, false, color::dimText},
    {{2, true, {}, {}}, 915, 711, 11, "(carrier)", color::screenSoft, Align::Left, false, color::dimText},
    {{3, true, {}, {}}, 27, 644, 12, "ALG", color::screenHead, Align::Left, true, color::dimText},
    {{3, true, {}, {}}, 27, 678, 12, "FB", color::screenHead, Align::Left, true, color::dimText},
    {{3, true, {}, {}}, 318.5, 600, 11, "AR", color::screenHead, Align::Center, true, color::dimText},
    {{3, true, {}, {}}, 373.5, 600, 11, "DR", color::screenHead, Align::Center, true, color::dimText},
    {{3, true, {}, {}}, 428.5, 600, 11, "SR", color::screenHead, Align::Center, true, color::dimText},
    {{3, true, {}, {}}, 483.5, 600, 11, "RR", color::screenHead, Align::Center, true, color::dimText},
    {{3, true, {}, {}}, 532.5, 600, 11, "SL", color::screenHead, Align::Center, true, color::dimText},
    {{3, true, {}, {}}, 589.5, 600, 11, "TL", color::screenHead, Align::Center, true, color::dimText},
    {{3, true, {}, {}}, 644.5, 600, 11, "KS", color::screenHead, Align::Center, true, color::dimText},
    {{3, true, {}, {}}, 685.5, 600, 11, "ML", color::screenHead, Align::Center, true, color::dimText},
    {{3, true, {}, {}}, 728.5, 600, 11, "DT", color::screenHead, Align::Center, true, color::dimText},
    {{3, true, {}, {}}, 783.5, 600, 11, "SSG-EG", color::screenHead, Align::Center, true, color::dimText},
    {{3, true, {kWhen0, 1}, {}}, 849.5, 600, 11, "SLOT DT", color::screenHead, Align::Center, true, color::screenFaded},
    {{3, true, {}, {}}, 937, 640, 11, "Small number:", color::screenSoft, Align::Left, false, color::dimText},
    {{3, true, {}, {}}, 899, 655, 11, "what sounds, after", color::screenSoft, Align::Left, false, color::dimText},
    {{3, true, {}, {}}, 899, 670, 11, "Volume and TONE ±", color::screenSoft, Align::Left, false, color::dimText},
    {{3, true, {}, {}}, 915, 696, 11, "OP heard directly", color::screenSoft, Align::Left, false, color::dimText},
    {{3, true, {}, {}}, 915, 711, 11, "(carrier)", color::screenSoft, Align::Left, false, color::dimText},
};

struct Speed {
    Part part;
    double x;
    double y;
    double size;
};
inline constexpr Speed kSpeed[] = {
    {{1, false, {kWhen5, 2}, {}}, 272, 551, 13},
    {{2, false, {kWhen6, 2}, {}}, 546, 551, 13},
    {{3, false, {kWhen7, 2}, {}}, 820, 551, 13},
};

struct Lamp {
    Part part;
    LampKind lamp;
    double x;
    double y;
    double w;
    double h;
};
inline constexpr Lamp kLamp[] = {
    {{0, false, {}, {}}, LampKind::Stray, 981, 72, 14, 8},
    {{3, false, {kWhen0, 1}, {}}, LampKind::Slot, 676, 78, 14, 8},
};

struct Voice {
    Part part;
    int param;
    double x;
    double y;
    double w;
    double h;
    double size;
};
inline constexpr Voice kVoice[] = {
    {{1, false, {}, {}}, 1050, 26, 104, 246, 24, 12},
    {{2, false, {kWhen0, 1}, {}}, 2050, 300, 104, 246, 24, 12},
    {{3, false, {kWhen0, 1}, {}}, 3050, 574, 104, 246, 24, 12},
};

struct HFader {
    Part part;
    int param;
    double x;
    double y;
    double w;
    double h;
    int ticks;
    double valueX;
    double valueY;
    double valueW;
    Rect area;   // 右クリックを受ける範囲
    Rect entry;  // 数値の入力欄が出る場所
};
inline constexpr HFader kHFader[] = {
    {{0, false, {kWhen8, 2}, {}}, 111, 848, 263, 118, 24, 11, 1046, 280, 76, {848, 263, 198, 24}, {970, 267, 76, 18}},
    {{0, false, {}, {}}, 120, 848, 377, 118, 24, 11, 1046, 394, 76, {848, 377, 198, 24}, {970, 381, 76, 18}},
    {{0, false, {kWhen9, 1}, {}}, 170, 848, 437, 118, 24, 11, 1046, 454, 76, {848, 437, 198, 24}, {970, 441, 76, 18}},
    {{1, false, {}, {}}, 1001, 78, 138, 152, 26, 16, 272, 155, 42, {78, 138, 194, 26}, {230, 142, 42, 18}},
    {{2, false, {kWhen0, 1}, {}}, 2001, 352, 138, 152, 26, 16, 546, 155, 42, {352, 138, 194, 26}, {504, 142, 42, 18}},
    {{3, false, {kWhen0, 1}, {}}, 3001, 626, 138, 152, 26, 16, 820, 155, 42, {626, 138, 194, 26}, {778, 142, 42, 18}},
};

struct VFader {
    Part part;
    int param;
    double x;
    double y;
    double w;
    double h;
    const char* label;
    Rect area;   // 右クリックを受ける範囲
    Rect entry;  // 数値の入力欄が出る場所
};
inline constexpr VFader kVFader[] = {
    {{1, false, {kWhen10, 1}, {}}, 1002, 25, 209, 48, 92, "Brightness", {25, 209, 48, 137}, {25, 316, 48, 18}},
    {{1, false, {}, {}}, 1003, 74, 209, 48, 92, "Attack", {74, 209, 48, 137}, {74, 316, 48, 18}},
    {{1, false, {}, {}}, 1004, 123, 209, 48, 92, "Decay", {123, 209, 48, 137}, {123, 316, 48, 18}},
    {{1, false, {}, {}}, 1005, 172, 209, 48, 92, "Release", {172, 209, 48, 137}, {172, 316, 48, 18}},
    {{1, false, {kWhen11, 1}, {}}, 1021, 25, 383, 48, 92, "Delay", {25, 383, 48, 137}, {25, 490, 48, 18}},
    {{1, false, {kWhen11, 1}, {}}, 1022, 74, 383, 48, 92, "Rate", {74, 383, 48, 137}, {74, 490, 48, 18}},
    {{1, false, {kWhen11, 1}, {}}, 1023, 123, 383, 48, 92, "Depth", {123, 383, 48, 137}, {123, 490, 48, 18}},
    {{1, false, {kWhen12, 1}, {}}, 1031, 172, 383, 48, 92, "Amount", {172, 383, 48, 137}, {172, 490, 48, 18}},
    {{1, false, {kWhen13, 1}, {}}, 1061, 223, 383, 48, 92, "Level", {223, 383, 48, 137}, {223, 490, 48, 18}},
    {{2, false, {kWhen14, 2}, {}}, 2002, 299, 209, 48, 92, "Brightness", {299, 209, 48, 137}, {299, 316, 48, 18}},
    {{2, false, {kWhen0, 1}, {}}, 2003, 348, 209, 48, 92, "Attack", {348, 209, 48, 137}, {348, 316, 48, 18}},
    {{2, false, {kWhen0, 1}, {}}, 2004, 397, 209, 48, 92, "Decay", {397, 209, 48, 137}, {397, 316, 48, 18}},
    {{2, false, {kWhen0, 1}, {}}, 2005, 446, 209, 48, 92, "Release", {446, 209, 48, 137}, {446, 316, 48, 18}},
    {{2, false, {kWhen15, 2}, {}}, 2021, 299, 383, 48, 92, "Delay", {299, 383, 48, 137}, {299, 490, 48, 18}},
    {{2, false, {kWhen15, 2}, {}}, 2022, 348, 383, 48, 92, "Rate", {348, 383, 48, 137}, {348, 490, 48, 18}},
    {{2, false, {kWhen15, 2}, {}}, 2023, 397, 383, 48, 92, "Depth", {397, 383, 48, 137}, {397, 490, 48, 18}},
    {{2, false, {kWhen16, 2}, {}}, 2031, 446, 383, 48, 92, "Amount", {446, 383, 48, 137}, {446, 490, 48, 18}},
    {{2, false, {kWhen17, 2}, {}}, 2061, 497, 383, 48, 92, "Level", {497, 383, 48, 137}, {497, 490, 48, 18}},
    {{3, false, {kWhen18, 2}, {}}, 3002, 573, 209, 48, 92, "Brightness", {573, 209, 48, 137}, {573, 316, 48, 18}},
    {{3, false, {kWhen0, 1}, {}}, 3003, 622, 209, 48, 92, "Attack", {622, 209, 48, 137}, {622, 316, 48, 18}},
    {{3, false, {kWhen0, 1}, {}}, 3004, 671, 209, 48, 92, "Decay", {671, 209, 48, 137}, {671, 316, 48, 18}},
    {{3, false, {kWhen0, 1}, {}}, 3005, 720, 209, 48, 92, "Release", {720, 209, 48, 137}, {720, 316, 48, 18}},
    {{3, false, {kWhen19, 2}, {}}, 3021, 573, 383, 48, 92, "Delay", {573, 383, 48, 137}, {573, 490, 48, 18}},
    {{3, false, {kWhen19, 2}, {}}, 3022, 622, 383, 48, 92, "Rate", {622, 383, 48, 137}, {622, 490, 48, 18}},
    {{3, false, {kWhen19, 2}, {}}, 3023, 671, 383, 48, 92, "Depth", {671, 383, 48, 137}, {671, 490, 48, 18}},
    {{3, false, {kWhen20, 2}, {}}, 3031, 720, 383, 48, 92, "Amount", {720, 383, 48, 137}, {720, 490, 48, 18}},
    {{3, false, {kWhen21, 2}, {}}, 3061, 771, 383, 48, 92, "Level", {771, 383, 48, 137}, {771, 490, 48, 18}},
};

struct Slide {
    Part part;
    int param;
    double x;
    double y;
    double w;
    double h;
    int count;
    const char* labels[3];
    double cuts[3];
};
inline constexpr Slide kSlide[] = {
    {{0, false, {}, {}}, 100, 848, 86, 198, 24, 2, {"Track", "Poly"}, {99, 99}},
    {{0, false, {kWhen0, 1}, {}}, 110, 848, 234, 198, 24, 2, {"Time", "Sync"}, {99, 99}},
    {{0, false, {kWhen0, 1}, {}}, 113, 848, 323, 198, 24, 2, {"Low First", "Press Order"}, {99, 99}},
    {{0, false, {}, {}}, 171, 904, 409, 142, 24, 2, {"Time", "Next Note"}, {71, 71}},
    {{0, false, {kWhen4, 1}, {}}, 141, 848, 536, 198, 24, 2, {"16 Steps", "Smooth"}, {99, 99}},
};

struct Menu {
    Part part;
    int param;
    double x;
    double y;
    double w;
    double h;
};
inline constexpr Menu kMenu[] = {
    {{0, false, {kWhen2, 2}, {}}, 112, 938, 292, 108, 24},
};

struct Toggle {
    Part part;
    int param;
    double x;
    double y;
    double w;
    double h;
    const char* label;
};
inline constexpr Toggle kToggle[] = {
    {{1, false, {}, {}}, 1020, 26, 351, 58, 27, "VIB"},
    {{1, false, {}, {}}, 1030, 166, 351, 60, 27, "DETUNE"},
    {{1, false, {}, {}}, 1060, 228, 351, 44, 27, "ECHO"},
    {{1, false, {kWhen0, 1}, {}}, 1040, 26, 533, 58, 27, "ARP"},
    {{2, false, {kWhen0, 1}, {}}, 2020, 300, 351, 58, 27, "VIB"},
    {{2, false, {kWhen0, 1}, {}}, 2030, 440, 351, 60, 27, "DETUNE"},
    {{2, false, {kWhen0, 1}, {}}, 2060, 502, 351, 44, 27, "ECHO"},
    {{2, false, {kWhen0, 1}, {}}, 2040, 300, 533, 58, 27, "ARP"},
    {{3, false, {kWhen0, 1}, {}}, 3020, 574, 351, 58, 27, "VIB"},
    {{3, false, {kWhen0, 1}, {}}, 3030, 714, 351, 60, 27, "DETUNE"},
    {{3, false, {kWhen0, 1}, {}}, 3060, 776, 351, 44, 27, "ECHO"},
    {{3, false, {kWhen0, 1}, {}}, 3040, 574, 533, 58, 27, "ARP"},
};

struct Push {
    Part part;
    int param;
    double x;
    double y;
    double w;
    double h;
    double ledX;
    double ledY;
};
inline constexpr Push kPush[] = {
    {{0, false, {}, {}}, 150, 848, 487, 56, 24, 914, 495},
};

struct Tab {
    Part part;
    double x;
    double y;
    double w;
    double h;
    const char* label;
};
inline constexpr Tab kTab[] = {
    {{1, false, {}, {}}, 20, 70, 100, 24, "TRACK 1"},
    {{2, false, {kWhen0, 1}, {}}, 294, 70, 100, 24, "TRACK 2"},
    {{3, false, {kWhen0, 1}, {}}, 568, 70, 100, 24, "TRACK 3"},
};

struct Selection {
    Part part;
    double x;
    double y;
    double w;
    double h;
    const char* text;
    double textX;
    double textY;
    double jointX;
    double jointY;
    double jointW;
    double jointH;
};
inline constexpr Selection kSelection[] = {
    {{1, false, {}, {}}, 16, 60, 266, 4, "Detail below", 256, 87, 109, 572, 48, 9},
    {{2, false, {kWhen0, 1}, {}}, 290, 60, 266, 4, "Detail below", 256, 87, 109, 572, 48, 9},
    {{3, false, {kWhen0, 1}, {}}, 564, 60, 266, 4, "Detail below", 256, 87, 109, 572, 48, 9},
};

struct TrackChip {
    Part part;
    double x;
    double y;
    double w;
    double h;
};
inline constexpr TrackChip kTrackChip[] = {
    {{1, true, {}, {}}, 26, 590, 74, 24},
    {{2, true, {}, {}}, 26, 590, 74, 24},
    {{3, true, {}, {}}, 26, 590, 74, 24},
};

struct VoiceName {
    Part part;
    double x;
    double y;
    double size;
};
inline constexpr VoiceName kVoiceName[] = {
    {{1, true, {}, {}}, 108, 607, 13},
    {{2, true, {}, {}}, 108, 607, 13},
    {{3, true, {}, {}}, 108, 607, 13},
};

struct ScreenButton {
    Part part;
    const char* action;
    const char* label;
    double x;
    double y;
    double w;
    double h;
};
inline constexpr ScreenButton kScreenButton[] = {
    {{1, true, {}, {}}, "store", "STORE", 899, 590, 47, 24},
    {{1, true, {}, {}}, "copy", "COPY", 949, 590, 47, 24},
    {{1, true, {}, {}}, "paste", "PASTE", 999, 590, 47, 24},
    {{2, true, {}, {}}, "store", "STORE", 899, 590, 47, 24},
    {{2, true, {}, {}}, "copy", "COPY", 949, 590, 47, 24},
    {{2, true, {}, {}}, "paste", "PASTE", 999, 590, 47, 24},
    {{3, true, {}, {}}, "store", "STORE", 899, 590, 47, 24},
    {{3, true, {}, {}}, "copy", "COPY", 949, 590, 47, 24},
    {{3, true, {}, {}}, "paste", "PASTE", 999, 590, 47, 24},
};

struct Cell {
    Part part;
    int param;
    double x;
    double y;
    double w;
    double h;
    double soundW;
    Rect area;   // 右クリックを受ける範囲
    Rect entry;  // 数値の入力欄が出る場所
};
inline constexpr Cell kCell[] = {
    {{1, true, {}, {}}, 1100, 56, 626, 34, 27, 0, {56, 626, 34, 27}, {56, 629, 34, 18}},
    {{1, true, {}, {}}, 1101, 56, 660, 34, 27, 0, {56, 660, 34, 27}, {56, 663, 34, 18}},
    {{1, true, {}, {}}, 1200, 292, 607, 53, 27, 25, {292, 607, 53, 27}, {292, 610, 53, 18}},
    {{1, true, {}, {}}, 1201, 347, 607, 53, 27, 25, {347, 607, 53, 27}, {347, 610, 53, 18}},
    {{1, true, {}, {}}, 1202, 402, 607, 53, 27, 25, {402, 607, 53, 27}, {402, 610, 53, 18}},
    {{1, true, {}, {}}, 1203, 457, 607, 53, 27, 25, {457, 607, 53, 27}, {457, 610, 53, 18}},
    {{1, true, {}, {}}, 1204, 512, 607, 41, 27, 0, {512, 607, 41, 27}, {512, 610, 41, 18}},
    {{1, true, {}, {}}, 1205, 555, 607, 69, 27, 31, {555, 607, 69, 27}, {555, 610, 69, 18}},
    {{1, true, {}, {}}, 1206, 626, 607, 37, 27, 0, {626, 607, 37, 27}, {626, 610, 37, 18}},
    {{1, true, {}, {}}, 1207, 665, 607, 41, 27, 0, {665, 607, 41, 27}, {665, 610, 41, 18}},
    {{1, true, {}, {}}, 1208, 708, 607, 41, 27, 0, {708, 607, 41, 27}, {708, 610, 41, 18}},
    {{1, true, {}, {}}, 1220, 292, 637, 53, 27, 25, {292, 637, 53, 27}, {292, 640, 53, 18}},
    {{1, true, {}, {}}, 1221, 347, 637, 53, 27, 25, {347, 637, 53, 27}, {347, 640, 53, 18}},
    {{1, true, {}, {}}, 1222, 402, 637, 53, 27, 25, {402, 637, 53, 27}, {402, 640, 53, 18}},
    {{1, true, {}, {}}, 1223, 457, 637, 53, 27, 25, {457, 637, 53, 27}, {457, 640, 53, 18}},
    {{1, true, {}, {}}, 1224, 512, 637, 41, 27, 0, {512, 637, 41, 27}, {512, 640, 41, 18}},
    {{1, true, {}, {}}, 1225, 555, 637, 69, 27, 31, {555, 637, 69, 27}, {555, 640, 69, 18}},
    {{1, true, {}, {}}, 1226, 626, 637, 37, 27, 0, {626, 637, 37, 27}, {626, 640, 37, 18}},
    {{1, true, {}, {}}, 1227, 665, 637, 41, 27, 0, {665, 637, 41, 27}, {665, 640, 41, 18}},
    {{1, true, {}, {}}, 1228, 708, 637, 41, 27, 0, {708, 637, 41, 27}, {708, 640, 41, 18}},
    {{1, true, {}, {}}, 1240, 292, 667, 53, 27, 25, {292, 667, 53, 27}, {292, 670, 53, 18}},
    {{1, true, {}, {}}, 1241, 347, 667, 53, 27, 25, {347, 667, 53, 27}, {347, 670, 53, 18}},
    {{1, true, {}, {}}, 1242, 402, 667, 53, 27, 25, {402, 667, 53, 27}, {402, 670, 53, 18}},
    {{1, true, {}, {}}, 1243, 457, 667, 53, 27, 25, {457, 667, 53, 27}, {457, 670, 53, 18}},
    {{1, true, {}, {}}, 1244, 512, 667, 41, 27, 0, {512, 667, 41, 27}, {512, 670, 41, 18}},
    {{1, true, {}, {}}, 1245, 555, 667, 69, 27, 31, {555, 667, 69, 27}, {555, 670, 69, 18}},
    {{1, true, {}, {}}, 1246, 626, 667, 37, 27, 0, {626, 667, 37, 27}, {626, 670, 37, 18}},
    {{1, true, {}, {}}, 1247, 665, 667, 41, 27, 0, {665, 667, 41, 27}, {665, 670, 41, 18}},
    {{1, true, {}, {}}, 1248, 708, 667, 41, 27, 0, {708, 667, 41, 27}, {708, 670, 41, 18}},
    {{1, true, {}, {}}, 1260, 292, 697, 53, 27, 25, {292, 697, 53, 27}, {292, 700, 53, 18}},
    {{1, true, {}, {}}, 1261, 347, 697, 53, 27, 25, {347, 697, 53, 27}, {347, 700, 53, 18}},
    {{1, true, {}, {}}, 1262, 402, 697, 53, 27, 25, {402, 697, 53, 27}, {402, 700, 53, 18}},
    {{1, true, {}, {}}, 1263, 457, 697, 53, 27, 25, {457, 697, 53, 27}, {457, 700, 53, 18}},
    {{1, true, {}, {}}, 1264, 512, 697, 41, 27, 0, {512, 697, 41, 27}, {512, 700, 41, 18}},
    {{1, true, {}, {}}, 1265, 555, 697, 69, 27, 31, {555, 697, 69, 27}, {555, 700, 69, 18}},
    {{1, true, {}, {}}, 1266, 626, 697, 37, 27, 0, {626, 697, 37, 27}, {626, 700, 37, 18}},
    {{1, true, {}, {}}, 1267, 665, 697, 41, 27, 0, {665, 697, 41, 27}, {665, 700, 41, 18}},
    {{1, true, {}, {}}, 1268, 708, 697, 41, 27, 0, {708, 697, 41, 27}, {708, 700, 41, 18}},
    {{2, true, {}, {}}, 2100, 56, 626, 34, 27, 0, {56, 626, 34, 27}, {56, 629, 34, 18}},
    {{2, true, {}, {}}, 2101, 56, 660, 34, 27, 0, {56, 660, 34, 27}, {56, 663, 34, 18}},
    {{2, true, {}, {}}, 2200, 292, 607, 53, 27, 25, {292, 607, 53, 27}, {292, 610, 53, 18}},
    {{2, true, {}, {}}, 2201, 347, 607, 53, 27, 25, {347, 607, 53, 27}, {347, 610, 53, 18}},
    {{2, true, {}, {}}, 2202, 402, 607, 53, 27, 25, {402, 607, 53, 27}, {402, 610, 53, 18}},
    {{2, true, {}, {}}, 2203, 457, 607, 53, 27, 25, {457, 607, 53, 27}, {457, 610, 53, 18}},
    {{2, true, {}, {}}, 2204, 512, 607, 41, 27, 0, {512, 607, 41, 27}, {512, 610, 41, 18}},
    {{2, true, {}, {}}, 2205, 555, 607, 69, 27, 31, {555, 607, 69, 27}, {555, 610, 69, 18}},
    {{2, true, {}, {}}, 2206, 626, 607, 37, 27, 0, {626, 607, 37, 27}, {626, 610, 37, 18}},
    {{2, true, {}, {}}, 2207, 665, 607, 41, 27, 0, {665, 607, 41, 27}, {665, 610, 41, 18}},
    {{2, true, {}, {}}, 2208, 708, 607, 41, 27, 0, {708, 607, 41, 27}, {708, 610, 41, 18}},
    {{2, true, {}, {}}, 2220, 292, 637, 53, 27, 25, {292, 637, 53, 27}, {292, 640, 53, 18}},
    {{2, true, {}, {}}, 2221, 347, 637, 53, 27, 25, {347, 637, 53, 27}, {347, 640, 53, 18}},
    {{2, true, {}, {}}, 2222, 402, 637, 53, 27, 25, {402, 637, 53, 27}, {402, 640, 53, 18}},
    {{2, true, {}, {}}, 2223, 457, 637, 53, 27, 25, {457, 637, 53, 27}, {457, 640, 53, 18}},
    {{2, true, {}, {}}, 2224, 512, 637, 41, 27, 0, {512, 637, 41, 27}, {512, 640, 41, 18}},
    {{2, true, {}, {}}, 2225, 555, 637, 69, 27, 31, {555, 637, 69, 27}, {555, 640, 69, 18}},
    {{2, true, {}, {}}, 2226, 626, 637, 37, 27, 0, {626, 637, 37, 27}, {626, 640, 37, 18}},
    {{2, true, {}, {}}, 2227, 665, 637, 41, 27, 0, {665, 637, 41, 27}, {665, 640, 41, 18}},
    {{2, true, {}, {}}, 2228, 708, 637, 41, 27, 0, {708, 637, 41, 27}, {708, 640, 41, 18}},
    {{2, true, {}, {}}, 2240, 292, 667, 53, 27, 25, {292, 667, 53, 27}, {292, 670, 53, 18}},
    {{2, true, {}, {}}, 2241, 347, 667, 53, 27, 25, {347, 667, 53, 27}, {347, 670, 53, 18}},
    {{2, true, {}, {}}, 2242, 402, 667, 53, 27, 25, {402, 667, 53, 27}, {402, 670, 53, 18}},
    {{2, true, {}, {}}, 2243, 457, 667, 53, 27, 25, {457, 667, 53, 27}, {457, 670, 53, 18}},
    {{2, true, {}, {}}, 2244, 512, 667, 41, 27, 0, {512, 667, 41, 27}, {512, 670, 41, 18}},
    {{2, true, {}, {}}, 2245, 555, 667, 69, 27, 31, {555, 667, 69, 27}, {555, 670, 69, 18}},
    {{2, true, {}, {}}, 2246, 626, 667, 37, 27, 0, {626, 667, 37, 27}, {626, 670, 37, 18}},
    {{2, true, {}, {}}, 2247, 665, 667, 41, 27, 0, {665, 667, 41, 27}, {665, 670, 41, 18}},
    {{2, true, {}, {}}, 2248, 708, 667, 41, 27, 0, {708, 667, 41, 27}, {708, 670, 41, 18}},
    {{2, true, {}, {}}, 2260, 292, 697, 53, 27, 25, {292, 697, 53, 27}, {292, 700, 53, 18}},
    {{2, true, {}, {}}, 2261, 347, 697, 53, 27, 25, {347, 697, 53, 27}, {347, 700, 53, 18}},
    {{2, true, {}, {}}, 2262, 402, 697, 53, 27, 25, {402, 697, 53, 27}, {402, 700, 53, 18}},
    {{2, true, {}, {}}, 2263, 457, 697, 53, 27, 25, {457, 697, 53, 27}, {457, 700, 53, 18}},
    {{2, true, {}, {}}, 2264, 512, 697, 41, 27, 0, {512, 697, 41, 27}, {512, 700, 41, 18}},
    {{2, true, {}, {}}, 2265, 555, 697, 69, 27, 31, {555, 697, 69, 27}, {555, 700, 69, 18}},
    {{2, true, {}, {}}, 2266, 626, 697, 37, 27, 0, {626, 697, 37, 27}, {626, 700, 37, 18}},
    {{2, true, {}, {}}, 2267, 665, 697, 41, 27, 0, {665, 697, 41, 27}, {665, 700, 41, 18}},
    {{2, true, {}, {}}, 2268, 708, 697, 41, 27, 0, {708, 697, 41, 27}, {708, 700, 41, 18}},
    {{3, true, {}, {}}, 3100, 56, 626, 34, 27, 0, {56, 626, 34, 27}, {56, 629, 34, 18}},
    {{3, true, {}, {}}, 3101, 56, 660, 34, 27, 0, {56, 660, 34, 27}, {56, 663, 34, 18}},
    {{3, true, {}, {}}, 3200, 292, 607, 53, 27, 25, {292, 607, 53, 27}, {292, 610, 53, 18}},
    {{3, true, {}, {}}, 3201, 347, 607, 53, 27, 25, {347, 607, 53, 27}, {347, 610, 53, 18}},
    {{3, true, {}, {}}, 3202, 402, 607, 53, 27, 25, {402, 607, 53, 27}, {402, 610, 53, 18}},
    {{3, true, {}, {}}, 3203, 457, 607, 53, 27, 25, {457, 607, 53, 27}, {457, 610, 53, 18}},
    {{3, true, {}, {}}, 3204, 512, 607, 41, 27, 0, {512, 607, 41, 27}, {512, 610, 41, 18}},
    {{3, true, {}, {}}, 3205, 555, 607, 69, 27, 31, {555, 607, 69, 27}, {555, 610, 69, 18}},
    {{3, true, {}, {}}, 3206, 626, 607, 37, 27, 0, {626, 607, 37, 27}, {626, 610, 37, 18}},
    {{3, true, {}, {}}, 3207, 665, 607, 41, 27, 0, {665, 607, 41, 27}, {665, 610, 41, 18}},
    {{3, true, {}, {}}, 3208, 708, 607, 41, 27, 0, {708, 607, 41, 27}, {708, 610, 41, 18}},
    {{3, true, {kWhen0, 1}, {}}, 3900, 818, 607, 63, 27, 0, {818, 607, 63, 27}, {818, 610, 63, 18}},
    {{3, true, {}, {}}, 3220, 292, 637, 53, 27, 25, {292, 637, 53, 27}, {292, 640, 53, 18}},
    {{3, true, {}, {}}, 3221, 347, 637, 53, 27, 25, {347, 637, 53, 27}, {347, 640, 53, 18}},
    {{3, true, {}, {}}, 3222, 402, 637, 53, 27, 25, {402, 637, 53, 27}, {402, 640, 53, 18}},
    {{3, true, {}, {}}, 3223, 457, 637, 53, 27, 25, {457, 637, 53, 27}, {457, 640, 53, 18}},
    {{3, true, {}, {}}, 3224, 512, 637, 41, 27, 0, {512, 637, 41, 27}, {512, 640, 41, 18}},
    {{3, true, {}, {}}, 3225, 555, 637, 69, 27, 31, {555, 637, 69, 27}, {555, 640, 69, 18}},
    {{3, true, {}, {}}, 3226, 626, 637, 37, 27, 0, {626, 637, 37, 27}, {626, 640, 37, 18}},
    {{3, true, {}, {}}, 3227, 665, 637, 41, 27, 0, {665, 637, 41, 27}, {665, 640, 41, 18}},
    {{3, true, {}, {}}, 3228, 708, 637, 41, 27, 0, {708, 637, 41, 27}, {708, 640, 41, 18}},
    {{3, true, {kWhen0, 1}, {}}, 3901, 818, 637, 63, 27, 0, {818, 637, 63, 27}, {818, 640, 63, 18}},
    {{3, true, {}, {}}, 3240, 292, 667, 53, 27, 25, {292, 667, 53, 27}, {292, 670, 53, 18}},
    {{3, true, {}, {}}, 3241, 347, 667, 53, 27, 25, {347, 667, 53, 27}, {347, 670, 53, 18}},
    {{3, true, {}, {}}, 3242, 402, 667, 53, 27, 25, {402, 667, 53, 27}, {402, 670, 53, 18}},
    {{3, true, {}, {}}, 3243, 457, 667, 53, 27, 25, {457, 667, 53, 27}, {457, 670, 53, 18}},
    {{3, true, {}, {}}, 3244, 512, 667, 41, 27, 0, {512, 667, 41, 27}, {512, 670, 41, 18}},
    {{3, true, {}, {}}, 3245, 555, 667, 69, 27, 31, {555, 667, 69, 27}, {555, 670, 69, 18}},
    {{3, true, {}, {}}, 3246, 626, 667, 37, 27, 0, {626, 667, 37, 27}, {626, 670, 37, 18}},
    {{3, true, {}, {}}, 3247, 665, 667, 41, 27, 0, {665, 667, 41, 27}, {665, 670, 41, 18}},
    {{3, true, {}, {}}, 3248, 708, 667, 41, 27, 0, {708, 667, 41, 27}, {708, 670, 41, 18}},
    {{3, true, {kWhen0, 1}, {}}, 3902, 818, 667, 63, 27, 0, {818, 667, 63, 27}, {818, 670, 63, 18}},
    {{3, true, {}, {}}, 3260, 292, 697, 53, 27, 25, {292, 697, 53, 27}, {292, 700, 53, 18}},
    {{3, true, {}, {}}, 3261, 347, 697, 53, 27, 25, {347, 697, 53, 27}, {347, 700, 53, 18}},
    {{3, true, {}, {}}, 3262, 402, 697, 53, 27, 25, {402, 697, 53, 27}, {402, 700, 53, 18}},
    {{3, true, {}, {}}, 3263, 457, 697, 53, 27, 25, {457, 697, 53, 27}, {457, 700, 53, 18}},
    {{3, true, {}, {}}, 3264, 512, 697, 41, 27, 0, {512, 697, 41, 27}, {512, 700, 41, 18}},
    {{3, true, {}, {}}, 3265, 555, 697, 69, 27, 31, {555, 697, 69, 27}, {555, 700, 69, 18}},
    {{3, true, {}, {}}, 3266, 626, 697, 37, 27, 0, {626, 697, 37, 27}, {626, 700, 37, 18}},
    {{3, true, {}, {}}, 3267, 665, 697, 41, 27, 0, {665, 697, 41, 27}, {665, 700, 41, 18}},
    {{3, true, {}, {}}, 3268, 708, 697, 41, 27, 0, {708, 697, 41, 27}, {708, 700, 41, 18}},
    {{3, true, {kWhen0, 1}, {}}, 3903, 818, 697, 63, 27, 0, {818, 697, 63, 27}, {818, 700, 63, 18}},
};

struct CellMenu {
    Part part;
    int param;
    double x;
    double y;
    double w;
    double h;
};
inline constexpr CellMenu kCellMenu[] = {
    {{1, true, {}, {}}, 1209, 751, 607, 65, 27},
    {{1, true, {}, {}}, 1229, 751, 637, 65, 27},
    {{1, true, {}, {}}, 1249, 751, 667, 65, 27},
    {{1, true, {}, {}}, 1269, 751, 697, 65, 27},
    {{2, true, {}, {}}, 2209, 751, 607, 65, 27},
    {{2, true, {}, {}}, 2229, 751, 637, 65, 27},
    {{2, true, {}, {}}, 2249, 751, 667, 65, 27},
    {{2, true, {}, {}}, 2269, 751, 697, 65, 27},
    {{3, true, {}, {}}, 3209, 751, 607, 65, 27},
    {{3, true, {}, {}}, 3229, 751, 637, 65, 27},
    {{3, true, {}, {}}, 3249, 751, 667, 65, 27},
    {{3, true, {}, {}}, 3269, 751, 697, 65, 27},
};

struct Algorithm {
    Part part;
    int param;
    double x;
    double y;
    double w;
    double h;
    double box;
    double pitch;
};
inline constexpr Algorithm kAlgorithm[] = {
    {{1, true, {}, {}}, 1100, 100, 622, 138, 102, 16, 28},
    {{2, true, {}, {}}, 2100, 100, 622, 138, 102, 16, 28},
    {{3, true, {}, {}}, 3100, 100, 622, 138, 102, 16, 28},
};

struct OpTag {
    Part part;
    int op;
    double x;
    double y;
    double w;
    double h;
};
inline constexpr OpTag kOpTag[] = {
    {{1, true, {}, {}}, 1, 250, 610, 36, 21},
    {{1, true, {}, {}}, 2, 250, 640, 36, 21},
    {{1, true, {}, {}}, 3, 250, 670, 36, 21},
    {{1, true, {}, {}}, 4, 250, 700, 36, 21},
    {{2, true, {}, {}}, 1, 250, 610, 36, 21},
    {{2, true, {}, {}}, 2, 250, 640, 36, 21},
    {{2, true, {}, {}}, 3, 250, 670, 36, 21},
    {{2, true, {}, {}}, 4, 250, 700, 36, 21},
    {{3, true, {}, {}}, 1, 250, 610, 36, 21},
    {{3, true, {}, {}}, 2, 250, 640, 36, 21},
    {{3, true, {}, {}}, 3, 250, 670, 36, 21},
    {{3, true, {}, {}}, 4, 250, 700, 36, 21},
};

struct SoundSample {
    Part part;
    double x;
    double y;
};
inline constexpr SoundSample kSoundSample[] = {
    {{1, true, {}, {}}, 899, 640},
    {{2, true, {}, {}}, 899, 640},
    {{3, true, {}, {}}, 899, 640},
};

struct Swatch {
    Part part;
    double x;
    double y;
    double w;
    double h;
    Color color;
};
inline constexpr Swatch kSwatch[] = {
    {{1, true, {}, {}}, 899, 687, 10, 10, color::accent},
    {{2, true, {}, {}}, 899, 687, 10, 10, color::accent},
    {{3, true, {}, {}}, 899, 687, 10, 10, color::accent},
};

// ALG 0〜7 の図。
struct AlgorithmShape {
    double at[4][2];  // オペレーター 1〜4 の箱の、列と行。行は 0〜1 の割合
    int count;
    int links[3][2];  // つなぐ線の、元と先。0 がオペレーター 1
};
inline constexpr AlgorithmShape kAlgorithmShape[] = {
    {{{0, 0.5}, {1, 0.5}, {2, 0.5}, {3, 0.5}}, 3, {{0, 1}, {1, 2}, {2, 3}}},
    {{{0, 0.2}, {0, 0.8}, {1, 0.5}, {2, 0.5}}, 3, {{0, 2}, {1, 2}, {2, 3}}},
    {{{1, 0.2}, {0, 0.8}, {1, 0.8}, {2, 0.5}}, 3, {{0, 3}, {1, 2}, {2, 3}}},
    {{{0, 0.2}, {1, 0.2}, {1, 0.8}, {2, 0.5}}, 3, {{0, 1}, {1, 3}, {2, 3}}},
    {{{0, 0.2}, {1, 0.2}, {0, 0.8}, {1, 0.8}}, 2, {{0, 1}, {2, 3}}},
    {{{0, 0.5}, {1, 0.1}, {1, 0.5}, {1, 0.9}}, 3, {{0, 1}, {0, 2}, {0, 3}}},
    {{{0, 0.1}, {1, 0.1}, {1, 0.5}, {1, 0.9}}, 1, {{0, 1}}},
    {{{0, 0}, {0, 0.333}, {0, 0.667}, {0, 1}}, 0, {}},
};

}  // namespace rpf::gui::layout
