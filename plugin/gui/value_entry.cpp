#include "gui/value_entry.h"

#include <imm.h>

#include <string>
#include <utility>

#include "gui/canvas.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/events.h"
#include "vstgui/lib/platform/iplatformframe.h"

using namespace VSTGUI;

namespace rpf::gui {

namespace {

// 開いている入力欄に、日本語入力の変換中の文字があれば確定させる。
void completeComposition(CFrame* frame) {
    const auto window = static_cast<HWND>(frame->getPlatformFrame()->getPlatformRepresentation());
    const HWND edit = FindWindowExW(window, nullptr, L"EDIT", nullptr);
    const HIMC context = edit ? ImmGetContext(edit) : nullptr;
    if (!context) return;
    if (ImmGetCompositionStringW(context, GCS_COMPSTR, nullptr, 0) > 0) {
        ImmNotifyIME(context, NI_COMPOSITIONSTR, CPS_COMPLETE, 0);
        // 確定した文字は WM_CHAR で後から届くので、入力欄が壊される前に受け取らせる。
        MSG message;
        while (PeekMessageW(&message, edit, WM_CHAR, WM_CHAR, PM_REMOVE)) DispatchMessageW(&message);
    }
    ImmReleaseContext(edit, context);
}

}  // namespace

EntryEdit::EntryEdit(IControlListener* listener, std::function<void(bool)> onTab)
    : CTextEdit(CRect(), listener, -1), onTab_(std::move(onTab)) {
    setFont(makeOwned<CFontDesc>(layout::kFont, layout::kEntryTextSize, kBoldFace));
    setBackColor(toColor(layout::color::slot));
    setFontColor(toColor(layout::color::slotText));
    setHoriAlign(kCenterText);
    setStyle(kNoFrame);
    setVisible(false);
}

void EntryEdit::onKeyboardEvent(KeyboardEvent& event) {
    if (event.type == EventType::KeyDown && event.virt == VirtualKey::Tab) {
        event.consumed = true;  // フレームに渡すと、次の部品へ移ろうとして欄が閉じる
        // このイベントは OS の入力欄の中から来ているので、終わるまで欄を閉じない。
        getFrame()->doAfterEventProcessing(
            [self = shared(this), isBackward = event.modifiers.has(ModifierKey::Shift)] {
                if (self->getPlatformTextEdit()) self->onTab_(isBackward);
            });
        return;
    }
    isClosingByKey_ = event.type == EventType::KeyDown &&
                      (event.virt == VirtualKey::Return || event.virt == VirtualKey::Escape);
    CTextEdit::onKeyboardEvent(event);
    isClosingByKey_ = false;
}

// どの閉じ方でもここを通り、この後で OS の入力欄の文字が読まれて、入力欄が壊される。
// 日本語入力の変換中の文字は、確定させないと読まれずに捨てられる。
void EntryEdit::looseFocus() {
    if (getPlatformTextEdit() && !isClosingByKey_) completeComposition(getFrame());
    CTextEdit::looseFocus();
}

ValueEntry::ValueEntry(Steinberg::Vst::EditController& controller, CViewContainer& root, HWND parent,
                       std::function<void()> onClosed, std::function<void(ParamId, bool)> onTab)
    : controller_(controller), root_(root), parent_(parent), onClosed_(std::move(onClosed)),
      edit_(new EntryEdit(this, [this, onTab = std::move(onTab)](bool isBackward) { onTab(id_, isBackward); })) {
    edit_->registerTextEditListener(this);
    root_.addView(edit_);
}

ValueEntry::~ValueEntry() {
    commit();
    edit_->unregisterTextEditListener(this);
    root_.removeView(edit_);
}

void ValueEntry::open(ParamId id, const layout::Rect& area) {
    commit();
    isClosedByPress_ = false;
    id_ = id;
    const double normalized = controller_.getParamNormalized(static_cast<Steinberg::Vst::ParamID>(id));
    edit_->setViewSize(toRect(area));
    edit_->setText(plainToText(id, normalizedToPlain(id, normalized), false));
    edit_->setVisible(true);
    edit_->takeFocus();
}

void ValueEntry::commit() {
    // 文字が変わっていれば、この中で valueChanged が呼ばれる。
    if (isOpen()) edit_->getFrame()->setFocusView(nullptr);
}

void ValueEntry::commitAndReturnFocus() {
    if (!isOpen()) return;
    commit();
    isClosedByPress_ = false;
    SetFocus(parent_);
}

void ValueEntry::returnFocusAfterPress() {
    if (!isClosedByPress_) return;
    isClosedByPress_ = false;
    returnFocusAfterEvent();
}

// フォーカスを失う通知の中で直接移すと、次に開いた欄が Enter で閉じなくなる。
void ValueEntry::returnFocusAfterEvent() {
    edit_->getFrame()->doAfterEventProcessing([parent = parent_] { SetFocus(parent); });
}

void ValueEntry::valueChanged(CControl*) {
    const auto tag = static_cast<Steinberg::Vst::ParamID>(id_);
    std::u16string text = Steinberg::Vst::StringConvert::convert(edit_->getText().getString());
    Steinberg::Vst::ParamValue value = 0.0;
    if (controller_.getParamValueByString(tag, text.data(), value) != Steinberg::kResultTrue) return;
    controller_.beginEdit(tag);
    controller_.setParamNormalized(tag, value);
    controller_.performEdit(tag, value);
    controller_.endEdit(tag);
}

// OS の入力欄が無くなった直後。確定の valueChanged より後に来る。
void ValueEntry::onTextEditPlatformControlLostFocus(CTextEdit*) {
    CFrame* frame = edit_->getFrame();
    edit_->setVisible(false);
    // この時の GetFocus() は、フォーカスの移り先。
    if (edit_->isClosingByKey()) returnFocusAfterEvent();
    else isClosedByPress_ = GetFocus() == frame->getPlatformFrame()->getPlatformRepresentation();
    onClosed_();
}

}  // namespace rpf::gui
