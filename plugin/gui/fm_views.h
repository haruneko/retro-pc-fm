#pragma once

#include <string>

#include "gui/views.h"

// FM だけの部品: トラックの札、選んだ列の印、詳細の表とボタン、ALG の図。
namespace rpf::gui {

// 詳細の部品が、パラメータのほかに見るものと頼む相手。Editor がこれになる。
class DetailHost {
public:
    virtual ~DetailHost() = default;
    // 詳細で見るトラック(1〜3)。パラメータではない。
    virtual int shownTrack() const = 0;
    virtual void showTrack(int track) = 0;
    // STORE、COPY、PASTE が押された。
    virtual void onButton(const layout::ScreenButton& button) = 0;
};

// createPart の FM 版。知らない名前か番号なら nullptr。
VSTGUI::CView* createFmPart(const std::string& name, int index, const VSTGUI::CRect& area,
                            VSTGUI::IControlListener* listener, PartHost& host, DetailHost& detail);

}  // namespace rpf::gui
