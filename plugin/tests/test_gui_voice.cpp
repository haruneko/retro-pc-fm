// 音色の一覧、登録、戻す、直した印、コピーと貼り付け、実効値、ALG の図。
#include "fake_clipboard.h"
#include "gui_host.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <string_view>

#include "gui/views.h"
#include "gui/voice_list.h"

using namespace gui_host;

namespace {

namespace color = layout::color;
namespace dims = layout::voice_list;
using rpf::OpParam;
using rpf::gui::VoiceList;

const CPoint kNowhere(400, 30);  // 部品の無い所
constexpr int kU01 = 64;
constexpr double kPresetsW = 2 * dims::presetW;  // 用意した音色は 32 個で 2 列

// track は 0〜2、op は 0〜3。
ParamId op(int track, int n, OpParam p) { return rpf::opParam(track, n, p); }

VoiceList& listOf(const Window& w) {
    VoiceList* found = nullptr;
    const auto look = [&](VSTGUI::CView* v) {
        if (auto* list = dynamic_cast<VoiceList*>(v)) found = list;
    };
    forEachView(w.root(), look);
    REQUIRE((found != nullptr));
    return *found;
}

CPoint centerOf(const layout::Rect& r) { return CPoint(r.x + r.w / 2, r.y + r.h / 2); }
CRect rectOf(const layout::Rect& r) { return CRect(CPoint(r.x, r.y), CPoint(r.w, r.h)); }
template <class Item>
CPoint middle(const Item& i) {
    return CPoint(i.x + i.w / 2, i.y + i.h / 2);
}
CPoint voiceAt(int track) { return middle(layout::kVoice[track]); }
CPoint buttonAt(int track, std::string_view action) {
    const auto* i = std::find_if(std::begin(layout::kScreenButton), std::end(layout::kScreenButton),
                                 [&](const auto& b) { return b.part.track == track + 1 && b.action == action; });
    REQUIRE((i != std::end(layout::kScreenButton)));
    return middle(*i);
}

bool hasInk(const Picture& p, const CRect& area, layout::Color c) {
    for (double y = area.top; y < area.bottom; ++y)
        for (double x = area.left; x < area.right; ++x)
            if (p.at(x, y) == rgb(c)) return true;
    return false;
}
// 範囲の中が、2 枚で違うか。
bool isChanged(const Picture& a, const Picture& b, const CRect& area) {
    for (double y = area.top; y < area.bottom; ++y)
        for (double x = area.left; x < area.right; ++x)
            if (a.at(x, y) != b.at(x, y)) return true;
    return false;
}
CRect hintArea() { return CRect(CPoint(layout::kHint[0].x - 300, layout::kHint[0].y - 9), CPoint(600, 12)); }

// 画面 1 つと、その中の一覧。
struct Desk {
    Synth& s;
    Window w{s.createView()};
    Mouse mouse{w.frame()};
    VoiceList& list = listOf(w);

    std::string message() const {
        auto* host = dynamic_cast<rpf::gui::PartHost*>(w.view.get());
        REQUIRE((host != nullptr));
        return host->message();
    }
    void openVoices(int track) {
        mouse.click(voiceAt(track));
        REQUIRE(list.isOpen());
    }
    void openStore(int track) {
        mouse.click(buttonAt(track, "store"));
        REQUIRE(list.isOpen());
    }
    void pick(int n) {
        const layout::Rect at = list.cellRect(n);
        REQUIRE(at.w > 0);
        mouse.click(centerOf(at));
        CHECK_FALSE(list.isOpen());
    }
    bool has(int n) const { return list.cellRect(n).w > 0; }
    // 押したキーは、フォーカスのある窓に届く。
    void key(WPARAM k) const {
        PostMessageW(GetFocus(), WM_KEYDOWN, k, 1);
        pump(20);
    }
};

}  // namespace

// ---- 音色の一覧

TEST_CASE("音色の一覧: 名前を押すとすぐ下に開き、用意した音色と自作が原本の段組みで並ぶ") {
    Synth s;
    Desk d{s};
    CHECK_FALSE(d.list.isOpen());
    const Picture closed = screenshot(d.w);
    for (int track = 0; track < 3; ++track) {
        CAPTURE(track);
        const auto& voice = layout::kVoice[track];
        d.openVoices(track);
        const double width = 3 * dims::pad + kPresetsW + 4 * dims::userW;
        const double left = std::min(voice.x, layout::kWidth - width - 8), top = voice.y + voice.h + 2;
        const auto check = [&](int n, double x, double y, double w) {
            CAPTURE(n);
            const layout::Rect r = d.list.cellRect(n);
            CHECK(r.x == left + x);
            CHECK(r.y == top + dims::headH + y);
            CHECK(r.w == w - 4);
            CHECK(r.h == dims::rowH);
        };
        const double user = 2 * dims::pad + kPresetsW;
        check(0, dims::pad, 0, dims::presetW);
        check(15, dims::pad, 15 * dims::rowH, dims::presetW);
        check(16, dims::pad + dims::presetW, 0, dims::presetW);
        check(31, dims::pad + dims::presetW, 15 * dims::rowH, dims::presetW);
        check(64, user, 0, dims::userW);
        check(79, user, 15 * dims::rowH, dims::userW);
        check(80, user + dims::userW, 0, dims::userW);
        check(127, user + 3 * dims::userW, 15 * dims::rowH, dims::userW);
        for (int n = 32; n < 64; ++n) CHECK_FALSE(d.has(n));  // 空きの番号は出さない
        CHECK_FALSE(d.has(VoiceList::kBack));
        CHECK(d.list.hovered() == 0);
        const Picture p = screenshot(d.w);
        const layout::Rect now = d.list.cellRect(0);
        CHECK(p.at(now.x + 1, now.y + 1) == rgb(color::print));
        CHECK(p.at(left + 2, top + 2) == rgb(color::bodyLight));
        CHECK(p.at(left - .5, top + 9) == rgb(color::print));  // 縁
        d.mouse.click(kNowhere);
        CHECK_FALSE(d.list.isOpen());
        CHECK(differences(closed, screenshot(d.w)) == 0);
    }
    CHECK(s.log.edits.empty());
}

TEST_CASE("音色の一覧: 開いた時の今の番号は、押したトラックのもの") {
    Synth s;
    Desk d{s};
    for (int track = 0; track < 3; ++track) s.set(program(track), 70 + 20 * track);
    for (int track = 0; track < 3; ++track) {
        CAPTURE(track);
        d.openVoices(track);
        CHECK(d.list.hovered() == 70 + 20 * track);
        d.mouse.click(kNowhere);
        d.mouse.click(tabOf(track));
        d.openStore(track);
        CHECK(d.list.hovered() == 70 + 20 * track);
        d.mouse.click(kNowhere);
    }
}

TEST_CASE("音色の一覧: 選ぶと Program を 1 回だけ編集し、値が写る。下の部品には届かない") {
    Synth s;
    Desk d{s};
    for (int track = 0; track < 3; ++track) {
        CAPTURE(track);
        const ParamId alg = local(track, TrackParam::Alg), attack = local(track, TrackParam::Attack);
        s.set(alg, 7);
        s.set(attack, 9);
        d.openVoices(track);
        s.log.edits.clear();
        d.pick(kU01 + 5);
        CHECK(s.log.kinds(program(track)) == "bpe");
        CHECK(s.log.edits.size() == 3);
        CHECK(s.plain(program(track)) == kU01 + 5);
        CHECK(s.plain(alg) == 4.0);
        CHECK(s.plain(attack) == 0.0);
    }
    CHECK(s.plugin->shownTrack() == 0);
}

TEST_CASE("音色の一覧: 行をダブルクリックしても、選ぶのは 1 回だけで、下の部品には届かない") {
    Synth s;
    Desk d{s};
    const double initial = s.get(local(0, TrackParam::Volume));
    s.set(local(0, TrackParam::Volume), 9);
    const auto isPressIgnored = [&](CPoint at) {
        const auto before = save(*s.plugin);
        const std::string message = d.message();
        s.log.edits.clear();
        d.mouse.click(at, 2);
        return save(*s.plugin) == before && s.log.edits.empty() && d.message() == message && !d.list.isOpen();
    };
    for (int track = 0; track < 3; ++track) {
        d.mouse.click(tabOf(track));
        for (bool isStore : {false, true}) {
            for (int n = isStore ? kU01 : 0; n < 128; n = n == 0 ? kU01 : n + 1) {
                if (isStore) d.openStore(track);
                else d.openVoices(track);
                const CPoint at = centerOf(d.list.cellRect(n));
                d.pick(n);
                CAPTURE(track);
                CAPTURE(isStore);
                CAPTURE(n);
                CHECK(isPressIgnored(at));
            }
        }
        d.openVoices(track);
        const CPoint at = centerOf(d.list.cellRect(VoiceList::kBack));
        d.pick(VoiceList::kBack);
        CHECK(isPressIgnored(at));
    }
    // 外を押して閉じた時も
    const CPoint volume = center(local(0, TrackParam::Volume));
    d.openVoices(1);
    d.mouse.click(volume);
    CHECK(isPressIgnored(volume));
    // その次の押しからは、ふつうに届く
    d.mouse.click(volume);
    d.mouse.click(volume, 2);
    CHECK(s.get(local(0, TrackParam::Volume)) == initial);
    d.openVoices(1);
    d.mouse.click(kNowhere);
    s.set(local(0, TrackParam::Volume), 9);
    d.mouse.click(volume);
    d.mouse.click(volume, 2);
    CHECK(s.get(local(0, TrackParam::Volume)) == initial);
}

TEST_CASE("音色の一覧: 行のダブルクリックを、OS の通知で送る") {
    Synth s;
    Desk d{s};
    d.openVoices(0);
    // 真ん中が、別のトラックの縦のフェーダーと重なる行
    CPoint p;
    ParamId under{};
    for (int n = kU01; n < 128; ++n) {
        const CPoint at = centerOf(d.list.cellRect(n));
        for (const auto& v : layout::kVFader) {
            if (!CRect(CPoint(v.x, v.y), CPoint(v.w, v.h)).pointInside(at) || v.param / 1000 == 1) continue;
            p = at;
            under = static_cast<ParamId>(v.param);
        }
    }
    REQUIRE(p.x > 0);
    s.setNormalized(under, 0.37);
    const double before = s.get(under);
    s.log.edits.clear();
    const LPARAM at = MAKELPARAM(static_cast<int>(p.x), static_cast<int>(p.y));
    for (UINT message : {WM_LBUTTONDOWN, WM_LBUTTONDBLCLK}) {
        setButtons(true, false);
        SendMessageW(d.w.child(), message, MK_LBUTTON, at);
        setButtons(false, false);
        SendMessageW(d.w.child(), WM_LBUTTONUP, 0, at);
    }
    pump(50);
    for (const auto& e : s.log.edits) CHECK(e.id == tag(program(0)));
    CHECK(s.get(under) == before);
}

TEST_CASE("音色の一覧: 選ぶ直前に回していたホイールの終わりは、選ぶ前に伝わる") {
    Synth s;
    Desk d{s};
    const ParamId attack = local(0, TrackParam::Attack);
    d.mouse.wheel(center(attack), 1);
    d.openVoices(0);
    CHECK(s.log.kinds(attack) == "bpe");
    s.log.edits.clear();
    d.pick(kU01);
    CHECK(s.log.edits.size() == 3);
    pump(600);
    CHECK(s.log.edits.size() == 3);
}

TEST_CASE("音色の一覧: 今と同じ番号を選ぶと、編集せずに一覧の値へ戻る") {
    Synth s;
    Desk d{s};
    s.set(local(0, TrackParam::Alg), 7);
    d.openVoices(0);
    d.pick(0);
    CHECK(s.plain(local(0, TrackParam::Alg)) == 4.0);
    CHECK(s.log.edits.empty());
}

TEST_CASE("音色の一覧: 外を押すか Esc で、何もせず閉じる。見出しでは閉じない") {
    Synth s;
    Desk d{s};
    const auto isUntouched = [&] {
        return s.log.edits.empty() && s.log.menus == 0 && s.get(ParamId::Velocity) == 1.0 &&
               s.plugin->shownTrack() == 0;
    };
    for (const CPoint& at : {center(ParamId::Velocity), tabOf(2), kNowhere, center(local(2, TrackParam::Volume)),
                             voiceAt(0)}) {
        CAPTURE(at.x);
        for (auto button : {VSTGUI::MouseButton::Left, VSTGUI::MouseButton::Right}) {
            d.openVoices(0);
            d.mouse.down(at, 1, button);
            d.mouse.up(at);
            CHECK_FALSE(d.list.isOpen());
            CHECK(isUntouched());
            CHECK((FindWindowExW(d.w.child(), nullptr, L"EDIT", nullptr) == nullptr));
        }
    }
    d.openVoices(0);
    const layout::Rect first = d.list.cellRect(0);
    d.mouse.click(CPoint(first.x + 5, first.y - 10));
    CHECK(d.list.isOpen());
    CHECK((GetFocus() == d.w.child()));
    d.key(VK_ESCAPE);
    CHECK_FALSE(d.list.isOpen());
    CHECK((GetFocus() == d.w.hwnd));  // キーは DAW へ戻る
    CHECK(isUntouched());
}

TEST_CASE("音色の一覧: 上下左右の鍵で行を動かし、Enter で選ぶ") {
    Synth s;
    Desk d{s};
    d.openVoices(1);
    const auto after = [&](WPARAM k) {
        d.key(k);
        return d.list.hovered();
    };
    CHECK(after(VK_UP) == 0);  // 端では動かない
    CHECK(after(VK_LEFT) == 0);
    CHECK(after(VK_RIGHT) == 16);
    CHECK(after(VK_RIGHT) == 64);
    CHECK(after(VK_DOWN) == 65);
    CHECK(after(VK_RIGHT) == 81);
    CHECK(after(VK_UP) == 80);
    CHECK(after(VK_RIGHT) == 96);
    CHECK(after(VK_RIGHT) == 112);
    CHECK(after(VK_RIGHT) == 112);
    CHECK(after(VK_LEFT) == 96);
    CHECK(after(VK_TAB) == 96);
    CHECK(d.list.isOpen());
    const Picture p = screenshot(d.w);
    const layout::Rect row = d.list.cellRect(96);
    CHECK(p.at(row.x + 1, row.y + 1) == rgb(color::print));
    const layout::Rect now = d.list.cellRect(0);
    CHECK(p.at(now.x + 1, now.y + 1) == rgb(color::buttonLight));  // 今の番号の色は残る
    d.key(VK_RETURN);
    CHECK_FALSE(d.list.isOpen());
    CHECK(s.plain(program(1)) == 96.0);
    CHECK((GetFocus() == d.w.hwnd));
    d.key(VK_RETURN);  // 閉じた後は何も起きない
    CHECK(s.log.kinds(program(1)) == "bpe");
}

TEST_CASE("音色の一覧: マウスの下の行に色が付く。動いていないマウスの知らせでは、鍵で選んだ行が消えない") {
    Synth s;
    Desk d{s};
    d.openVoices(0);
    const auto none = VSTGUI::MouseButton::None;
    d.mouse.move(voiceAt(0), none);
    CHECK(d.list.hovered() == 0);
    const CPoint on70 = centerOf(d.list.cellRect(70));
    d.mouse.move(on70, none);
    CHECK(d.list.hovered() == 70);
    d.key(VK_DOWN);
    d.mouse.move(on70, none);
    CHECK(d.list.hovered() == 71);
    d.mouse.move(kNowhere, none);
    CHECK(d.list.hovered() == VoiceList::kNone);
    d.key(VK_RETURN);  // 色の付いた行が無ければ、選ばずに閉じる
    CHECK_FALSE(d.list.isOpen());
    CHECK(s.log.edits.empty());
}

TEST_CASE("音色の一覧: 開いている間は、どこで回してもホイールが効かない") {
    Synth s;
    Desk d{s};
    d.openVoices(0);
    d.mouse.wheel(center(local(2, TrackParam::Volume)), -1);
    d.mouse.wheel(centerOf(d.list.cellRect(70)), 1);
    CHECK(d.list.isOpen());
    CHECK(s.log.edits.empty());
}

TEST_CASE("音色の一覧: 数値の入力欄が開いていたら、確定してから開き、開いたまま鍵を受ける") {
    Synth s;
    Desk d{s};
    const ParamId volume = local(0, TrackParam::Volume);
    const auto at = [&](const CPoint& p) { return MAKELPARAM(static_cast<int>(p.x), static_cast<int>(p.y)); };
    SendMessageW(d.w.child(), WM_RBUTTONDOWN, MK_RBUTTON, at(center(volume)));
    SendMessageW(d.w.child(), WM_RBUTTONUP, 0, at(center(volume)));
    const HWND edit = FindWindowExW(d.w.child(), nullptr, L"EDIT", nullptr);
    REQUIRE((edit != nullptr));
    SendMessageW(edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L"90"));
    setButtons(true, false);
    SendMessageW(d.w.child(), WM_LBUTTONDOWN, MK_LBUTTON, at(voiceAt(0)));
    setButtons(false, false);
    SendMessageW(d.w.child(), WM_LBUTTONUP, 0, at(voiceAt(0)));
    pump(50);
    CHECK(s.plain(volume) == 90.0);
    CHECK(d.list.isOpen());
    CHECK((GetFocus() == d.w.child()));
    d.key(VK_DOWN);
    CHECK(d.list.isOpen());
}

TEST_CASE("音色の一覧: ほかの窓へ移る、見るトラックが変わる、画面を閉じる、のどれでも閉じる") {
    Synth s;
    {
        Desk d{s};
        d.openVoices(0);
        SetFocus(d.w.hwnd);
        CHECK_FALSE(d.list.isOpen());
        SetFocus(d.w.child());
        CHECK_FALSE(d.list.isOpen());
        d.openStore(0);
        s.plugin->showTrack(2);  // 同じプラグインのもう 1 つの画面から
        CHECK(isTrueSoon([&] { return !d.list.isOpen(); }));
        d.openVoices(0);
    }
    Desk again{s};
    CHECK_FALSE(again.list.isOpen());
    CHECK(s.log.edits.empty());
}

TEST_CASE("音色の一覧: 開いている間に音色変更が届いたら、今の番号の色が移る") {
    Synth s;
    Desk d{s};
    d.openVoices(0);
    d.mouse.move(kNowhere, VSTGUI::MouseButton::None);
    s.param(0, program(0), 70);
    s.process(64);
    const auto isMarked = [&](int n) {
        const layout::Rect r = d.list.cellRect(n);
        return screenshot(d.w).at(r.x + 1, r.y + 1) == rgb(color::buttonLight);
    };
    CHECK(isTrueSoon([&] { return isMarked(70); }));
    CHECK_FALSE(isMarked(0));
}

TEST_CASE("音色の一覧: 倍率を変えても、行の位置と操作が合う") {
    Synth s;
    Desk d{s};
    d.w.setScale(1.5);
    d.mouse.scale = 1.5;
    d.openVoices(2);
    const layout::Rect r = d.list.cellRect(100);
    d.mouse.move(centerOf(r), VSTGUI::MouseButton::None);
    CHECK(screenshot(d.w).at(r.x + 1, r.y + 1, 1.5) == rgb(color::print));
    d.pick(100);
    CHECK(s.plain(program(2)) == 100.0);
}

TEST_CASE("音色の一覧: 行の色だけの変化では、一覧の中しか描き直さない") {
    Synth s;
    Desk d{s};
    d.w.show();
    d.openVoices(0);
    UpdateWindow(d.w.child());
    pump(60);
    UpdateWindow(d.w.child());
    d.mouse.move(centerOf(d.list.cellRect(70)), VSTGUI::MouseButton::None);
    RECT r{};
    GetUpdateRect(d.w.child(), &r, FALSE);
    CHECK(r.right > r.left);
    CHECK(r.right - r.left < 640);
    CHECK(r.bottom - r.top < 400);
}

// ---- 戻す

TEST_CASE("戻す: 選んだトラックにだけ行が出て、選ぶ直前の値に戻る。戻すと行が消える") {
    Synth s;
    Desk d{s};
    const ParamId alg = local(2, TrackParam::Alg), decay = local(2, TrackParam::Decay);
    s.set(alg, 7);
    s.set(decay, -4);
    s.set(rpf::slotDetuneParam(1), 200);
    d.openVoices(2);
    d.pick(kU01);
    CHECK(s.plain(rpf::slotDetuneParam(1)) == 0.0);
    d.openVoices(1);
    CHECK_FALSE(d.has(VoiceList::kBack));
    d.mouse.click(kNowhere);
    d.openStore(0);
    CHECK_FALSE(d.has(VoiceList::kBack));
    d.mouse.click(kNowhere);
    d.openVoices(2);
    REQUIRE(d.has(VoiceList::kBack));
    const layout::Rect back = d.list.cellRect(VoiceList::kBack);
    CHECK(back.y == d.list.cellRect(79).y + dims::rowH + dims::footH + 1);
    CHECK(back.w == 3 * dims::pad + kPresetsW + 4 * dims::userW - 2 * dims::pad);
    // 鍵でも届く
    d.mouse.move(centerOf(d.list.cellRect(79)), VSTGUI::MouseButton::None);
    d.key(VK_DOWN);
    CHECK(d.list.hovered() == VoiceList::kBack);
    CHECK(screenshot(d.w).at(back.x + 1, back.y + 1) == rgb(color::print));
    s.log.edits.clear();
    d.pick(VoiceList::kBack);
    CHECK(s.plain(program(2)) == 0.0);
    CHECK(s.plain(alg) == 7.0);
    CHECK(s.plain(decay) == -4.0);
    CHECK(s.plain(rpf::slotDetuneParam(1)) == 200.0);
    CHECK(s.log.edits.empty());
    CHECK(d.message() == "Back to 001 E.Piano *");
    d.openVoices(2);
    CHECK_FALSE(d.has(VoiceList::kBack));
}

// ---- 登録

TEST_CASE("登録: STORE で自作の番号だけの一覧が窓の中に出て、選ぶと今鳴る音が入る") {
    Synth s;
    Desk d{s};
    d.mouse.click(tabOf(2));
    s.set(op(2, 0, OpParam::Tl), 40);
    s.set(local(2, TrackParam::Brightness), 10);
    s.set(rpf::slotDetuneParam(1), 200);
    d.openStore(2);
    CHECK_FALSE(d.has(0));
    for (int n = kU01; n < 128; ++n) CHECK(d.has(n));
    CHECK(d.list.hovered() == VoiceList::kNone);  // 今の番号は、この一覧に無い
    const double width = 2 * dims::pad + 4 * dims::userW, height = dims::headH + 16 * dims::rowH + dims::footH;
    CHECK(d.list.cellRect(kU01).x == layout::kWidth - width - 8 + dims::pad);
    CHECK(d.list.cellRect(kU01).y == layout::kScreenButton[0].y - height - 2 + dims::headH);
    d.pick(kU01 + 2);
    CHECK(s.plain(program(2)) == kU01 + 2);
    CHECK(s.plain(op(2, 0, OpParam::Tl)) == 30.0);
    CHECK(s.plain(local(2, TrackParam::Brightness)) == 0.0);
    CHECK(s.plain(rpf::slotDetuneParam(1)) == 200.0);
    CHECK(s.plugin->userTones()[2].slotDetune[1] == 200);
    CHECK(s.plugin->voiceText(2) == "067 U03");  // * は付かない
    CHECK(s.log.edits.empty());
    CHECK(d.message() == "Stored TRACK 3 to 067");
}

TEST_CASE("登録: 登録した番号に印が付き、まだ登録していない番号は薄い") {
    Synth s;
    Desk d{s};
    s.set(local(0, TrackParam::Alg), 7);
    d.openStore(0);
    d.pick(kU01 + 1);
    for (bool isStore : {false, true}) {
        CAPTURE(isStore);
        if (isStore) d.openStore(0);
        else d.openVoices(1);
        d.mouse.move(kNowhere, VSTGUI::MouseButton::None);
        const Picture p = screenshot(d.w);
        const CRect stored = rectOf(d.list.cellRect(kU01 + 1)), fresh = rectOf(d.list.cellRect(kU01 + 2));
        CHECK(p.at(stored.right - 9, stored.top + 10) == rgb(color::ledOn));
        CHECK_FALSE(hasInk(p, fresh, color::ledOn));
        CHECK_FALSE(hasInk(p, fresh, color::print));
        d.mouse.click(kNowhere);
    }
}

TEST_CASE("登録: 初めの音色と同じ値のまま登録しても印が付き、保存して開き直しても残る") {
    Synth s, other;
    const auto isMarked = [](Desk& d, int n) {
        d.openVoices(1);
        d.mouse.move(kNowhere, VSTGUI::MouseButton::None);
        const Picture p = screenshot(d.w);
        const CRect row = rectOf(d.list.cellRect(n));
        d.mouse.click(kNowhere);
        const bool hasMark = hasInk(p, row, color::ledOn);
        CHECK(hasInk(p, row, color::print) == hasMark);
        return hasMark;
    };
    {
        Desk d{s};
        CHECK_FALSE(isMarked(d, kU01 + 6));
        d.openStore(0);
        d.pick(kU01 + 6);
        CHECK(isMarked(d, kU01 + 6));
        CHECK_FALSE(isMarked(d, kU01 + 5));
    }
    REQUIRE(load(*other.plugin, save(*s.plugin)) == kResultOk);
    Desk d{other};
    CHECK(isMarked(d, kU01 + 6));
    CHECK_FALSE(isMarked(d, kU01 + 5));
}

// ---- 直した印

TEST_CASE("直した印: 42 個を直すと名前が変わり、列と詳細の両方が描き直される") {
    Synth s;
    Desk d{s};
    const auto& voice = layout::kVoice[0];
    const auto& name = layout::kVoiceName[0];
    const CRect box(voice.x + 2, voice.y + 2, voice.x + 200, voice.y + voice.h - 2);
    const CRect detail(name.x, name.y - 12, name.x + 170, name.y + 3);
    d.w.show();
    const auto isDirty = [&](const CPoint& at) {
        const HRGN region = CreateRectRgn(0, 0, 0, 0);
        GetUpdateRgn(d.w.child(), region, FALSE);
        const bool has = PtInRegion(region, static_cast<int>(at.x), static_cast<int>(at.y)) != 0;
        DeleteObject(region);
        return has;
    };
    const Picture before = screenshot(d.w);
    pump(60);
    UpdateWindow(d.w.child());
    s.set(op(0, 3, OpParam::Sl), 9);
    CHECK(isDirty(voiceAt(0)));
    CHECK(isDirty(CPoint(name.x + 5, name.y - 4)));
    const Picture after = screenshot(d.w);
    CHECK(isChanged(before, after, box));
    CHECK(isChanged(before, after, detail));
    s.set(op(0, 3, OpParam::Sl), 3);
    CHECK_FALSE(isChanged(before, screenshot(d.w), box));
    s.set(local(0, TrackParam::Brightness), 5);  // Simple は数えない
    CHECK_FALSE(isChanged(before, screenshot(d.w), box));
}

// ---- コピーと貼り付け

TEST_CASE("COPY / PASTE: 見ているトラックの音を文字で運び、案内の行に結果が出る") {
    Synth s;
    Desk d{s};
    s.set(local(0, TrackParam::Alg), 2);
    s.set(local(0, TrackParam::Brightness), 6);
    d.mouse.click(buttonAt(0, "copy"));
    CHECK(d.message() == "Copied the voice as text");
    REQUIRE(fake::clipboard().text);
    CHECK(*fake::clipboard().text == s.plugin->copyTone(0));
    CHECK(s.log.edits.empty());
    d.mouse.click(tabOf(2));
    CHECK(d.message().empty());
    s.set(rpf::slotDetuneParam(0), 7);
    s.set(local(2, TrackParam::Release), 7);
    d.mouse.wheel(center(op(2, 0, OpParam::Ar)), -1);  // 直前のホイールの終わりが、貼り付けに混ざらない
    d.mouse.click(buttonAt(2, "paste"));
    CHECK(d.message() == "Pasted the voice");
    CHECK(s.plugin->copyTone(2) == *fake::clipboard().text);
    CHECK(s.plain(local(2, TrackParam::Release)) == 0.0);
    CHECK(s.plain(rpf::slotDetuneParam(0)) == 0.0);
    CHECK(s.plain(program(2)) == 0.0);
    CHECK(s.plugin->voiceText(2) == "001 E.Piano *");
    std::string kinds = s.log.kinds(op(2, 1, OpParam::Tl));
    kinds.erase(std::remove(kinds.begin(), kinds.end(), '?'), kinds.end());
    CHECK(kinds == "bpe");
    const auto count = s.log.edits.size();
    pump(600);
    CHECK(s.log.edits.size() == count);
}

TEST_CASE("COPY / PASTE: 読めない時と、クリップボードを開けない時は、何も変えずに知らせる") {
    Synth s;
    Desk d{s};
    s.set(local(0, TrackParam::Alg), 2);
    const std::string unread = "Could not read a voice from the clipboard. Nothing was changed";
    for (const auto& text : {std::optional<std::string>("hello"), std::optional<std::string>()}) {
        fake::clipboard().text = text;
        d.mouse.down(kNowhere);
        d.mouse.click(buttonAt(0, "paste"));
        CHECK(d.message() == unread);
    }
    fake::clipboard() = {"before", true};
    d.mouse.click(buttonAt(0, "copy"));
    CHECK(d.message() == "Could not open the clipboard. Nothing was copied");
    fake::clipboard().isBusy = false;
    CHECK(fake::clipboard().text == "before");
    CHECK(s.log.edits.empty());
    CHECK(s.plain(local(0, TrackParam::Alg)) == 2.0);
}

TEST_CASE("案内の行: 知らせは、次に画面を押すまで出る") {
    Synth s;
    Desk d{s};
    const Picture before = screenshot(d.w);
    d.mouse.click(buttonAt(0, "copy"));
    pump(60);
    CHECK(isChanged(before, screenshot(d.w), hintArea()));
    CHECK(hasInk(screenshot(d.w), hintArea(), color::lower));
    d.mouse.click(tabOf(0));
    CHECK(d.message().empty());
    CHECK_FALSE(isChanged(before, screenshot(d.w), hintArea()));
}

TEST_CASE("案内の行: 同じ画面を閉じて開き直すと、前の知らせは残らない") {
    Synth s;
    Desk d{s};
    const Picture before = screenshot(d.w);
    d.openStore(0);
    d.pick(kU01);
    REQUIRE_FALSE(d.message().empty());
    REQUIRE(d.w.view->removed() == kResultTrue);
    REQUIRE(d.w.view->attached(d.w.hwnd, kPlatformTypeHWND) == kResultTrue);
    CHECK(d.message().empty());
    CHECK_FALSE(isChanged(before, screenshot(d.w), hintArea()));
}

// ---- 実効値

TEST_CASE("実効値: 詳細の値と違う欄にだけ、小さい数が出る") {
    Synth s;
    Desk d{s};
    const auto shown = [&](int track) {
        const Picture p = screenshot(d.w);
        std::string found;
        for (const auto& i : layout::kCell) {
            if (i.part.track != track + 1 || !hasInk(p, CRect(i.x, i.y, i.x + i.w, i.y + i.h - 6), color::sound)) continue;
            found += std::to_string(i.param % 1000) + " ";
        }
        return found;
    };
    CHECK(shown(0).empty());
    // 初期の音色は ALG 4: キャリアは OP2 と OP4
    s.set(local(0, TrackParam::Volume), 100);
    CHECK(shown(0) == "225 265 ");
    s.set(local(0, TrackParam::Volume), 127);
    s.set(local(0, TrackParam::Brightness), 5);
    CHECK(shown(0) == "205 245 ");
    s.set(local(0, TrackParam::Brightness), 0);
    s.set(local(0, TrackParam::Attack), 31);
    CHECK(shown(0) == "220 260 ");
    s.set(local(0, TrackParam::Attack), 0);
    s.set(local(0, TrackParam::Decay), 31);
    CHECK(shown(0) == "221 261 ");  // SR の 2 と 3 は、右の端の外
    s.set(local(0, TrackParam::Decay), 0);
    s.set(local(0, TrackParam::Release), -15);
    CHECK(shown(0) == "223 263 ");
    s.set(local(0, TrackParam::Alg), 7);
    CHECK(shown(0) == "203 223 243 263 ");
    d.mouse.click(tabOf(1));
    CHECK(shown(1).empty());
}

TEST_CASE("実効値: Simple のつまみと ALG が変わったら、効く欄だけ描き直す") {
    Synth s;
    Desk d{s};
    d.w.show();
    const auto isDirty = [&](ParamId id) {
        const HRGN region = CreateRectRgn(0, 0, 0, 0);
        GetUpdateRgn(d.w.child(), region, FALSE);
        const CPoint at = center(id);
        const bool has = PtInRegion(region, static_cast<int>(at.x), static_cast<int>(at.y)) != 0;
        DeleteObject(region);
        return has;
    };
    const auto clean = [&] {
        // 開いて最初の見直しでは、どの部品も描き直す。値を変えて、先に済ませておく。
        s.set(ParamId::ArpTime, s.plain(ParamId::ArpTime) + 1);
        pump(0);
        UpdateWindow(d.w.child());
        REQUIRE_FALSE(isDirty(op(0, 1, OpParam::Tl)));
    };
    clean();
    s.set(local(0, TrackParam::Volume), 100);
    CHECK(isDirty(op(0, 1, OpParam::Tl)));
    CHECK_FALSE(isDirty(op(0, 0, OpParam::Tl)));
    clean();
    s.set(local(0, TrackParam::Alg), 7);
    CHECK(isDirty(op(0, 0, OpParam::Tl)));
    CHECK_FALSE(isDirty(op(0, 1, OpParam::Tl)));
}

// ---- ALG の図

TEST_CASE("ALG の図: 箱の並びは原本のとおりで、キャリアの箱に色が付く") {
    Synth s;
    Desk d{s};
    d.mouse.click(tabOf(1));
    const auto& i = layout::kAlgorithm[1];
    const char* const want[] = {"4", "4", "4", "4", "24", "234", "234", "1234"};
    for (int alg = 0; alg < 8; ++alg) {
        CAPTURE(alg);
        s.set(local(1, TrackParam::Alg), alg);
        const auto& shape = layout::kAlgorithmShape[alg];
        double columns = 0;
        for (const auto& at : shape.at) columns = std::max(columns, at[0] + 1);
        const double left = i.x + (i.w - (columns * i.pitch + 8)) / 2 + 4;
        const Picture p = screenshot(d.w);
        std::string carriers;
        for (int n = 0; n < 4; ++n) {
            const double x = left + shape.at[n][0] * i.pitch, y = i.y + 11 + shape.at[n][1] * (i.h - 21 - i.box);
            const uint32_t c = p.at(x + 2, y + i.box - 2);
            CHECK((c == rgb(color::accent) || c == rgb(color::screenBox)));
            if (c == rgb(color::accent)) carriers += static_cast<char>('1' + n);
        }
        CHECK(carriers == want[alg]);
        CHECK(p.at(i.x + 1, i.y + 1) == rgb(color::screenWell));
    }
}

// ---- 部品として

TEST_CASE("カーソル: 音色の名前と詳細のボタンの上では手") {
    Synth s;
    Desk d{s};
    const auto isHand = [&] {
        return reinterpret_cast<HCURSOR>(GetClassLongPtrW(d.w.child(), GCLP_HCURSOR)) == LoadCursorW(nullptr, IDC_HAND);
    };
    const auto none = VSTGUI::MouseButton::None;
    for (const CPoint& at : {voiceAt(1), buttonAt(0, "store"), buttonAt(0, "copy"), buttonAt(0, "paste")}) {
        d.mouse.move(kNowhere, none);
        CHECK_FALSE(isHand());
        d.mouse.move(at, none);
        CHECK(isHand());
    }
}

TEST_CASE("音色の一覧: 開いたまま画面を閉じることを繰り返しても、窓や描画の資源が増えない") {
    Synth s;
    const auto cycle = [&] {
        Desk d{s};
        d.openVoices(0);
        screenshot(d.w);
        pump(0);
    };
    const auto resources = [](DWORD kind) { return GetGuiResources(GetCurrentProcess(), kind); };
    for (int i = 0; i < 5; ++i) cycle();
    const DWORD gdi = resources(GR_GDIOBJECTS), user = resources(GR_USEROBJECTS);
    for (int i = 0; i < 20; ++i) cycle();
    CHECK(resources(GR_GDIOBJECTS) <= gdi);
    CHECK(resources(GR_USEROBJECTS) <= user);
}
