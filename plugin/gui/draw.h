#pragma once

#include <string>

#include "gui/layout_generated.h"
#include "rpf/params.h"
#include "vstgui/lib/cdrawcontext.h"

// 部品の絵。ui/mock.html の同じ種類の描画関数と 1 対 1 で合わせる。兄弟の SSG と同じに保つ。
namespace rpf::gui {

// パラメータを見せる部品の、絵を決めるもの。
struct Look {
    double normalized = 0.0;
    bool isDim = false;
    bool isTyped = false;  // 数値の入力欄が開いている。値の文字は描かない(欄が同じ場所に出る)

    bool operator==(const Look& o) const {
        return normalized == o.normalized && isDim == o.isDim && isTyped == o.isTyped;
    }
};

inline ParamId idOf(int param) { return static_cast<ParamId>(param); }
inline layout::Color inkOf(bool isDim) { return isDim ? layout::color::dimText : layout::color::print; }

// 画面に出す値。中核の文字の、マイナスを U+2212 にしたもの。
std::string shownValue(ParamId id, double normalized, bool withUnit = true);

void drawBody(VSTGUI::CDrawContext& context);
void draw(VSTGUI::CDrawContext& context, const layout::Title& i);
void draw(VSTGUI::CDrawContext& context, const layout::Louver& i);
void draw(VSTGUI::CDrawContext& context, const layout::Panel& i);
void draw(VSTGUI::CDrawContext& context, const layout::Rule& i);
void draw(VSTGUI::CDrawContext& context, const layout::Screen& i);
void draw(VSTGUI::CDrawContext& context, const layout::Hint& i, const std::string& text);
void draw(VSTGUI::CDrawContext& context, const layout::Text& i, bool isDim);
// text は、高速切り替えの今の速さ。
void draw(VSTGUI::CDrawContext& context, const layout::Speed& i, const std::string& text, bool isDim);
void draw(VSTGUI::CDrawContext& context, const layout::Lamp& i, bool isOn);
void draw(VSTGUI::CDrawContext& context, const layout::HFader& i, const Look& look);
void draw(VSTGUI::CDrawContext& context, const layout::VFader& i, const Look& look);
void draw(VSTGUI::CDrawContext& context, const layout::Slide& i, const Look& look);
void draw(VSTGUI::CDrawContext& context, const layout::Menu& i, const Look& look);
void draw(VSTGUI::CDrawContext& context, const layout::Toggle& i, const Look& look);
void draw(VSTGUI::CDrawContext& context, const layout::Push& i, const Look& look);
// text は、音色の番号と名前。
void draw(VSTGUI::CDrawContext& context, const layout::Voice& i, const std::string& text, bool isDim);

}  // namespace rpf::gui
