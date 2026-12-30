#pragma once

#include <string>

#include "gui/layout_generated.h"
#include "vstgui/lib/cdrawcontext.h"

// 絵の部品の下敷き。兄弟の SSG と同じに保つ。
namespace rpf::gui {

inline VSTGUI::CColor toColor(layout::Color c) { return VSTGUI::CColor(c.r, c.g, c.b); }
inline VSTGUI::CRect toRect(const layout::Rect& r) {
    return VSTGUI::CRect(VSTGUI::CPoint(r.x, r.y), VSTGUI::CPoint(r.w, r.h));
}

// ui/mock.html の描画命令と同じ名前と引数の並び。
class Canvas {
public:
    explicit Canvas(VSTGUI::CDrawContext& context);

    void rect(double x, double y, double w, double h, layout::Color col);
    void line(double x1, double y1, double x2, double y2, layout::Color col, double t);
    // y は文字の基線。戻り値は幅。
    double text(const std::string& s, double x, double y, double size, layout::Color col,
                layout::Align align = layout::Align::Left, bool isBold = false, bool isMono = false);
    // 下向きの印。
    void chevron(double x, double y, layout::Color col);
    void led(double x, double y, double w, double h, bool isOn, bool isDim = false);
    // 押しボタンの面。押し込むと 1 ピクセル下がり、縁の明暗が入れ替わる。戻り値は下がった量。
    double buttonFace(double x, double y, double w, double h, bool isOn, bool isDim);
    // フェーダーのつまみ。hasRow なら横線、そうでなければ縦線が入る。
    void grip(double x, double y, double w, double h, bool isDim, bool hasRow);
    // 押すと一覧が出る欄。
    void dropdown(double x, double y, double w, double h, const std::string& s, double size, bool isDim);

private:
    VSTGUI::CDrawContext& c;
};

}  // namespace rpf::gui
