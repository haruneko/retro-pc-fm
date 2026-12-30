#pragma once

#include <cstdint>
#include <string>

#include "gui/draw.h"
#include "gui/layout_generated.h"
#include "rpf/params.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/coptionmenu.h"

// 画面の部品。兄弟の SSG と同じに保つ。FM だけの部品は fm_views.h。
namespace rpf::gui {

class NumberView;

// 部品だけではできないことを頼む相手。Editor がこれになる。
class PartHost {
public:
    virtual ~PartHost() = default;
    // 今の正規化値。CControl の値は float なので、表示が DAW と食い違うことがある。
    virtual double valueOf(ParamId id) const = 0;
    // 数値の入力欄が、このパラメータに開いているか。
    virtual bool isTyped(ParamId id) const = 0;
    // 明かりが点いているか。track は 1〜3、全体のものは 0。
    virtual bool isLit(layout::LampKind lamp, int track) const = 0;
    // 音色の番号と名前。一覧の値から直してあれば * が付く。track は 1〜3。
    virtual std::string voiceText(int track) const = 0;
    // 音色の一覧を開く。
    virtual void openVoices(int track, const layout::Rect& anchor) = 0;
    // 案内の行に、操作の案内の代わりに出す知らせ。空なら無い。
    virtual const std::string& message() const = 0;
    // 掴んでいる間と、数値の入力欄が開いている間は、ホイールを効かせない。
    virtual bool ignoresWheel() const = 0;
    // 部品の今の値を、利用者の編集としてホストへ送る。beginEdit と endEdit の間に呼ぶ。
    virtual void sendValue(VSTGUI::CControl& control) = 0;
    // 掴まれた。この後の動きと離れは host が受け、dragTo と finishEdit で伝える。
    virtual void onGrab(NumberView& view) = 0;
    // マウスの下にあるもののカーソル。掴んでいる間は、離すまで見た目を変えない。
    virtual void showCursor(VSTGUI::CCursorType cursor) = 0;
};

// 今の値で、部品を薄く描くか、出すか。
bool isDimmed(const layout::Part& part, const PartHost& host);
bool isShown(const layout::Part& part, const PartHost& host);

// 背景のほかの、全部の部品。
class PartView {
public:
    virtual ~PartView() = default;
    // 絵を決めるものが変わっていたら描き直す。値が変わった時と、画面のタイマーから呼ばれる。
    virtual void refresh() = 0;
};

// 値が数の部品。掴んで動かす、ホイール、ダブルクリック、右クリックの数値入力を受ける。
class NumberView : public VSTGUI::CControl, public PartView, private VSTGUI::CMouseWheelEditingSupport {
public:
    ParamId id() const { return id_; }
    // 右クリックを受ける範囲と、数値の入力欄が出る場所。
    const layout::Rect& typingArea() const { return typingArea_; }
    const layout::Rect& entryRect() const { return entryRect_; }
    void dragTo(const VSTGUI::CPoint& at, bool isFine);
    // ドラッグかホイールの操作が続いていれば、その場で終わりを伝える。
    void finishEdit();
    // 数値の入力欄の Tab で、同じ印のある隣の部品へ進むか。
    virtual bool isTabStop() const { return false; }

    void refresh() override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;
    void onMouseWheelEvent(VSTGUI::MouseWheelEvent& event) override;
    void onMouseEnterEvent(VSTGUI::MouseEnterEvent& event) override;
    void onMouseExitEvent(VSTGUI::MouseExitEvent& event) override;

    CLASS_METHODS_NOCOPY(NumberView, CControl)

protected:
    // travel は、全範囲を動かすのに掴んで動かす長さ。
    template <class Item>
    NumberView(const VSTGUI::CRect& area, VSTGUI::IControlListener* listener, PartHost& host, const Item& item,
               bool isAcross, double travel)
        : NumberView(area, listener, host, item.part, item.param, {item.x, item.y, item.w, item.h}, item.area,
                     item.entry, isAcross, travel) {}

    PartHost& host() const { return host_; }
    Look look() const;

private:
    NumberView(const VSTGUI::CRect& area, VSTGUI::IControlListener* listener, PartHost& host,
               const layout::Part& part, int param, const layout::Rect& body, const layout::Rect& typingArea,
               const layout::Rect& entryRect, bool isAcross, double travel);
    void moveBy(double delta);

    PartHost& host_;
    const layout::Part& part_;
    const ParamId id_;
    const layout::Rect &typingArea_, &entryRect_;
    const bool isAcross_;
    const double travel_;
    Look last_;
    bool isDragging_ = false;
    VSTGUI::CPoint at_;
    double position_ = 0.0;  // 段に丸める前の位置。ゆっくり動かしても進むように持つ
};

// 溝に沿って動くフェーダー。横は右、縦は上が大きい。
class HFaderView final : public NumberView {
public:
    HFaderView(const VSTGUI::CRect& area, VSTGUI::IControlListener* listener, PartHost& host,
               const layout::HFader& item);
    void draw(VSTGUI::CDrawContext* context) override;

private:
    const layout::HFader& item_;
};

class VFaderView final : public NumberView {
public:
    VFaderView(const VSTGUI::CRect& area, VSTGUI::IControlListener* listener, PartHost& host,
               const layout::VFader& item);
    void draw(VSTGUI::CDrawContext* context) override;

private:
    const layout::VFader& item_;
};

// 押して選ぶ部品の共通の所。
class ChoiceView : public VSTGUI::CControl, public PartView {
public:
    void refresh() override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;
    void onMouseEnterEvent(VSTGUI::MouseEnterEvent& event) override;
    void onMouseExitEvent(VSTGUI::MouseExitEvent& event) override;

    CLASS_METHODS_NOCOPY(ChoiceView, CControl)

protected:
    template <class Item>
    ChoiceView(const VSTGUI::CRect& area, VSTGUI::IControlListener* listener, PartHost& host, const Item& item)
        : ChoiceView(area, listener, host, item.part, item.param, {item.x, item.y, item.w, item.h}) {}

    // 左で押された。
    virtual void onPress(const VSTGUI::CPoint& at) = 0;
    PartHost& host() const { return host_; }
    ParamId id() const { return id_; }
    int choice() const;
    // 今と違う番号なら、開始・変更・終了を 1 組で伝える。
    void choose(int index);
    Look look() const;

private:
    ChoiceView(const VSTGUI::CRect& area, VSTGUI::IControlListener* listener, PartHost& host,
               const layout::Part& part, int param, const layout::Rect& body);

    PartHost& host_;
    const layout::Part& part_;
    const ParamId id_;
    Look last_;
};

// 押した所の札を選ぶ。
class SlideView final : public ChoiceView {
public:
    SlideView(const VSTGUI::CRect& area, VSTGUI::IControlListener* listener, PartHost& host,
              const layout::Slide& item);
    void draw(VSTGUI::CDrawContext* context) override;

private:
    void onPress(const VSTGUI::CPoint& at) override;
    const layout::Slide& item_;
};

// 押すとオンとオフが入れ替わる。Item は layout::Toggle か layout::Push。
template <class Item>
class SwitchView final : public ChoiceView {
public:
    SwitchView(const VSTGUI::CRect& area, VSTGUI::IControlListener* listener, PartHost& host, const Item& item);
    void draw(VSTGUI::CDrawContext* context) override;

private:
    void onPress(const VSTGUI::CPoint& at) override;
    const Item& item_;
};

// 押すと OS の一覧を出す部品の共通の所。
class MenuView : public ChoiceView {
public:
    // 今の値に印の付いた一覧。
    VSTGUI::SharedPointer<VSTGUI::COptionMenu> createMenu() const;

protected:
    template <class Item>
    MenuView(const VSTGUI::CRect& area, VSTGUI::IControlListener* listener, PartHost& host, const Item& item)
        : ChoiceView(area, listener, host, item), where_(item.x, item.y + item.h + 2) {}

private:
    void onPress(const VSTGUI::CPoint& at) override;
    void popup();
    const VSTGUI::CPoint where_;  // 一覧の左上。拡大前の座標
};

// uidesc の custom-view-name(background と、mock.html の部品の種類)から作る。
// index は、同じ種類の定数(layout::kText など)の中での番号。知らない名前か番号なら nullptr。
VSTGUI::CView* createPart(const std::string& name, int index, const VSTGUI::CRect& area,
                          VSTGUI::IControlListener* listener, PartHost& host);

}  // namespace rpf::gui
