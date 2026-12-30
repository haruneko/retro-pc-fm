#include "gui/draw.h"

#include "gui/canvas.h"

using namespace VSTGUI;

namespace rpf::gui {

namespace color = layout::color;
using layout::Align;

namespace {

int plainOf(int param, const Look& look) {
    return static_cast<int>(normalizedToPlain(idOf(param), look.normalized));
}

}  // namespace

std::string shownValue(ParamId id, double normalized, bool withUnit) {
    std::string s = plainToText(id, normalizedToPlain(id, normalized), withUnit);
    if (!s.empty() && s.front() == '-') s.replace(0, 1, "\xE2\x88\x92");
    return s;
}

void drawBody(CDrawContext& context) {
    using namespace layout;
    Canvas c(context);
    c.rect(0, 0, kWidth, kHeight, color::body);
    c.rect(0, kLowerY, kWidth, kHeight - kLowerY, color::lower);
    c.rect(0, kLowerY - 1, kWidth, 1, color::bodyShade);
    c.rect(0, kLowerY, kWidth, 1, color::bodyLight);
    c.rect(0, 0, kWidth, 2, color::bodyLight);
    c.rect(0, kHeight - 2, kWidth, 2, color::bodyShade);
}

void draw(CDrawContext& context, const layout::Title& i) {
    Canvas c(context);
    const double w = c.text(i.solid, i.x, i.y, i.size, color::print, Align::Left, true);
    const double w2 = c.text(i.striped, i.x + w, i.y, i.size, color::print, Align::Left, true);
    // 後半の文字は、本体の色の横線を重ねて縞にする。
    for (double y = i.y - i.size + 3; y < i.y + 4; y += 3) c.rect(i.x + w, y, w2 + 1, 1, color::body);
}

void draw(CDrawContext& context, const layout::Louver& i) {
    Canvas c(context);
    for (int n = 0; n < i.lines; ++n) {
        c.rect(i.x, i.y + n * i.pitch, i.w, 2, color::groove);
        c.rect(i.x, i.y + n * i.pitch + 2, i.w, 1, color::bodyLight);
    }
}

void draw(CDrawContext& context, const layout::Panel& i) {
    Canvas c(context);
    c.rect(i.x, i.y, i.w, i.h, color::panel);
    c.rect(i.x, i.y, i.w, 1, color::bodyShade);
    c.rect(i.x, i.y, 1, i.h, color::bodyShade);
    c.rect(i.x, i.y + i.h - 1, i.w, 1, color::bodyLight);
    c.rect(i.x + i.w - 1, i.y, 1, i.h, color::bodyLight);
}

void draw(CDrawContext& context, const layout::Rule& i) {
    Canvas c(context);
    c.rect(i.x, i.y, i.w, 1, color::bodyShade);
    c.rect(i.x, i.y + 1, i.w, 1, color::bodyLight);
}

void draw(CDrawContext& context, const layout::Screen& i) {
    Canvas c(context);
    c.rect(i.x, i.y, i.w, i.h, color::groove);
    c.rect(i.x + 3, i.y + 3, i.w - 6, i.h - 6, color::screen);
}

void draw(CDrawContext& context, const layout::Hint& i, const std::string& text) {
    Canvas(context).text(text, i.x, i.y, i.size, color::print, Align::Center);
}

void draw(CDrawContext& context, const layout::Text& i, bool isDim) {
    Canvas(context).text(i.text, i.x, i.y, i.size, isDim ? i.dimColor : i.color, i.align, i.isBold);
}

void draw(CDrawContext& context, const layout::Speed& i, const std::string& text, bool isDim) {
    Canvas(context).text(text, i.x, i.y, i.size, inkOf(isDim), Align::Right, true);
}

void draw(CDrawContext& context, const layout::Lamp& i, bool isOn) {
    Canvas(context).led(i.x, i.y, i.w, i.h, isOn);
}

void draw(CDrawContext& context, const layout::HFader& i, const Look& look) {
    Canvas c(context);
    const bool dim = look.isDim;
    const double y = i.y + i.h / 2, a = i.x + 7, l = i.w - 14;
    for (int n = 0; n < i.ticks; ++n)
        c.rect(a + l * n / (i.ticks - 1) - .5, y + 7, 1, 4, dim ? color::faded : color::print);
    c.rect(a - 4, y - 2, l + 8, 4, dim ? color::knobOffEdge : color::slot);
    c.rect(a - 4, y + 2, l + 8, 1, color::bodyLight);
    c.grip(a + l * look.normalized - 7, y - 10, 14, 20, dim, false);
    if (look.isTyped) return;
    c.text(shownValue(idOf(i.param), look.normalized), i.valueX, i.valueY, 13, inkOf(dim), Align::Right, true);
}

void draw(CDrawContext& context, const layout::VFader& i, const Look& look) {
    Canvas c(context);
    const bool dim = look.isDim;
    const double x = i.x + i.w / 2, a = i.y + 8, l = i.h - 16, bottom = i.y + i.h;
    for (int n = 0; n <= 10; ++n)
        c.rect(x + 14, a + l * n / 10 - .5, n % 5 ? 3 : 6, 1, dim ? color::faded : color::print);
    c.rect(x - 2, a - 4, 4, l + 8, dim ? color::knobOffEdge : color::slot);
    c.rect(x + 2, a - 4, 1, l + 8, color::bodyLight);
    c.grip(x - 12, a + l * (1 - look.normalized) - 7, 24, 14, dim, true);
    const layout::Color ink = inkOf(dim);
    c.text(i.label, x, bottom + 14, 11, ink, Align::Center);
    if (!look.isTyped)
        c.text(shownValue(idOf(i.param), look.normalized, false), x, bottom + 28, 12, ink, Align::Center, true);
    c.text(findParam(idOf(i.param))->unit, x, bottom + 41, 11, ink, Align::Center);
}

void draw(CDrawContext& context, const layout::Slide& i, const Look& look) {
    Canvas c(context);
    const bool dim = look.isDim;
    const int now = plainOf(i.param, look);
    double x = i.x;
    c.rect(i.x, i.y, i.w, i.h, dim ? color::knobOffEdge : color::slot);
    for (int n = 0; n < i.count; ++n) {
        const bool on = n == now;
        const double w = i.cuts[n];
        if (on) {
            c.rect(x + 2, i.y + 2, w - 4, i.h - 4, dim ? color::panel : color::bodyLight);
            if (!dim) c.rect(x + 2, i.y + i.h - 3, w - 4, 1, color::bodyShade);
        }
        const layout::Color ink =
            dim ? (on ? color::dimText : color::groove) : (on ? color::print : color::knobOff);
        c.text(i.labels[n], x + w / 2, i.y + 16, 12, ink, Align::Center, on);
        x += w;
    }
}

void draw(CDrawContext& context, const layout::Menu& i, const Look& look) {
    Canvas(context).dropdown(i.x, i.y, i.w, i.h, shownValue(idOf(i.param), look.normalized), 12, look.isDim);
}

void draw(CDrawContext& context, const layout::Toggle& i, const Look& look) {
    Canvas c(context);
    const bool on = plainOf(i.param, look) == 1;
    const double d = c.buttonFace(i.x, i.y, i.w, i.h, on, look.isDim);
    c.led(i.x + i.w / 2 - 9, i.y + 5 + d, 18, 6, on, look.isDim);
    c.text(i.label, i.x + i.w / 2, i.y + 21 + d, 11, look.isDim ? color::dimText : color::buttonText,
           Align::Center, true);
}

void draw(CDrawContext& context, const layout::Push& i, const Look& look) {
    Canvas c(context);
    const bool on = plainOf(i.param, look) == 1;
    c.buttonFace(i.x, i.y, i.w, i.h, on, look.isDim);
    c.led(i.ledX, i.ledY, 14, 8, on, look.isDim);
}

void draw(CDrawContext& context, const layout::Voice& i, const std::string& text, bool isDim) {
    Canvas(context).dropdown(i.x, i.y, i.w, i.h, text, i.size, isDim);
}

}  // namespace rpf::gui
