#include "gui/views.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

#include "gui/canvas.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/events.h"

using namespace VSTGUI;

namespace rpf::gui {

namespace {

// Shift を押している間の、動く量。ホイール 1 刻みの量(段の無いもの)。mock.html と同じ。
constexpr double kFine = .1;
constexpr double kWheelStep = .02, kWheelStepFine = .002;

bool holds(const layout::Condition& c, const PartHost& host) {
    const auto is = [&](ParamId id) { return normalizedToPlain(id, host.valueOf(id)) == c.is; };
    if (!c.isEveryTrack) return is(idOf(c.param));
    for (int track = 0; track < kNumTracks; ++track) {
        if (!is(trackParam(track, static_cast<TrackParam>(c.param)))) return false;
    }
    return true;
}

// 開始・変更・終了が必ず 1 組になる、1 回きりの変更。
void changeOnce(PartHost& host, CControl& control, double normalized) {
    control.beginEdit();
    control.setValueNormalized(static_cast<float>(normalized));
    host.sendValue(control);
    control.endEdit();
    control.invalid();
}

}  // namespace

bool isDimmed(const layout::Part& part, const PartHost& host) {
    return std::any_of(part.dim.begin(), part.dim.end(), [&](const auto& c) { return holds(c, host); });
}

bool isShown(const layout::Part& part, const PartHost& host) {
    return std::all_of(part.show.begin(), part.show.end(), [&](const auto& c) { return holds(c, host); });
}

// ---- 数の部品

NumberView::NumberView(const CRect& area, IControlListener* listener, PartHost& host, const layout::Part& part,
                       int param, const layout::Rect& body, const layout::Rect& typingArea,
                       const layout::Rect& entryRect, bool isAcross, double travel)
    : CControl(area, listener, param), host_(host), part_(part), id_(idOf(param)), typingArea_(typingArea),
      entryRect_(entryRect), isAcross_(isAcross), travel_(travel) {
    // 絵は名前や値の分だけ広いので、押せる範囲を部品の本体に絞る。
    setMouseableArea(toRect(body));
    setTransparency(true);
}

Look NumberView::look() const { return {host_.valueOf(id_), isDimmed(part_, host_), host_.isTyped(id_)}; }

void NumberView::refresh() {
    const Look now = look();
    if (now == last_) return;
    last_ = now;
    invalid();
}

void NumberView::onMouseDownEvent(MouseDownEvent& event) {
    if (!event.buttonState.isLeft()) return;
    finishEdit();
    event.consumed = true;
    event.ignoreFollowUpMoveAndUpEvents(true);  // この後の動きは host から受ける
    if (event.clickCount == 2) {
        changeOnce(host_, *this, plainToNormalized(id_, findParam(id_)->defaultPlain));
        return;
    }
    isDragging_ = true;
    at_ = event.mousePosition;
    position_ = getValueNormalized();
    beginEdit();
    host_.onGrab(*this);
}

void NumberView::dragTo(const CPoint& at, bool isFine) {
    const double moved = isAcross_ ? at.x - at_.x : at_.y - at.y;
    at_ = at;
    moveBy(moved / travel_ * (isFine ? kFine : 1));
}

void NumberView::onMouseWheelEvent(MouseWheelEvent& event) {
    event.consumed = true;
    const double delta = event.deltaY != 0 ? event.deltaY : event.deltaX;
    if (host_.ignoresWheel() || delta == 0) return;
    const int steps = findParam(id_)->stepCount;
    const bool isFine = event.modifiers.has(ModifierKey::Shift);
    const double step = steps > 0 ? 1.0 / steps : isFine ? kWheelStepFine : kWheelStep;
    onMouseWheelEditing(this);
    moveBy(delta * step);
}

void NumberView::onMouseEnterEvent(MouseEnterEvent&) {
    host_.showCursor(isAcross_ ? kCursorHSize : kCursorVSize);
}
void NumberView::onMouseExitEvent(MouseExitEvent&) { host_.showCursor(kCursorDefault); }

void NumberView::moveBy(double delta) {
    // 段の途中まで溜めた位置は、外から値が変わったら捨てる。
    const double now = getValueNormalized(), kept = plainToNormalized(id_, normalizedToPlain(id_, position_));
    if (std::fabs(kept - now) > 1e-6) position_ = now;
    position_ = std::clamp(position_ + delta, 0.0, 1.0);
    const float before = getValue();
    setValueNormalized(static_cast<float>(plainToNormalized(id_, normalizedToPlain(id_, position_))));
    if (getValue() == before) return;
    host_.sendValue(*this);
    invalid();
}

void NumberView::finishEdit() {
    invalidMouseWheelEditTimer(this);
    if (!isDragging_) return;
    isDragging_ = false;
    endEdit();
}

HFaderView::HFaderView(const CRect& area, IControlListener* listener, PartHost& host, const layout::HFader& item)
    : NumberView(area, listener, host, item, true, item.w - 14), item_(item) {}

void HFaderView::draw(CDrawContext* context) {
    gui::draw(*context, item_, look());
    setDirty(false);
}

VFaderView::VFaderView(const CRect& area, IControlListener* listener, PartHost& host, const layout::VFader& item)
    : NumberView(area, listener, host, item, false, item.h - 16), item_(item) {}

void VFaderView::draw(CDrawContext* context) {
    gui::draw(*context, item_, look());
    setDirty(false);
}

// ---- 押して選ぶ部品

ChoiceView::ChoiceView(const CRect& area, IControlListener* listener, PartHost& host, const layout::Part& part,
                       int param, const layout::Rect& body)
    : CControl(area, listener, param), host_(host), part_(part), id_(idOf(param)) {
    setMouseableArea(toRect(body));
    setTransparency(true);
}

Look ChoiceView::look() const { return {host_.valueOf(id_), isDimmed(part_, host_)}; }

void ChoiceView::refresh() {
    const Look now = look();
    if (now == last_) return;
    last_ = now;
    invalid();
}

int ChoiceView::choice() const { return static_cast<int>(normalizedToPlain(id_, host_.valueOf(id_))); }

void ChoiceView::choose(int index) {
    if (index != choice()) changeOnce(host_, *this, plainToNormalized(id_, index));
}

void ChoiceView::onMouseDownEvent(MouseDownEvent& event) {
    if (!event.buttonState.isLeft()) return;
    onPress(event.mousePosition);
    event.consumed = true;
    event.ignoreFollowUpMoveAndUpEvents(true);
}

void ChoiceView::onMouseEnterEvent(MouseEnterEvent&) { host_.showCursor(kCursorHand); }
void ChoiceView::onMouseExitEvent(MouseExitEvent&) { host_.showCursor(kCursorDefault); }

SlideView::SlideView(const CRect& area, IControlListener* listener, PartHost& host, const layout::Slide& item)
    : ChoiceView(area, listener, host, item), item_(item) {}

void SlideView::draw(CDrawContext* context) {
    gui::draw(*context, item_, look());
    setDirty(false);
}

void SlideView::onPress(const CPoint& at) {
    int n = 0;
    for (double right = item_.x + item_.cuts[0]; n < item_.count - 1 && at.x >= right; right += item_.cuts[n]) ++n;
    choose(n);
}

template <class Item>
SwitchView<Item>::SwitchView(const CRect& area, IControlListener* listener, PartHost& host, const Item& item)
    : ChoiceView(area, listener, host, item), item_(item) {}

template <class Item>
void SwitchView<Item>::draw(CDrawContext* context) {
    gui::draw(*context, item_, look());
    setDirty(false);
}

template <class Item>
void SwitchView<Item>::onPress(const CPoint&) {
    choose(1 - choice());
}

SharedPointer<COptionMenu> MenuView::createMenu() const {
    auto menu = makeOwned<COptionMenu>(CRect(), nullptr, -1, nullptr, nullptr, COptionMenu::kCheckStyle);
    const int last = findParam(id())->stepCount;
    for (int i = 0; i <= last; ++i) menu->addEntry(UTF8String(plainToText(id(), i)));
    menu->setValue(static_cast<float>(choice()));
    return menu;
}

void MenuView::popup() {
    if (!getFrame()) return;
    const auto self = shared(this);
    createMenu()->popup(getFrame(), where_, [self](COptionMenu* menu) {
        // 一覧を出している間に画面が閉じていたら、伝える相手がもういない。負なら、選ばずに閉じた。
        const int index = menu->getLastResult();
        if (self->getFrame() && index >= 0) self->choose(index);
    });
}

void MenuView::onPress(const CPoint&) {
    getFrame()->doAfterEventProcessing([self = shared(this)] { self->popup(); });
}

namespace {

class DropdownView final : public MenuView {
public:
    DropdownView(const CRect& area, IControlListener* listener, PartHost& host, const layout::Menu& item)
        : MenuView(area, listener, host, item), item_(item) {}
    void draw(CDrawContext* context) override {
        gui::draw(*context, item_, look());
        setDirty(false);
    }

private:
    const layout::Menu& item_;
};

// ---- マウスを受けない部品

class BackgroundView final : public CView {
public:
    explicit BackgroundView(const CRect& area) : CView(area) { setMouseEnabled(false); }
    void draw(CDrawContext* context) override {
        drawBody(*context);
        drawAll(*context, layout::kTitle);
        drawAll(*context, layout::kLouver);
        drawAll(*context, layout::kPanel);
        drawAll(*context, layout::kRule);
        drawAll(*context, layout::kScreen);
        for (const layout::Text& i : layout::kText) {
            if (!i.part.isDetail && i.part.dim.count + i.part.show.count == 0) gui::draw(*context, i, false);
        }
        setDirty(false);
    }

private:
    template <class Items>
    static void drawAll(CDrawContext& context, const Items& items) {
        for (const auto& i : items) gui::draw(context, i);
    }
};

class TextView final : public CView, public PartView {
public:
    TextView(const CRect& area, PartHost& host, const layout::Text& item) : CView(area), host_(host), item_(item) {
        setMouseEnabled(false);
        setTransparency(true);
    }
    void refresh() override {
        const bool isDim = isDimmed(item_.part, host_), isShown = gui::isShown(item_.part, host_);
        if (isDim == isDim_ && isShown == isShown_) return;
        isDim_ = isDim;
        isShown_ = isShown;
        invalid();
    }
    void draw(CDrawContext* context) override {
        if (isShown(item_.part, host_)) gui::draw(*context, item_, isDimmed(item_.part, host_));
        setDirty(false);
    }

private:
    PartHost& host_;
    const layout::Text& item_;
    bool isDim_ = false, isShown_ = false;
};

// 高速切り替えの今の速さ(全体の設定の写し)。
class SpeedView final : public CView, public PartView {
public:
    SpeedView(const CRect& area, PartHost& host, const layout::Speed& item)
        : CView(area), host_(host), item_(item) {
        setMouseEnabled(false);
        setTransparency(true);
    }
    void refresh() override {
        const bool isDim = isDimmed(item_.part, host_);
        std::string text = speed();
        if (isDim == isDim_ && text == text_) return;
        isDim_ = isDim;
        text_ = std::move(text);
        invalid();
    }
    void draw(CDrawContext* context) override {
        gui::draw(*context, item_, speed(), isDimmed(item_.part, host_));
        setDirty(false);
    }

private:
    std::string speed() const {
        const double mode = normalizedToPlain(ParamId::ArpMode, host_.valueOf(ParamId::ArpMode));
        const ParamId id = mode == static_cast<int>(ArpMode::Sync) ? ParamId::ArpSync : ParamId::ArpTime;
        return shownValue(id, host_.valueOf(id));
    }

    PartHost& host_;
    const layout::Speed& item_;
    bool isDim_ = false;
    std::string text_;
};

class LampView final : public CView, public PartView {
public:
    LampView(const CRect& area, PartHost& host, const layout::Lamp& item) : CView(area), host_(host), item_(item) {
        setMouseEnabled(false);
    }
    void refresh() override {
        const bool isOn = host_.isLit(item_.lamp, item_.part.track);
        if (isOn == isOn_) return;
        isOn_ = isOn;
        invalid();
    }
    void draw(CDrawContext* context) override {
        gui::draw(*context, item_, host_.isLit(item_.lamp, item_.part.track));
        setDirty(false);
    }

private:
    PartHost& host_;
    const layout::Lamp& item_;
    bool isOn_ = false;
};

// 案内の行。知らせがある間は、操作の案内の代わりに出す。
class HintView final : public CView, public PartView {
public:
    HintView(const CRect& area, PartHost& host, const layout::Hint& item) : CView(area), host_(host), item_(item) {
        setMouseEnabled(false);
        setTransparency(true);
    }
    void refresh() override {
        if (host_.message() == message_) return;
        message_ = host_.message();
        invalid();
    }
    void draw(CDrawContext* context) override {
        gui::draw(*context, item_, host_.message().empty() ? item_.text : host_.message());
        setDirty(false);
    }

private:
    PartHost& host_;
    const layout::Hint& item_;
    std::string message_;
};

// 音色の番号と名前。押すと、すぐ下に音色の一覧が開く。
class VoiceView final : public ChoiceView {
public:
    VoiceView(const CRect& area, IControlListener* listener, PartHost& host, const layout::Voice& item)
        : ChoiceView(area, listener, host, item), item_(item) {}
    void refresh() override {
        std::string text = host().voiceText(item_.part.track);
        if (text != text_) {
            text_ = std::move(text);
            invalid();
        }
        ChoiceView::refresh();
    }
    void draw(CDrawContext* context) override {
        gui::draw(*context, item_, host().voiceText(item_.part.track), look().isDim);
        setDirty(false);
    }

private:
    void onPress(const CPoint&) override {
        host().openVoices(item_.part.track, {item_.x, item_.y, item_.w, item_.h});
    }

    const layout::Voice& item_;
    std::string text_;
};

template <class Item, std::size_t N>
const Item* at(const Item (&items)[N], int index) {
    return index >= 0 && static_cast<std::size_t>(index) < N ? &items[index] : nullptr;
}

}  // namespace

CView* createPart(const std::string& name, int index, const CRect& area, IControlListener* listener,
                  PartHost& host) {
    if (name == "background") return new BackgroundView(area);
    if (name == "text") {
        if (const auto* i = at(layout::kText, index)) return new TextView(area, host, *i);
    } else if (name == "speed") {
        if (const auto* i = at(layout::kSpeed, index)) return new SpeedView(area, host, *i);
    } else if (name == "lamp") {
        if (const auto* i = at(layout::kLamp, index)) return new LampView(area, host, *i);
    } else if (name == "hint") {
        if (const auto* i = at(layout::kHint, index)) return new HintView(area, host, *i);
    } else if (name == "voice") {
        if (const auto* i = at(layout::kVoice, index)) return new VoiceView(area, listener, host, *i);
    } else if (name == "hfader") {
        if (const auto* i = at(layout::kHFader, index)) return new HFaderView(area, listener, host, *i);
    } else if (name == "vfader") {
        if (const auto* i = at(layout::kVFader, index)) return new VFaderView(area, listener, host, *i);
    } else if (name == "slide") {
        if (const auto* i = at(layout::kSlide, index)) return new SlideView(area, listener, host, *i);
    } else if (name == "menu") {
        if (const auto* i = at(layout::kMenu, index)) return new DropdownView(area, listener, host, *i);
    } else if (name == "toggle") {
        if (const auto* i = at(layout::kToggle, index))
            return new SwitchView<layout::Toggle>(area, listener, host, *i);
    } else if (name == "push") {
        if (const auto* i = at(layout::kPush, index)) return new SwitchView<layout::Push>(area, listener, host, *i);
    }
    return nullptr;
}

}  // namespace rpf::gui
