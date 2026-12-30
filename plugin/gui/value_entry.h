#pragma once

#define NOMINMAX
#include <windows.h>

#include <functional>

#include "gui/layout_generated.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "rpf/params.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/controls/icontrollistener.h"
#include "vstgui/lib/controls/itexteditlistener.h"

namespace rpf::gui {

// VSTGUI の入力欄に、キーの扱い 2 点と、変換中の文字の確定を足したもの(前作の DESIGN §7.5)。
class EntryEdit final : public VSTGUI::CTextEdit {
public:
    EntryEdit(VSTGUI::IControlListener* listener, std::function<void(bool isBackward)> onTab);
    void onKeyboardEvent(VSTGUI::KeyboardEvent& event) override;
    void looseFocus() override;
    // Enter か Esc で閉じるところか。
    bool isClosingByKey() const { return isClosingByKey_; }

private:
    const std::function<void(bool isBackward)> onTab_;
    bool isClosingByKey_ = false;
};

// 数値の入力欄。1 つを全部の数の部品で使い回す。開く、確定、閉じた後の始末を受け持つ
// (前作の DESIGN §7.5)。
// 取り消しは Esc だけで、VSTGUI の標準の動きに任せる。
class ValueEntry final : private VSTGUI::IControlListener, private VSTGUI::ITextEditListener {
public:
    // root に入力欄を足す。parent はホストの窓で、閉じた後のキーの行き先。onClosed は、閉じるたびに呼ぶ。
    // onTab は、開いている間に Tab が押されると、キーのイベントの後で呼ぶ。欄はまだ開いている。
    ValueEntry(Steinberg::Vst::EditController& controller, VSTGUI::CViewContainer& root, HWND parent,
               std::function<void()> onClosed, std::function<void(ParamId id, bool isBackward)> onTab);
    ~ValueEntry();  // 開いていれば確定する
    ValueEntry(const ValueEntry&) = delete;
    ValueEntry& operator=(const ValueEntry&) = delete;

    bool isOpen() const { return edit_->isVisible(); }
    bool isOpenFor(ParamId id) const { return isOpen() && id_ == id; }
    void open(ParamId id, const layout::Rect& area);
    // 開いていれば、確定して閉じる。
    void commit();
    // commit に加えて、キーの行き先を親の窓へ戻す。マウスやキーのイベントの外で使う。
    void commitAndReturnFocus();
    // マウスを押したことで欄が閉じていたら、そのイベントの後にキーの行き先を親の窓へ戻す。
    void returnFocusAfterPress();

private:
    void valueChanged(VSTGUI::CControl*) override;
    void onTextEditPlatformControlTookFocus(VSTGUI::CTextEdit*) override {}
    void onTextEditPlatformControlLostFocus(VSTGUI::CTextEdit*) override;
    void returnFocusAfterEvent();

    Steinberg::Vst::EditController& controller_;
    VSTGUI::CViewContainer& root_;
    const HWND parent_;
    const std::function<void()> onClosed_;
    EntryEdit* edit_;  // root_ が持つ
    ParamId id_{};
    bool isClosedByPress_ = false;
};

}  // namespace rpf::gui
