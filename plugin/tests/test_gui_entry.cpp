// 右クリックの数値入力と、掴んでいる間のほかのボタン。OS からのメッセージで動かす。
#include "gui_host.h"

#include <imm.h>

#include <cmath>
#include <map>

#include "vstgui/lib/controls/ctextedit.h"

using namespace gui_host;

namespace {

const ParamId kArpTime = ParamId::ArpTime, kEchoTime = ParamId::EchoTime, kBend = ParamId::BendRange;
const ParamId kDelay = local(0, TrackParam::VibDelay), kVelocity = ParamId::Velocity;
const CPoint kNowhere(400, 30);  // 部品の無い所
using rpf::OpParam;

// VSTGUI は、キーボードの本物の Shift を見る。Ctrl が押されていると、OS が数字のキーを文字にしない。
// テスト中に人が押していたら、離すまで待つ。
void waitForModifierRelease() {
    const auto isHeld = [] { return GetAsyncKeyState(VK_SHIFT) < 0 || GetAsyncKeyState(VK_CONTROL) < 0; };
    for (int i = 0; i < 1000 && isHeld(); ++i) Sleep(5);
}

// OS からのマウスのメッセージ。どのボタンが押されているかも、OS と同じように持つ。
struct RawMouse {
    HWND hwnd;
    double scale = 1.0;
    WPARAM held = 0;

    ~RawMouse() {
        held = 0;
        sync();
    }
    void sync() const { setButtons((held & MK_LBUTTON) != 0, (held & MK_RBUTTON) != 0); }
    LPARAM where(CPoint at) const { return MAKELPARAM(static_cast<int>(at.x * scale), static_cast<int>(at.y * scale)); }
    void send(UINT message, CPoint at) const {
        sync();
        SendMessageW(hwnd, message, held, where(at));
    }
    void move(CPoint at) const { send(WM_MOUSEMOVE, at); }
    // MK_XBUTTON1 と 2 は、親指で押す、戻る / 進むのボタン。
    void press(WPARAM button, CPoint at) {
        held |= button;
        if (isSide(button)) return sendSide(WM_XBUTTONDOWN, button, at);
        send(button == MK_LBUTTON ? WM_LBUTTONDOWN : button == MK_RBUTTON ? WM_RBUTTONDOWN : WM_MBUTTONDOWN, at);
    }
    void release(WPARAM button, CPoint at) {
        held &= ~button;
        if (isSide(button)) return sendSide(WM_XBUTTONUP, button, at);
        send(button == MK_LBUTTON ? WM_LBUTTONUP : button == MK_RBUTTON ? WM_RBUTTONUP : WM_MBUTTONUP, at);
    }
    static bool isSide(WPARAM button) { return button == MK_XBUTTON1 || button == MK_XBUTTON2; }
    void sendSide(UINT message, WPARAM button, CPoint at) const {
        sync();
        SendMessageW(hwnd, message, MAKEWPARAM(held, button == MK_XBUTTON1 ? XBUTTON1 : XBUTTON2), where(at));
    }
    void wheel(UINT message, int amount, CPoint at) const {
        POINT p{static_cast<int>(at.x * scale), static_cast<int>(at.y * scale)};
        ClientToScreen(hwnd, &p);
        waitForModifierRelease();
        SendMessageW(hwnd, message, MAKEWPARAM(held, amount), MAKELPARAM(p.x, p.y));
    }
};

struct Entry {
    Window& w;
    double scale = 1.0;
    RawMouse mouse{w.child(), scale};

    HWND edit() const { return FindWindowExW(w.child(), nullptr, L"EDIT", nullptr); }
    int count() const {
        int n = 0;
        for (HWND h = nullptr; (h = FindWindowExW(w.child(), h, L"EDIT", nullptr)) != nullptr;) ++n;
        return n;
    }
    // OS の入力欄も、その下の部品も残っていない。
    bool isClosed() const {
        bool isVisible = false;
        const auto look = [&](VSTGUI::CView* v) {
            if (dynamic_cast<VSTGUI::CTextEdit*>(v)) isVisible = isVisible || v->isVisible();
        };
        forEachView(w.root(), look);
        return !edit() && !isVisible;
    }
    void click(WPARAM button, CPoint at) {
        mouse.press(button, at);
        mouse.release(button, at);
    }
    void open(ParamId id) {
        click(MK_RBUTTON, center(id));
        REQUIRE((edit() != nullptr));
    }
    std::wstring text() const {
        wchar_t s[256] = {};
        GetWindowTextW(edit(), s, 256);
        return s;
    }
    void type(const wchar_t* s) const { SendMessageW(edit(), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(s)); }
    // 押したキーは、フォーカスのある窓に届く。文字への変換も OS に任せる。
    static void key(WPARAM k) {
        waitForModifierRelease();
        PostMessageW(GetFocus(), WM_KEYDOWN, k, 1);
        pump(20);
    }
};

// 入力できる部品と、欄が出る場所。
struct Field {
    ParamId id;
    layout::Rect area, entry;
};
std::vector<Field> fields() {
    std::vector<Field> all;
    for (const auto& i : layout::kHFader) all.push_back({global(i.param), i.area, i.entry});
    for (const auto& i : layout::kVFader) all.push_back({global(i.param), i.area, i.entry});
    return all;
}
// 詳細の数の欄。track は 0〜2。並びは画面の左上から。
std::vector<Field> cells(int track) {
    std::vector<Field> all;
    for (const auto& i : layout::kCell)
        if (i.part.track == track + 1) all.push_back({global(i.param), i.area, i.entry});
    return all;
}

// その部品の通知だけを並べた文字列。続く変更もまとめない。
std::string editsOf(const Synth& s, ParamId id) {
    std::string kinds;
    for (const auto& e : s.log.edits) if (e.id == tag(id)) kinds += e.kind;
    return kinds;
}

}  // namespace

TEST_CASE("入力欄: 絵・名前・値のどこを右クリックしても、値の位置に開き、単位なしの値が全部選ばれている") {
    Synth s;
    s.set(kArpTime, 12.5);
    s.set(local(0, TrackParam::Brightness), -5);
    s.set(local(0, TrackParam::Attack), 5);
    Window w(s.createView());
    Entry e{w};
    const std::map<ParamId, std::wstring> texts{{kArpTime, L"12.5"}, {kEchoTime, L"400.0"}, {kBend, L"2"},
                                                {kDelay, L"300.0"}, {local(0, TrackParam::Brightness), L"-5"},
                                                {local(0, TrackParam::Attack), L"+5"},
                                                {local(2, TrackParam::EchoLevel), L"-4.0"},
                                                {local(1, TrackParam::Volume), L"127"}};
    CHECK(fields().size() == 33);
    for (const Field& f : fields()) {
        CAPTURE(tag(f.id));
        const auto& r = f.entry;
        const CPoint last(f.area.x + f.area.w - 1, f.area.y + f.area.h - 1);
        for (const CPoint& at : {center(f.id), CPoint(r.x + r.w / 2, r.y + r.h / 2), CPoint(f.area.x, f.area.y), last}) {
            e.click(MK_RBUTTON, at);
            REQUIRE((e.edit() != nullptr));
            CHECK(e.count() == 1);
            CHECK((GetFocus() == e.edit()));
            RECT where;
            GetWindowRect(e.edit(), &where);
            MapWindowPoints(nullptr, w.child(), reinterpret_cast<POINT*>(&where), 2);
            CHECK(std::abs(where.left - r.x) <= 1);
            if (texts.count(f.id)) CHECK((e.text() == texts.at(f.id)));
            DWORD from = 1, to = 0;
            SendMessageW(e.edit(), EM_GETSEL, reinterpret_cast<WPARAM>(&from), reinterpret_cast<LPARAM>(&to));
            CHECK(from == 0);
            CHECK(to == e.text().size());
        }
    }
    Entry::key(VK_ESCAPE);
    CHECK(e.isClosed());
    CHECK(s.log.menus == 0);  // フェーダーの上では、ホストのメニューを求めない
    CHECK(s.log.edits.empty());
}

#if !defined(VSTGUI_LIVE_EDITING)  // Debug では SDK の画面編集用のメニューが開き、閉じるまで戻らない
TEST_CASE("入力欄: スイッチ、一覧、札、部品の無い所の右クリックでは開かず、ホストに任せる") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    std::vector<CPoint> places{center(ParamId::ArpSync), kNowhere, center(kVelocity), tabOf(1),
                               labelOf(ParamId::Mode, 1), center(local(0, TrackParam::Vib)),
                               CPoint(layout::kVoice[0].x + 9, layout::kVoice[0].y + 9),
                               center(rpf::opParam(0, 0, OpParam::SsgEg)), center(rpf::slotDetuneParam(0)),
                               CPoint(layout::kOpTag[0].x + 5, layout::kOpTag[0].y + 5)};
    for (const CPoint& at : places) {
        CAPTURE(at.x);
        CAPTURE(at.y);
        s.log.menus = 0;
        e.click(MK_RBUTTON, at);
        CHECK(e.isClosed());
        CHECK(s.log.menus == 1);
    }
    CHECK(s.log.edits.empty());
    CHECK(s.plugin->shownTrack() == 0);
}
#endif

TEST_CASE("入力欄: 開いている間は、下の値を描かない。閉じたらすぐ描く") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    const auto inked = [&](ParamId id) {
        // 欄(部品)そのものは除いて、下の絵だけを見る。
        const layout::Rect r = id == kBend    ? findItem(layout::kHFader, id)->entry
                               : id == kDelay ? findItem(layout::kVFader, id)->entry
                                              : findItem(layout::kCell, id)->entry;
        const uint32_t back = rgb(id == kBend || id == kDelay ? layout::color::panel : layout::color::screenCell);
        const Picture p = paint(CPoint(layout::kWidth, layout::kHeight), [&](VSTGUI::CDrawContext& c) {
            const auto draw = [&](VSTGUI::CView* v) {
                if (!dynamic_cast<VSTGUI::CTextEdit*>(v)) v->draw(&c);
            };
            forEachView(w.root(), draw, true);
        });
        for (double y = r.y + 2; y < r.y + r.h - 2; ++y)
            for (double x = r.x; x < r.x + r.w; ++x)
                if (p.at(x, y) != back) return true;
        return false;
    };
    for (ParamId id : {kBend, kDelay, rpf::opParam(0, 1, OpParam::Tl)}) {
        CHECK(inked(id));
        e.open(id);
        CHECK_FALSE(inked(id));
        Entry::key(VK_ESCAPE);
        CHECK(inked(id));
    }
}

TEST_CASE("入力欄: 薄く表示中でも開いて入り、スイッチは変わらない") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    e.open(kArpTime);
    e.type(L"35");
    Entry::key(VK_RETURN);
    CHECK(e.isClosed());
    CHECK(s.plain(kArpTime) == doctest::Approx(35.0));
    CHECK(s.plain(ParamId::ArpMode) == 1.0);
    CHECK(s.log.kinds(kArpTime) == "bpe");
}

TEST_CASE("入力欄: 文字と背景の色は、原本の slotText と slot") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    for (ParamId id : {kArpTime, kBend, kDelay}) {
        e.open(id);
        // OS の入力欄は、描く前にこのメッセージで色を尋ねる
        const HDC dc = CreateCompatibleDC(nullptr);
        const auto brush = reinterpret_cast<HBRUSH>(SendMessageW(
            w.child(), WM_CTLCOLOREDIT, reinterpret_cast<WPARAM>(dc), reinterpret_cast<LPARAM>(e.edit())));
        const COLORREF text = GetTextColor(dc), back = GetBkColor(dc);
        DeleteDC(dc);
        LOGBRUSH fill{};
        GetObjectW(brush, sizeof fill, &fill);
        const auto color = [](layout::Color c) { return RGB(c.r, c.g, c.b); };
        CHECK(text == color(layout::color::slotText));
        CHECK(back == color(layout::color::slot));
        CHECK(fill.lbColor == color(layout::color::slot));  // 文字の無い所
    }
}

TEST_CASE("入力欄: 倍率を変えても、位置と文字の大きさが値の表示に合う") {
    Synth s;
    for (double scale : {1.0, 1.25, 1.5}) {
        CAPTURE(scale);
        Window before(s.createView(), scale), after(s.createView());
        after.setScale(scale);
        for (Window* w : {&before, &after}) {
            Entry e{*w, scale};
            std::vector<Field> all = fields();
            all.push_back(cells(0).back());
            for (const Field& f : all) {
                if (f.id != kArpTime && f.id != kDelay && f.id != local(2, TrackParam::Volume) && f.id != all.back().id)
                    continue;
                CAPTURE(tag(f.id));
                const auto& i = f.entry;
                e.open(f.id);
                RECT r;
                GetWindowRect(e.edit(), &r);
                MapWindowPoints(nullptr, w->child(), reinterpret_cast<POINT*>(&r), 2);
                CHECK(std::abs(r.left - i.x * scale) <= 1);
                CHECK(std::abs(r.right - (i.x + i.w) * scale) <= 1);
                CHECK(r.top >= i.y * scale - 1);  // 上下は、文字の高さに合わせて少し縮む
                CHECK(r.bottom <= (i.y + i.h) * scale + 1);
                CHECK(std::abs((r.top + r.bottom) / 2.0 - (i.y + i.h / 2) * scale) <= 1);
                LOGFONTW font{};
                GetObjectW(reinterpret_cast<HFONT>(SendMessageW(e.edit(), WM_GETFONT, 0, 0)), sizeof font, &font);
                CHECK(std::abs(std::abs(font.lfHeight) - layout::kEntryTextSize * scale) <= 1);
                CHECK(font.lfWeight == FW_BOLD);
                CHECK((std::wstring(font.lfFaceName) == L"Tahoma"));
            }
            Entry::key(VK_ESCAPE);
        }
    }
}

TEST_CASE("入力欄: Enter は確定、Esc は取り消し。閉じたらキーは親の窓に届き、次の欄も開いて閉じられる") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    for (int i = 0; i < 2; ++i) {
        s.set(kArpTime, 3);
        s.log.edits.clear();
        e.open(kArpTime);
        e.type(L"12.5");
        CHECK(s.log.edits.empty());  // 打っている間は伝えない
        Entry::key(VK_RETURN);
        CHECK(e.isClosed());
        CHECK(s.plain(kArpTime) == doctest::Approx(12.5));
        CHECK(s.log.kinds(kArpTime) == "bpe");
        REQUIRE(s.log.edits.size() == 3);
        CHECK(s.log.edits[1].value == s.get(kArpTime));
        CHECK(control(w, kArpTime).getValueNormalized() == doctest::Approx(s.get(kArpTime)));
        CHECK((GetFocus() == w.hwnd));

        s.log.edits.clear();
        e.open(kArpTime);
        e.type(L"30");
        Entry::key(VK_ESCAPE);
        CHECK(e.isClosed());
        CHECK(s.plain(kArpTime) == doctest::Approx(12.5));
        CHECK(s.log.edits.empty());
        CHECK((GetFocus() == w.hwnd));
    }
}

TEST_CASE("画面の編集: まだ process に届いていない値は、その前に来た音色変更で消えない") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    const ParamId attack = local(0, TrackParam::Attack), decay = local(0, TrackParam::Decay);
    const ParamId release = local(0, TrackParam::Release), ar = rpf::opParam(0, 0, OpParam::Ar);
    s.process(64);
    Mouse m{w.frame()};
    m.down(center(attack));
    m.move(center(attack) - CPoint(0, 20));
    m.up(center(attack));
    e.open(decay);
    e.type(L"-7");
    Entry::key(VK_RETURN);
    m.wheel(center(release), 1);
    m.wheel(center(ar), -1);
    const double moved = s.plain(attack);
    CHECK(moved > 0);
    s.param(0, program(0), 64);  // 編集の点は、まだ届いていない
    s.process(64);
    REQUIRE(isTrueSoon([&] { return s.plain(program(0)) == 64.0; }));
    CHECK(s.plain(attack) == moved);
    CHECK(s.plain(decay) == -7.0);
    CHECK(s.plain(release) == 1.0);
    CHECK(s.plain(ar) == 30.0);
}

TEST_CASE("入力欄: 画面の中のどこをどのボタンで押しても、確定してから普通の扱いになる") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    const CPoint same = center(kArpTime), other = center(kBend), push = center(kVelocity);
    for (WPARAM button : {MK_LBUTTON, MK_RBUTTON, MK_MBUTTON}) {
        for (const CPoint& at : {kNowhere, push, other, same}) {
            CAPTURE(button);
            CAPTURE(at.x);
            CAPTURE(at.y);
            const bool isRight = button == MK_RBUTTON, isOnFader = at == other || at == same;
#if defined(VSTGUI_LIVE_EDITING)
            if (isRight && !isOnFader) continue;
#endif
            s.set(kArpTime, 3);
            const double velocity = s.get(kVelocity);
            e.open(kArpTime);
            e.type(L"12.5");
            s.log.edits.clear();
            s.log.menus = 0;
            e.mouse.press(button, at);
            CHECK(s.plain(kArpTime) == doctest::Approx(12.5));
            CHECK(editsOf(s, kArpTime) == (button == MK_LBUTTON && at == same ? "bpeb" : "bpe"));
            CHECK(s.log.menus == (isRight && !isOnFader ? 1 : 0));
            CHECK((GetCapture() == w.child()) == (button == MK_LBUTTON && isOnFader));
            if (isRight && isOnFader) {
                CHECK(e.count() == 1);
                CHECK((e.text() == (at == other ? L"2" : L"12.5")));
                CHECK((GetFocus() == e.edit()));
            } else {
                CHECK(e.isClosed());
                CHECK((GetFocus() == w.hwnd));
            }
            e.mouse.release(button, at);
            if (isRight && isOnFader) {
                CHECK(e.count() == 1);  // ボタンを離しても閉じない
                Entry::key(VK_RETURN);
            }
            CHECK(e.isClosed());
            CHECK((GetFocus() == w.hwnd));
            CHECK(s.plain(kArpTime) == doctest::Approx(12.5));
            CHECK(editsOf(s, kArpTime) == (button == MK_LBUTTON && at == same ? "bpebe" : "bpe"));
            CHECK((s.get(kVelocity) != velocity) == (button == MK_LBUTTON && at == push));
        }
    }
}

TEST_CASE("入力欄: スイッチや札を左で押すと、確定してから 1 回だけ切り替わる") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    for (const auto& [id, at] : {std::pair{kVelocity, center(kVelocity)}, std::pair{ParamId::Mode, labelOf(ParamId::Mode, 1)},
                                 std::pair{local(1, TrackParam::Vib), center(local(1, TrackParam::Vib))}}) {
        CAPTURE(tag(id));
        const double before = s.get(id);
        s.set(kEchoTime, 200);
        e.open(kEchoTime);
        e.type(L"500");
        s.log.edits.clear();
        e.click(MK_LBUTTON, at);
        pump(20);
        CHECK(e.isClosed());
        CHECK(s.plain(kEchoTime) == doctest::Approx(500.0));
        CHECK(s.get(id) == 1.0 - before);
        CHECK(editsOf(s, kEchoTime) == "bpe");
        CHECK(editsOf(s, id) == "bpe");
        REQUIRE(s.log.edits.size() == 6);
        CHECK(s.log.edits[2].id == tag(kEchoTime));  // 先に欄の 3 つ、その後にスイッチ
        CHECK((GetFocus() == w.hwnd));
    }
    e.open(kEchoTime);
    e.type(L"600");
    e.click(MK_LBUTTON, tabOf(2));
    CHECK(s.plain(kEchoTime) == doctest::Approx(600.0));
    CHECK(s.plugin->shownTrack() == 2);
}

TEST_CASE("入力欄: 打った直後に同じフェーダーを掴むと打った値が残り、そこから動く") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    const CPoint c = center(kBend);
    e.open(kBend);
    e.type(L"6");
    e.mouse.press(MK_LBUTTON, c);
    CHECK((GetFocus() == w.hwnd));
    pump(30);
    e.mouse.move(c + CPoint(26, 0));
    e.mouse.move(c + CPoint(52, 0));
    CHECK(s.plain(kBend) == 18.0);  // 104 px で 24 段
    e.mouse.release(MK_LBUTTON, c);
    CHECK(s.log.kinds(kBend) == "bpebpe");
}

TEST_CASE("掴んでいる間: 左以外のボタンを押して離しても、欄もメニューも開かず、左を離すまでドラッグが続く") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    const CPoint c = center(kBend);
    for (WPARAM button : {MK_RBUTTON, MK_MBUTTON, MK_XBUTTON1, MK_XBUTTON2}) {
        for (const CPoint& at : {c + CPoint(10, 0), center(kDelay), center(kVelocity), kNowhere}) {
            CAPTURE(button);
            CAPTURE(at.x);
            s.set(kBend, 0);
            s.log.edits.clear();
            e.mouse.press(MK_LBUTTON, c);
            CHECK((GetCapture() == w.child()));
            e.mouse.move(c + CPoint(26, 0));
            CHECK(s.plain(kBend) == 6.0);
            e.mouse.press(button, at);
            CHECK(e.isClosed());
            CHECK(s.log.kinds(kBend) == "bp");
            e.mouse.move(c + CPoint(39, 0));
            CHECK(s.plain(kBend) == 9.0);
            e.mouse.release(button, at);
            CHECK(s.log.kinds(kBend) == "bp");
            CHECK(isTrueSoon([&] { return GetCapture() == w.child(); }));  // 窓の外へ出ても動きが届く
            e.mouse.move(c + CPoint(52, 0));
            CHECK(s.plain(kBend) == 12.0);
            e.mouse.release(MK_LBUTTON, c + CPoint(52, 0));
            CHECK((GetCapture() == nullptr));
            CHECK(e.isClosed());
            CHECK(s.log.menus == 0);
            CHECK(s.log.kinds(kBend) == "bpe");
            e.mouse.move(c + CPoint(80, 0));  // 離した後は動かない
            CHECK(s.plain(kBend) == 12.0);
        }
    }
    CHECK(s.plain(kVelocity) == 1.0);
    e.open(kBend);  // 終わった後は開く
}

TEST_CASE("掴んでいる間: ほかのボタンを押したまま左を離したら、そこで終わる。その直後に閉じても落ちない") {
    Synth s;
    Window w(s.createView());
    const CPoint c = center(kBend);
    {
        Entry e{w};
        for (WPARAM button : {MK_RBUTTON, MK_MBUTTON, MK_XBUTTON1}) {
            CAPTURE(button);
            s.set(kBend, 0);
            s.log.edits.clear();
            e.mouse.press(MK_LBUTTON, c);
            e.mouse.move(c + CPoint(26, 0));
            e.mouse.press(button, c + CPoint(26, 0));
            e.mouse.release(MK_LBUTTON, c + CPoint(26, 0));
            CHECK(s.log.kinds(kBend) == "bpe");
            CHECK((GetCapture() == nullptr));
            e.mouse.move(c + CPoint(60, 0));
            e.mouse.release(button, c);
            CHECK(e.isClosed());
            CHECK(s.plain(kBend) == 6.0);
        }
        s.log.edits.clear();
        e.mouse.press(MK_LBUTTON, c);
        e.mouse.move(c + CPoint(26, 0));
        e.mouse.press(MK_RBUTTON, c);
        e.mouse.release(MK_RBUTTON, c);
        w.close();
    }
    CHECK(s.log.kinds(kBend) == "bpe");
    pump(100);
    CHECK((GetCapture() == nullptr));
}

TEST_CASE("掴んでいる間: 左の離れを見逃しても、次に左を押した所で前のドラッグが終わる") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    const CPoint c = center(kBend);
    s.set(kBend, 0);
    m.down(c);
    m.move(c + CPoint(26, 0));
    m.down(c);
    CHECK(s.log.kinds(kBend) == "bpeb");
    m.move(c + CPoint(26, 0));
    m.up(c);
    CHECK(s.plain(kBend) == 12.0);
    CHECK(s.log.kinds(kBend) == "bpebpe");
}

TEST_CASE("カーソル: 縦は上下、横は左右、押す部品は手。掴んでいる間は、ほかの部品の上でも変わらない") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    // VSTGUI は窓のクラスのカーソルを変える
    const auto is = [&](LPCWSTR name) {
        return reinterpret_cast<HCURSOR>(GetClassLongPtrW(w.child(), GCLP_HCURSOR)) == LoadCursorW(nullptr, name);
    };
    const auto none = VSTGUI::MouseButton::None;
    for (const auto& [fader, shape] : {std::pair{center(kDelay), IDC_SIZENS}, std::pair{center(kBend), IDC_SIZEWE}}) {
        for (const CPoint& at : {center(kVelocity), center(ParamId::ArpSync), labelOf(ParamId::Mode, 0), tabOf(1),
                                 center(local(0, TrackParam::Vib))}) {
            m.move(at, none);
            CHECK(is(IDC_HAND));
            m.move(fader, none);
            CHECK(is(shape));
            m.down(fader);
            m.move(at);
            CHECK(is(shape));
            m.move(kNowhere);
            CHECK(is(shape));
            m.move(at);
            m.up(at);
            m.move(at, none);
            CHECK(is(IDC_HAND));
        }
    }
    m.move(kNowhere, none);
    CHECK(is(IDC_ARROW));
    m.move(center(rpf::opParam(0, 0, OpParam::Ar)), none);
    CHECK(is(IDC_SIZENS));
    m.move(center(rpf::opParam(0, 0, OpParam::SsgEg)), none);
    CHECK(is(IDC_HAND));
    m.move(CPoint(layout::kOpTag[0].x + 5, layout::kOpTag[0].y + 5), none);
    CHECK(is(IDC_ARROW));
}

TEST_CASE("入力欄: ほかの窓へ移ると確定する。フォーカスは移した先に残り、行き来しても勝手に開かない") {
    Synth s;
    Window w(s.createView()), other(s.createView());
    Entry e{w};
    for (HWND to : {other.hwnd, w.hwnd}) {  // 別の窓と、同じ DAW の画面
        s.set(kArpTime, 1);
        s.log.edits.clear();
        e.open(kArpTime);
        e.type(L"6");
        SetFocus(to);
        CHECK(e.isClosed());
        CHECK(s.plain(kArpTime) == doctest::Approx(6.0));
        CHECK(s.log.kinds(kArpTime) == "bpe");
        CHECK((GetFocus() == to));
        for (HWND h : {w.child(), other.hwnd, w.hwnd, w.child(), to}) {
            SetFocus(h);
            pump(10);
            CHECK(e.isClosed());
        }
        CHECK(s.log.kinds(kArpTime) == "bpe");
    }
}

TEST_CASE("入力欄: 画面を閉じると確定する") {
    Synth s;
    {
        Window w(s.createView());
        Entry e{w};
        e.open(kBend);
        e.type(L"12");
    }
    CHECK(s.plain(kBend) == 12.0);
    CHECK(s.log.kinds(kBend) == "bpe");
}

TEST_CASE("入力欄: 倍率が変わると確定し、キーは親の窓へ戻る。続けて開いた欄も Enter で閉じる") {
    Synth s;
    Window w(s.createView());
    {
        Entry e{w};
        e.open(kArpTime);
        e.type(L"8");
        w.setScale(1.5);
        CHECK(e.isClosed());
        CHECK(s.plain(kArpTime) == doctest::Approx(8.0));
        CHECK(s.log.kinds(kArpTime) == "bpe");
        CHECK((GetFocus() == w.hwnd));
    }
    Entry e{w, 1.5};
    e.open(kArpTime);
    e.type(L"9");
    Entry::key(VK_RETURN);
    CHECK(e.isClosed());
    CHECK(s.plain(kArpTime) == doctest::Approx(9.0));
    CHECK((GetFocus() == w.hwnd));
    // 欄が開いていなければ、フォーカスに触らない
    Window other(s.createView());
    SetFocus(other.hwnd);
    w.setScale(1.0);
    CHECK((GetFocus() == other.hwnd));
}

TEST_CASE("入力欄: フェーダーの欄では、Tab で何も起きない。変換が処理したキーでも閉じない") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    e.open(kArpTime);
    e.type(L"8");
    for (WPARAM k : {VK_TAB, VK_PROCESSKEY}) {
        Entry::key(k);
        REQUIRE((e.edit() != nullptr));
        CHECK((GetFocus() == e.edit()));
        CHECK((e.text() == L"8"));
    }
    CHECK(s.log.edits.empty());
    Entry::key(VK_RETURN);
    CHECK(s.plain(kArpTime) == doctest::Approx(8.0));
}

TEST_CASE("入力欄: 詳細では、見ているトラックの欄が開き、そのトラックの値だけが変わる") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    for (int track : {2, 0, 1}) {
        CAPTURE(track);
        e.click(MK_LBUTTON, tabOf(track));
        const auto all = cells(track);
        CHECK(all.size() == (track == 2 ? 42 : 38));
        for (const Field& f : all) {
            CAPTURE(tag(f.id));
            const double before = s.plain(f.id), next = before == 1 ? 2 : 1;
            s.log.edits.clear();
            e.open(f.id);
            RECT where;
            GetWindowRect(e.edit(), &where);
            MapWindowPoints(nullptr, w.child(), reinterpret_cast<POINT*>(&where), 2);
            CHECK(std::abs(where.left - f.entry.x) <= 1);
            CHECK(std::abs(where.right - (f.entry.x + f.entry.w)) <= 1);
            CHECK((e.text() == [&] {
                const std::string t = rpf::plainToText(f.id, before, false);
                return std::wstring(t.begin(), t.end());
            }()));
            e.type(next == 1 ? L"+1" : L"+2");
            Entry::key(VK_RETURN);
            CHECK(e.isClosed());
            CHECK(s.plain(f.id) == next);
            CHECK(s.log.kinds(f.id) == "bpe");  // ほかのトラックには何も伝わらない
        }
    }
    CHECK(s.log.menus == 0);
}

TEST_CASE("入力欄: DT は、原典の書き方(符号の無い 5〜7 は低い側)でも打てる") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    const ParamId dt = rpf::opParam(0, 3, OpParam::Dt);
    for (const auto& [text, plain] : {std::pair{L"3", 3}, {L"5", -1}, {L"7", -3}, {L"-2", -2}, {L"+9", 3}}) {
        s.set(dt, 1);
        e.open(dt);
        e.type(text);
        Entry::key(VK_RETURN);
        CHECK(s.plain(dt) == plain);
    }
}

TEST_CASE("入力欄: 詳細の欄では、Tab で確定して次へ、Shift+Tab で前へ進み、端では反対の端へ回る") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    // 本物の Shift は押せないので、キーの知らせを直接渡す
    const auto tabKey = [&](bool isBackward) {
        VSTGUI::KeyboardEvent k;
        k.type = VSTGUI::EventType::KeyDown;
        k.virt = VSTGUI::VirtualKey::Tab;
        if (isBackward) k.modifiers.add(VSTGUI::ModifierKey::Shift);
        w.frame().dispatchEvent(k);
        const bool isConsumed = k.consumed;
        CHECK(isConsumed);
        pump(0);
    };
    const auto isAt = [&](const Field& f) {
        REQUIRE((e.edit() != nullptr));
        CHECK(e.count() == 1);
        CHECK((GetFocus() == e.edit()));
        DWORD from = 1, to = 0;
        SendMessageW(e.edit(), EM_GETSEL, reinterpret_cast<WPARAM>(&from), reinterpret_cast<LPARAM>(&to));
        CHECK(from == 0);
        CHECK(to == e.text().size());  // 続けて打てば置き換わる
        RECT r;
        GetWindowRect(e.edit(), &r);
        MapWindowPoints(nullptr, w.child(), reinterpret_cast<POINT*>(&r), 2);
        return std::abs(r.left - f.entry.x) <= 1 && std::abs((r.top + r.bottom) / 2.0 - (f.entry.y + f.entry.h / 2)) <= 1;
    };
    for (int track : {0, 2}) {
        CAPTURE(track);
        e.click(MK_LBUTTON, tabOf(track));
        const auto all = cells(track);
        const int n = static_cast<int>(all.size());
        e.open(all[0].id);
        for (int i = 1; i <= n; ++i) {
            CAPTURE(i);
            Entry::key(VK_TAB);  // OS からの Tab
            CHECK(isAt(all[static_cast<std::size_t>(i % n)]));
        }
        CHECK(s.log.edits.empty());  // 文字が変わっていなければ、何も伝えない
        for (int i = n - 1; i >= 0; --i) {
            tabKey(true);
            CHECK(isAt(all[static_cast<std::size_t>(i)]));
        }
        Entry::key(VK_ESCAPE);
        CHECK(e.isClosed());
    }
}

TEST_CASE("入力欄: Tab で打った値が入り、読めない文字なら変えずに進む。Enter と Esc は今の欄だけに効く") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    const auto at = [](OpParam p) { return rpf::opParam(0, 0, p); };
    e.open(at(OpParam::Ar));
    for (int k : {int('1'), int('2')}) Entry::key(k);
    Entry::key(VK_TAB);
    CHECK(s.plain(at(OpParam::Ar)) == 12.0);
    CHECK(s.log.kinds(at(OpParam::Ar)) == "bpe");
    CHECK(control(w, at(OpParam::Ar)).getValueNormalized() == doctest::Approx(s.get(at(OpParam::Ar))));
    CHECK((e.text() == L"8"));
    s.log.edits.clear();
    e.type(L"abc");
    Entry::key(VK_TAB);
    CHECK(s.plain(at(OpParam::Dr)) == 8.0);
    CHECK((e.text() == L"0"));
    Entry::key(int('9'));  // Tab の文字は次の欄に入らない
    CHECK((e.text() == L"9"));
    Entry::key(VK_TAB);
    e.type(L"3");
    Entry::key(VK_ESCAPE);
    CHECK(e.isClosed());
    CHECK(s.plain(at(OpParam::Sr)) == 9.0);
    CHECK(s.plain(at(OpParam::Rr)) == 7.0);
    CHECK(s.log.kinds(at(OpParam::Sr)) == "bpe");
    CHECK((GetFocus() == w.hwnd));
    s.log.edits.clear();
    e.open(at(OpParam::Sl));
    Entry::key(VK_TAB);
    e.type(L"50");
    Entry::key(VK_RETURN);
    CHECK(e.isClosed());
    CHECK(s.plain(at(OpParam::Tl)) == 50.0);
    CHECK(s.log.kinds(at(OpParam::Tl)) == "bpe");
    CHECK((GetFocus() == w.hwnd));
}

TEST_CASE("入力欄: 開いている間に、もう 1 つの画面で見るトラックが変わったら、確定して閉じる") {
    Synth s;
    Window w(s.createView()), other(s.createView());
    Entry e{w};
    const ParamId ar = rpf::opParam(0, 0, OpParam::Ar);
    e.open(ar);
    e.type(L"12");
    Mouse{other.frame()}.click(tabOf(1));
    CHECK(isTrueSoon([&] { return e.isClosed(); }));
    CHECK(s.plain(ar) == 12.0);
    CHECK(s.log.kinds(ar) == "bpe");
}

TEST_CASE("入力欄: 日本語入力の変換中に閉じても、打った数字が入る") {
    Synth s;
    Window w(s.createView()), other(s.createView());
    Entry e{w};
    e.open(kArpTime);
    wchar_t composing[] = L"３０";
    bool isComposing = false;
    if (HIMC context = ImmGetContext(e.edit())) {
        ImmSetOpenStatus(context, TRUE);
        ImmSetCompositionStringW(context, SCS_SETSTR, composing, 2 * sizeof(wchar_t), nullptr, 0);
        pump(50);  // 変換中になるのは、メッセージが回った後
        isComposing = ImmGetCompositionStringW(context, GCS_COMPSTR, nullptr, 0) > 0;
        ImmReleaseContext(e.edit(), context);
    }
    if (!isComposing) {
        MESSAGE("日本語入力が無いので、確かめていない");
        return;
    }
    CHECK(s.log.edits.empty());
    SUBCASE("部品の無い所を押す") { e.click(MK_LBUTTON, kNowhere); }
    SUBCASE("別のフェーダーを右クリック") {
        e.click(MK_RBUTTON, center(kBend));
        CHECK((e.text() == L"2"));
        Entry::key(VK_ESCAPE);
    }
    SUBCASE("ほかの窓へ移る") { SetFocus(other.hwnd); }
    SUBCASE("倍率が変わる") { w.setScale(1.5); }
    SUBCASE("画面を閉じる") { w.close(); }
    CHECK(s.plain(kArpTime) == doctest::Approx(30.0));
    CHECK(s.log.kinds(kArpTime) == "bpe");
    if (w.view) CHECK(e.isClosed());
}

TEST_CASE("入力欄: 文字が開いた時のままなら、確定しても何もしない。外から変わった値も残る") {
    Synth s;
    Window w(s.createView()), other(s.createView());
    Entry e{w};
    const std::function<void()> ways[] = {
        [] { Entry::key(VK_RETURN); },
        [&] { e.click(MK_LBUTTON, kNowhere); },
        [&] { SetFocus(other.hwnd); },
        [&] { w.setScale(1.0); },
    };
    for (const auto& close : ways) {
        s.set(kArpTime, 12.34);
        const double before = s.get(kArpTime);
        e.open(kArpTime);
        CHECK((e.text() == L"12.3"));
        close();
        CHECK(e.isClosed());
        CHECK(s.get(kArpTime) == before);

        e.open(kArpTime);
        s.set(kArpTime, 40);
        pump(60);
        CHECK((e.text() == L"12.3"));
        close();
        CHECK(e.isClosed());
        CHECK(s.plain(kArpTime) == doctest::Approx(40.0));
    }
    CHECK(s.log.edits.empty());
}

TEST_CASE("入力欄: 開いている間は、どこで回してもホイールが効かず、欄も開いたまま") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    e.open(kBend);
    for (const Field& f : fields()) {
        e.mouse.wheel(WM_MOUSEWHEEL, 120, center(f.id));
        e.mouse.wheel(WM_MOUSEHWHEEL, 60, center(f.id));
    }
    CHECK((e.edit() != nullptr));
    CHECK(s.log.edits.empty());
    Entry::key(VK_ESCAPE);
    e.mouse.wheel(WM_MOUSEWHEEL, 60, center(kBend));
    e.mouse.wheel(WM_MOUSEWHEEL, 60, center(kBend));
    CHECK(s.plain(kBend) == 3.0);  // 閉じれば効く。開いている間の分は溜まっていない
}

TEST_CASE("入力欄: ホイールの直後に開いても、開始と終了が対になる") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    e.mouse.wheel(WM_MOUSEWHEEL, 120, center(kArpTime));
    e.open(kArpTime);
    CHECK(s.log.kinds(kArpTime) == "bpe");
    e.type(L"9");
    Entry::key(VK_RETURN);
    pump(600);
    CHECK(s.log.kinds(kArpTime) == "bpebpe");
    CHECK(s.plain(kArpTime) == doctest::Approx(9.0));
}

TEST_CASE("入力欄: 打った文字の読み方。範囲外は端、読めない文字と空は何もしない") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    const struct {
        ParamId id;
        const wchar_t* text;
        double plain;
    } readable[] = {
        {kArpTime, L" 1 2.5 MS ", 12.5},
        {kArpTime, L"\uFF11\uFF12\uFF0E\uFF15\uFF4D\uFF53", 12.5},  // 12.5ms(全角)
        {kArpTime, L"999", 200},
        {kDelay, L"\u30FC\uFF13", 0},  // ー3(全角)
        {kBend, L"\u00B17 st", 7},
        {kBend, L"2.5", 3},
        {local(2, TrackParam::EchoLevel), L"4", -4},  // 符号の無い数は、下げる量として読む
        {local(1, TrackParam::Detune), L"\u221212", -12},
        {local(1, TrackParam::Brightness), L"+40", 32},
    };
    for (const auto& c : readable) {
        CAPTURE(tag(c.id));
        CAPTURE(c.plain);
        s.setNormalized(c.id, 0.4);
        s.log.edits.clear();
        e.open(c.id);
        e.type(c.text);
        Entry::key(VK_RETURN);
        CHECK(e.isClosed());
        CHECK(s.plain(c.id) == doctest::Approx(c.plain));
        CHECK(s.log.kinds(c.id) == "bpe");
    }
    s.log.edits.clear();
    // 最後の 1 つは、対になっていないサロゲート
    for (const wchar_t* text : {L"", L" ", L"abc", L"1e1", L"1,5", L"--3", L"20 st", L"\xD800"}) {
        for (ParamId id : {kArpTime, kDelay}) {
            const double before = s.get(id);
            e.open(id);
            e.type(text);
            Entry::key(VK_RETURN);
            CHECK(e.isClosed());
            CHECK(s.get(id) == before);
        }
    }
    CHECK(s.log.edits.empty());
}

TEST_CASE("入力欄: 1 文字ずつ打つと、選ばれていた値が置き換わる。スペースも欄に入り、親の窓には届かない") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    e.open(kArpTime);
    for (int k : {int('1'), VK_SPACE, int('5')}) Entry::key(k);
    CHECK((e.text() == L"1 5"));
    CHECK((GetFocus() == e.edit()));
    // 矢印、Home、End、消すキーは、OS の入力欄の標準の動き
    for (int k : {VK_HOME, VK_RIGHT, VK_DELETE, VK_END, int('2'), VK_LEFT, VK_DECIMAL}) Entry::key(k);
    CHECK((e.text() == L"15.2"));
    Entry::key(VK_RETURN);
    CHECK(s.plain(kArpTime) == doctest::Approx(15.2));
}

namespace {

// 出た OS のメニューを見て、すぐ閉じる。メニューの持ち主の窓に差し込む。
struct MenuWatch {
    static inline WNDPROC original = nullptr;
    static inline std::function<void(HMENU)> onMenu;
    static inline UINT picked = 0;  // 0 でなければ、閉じる時にこの番号の行が選ばれたことにする
    HWND hwnd;

    MenuWatch(HWND h, std::function<void(HMENU)> f) : hwnd(h) {
        onMenu = std::move(f);
        picked = 0;
        original = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(h, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&proc)));
    }
    ~MenuWatch() { SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(original)); }
    static LRESULT CALLBACK proc(HWND h, UINT message, WPARAM wp, LPARAM lp) {
        if (message == WM_ENTERIDLE && wp == MSGF_MENU) {
            const HWND menu = reinterpret_cast<HWND>(lp);
            onMenu(reinterpret_cast<HMENU>(SendMessageW(menu, MN_GETHMENU, 0, 0)));
            return 0;
        }
        // 行が選ばれると、OS は持ち主の窓に WM_COMMAND を置く。
        if (message == WM_EXITMENULOOP && picked != 0) PostMessageW(h, WM_COMMAND, picked, 0);
        return CallWindowProcW(original, h, message, wp, lp);
    }
};

}  // namespace

TEST_CASE("Sync の一覧: 開いたままの欄を確定してから出る。選ぶと伝わり、選ばずに閉じると何も伝えない") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    e.open(kArpTime);
    e.type(L"50");
    int menus = 0, items = 0;
    double timeAtMenu = 0;
    bool wasClosedAtMenu = false;
    const auto open = [&](int picks) {
        MenuWatch watch(w.child(), [&](HMENU menu) {
            ++menus;
            items = GetMenuItemCount(menu);
            timeAtMenu = s.plain(kArpTime);
            wasClosedAtMenu = e.isClosed();
            if (picks >= 0) MenuWatch::picked = GetMenuItemID(menu, picks);
            EndMenu();
        });
        e.click(MK_LBUTTON, center(ParamId::ArpSync));
        pump(20);
    };
    open(-1);
    CHECK(menus == 1);
    CHECK(items == 13);
    CHECK(timeAtMenu == doctest::Approx(50.0));
    CHECK(wasClosedAtMenu);
    CHECK(s.log.kinds(kArpTime) == "bpe");
    CHECK((GetFocus() == w.hwnd));
    s.log.edits.clear();
    open(3);
    CHECK(menus == 2);
    CHECK(s.plain(ParamId::ArpSync) == 3.0);
    CHECK(s.log.kinds(ParamId::ArpSync) == "bpe");
}

TEST_CASE("SSG-EG の一覧: 押すと OS の一覧が出て、選ぶと伝わる") {
    Synth s;
    Window w(s.createView());
    Entry e{w};
    e.click(MK_LBUTTON, tabOf(1));
    const ParamId id = rpf::opParam(1, 3, OpParam::SsgEg);
    int items = 0;
    MenuWatch watch(w.child(), [&](HMENU menu) {
        items = GetMenuItemCount(menu);
        MenuWatch::picked = GetMenuItemID(menu, 5);
        EndMenu();
    });
    e.click(MK_LBUTTON, center(id));
    pump(20);
    CHECK(items == 9);
    CHECK(s.plain(id) == 5.0);
    CHECK(s.log.kinds(id) == "bpe");
}

TEST_CASE("入力欄: 開いたまま画面を閉じることを繰り返しても、窓や描画の資源が増えない") {
    Synth s;
    const auto cycle = [&] {
        Window w(s.createView());
        Entry e{w};
        e.open(kArpTime);
        pump(0);
    };
    const auto resources = [](DWORD kind) { return GetGuiResources(GetCurrentProcess(), kind); };
    for (int i = 0; i < 5; ++i) cycle();
    const DWORD gdi = resources(GR_GDIOBJECTS), user = resources(GR_USEROBJECTS);
    for (int i = 0; i < 30; ++i) cycle();
    CHECK(resources(GR_GDIOBJECTS) <= gdi);
    CHECK(resources(GR_USEROBJECTS) <= user);
}
