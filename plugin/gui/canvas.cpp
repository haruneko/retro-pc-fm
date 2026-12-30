#include "gui/canvas.h"

#include <cmath>

using namespace VSTGUI;

namespace rpf::gui {

namespace color = layout::color;
using layout::Align;

Canvas::Canvas(CDrawContext& context) : c(context) { c.setDrawMode(kAntiAliasing | kNonIntegralMode); }

void Canvas::rect(double x, double y, double w, double h, layout::Color col) {
    c.setFillColor(toColor(col));
    c.drawRect(CRect(CPoint(x, y), CPoint(w, h)), kDrawFilled);
}

void Canvas::line(double x1, double y1, double x2, double y2, layout::Color col, double t) {
    // drawLine は奇数の太さのとき半画素ずらすので、同じ形の四角形を塗る。
    const double length = std::hypot(x2 - x1, y2 - y1);
    const double nx = -(y2 - y1) / length * t / 2, ny = (x2 - x1) / length * t / 2;
    c.setFillColor(toColor(col));
    c.drawPolygon({{x1 + nx, y1 + ny}, {x2 + nx, y2 + ny}, {x2 - nx, y2 - ny}, {x1 - nx, y1 - ny}},
                  kDrawFilled);
}

double Canvas::text(const std::string& s, double x, double y, double size, layout::Color col, Align align,
                    bool isBold, bool isMono) {
    c.setFont(makeOwned<CFontDesc>(isMono ? layout::kMonoFont : layout::kFont, size, isBold ? kBoldFace : kNormalFace));
    c.setFontColor(toColor(col));
    const double w = c.getStringWidth(s.c_str());
    if (align == Align::Center) x -= w / 2;
    if (align == Align::Right) x -= w;
    c.drawString(s.c_str(), CPoint(x, y - .5));  // VSTGUI の Direct2D 側が 0.5 足すのを打ち消す
    return w;
}

void Canvas::chevron(double x, double y, layout::Color col) {
    line(x - 4, y - 2, x, y + 2, col, 2);
    line(x + 4, y - 2, x, y + 2, col, 2);
}

void Canvas::led(double x, double y, double w, double h, bool isOn, bool isDim) {
    rect(x, y, w, h, isDim ? color::bodyShade : color::slot);
    rect(x + 1, y + 1, w - 2, h - 2, isDim ? color::knobOff : isOn ? color::ledOn : color::ledOff);
}

double Canvas::buttonFace(double x, double y, double w, double h, bool isOn, bool isDim) {
    const double d = isOn ? 1 : 0;
    rect(x, y, w, h, isDim ? color::bodyShade : color::groove);
    rect(x + 2, y + 2, w - 4, h - 4, isDim ? color::panel : isOn ? color::buttonShade : color::buttonLight);
    rect(x + 3, y + 3 + d, w - 5 - d, h - 5 - d,
         isDim ? color::knobOffEdge : isOn ? color::button : color::buttonShade);
    rect(x + 3, y + 3 + d, w - 6, h - 7, isDim ? color::knobOff : color::button);
    return d;
}

void Canvas::grip(double x, double y, double w, double h, bool isDim, bool hasRow) {
    rect(x, y, w, h, isDim ? color::bodyShade : color::knobEdge);
    rect(x + 2, y + 2, w - 4, h - 4, isDim ? color::knobOff : color::knob);
    const layout::Color mark = isDim ? color::faded : color::pointer;
    if (hasRow) rect(x + 2, y + h / 2 - 1, w - 4, 2, mark);
    else rect(x + w / 2 - 1, y + 2, 2, h - 4, mark);
}

void Canvas::dropdown(double x, double y, double w, double h, const std::string& s, double size, bool isDim) {
    const layout::Color ink = isDim ? color::dimText : color::slotText;
    rect(x, y, w, h, isDim ? color::knobOff : color::slot);
    text(s, x + 6, y + h / 2 + 4, size, ink, Align::Left, true);
    chevron(x + w - 9, y + h / 2, ink);
}

}  // namespace rpf::gui
