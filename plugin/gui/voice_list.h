#pragma once

#include <functional>
#include <string>
#include <vector>

#include "gui/layout_generated.h"
#include "vstgui/lib/cview.h"

namespace rpf::gui {

// 番号(0〜127)の表示。001〜128。
std::string voiceDigits(int number);

// 音色の一覧と、登録先の一覧(DESIGN §8.5)。画面いっぱいの大きさで一番上に重ね、開いている間だけ出す。
// 開いている間は、マウスを全部ここで受けて、下の部品へ通さない。兄弟の SSG と同じに保つ。
class VoiceList final : public VSTGUI::CView {
public:
    // 音色の番号(0〜127)のほかに選べるもの。
    static constexpr int kBack = -1;   // 「戻す」の行
    static constexpr int kStore = -2;  // 登録先の一覧へ進むボタン

    struct Content {
        bool isStore = false;        // 登録先の一覧か。自作の番号だけを出す
        std::vector<int> presets;    // 用意した音色の番号
        std::vector<bool> isStored;  // 自作の番号ごとに、初めの値から変わっているか
        int current = 0;             // 今の番号
        std::string back;            // 「戻す」で戻る音色の名前。空なら行を出さない
    };
    using OnPick = std::function<void(int)>;

    // onClosed は、鍵の行き先を戻してよい時に、閉じた後で呼ぶ(ほかの窓へ移って閉じた時は呼ばない)。
    VoiceList(const VSTGUI::CRect& area, std::function<void()> onClosed);

    bool isOpen() const { return isOpen_; }
    // anchor のすぐ下に開く。はみ出すなら、窓の中に収まる所へずらす。
    // 鍵を受けるには、先に画面の窓へフォーカスを移しておく。
    void open(const layout::Rect& anchor, Content content, OnPick onPick);
    void close();
    // 開いている間に番号が変わった。
    void setCurrent(int number);

    // 行の場所(画面の座標)。無ければ幅が 0。
    layout::Rect cellRect(int pick) const;
    int hovered() const;  // 色の付いている行。無ければ kNone
    static constexpr int kNone = -3;

    void draw(VSTGUI::CDrawContext* context) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;
    void onMouseMoveEvent(VSTGUI::MouseMoveEvent& event) override;
    void onMouseWheelEvent(VSTGUI::MouseWheelEvent& event) override;
    void onKeyboardEvent(VSTGUI::KeyboardEvent& event) override;
    void looseFocus() override;

private:
    struct Cell {
        int pick;
        layout::Rect at;  // 一覧の左上から
    };
    struct Head {
        const char* text;
        double x;
    };

    void hide();
    void pick(int index);
    void setHover(int index);
    void moveHover(int dx, int dy);
    int cellAt(const VSTGUI::CPoint& at) const;
    void redraw();

    const std::function<void()> onClosed_;
    OnPick onPick_;
    Content content_;
    std::vector<Cell> cells_;
    std::vector<Head> heads_;
    layout::Rect box_{};
    double footY_ = 0;
    int hover_ = -1;  // cells_ の中での番号
    bool isOpen_ = false;
};

}  // namespace rpf::gui
