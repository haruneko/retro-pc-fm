#include "gui/fm_views.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <utility>

#include "gui/canvas.h"
#include "rpf/tones.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/events.h"

using namespace VSTGUI;

namespace rpf::gui {

namespace color = layout::color;
using layout::Align;

namespace {

// 段のある値。
int plainOf(ParamId id, const PartHost& host) { return static_cast<int>(normalizedToPlain(id, host.valueOf(id))); }
int algOf(int track, const PartHost& host) { return plainOf(trackParam(track - 1, TrackParam::Alg), host); }

// 数の欄の実効値: 詳細の値に、Simple のつまみを掛けた値(DESIGN §4.2)。
int soundOf(const layout::Cell& i, const PartHost& host) {
    const int track = i.part.track - 1, plain = plainOf(idOf(i.param), host);
    if (i.soundW <= 0) return plain;  // Simple のつまみが掛からない欄
    constexpr int kFirst = static_cast<int>(opParam(0, 0, OpParam::Ar)) - 1000;
    constexpr int kStride = static_cast<int>(opParam(0, 1, OpParam::Ar)) - static_cast<int>(opParam(0, 0, OpParam::Ar));
    const int at = i.param % 1000 - kFirst, op = at / kStride;
    const OpParam p = static_cast<OpParam>(at % kStride);
    const auto knob = [&](TrackParam k) { return plainOf(trackParam(track, k), host); };
    Tone tone{};
    tone.v[kToneAlg] = static_cast<std::uint8_t>(knob(TrackParam::Alg));
    tone.v[toneIndex(op, p)] = static_cast<std::uint8_t>(plain);
    const Tone heard = effectiveTone(tone, {knob(TrackParam::Brightness), knob(TrackParam::Attack),
                                            knob(TrackParam::Decay), knob(TrackParam::Release)});
    const int value = heard.v[toneIndex(op, p)];
    const bool hasVolume = p == OpParam::Tl && isCarrier(tone.v[kToneAlg], op);
    return hasVolume ? tlAtVolume(value, knob(TrackParam::Volume)) : value;
}

// 実効値の前に付く印。
void drawArrow(Canvas& c, double x, double y) {
    c.line(x, y - 3, x + 3, y, color::sound, 1.5);
    c.line(x, y + 3, x + 3, y, color::sound, 1.5);
}

struct TabLook {
    bool isPicked = false, isLit = false, isDim = false;
    bool operator==(const TabLook& o) const {
        return isPicked == o.isPicked && isLit == o.isLit && isDim == o.isDim;
    }
};

void drawTab(CDrawContext& context, const layout::Tab& i, const TabLook& look) {
    Canvas c(context);
    const bool on = look.isPicked;
    c.rect(i.x, i.y, i.w, i.h, on ? color::slot : color::bodyShade);
    if (!on) {
        c.rect(i.x + 1, i.y + 1, i.w - 2, i.h - 2, color::bodyLight);
        c.rect(i.x + 2, i.y + 2, i.w - 3, i.h - 3, color::body);
    }
    c.led(i.x + 6, i.y + 7, 14, 10, look.isLit);
    c.text(i.label, i.x + 26, i.y + 17, 14, on ? color::bodyLight : inkOf(look.isDim), Align::Left, true);
}

void drawSelection(CDrawContext& context, const layout::Selection& i, bool isDim) {
    Canvas c(context);
    c.rect(i.x, i.y, i.w, i.h, color::slot);
    c.rect(i.x + i.jointX, i.jointY, i.jointW, i.jointH, color::groove);
    c.text(i.text, i.x + i.textX, i.textY, 11, inkOf(isDim), Align::Right);
}

void drawTrackChip(CDrawContext& context, const layout::TrackChip& i) {
    Canvas c(context);
    c.rect(i.x, i.y, i.w, i.h, color::screenBox);
    c.text("TRACK " + std::to_string(i.part.track), i.x + i.w / 2, i.y + 17, 13, color::bodyLight, Align::Center,
           true);
}

// 凡例の見本。
void drawSoundSample(CDrawContext& context, const layout::SoundSample& i) {
    Canvas c(context);
    c.text("7", i.x, i.y, 15, color::screenText, Align::Left, false, true);
    drawArrow(c, i.x + 11, i.y - 5);
    c.text("12", i.x + 17, i.y, 11, color::sound, Align::Left, true, true);
}

void drawOpTag(CDrawContext& context, const layout::OpTag& i, bool isOut) {
    Canvas c(context);
    c.rect(i.x, i.y, i.w, i.h, isOut ? color::accent : color::screenBox);
    c.text("OP" + std::to_string(i.op), i.x + i.w / 2, i.y + 15, 12, isOut ? color::accentText : color::screenText,
           Align::Center, true);
}

void drawScreenButton(CDrawContext& context, const layout::ScreenButton& i) {
    Canvas c(context);
    c.rect(i.x, i.y, i.w, i.h, color::screenHead);
    c.rect(i.x + 1, i.y + 1, i.w - 2, i.h - 2, color::screen);
    c.text(i.label, i.x + i.w / 2, i.y + 16, 11, color::screenHead, Align::Center, true);
}

void drawAlgorithm(CDrawContext& context, const layout::Algorithm& i, int alg) {
    Canvas c(context);
    const layout::AlgorithmShape& shape = layout::kAlgorithmShape[alg];
    double columns = 0;
    for (const auto& at : shape.at) columns = std::max(columns, at[0] + 1);
    const double left = i.x + (i.w - (columns * i.pitch + 8)) / 2 + 4, bus = left + columns * i.pitch;
    const auto x = [&](int op) { return left + shape.at[op][0] * i.pitch; };
    const auto y = [&](int op) { return i.y + 11 + shape.at[op][1] * (i.h - 21 - i.box); };
    const auto middle = [&](int op) { return y(op) + i.box / 2; };
    c.rect(i.x, i.y, i.w, i.h, color::screenWell);
    for (int n = 0; n < shape.count; ++n) {
        const auto [from, to] = shape.links[n];
        c.line(x(from) + i.box, middle(from), x(to), middle(to), color::screenSoft, 1.5);
    }
    // キャリアは右の縦の線に集まり、1 本になって出ていく。
    double top = i.y + i.h, low = i.y;
    for (int op = 0; op < kNumOps; ++op) {
        if (!isCarrier(alg, op)) continue;
        c.line(x(op) + i.box, middle(op), bus, middle(op), color::accent, 2);
        top = std::min(top, middle(op));
        low = std::max(low, middle(op));
    }
    c.rect(bus, top - 1, 2, low - top + 2, color::accent);
    c.line(bus, (top + low) / 2, bus + 8, (top + low) / 2, color::accent, 2);
    // OP1 の戻り(FB)。
    const double fx = x(0), fy = y(0), down = i.box / 2 + 6;
    c.rect(fx - 5, fy - 6, 1, down, color::screenSoft);
    c.rect(fx - 5, fy - 6, i.box + 9, 1, color::screenSoft);
    c.rect(fx + i.box + 3, fy - 6, 1, down, color::screenSoft);
    c.rect(fx - 5, middle(0), 5, 1, color::screenSoft);
    c.rect(fx + i.box, middle(0), 4, 1, color::screenSoft);
    for (int op = 0; op < kNumOps; ++op) {
        const bool isOut = isCarrier(alg, op);
        c.rect(x(op), y(op), i.box, i.box, isOut ? color::accent : color::screenBox);
        c.text(std::to_string(op + 1), x(op) + i.box / 2, y(op) + 12, 11,
               isOut ? color::accentText : color::screenText, Align::Center, true);
    }
}

// 数の欄。sound は実効値で、詳細の値と違う時だけ、右に小さく出す。
void drawCell(CDrawContext& context, const layout::Cell& i, const Look& look, int sound) {
    Canvas c(context);
    c.rect(i.x, i.y, i.w, i.h, color::screenCell);
    if (!look.isTyped) {
        const double right = i.x + i.w - (i.soundW > 0 ? i.soundW : 5);
        c.text(shownValue(idOf(i.param), look.normalized), right, i.y + 18, 15,
               look.isDim ? color::screenFaded : color::screenText, Align::Right, false, true);
        if (sound != static_cast<int>(normalizedToPlain(idOf(i.param), look.normalized))) {
            drawArrow(c, right + 3, i.y + 13);
            c.text(std::to_string(sound), i.x + i.w - 4, i.y + 18, 11, color::sound, Align::Right, true, true);
        }
    }
    // 値の位置を示す細い棒。符号のある値は中央から。
    const double length = i.w - 8, from = findParam(idOf(i.param))->minPlain < 0 ? .5 : 0;
    const double left = std::min(from, look.normalized), right = std::max(from, look.normalized);
    c.rect(i.x + 4, i.y + i.h - 5, length, 2, color::screenBox);
    if (right > left) {
        c.rect(i.x + 4 + length * left, i.y + i.h - 5, length * (right - left), 2,
               look.isDim ? color::screenFaded : color::screenHead);
    }
}

void drawCellMenu(CDrawContext& context, const layout::CellMenu& i, const Look& look) {
    Canvas c(context);
    c.rect(i.x, i.y, i.w, i.h, color::screenCell);
    c.text(shownValue(idOf(i.param), look.normalized), i.x + 7, i.y + 18, 13,
           look.normalized > 0 ? color::screenText : color::screenSoft, Align::Left, false, true);
    c.chevron(i.x + i.w - 11, i.y + 13, color::screenSoft);
}

// トラックの札。押すと、詳細がそのトラックになる。
class TabView final : public CView, public PartView {
public:
    TabView(const CRect& area, PartHost& host, DetailHost& detail, const layout::Tab& item)
        : CView(area), host_(host), detail_(detail), item_(item) {}
    void refresh() override {
        const TabLook now = look();
        if (now == last_) return;
        last_ = now;
        invalid();
    }
    void draw(CDrawContext* context) override {
        drawTab(*context, item_, look());
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& event) override {
        if (!event.buttonState.isLeft()) return;
        event.consumed = true;
        event.ignoreFollowUpMoveAndUpEvents(true);
        detail_.showTrack(item_.part.track);
    }
    void onMouseEnterEvent(MouseEnterEvent&) override { host_.showCursor(kCursorHand); }
    void onMouseExitEvent(MouseExitEvent&) override { host_.showCursor(kCursorDefault); }

private:
    TabLook look() const {
        const int track = item_.part.track;
        return {detail_.shownTrack() == track, host_.isLit(layout::LampKind::Track, track),
                isDimmed(item_.part, host_)};
    }

    PartHost& host_;
    DetailHost& detail_;
    const layout::Tab& item_;
    TabLook last_;
};

// 選んだ列の印。上の縁、一言、詳細へつながる札。
class SelectionView final : public CView, public PartView {
public:
    SelectionView(const CRect& area, PartHost& host, DetailHost& detail, const layout::Selection& item)
        : CView(area), host_(host), detail_(detail), item_(item) {
        setMouseEnabled(false);
        setTransparency(true);
    }
    void refresh() override {
        const bool isPicked = this->isPicked(), isDim = isDimmed(item_.part, host_);
        if (isPicked == isPicked_ && isDim == isDim_) return;
        isPicked_ = isPicked;
        isDim_ = isDim;
        invalid();
    }
    void draw(CDrawContext* context) override {
        if (isPicked()) drawSelection(*context, item_, isDimmed(item_.part, host_));
        setDirty(false);
    }

private:
    bool isPicked() const { return detail_.shownTrack() == item_.part.track; }

    PartHost& host_;
    DetailHost& detail_;
    const layout::Selection& item_;
    bool isPicked_ = false, isDim_ = false;
};

// ---- 詳細

// 1 トラックぶんの詳細の入れ物。見ているトラックのものだけが出る。
// 中の座標が画面の座標のままになるよう、画面いっぱいに、Simple と全体の部品より下に置く。
class DetailView final : public CViewContainer, public PartView {
public:
    DetailView(const CRect& area, DetailHost& detail, int track)
        : CViewContainer(area), detail_(detail), track_(track) {
        setTransparency(true);
        setVisible(isPicked());
    }
    void refresh() override {
        if (isVisible() != isPicked()) setVisible(isPicked());
    }

private:
    bool isPicked() const { return detail_.shownTrack() == track_; }

    DetailHost& detail_;
    const int track_;
};

// 1 トラックぶんの詳細の、動かない絵。
class DetailBackgroundView final : public CView {
public:
    DetailBackgroundView(const CRect& area, int track) : CView(area), track_(track) {
        setMouseEnabled(false);
        setTransparency(true);
    }
    void draw(CDrawContext* context) override {
        drawTrackChip(*context, layout::kTrackChip[track_ - 1]);
        drawSoundSample(*context, layout::kSoundSample[track_ - 1]);
        const layout::Swatch& swatch = layout::kSwatch[track_ - 1];
        Canvas(*context).rect(swatch.x, swatch.y, swatch.w, swatch.h, swatch.color);
        for (const layout::Text& i : layout::kText) {
            if (i.part.isDetail && i.part.track == track_ && i.part.dim.count + i.part.show.count == 0)
                gui::draw(*context, i, false);
        }
        setDirty(false);
    }

private:
    const int track_;
};

// 音色の番号と名前。
class VoiceNameView final : public CView, public PartView {
public:
    VoiceNameView(const CRect& area, PartHost& host, const layout::VoiceName& item)
        : CView(area), host_(host), item_(item) {
        setMouseEnabled(false);
        setTransparency(true);
    }
    void refresh() override {
        std::string text = host_.voiceText(item_.part.track);
        if (text == text_) return;
        text_ = std::move(text);
        invalid();
    }
    void draw(CDrawContext* context) override {
        Canvas(*context).text(host_.voiceText(item_.part.track), item_.x, item_.y, item_.size, color::screenText,
                              Align::Left, true);
        setDirty(false);
    }

private:
    PartHost& host_;
    const layout::VoiceName& item_;
    std::string text_;
};

// STORE、COPY、PASTE。
class ScreenButtonView final : public CView {
public:
    ScreenButtonView(const CRect& area, PartHost& host, DetailHost& detail, const layout::ScreenButton& item)
        : CView(area), host_(host), detail_(detail), item_(item) {}
    void draw(CDrawContext* context) override {
        drawScreenButton(*context, item_);
        setDirty(false);
    }
    void onMouseDownEvent(MouseDownEvent& event) override {
        if (!event.buttonState.isLeft()) return;
        event.consumed = true;
        event.ignoreFollowUpMoveAndUpEvents(true);
        detail_.onButton(item_);
    }
    void onMouseEnterEvent(MouseEnterEvent&) override { host_.showCursor(kCursorHand); }
    void onMouseExitEvent(MouseExitEvent&) override { host_.showCursor(kCursorDefault); }

private:
    PartHost& host_;
    DetailHost& detail_;
    const layout::ScreenButton& item_;
};

// ALG の図。
class AlgorithmView final : public CView, public PartView {
public:
    AlgorithmView(const CRect& area, PartHost& host, const layout::Algorithm& item)
        : CView(area), host_(host), item_(item) {
        setMouseEnabled(false);
    }
    void refresh() override {
        const int alg = algOf(item_.part.track, host_);
        if (alg == alg_) return;
        alg_ = alg;
        invalid();
    }
    void draw(CDrawContext* context) override {
        drawAlgorithm(*context, item_, algOf(item_.part.track, host_));
        setDirty(false);
    }

private:
    PartHost& host_;
    const layout::Algorithm& item_;
    int alg_ = -1;
};

// 行の頭の札。その時の ALG でキャリアなら色が付く。
class OpTagView final : public CView, public PartView {
public:
    OpTagView(const CRect& area, PartHost& host, const layout::OpTag& item) : CView(area), host_(host), item_(item) {
        setMouseEnabled(false);
    }
    void refresh() override {
        const bool isOut = this->isOut();
        if (isOut == isOut_) return;
        isOut_ = isOut;
        invalid();
    }
    void draw(CDrawContext* context) override {
        drawOpTag(*context, item_, isOut());
        setDirty(false);
    }

private:
    bool isOut() const {
        return isCarrier(algOf(item_.part.track, host_), item_.op - 1);
    }

    PartHost& host_;
    const layout::OpTag& item_;
    bool isOut_ = false;
};

// 数の欄。縦に掴んで動かす。段の多いものは、1 ピクセル 1 段まで。
class CellView final : public NumberView {
public:
    CellView(const CRect& area, IControlListener* listener, PartHost& host, const layout::Cell& item)
        : NumberView(area, listener, host, item, false,
                     std::max(200.0, static_cast<double>(findParam(idOf(item.param))->stepCount))),
          item_(item) {}
    bool isTabStop() const override { return true; }
    void draw(CDrawContext* context) override {
        drawCell(*context, item_, look(), sound());
        setDirty(false);
    }
    void refresh() override {
        const int now = sound();
        if (now != sound_) {
            sound_ = now;
            invalid();
        }
        NumberView::refresh();
    }

private:
    int sound() const { return soundOf(item_, host()); }

    const layout::Cell& item_;
    int sound_ = 0;
};

class CellMenuView final : public MenuView {
public:
    CellMenuView(const CRect& area, IControlListener* listener, PartHost& host, const layout::CellMenu& item)
        : MenuView(area, listener, host, item), item_(item) {}
    void draw(CDrawContext* context) override {
        drawCellMenu(*context, item_, look());
        setDirty(false);
    }

private:
    const layout::CellMenu& item_;
};

}  // namespace

CView* createFmPart(const std::string& name, int index, const CRect& area, IControlListener* listener,
                    PartHost& host, DetailHost& detail) {
    const auto has = [&](const auto& items) {
        return index >= 0 && static_cast<std::size_t>(index) < std::size(items);
    };
    if (name == "tab" && has(layout::kTab)) return new TabView(area, host, detail, layout::kTab[index]);
    if (name == "selection" && has(layout::kSelection))
        return new SelectionView(area, host, detail, layout::kSelection[index]);
    if (name == "detail" && has(layout::kScreen)) return new DetailView(area, detail, index + 1);
    if (name == "detailBackground" && has(layout::kScreen)) return new DetailBackgroundView(area, index + 1);
    if (name == "voiceName" && has(layout::kVoiceName)) return new VoiceNameView(area, host, layout::kVoiceName[index]);
    if (name == "screenButton" && has(layout::kScreenButton))
        return new ScreenButtonView(area, host, detail, layout::kScreenButton[index]);
    if (name == "algorithm" && has(layout::kAlgorithm))
        return new AlgorithmView(area, host, layout::kAlgorithm[index]);
    if (name == "opTag" && has(layout::kOpTag)) return new OpTagView(area, host, layout::kOpTag[index]);
    if (name == "cell" && has(layout::kCell)) return new CellView(area, listener, host, layout::kCell[index]);
    if (name == "cellMenu" && has(layout::kCellMenu))
        return new CellMenuView(area, listener, host, layout::kCellMenu[index]);
    return nullptr;
}

}  // namespace rpf::gui
