#include "gui/voice_list.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

#include "gui/canvas.h"
#include "rpf/tones.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/events.h"

using namespace VSTGUI;

namespace rpf::gui {

namespace color = layout::color;
namespace dims = layout::voice_list;
using layout::Align;

namespace {

constexpr double kGap = 2, kMargin = 8;  // 押した部品との間と、窓の端との間

bool isInside(const layout::Rect& r, const CPoint& at) {
    return at.x >= r.x && at.x < r.x + r.w && at.y >= r.y && at.y < r.y + r.h;
}

}  // namespace

std::string voiceDigits(int number) {
    const std::string digits = std::to_string(number + 1);
    return std::string(3 - digits.size(), '0') + digits;
}

VoiceList::VoiceList(const CRect& area, std::function<void()> onClosed)
    : CView(area), onClosed_(std::move(onClosed)) {
    setTransparency(true);
    setVisible(false);
}

void VoiceList::open(const layout::Rect& anchor, Content content, OnPick onPick) {
    content_ = std::move(content);
    onPick_ = std::move(onPick);
    cells_.clear();
    heads_.clear();
    double x = dims::pad;
    const auto addBlock = [&](const std::vector<int>& numbers, double width, const char* head) {
        heads_.push_back({head, x});
        const int count = static_cast<int>(numbers.size());
        for (int i = 0; i < count; ++i) {
            cells_.push_back({numbers[static_cast<std::size_t>(i)],
                              {x + i / dims::rows * width, dims::headH + i % dims::rows * dims::rowH, width - 4,
                               dims::rowH}});
        }
        x += (count + dims::rows - 1) / dims::rows * width + dims::pad;
    };
    if (!content_.isStore) addBlock(content_.presets, dims::presetW, dims::presetHead);
    std::vector<int> users;
    for (int n = kFirstUserTone; n < kNumTones; ++n) users.push_back(n);
    addBlock(users, dims::userW, content_.isStore ? dims::storeHead : dims::userHead);

    footY_ = dims::headH + dims::rows * dims::rowH;
    box_ = {0, 0, x, footY_ + dims::footH};
    if constexpr (dims::storeW > 0) {
        if (!content_.isStore)
            cells_.push_back({kStore, {x - dims::pad - dims::storeW, footY_ + 2, dims::storeW, dims::footH - 5}});
    }
    if (!content_.back.empty()) {
        cells_.push_back({kBack, {dims::pad, box_.h + 1, x - 2 * dims::pad, dims::backH - 4}});
        box_.h += dims::backH;
    }
    const double below = anchor.y + anchor.h + kGap;
    box_.x = std::max(kMargin, std::min(anchor.x, layout::kWidth - box_.w - kMargin));
    box_.y = below + box_.h < layout::kHeight - kMargin ? below : std::max(kMargin, anchor.y - box_.h - kGap);

    const auto now = std::find_if(cells_.begin(), cells_.end(),
                                  [&](const Cell& c) { return c.pick == content_.current; });
    hover_ = now == cells_.end() ? -1 : static_cast<int>(now - cells_.begin());
    isOpen_ = true;
    setVisible(true);
    setWantsFocus(true);
    getFrame()->setFocusView(this);
}

void VoiceList::hide() {
    isOpen_ = false;
    setWantsFocus(false);
    setVisible(false);
}

void VoiceList::close() {
    if (!isOpen_) return;
    hide();
    getFrame()->setFocusView(nullptr);
    onClosed_();
}

// ほかの窓へ移った。キーの行き先は、移った先のままにする。
void VoiceList::looseFocus() {
    if (isOpen_) hide();
    CView::looseFocus();
}

void VoiceList::setCurrent(int number) {
    if (content_.current == number) return;
    content_.current = number;
    redraw();
}

layout::Rect VoiceList::cellRect(int pick) const {
    for (const Cell& c : cells_) {
        if (isOpen_ && c.pick == pick) return {box_.x + c.at.x, box_.y + c.at.y, c.at.w, c.at.h};
    }
    return {};
}

int VoiceList::hovered() const { return hover_ < 0 ? kNone : cells_[static_cast<std::size_t>(hover_)].pick; }

int VoiceList::cellAt(const CPoint& at) const {
    const CPoint inner(at.x - box_.x, at.y - box_.y);
    const auto found = std::find_if(cells_.begin(), cells_.end(), [&](const Cell& c) { return isInside(c.at, inner); });
    return found == cells_.end() ? -1 : static_cast<int>(found - cells_.begin());
}

// 縁まで。
void VoiceList::redraw() { invalidRect(toRect({box_.x - 2, box_.y - 2, box_.w + 4, box_.h + 4})); }

void VoiceList::setHover(int index) {
    if (index == hover_) return;
    hover_ = index;
    redraw();
}

void VoiceList::pick(int index) {
    const int picked = index < 0 ? kNone : cells_[static_cast<std::size_t>(index)].pick;
    const OnPick onPick = onPick_;
    close();
    if (picked != kNone) onPick(picked);
}

void VoiceList::onMouseDownEvent(MouseDownEvent& event) {
    event.consumed = true;
    event.ignoreFollowUpMoveAndUpEvents(true);
    const int index = cellAt(event.mousePosition);
    if (index < 0 && isInside(box_, event.mousePosition)) return;  // 見出しと余白
    pick(index);
}

void VoiceList::onMouseMoveEvent(MouseMoveEvent& event) {
    event.consumed = true;
    setHover(cellAt(event.mousePosition));
}

void VoiceList::onMouseWheelEvent(MouseWheelEvent& event) { event.consumed = true; }

void VoiceList::onKeyboardEvent(KeyboardEvent& event) {
    if (!isOpen_ || event.type != EventType::KeyDown) return;
    switch (event.virt) {
        case VirtualKey::Left: moveHover(-1, 0); break;
        case VirtualKey::Right: moveHover(1, 0); break;
        case VirtualKey::Up: moveHover(0, -1); break;
        case VirtualKey::Down: moveHover(0, 1); break;
        case VirtualKey::Escape: close(); break;
        case VirtualKey::Return:
        case VirtualKey::Enter: pick(hover_); break;
        case VirtualKey::Tab: break;  // フレームに渡すと、フォーカスが移って閉じる
        default: return;              // ほかの鍵は DAW へ
    }
    event.consumed = true;
}

// その向きの、一番近い行へ動く。mock.html の moveHover と同じ。
void VoiceList::moveHover(int dx, int dy) {
    const Cell& from = cells_[static_cast<std::size_t>(std::max(hover_, 0))];
    const auto middle = [](const Cell& c) { return c.at.x + c.at.w / 2; };
    int best = -1;
    double least = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < cells_.size(); ++i) {
        const Cell& c = cells_[i];
        const double along = dx != 0 ? (c.at.x - from.at.x) * dx : (c.at.y - from.at.y) * dy;
        // 番号の行どうしの上下は、同じ列の中を動く。「戻す」などの広い行とは、真ん中の近い列へ。
        double off = std::fabs(dx != 0 ? c.at.y - from.at.y : c.at.x - from.at.x);
        if (dx == 0 && (c.pick < 0 || from.pick < 0)) off = std::fabs(middle(c) - middle(from)) / 1000;
        if (along <= 0 || along + off * 50 >= least) continue;
        least = along + off * 50;
        best = static_cast<int>(i);
    }
    if (best >= 0) setHover(best);
}

void VoiceList::draw(CDrawContext* context) {
    setDirty(false);
    if (!isOpen_) return;
    Canvas c(*context);
    const layout::Rect& b = box_;
    c.rect(b.x - 1, b.y - 1, b.w + 2, b.h + 2, color::print);
    c.rect(b.x, b.y, b.w, b.h, color::bodyLight);
    for (const Head& h : heads_) {
        c.text(h.text, b.x + h.x + 5, b.y + 16, 11, color::print, Align::Left, true);
        if (h.x > dims::pad) c.rect(b.x + h.x - 7, b.y + 6, 1, footY_ - 12, color::bodyShade);
    }
    const double left = b.x + dims::pad, foot = b.y + footY_;
    c.rect(left, foot + 1, b.w - dims::pad * 2, 1, color::bodyShade);
    c.rect(left + 5, foot + 9, 8, 8, color::ledOn);
    c.text("stored", left + 18, foot + 17, 11, color::print);
    c.text(dims::legend, left + 72, foot + 17, 11, color::print);
    for (std::size_t i = 0; i < cells_.size(); ++i) {
        const Cell& cell = cells_[i];
        const bool isHovered = static_cast<int>(i) == hover_;
        const double x = b.x + cell.at.x, y = b.y + cell.at.y, w = cell.at.w, h = cell.at.h;
        if (cell.pick == kStore) {
            c.buttonFace(x, y, w, h, isHovered, false);
            c.text("Store to\xE2\x80\xA6", x + w / 2, y + 14, 11, color::buttonText, Align::Center, true);
            continue;
        }
        if (cell.pick == kBack) {
            c.rect(x, y - 3, w, 1, color::bodyShade);
            if (isHovered) c.rect(x, y, w, h, color::print);
            c.text("Back: " + content_.back, x + 5, y + 14, 12, isHovered ? color::bodyLight : color::print,
                   Align::Left, true);
            continue;
        }
        const bool isUser = cell.pick >= kFirstUserTone;
        const bool isStored = isUser && content_.isStored[static_cast<std::size_t>(cell.pick - kFirstUserTone)];
        const bool isFresh = isUser && !isStored;
        const layout::Color ink = isHovered ? color::bodyLight : isFresh ? color::dimText : color::print;
        if (isHovered || cell.pick == content_.current)
            c.rect(x, y, w, h, isHovered ? color::print : color::buttonLight);
        c.text(voiceDigits(cell.pick), x + 5, y + 14, 12, ink);
        c.text(toneName(cell.pick), x + 32, y + 14, 12, ink, Align::Left, !isFresh);
        if (isStored) c.rect(x + w - 13, y + 6, 8, 8, isHovered ? color::bodyLight : color::ledOn);
    }
}

}  // namespace rpf::gui
