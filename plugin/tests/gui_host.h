#pragma once

#define NOMINMAX
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "gui/layout_generated.h"
#include "host.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "pluginterfaces/vst/ivstcontextmenu.h"
#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/coffscreencontext.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/events.h"
#include "vstgui/lib/platform/platformfactory.h"
#include "vstgui/plugin-bindings/vst3editor.h"

// 画面のテストで使う小道具。窓は見えない所に、前面を奪わずに作る。
namespace gui_host {

using namespace host;
namespace layout = rpf::gui::layout;
using VSTGUI::CPoint;
using VSTGUI::CRect;

inline ParamId global(int id) { return static_cast<ParamId>(id); }
// track は 0〜2。
inline ParamId local(int track, TrackParam p) { return rpf::trackParam(track, p); }

// ホストへの通知の記録。
struct EditLog : IComponentHandler, IComponentHandler3 {
    struct Edit {
        char kind;  // b = 開始、p = 変更、e = 終了
        ParamID id;
        double value;
    };
    std::vector<Edit> edits;
    int menus = 0;  // ホストのメニューを求められた回数
    virtual ~EditLog() = default;
    tresult PLUGIN_API beginEdit(ParamID id) override { return add({'b', id, 0}); }
    tresult PLUGIN_API performEdit(ParamID id, ParamValue v) override { return add({'p', id, v}); }
    tresult PLUGIN_API endEdit(ParamID id) override { return add({'e', id, 0}); }
    tresult PLUGIN_API restartComponent(int32) override { return kResultOk; }
    IContextMenu* PLUGIN_API createContextMenu(IPlugView*, const ParamID*) override {
        ++menus;
        return nullptr;
    }
    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
        QUERY_INTERFACE(iid, obj, IComponentHandler3::iid, IComponentHandler3)
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }

    // 種類だけを並べた文字列。続く変更は 1 つにまとめる。id 以外の通知があれば ? を入れる。
    std::string kinds(ParamId id) const {
        std::string s;
        for (const Edit& e : edits) {
            if (e.id != tag(id)) s += '?';
            else if (e.kind != 'p' || s.empty() || s.back() != 'p') s += e.kind;
        }
        return s;
    }

private:
    tresult add(const Edit& e) {
        edits.push_back(e);
        return kResultOk;
    }
};

// 音も出せるプラグイン 1 つ。
struct Synth : Host {
    EditLog log;
    Synth() { plugin->setComponentHandler(&log); }
    ~Synth() {
        plugin->setComponentHandler(nullptr);
        CHECK(plugin->addRef() == 2);  // 画面が参照を残していない
        plugin->release();
    }
    IPlugView* createView() { return plugin->createView(ViewType::kEditor); }
    double get(ParamId id) { return plugin->getParamNormalized(tag(id)); }
    void setNormalized(ParamId id, double n) { plugin->setParamNormalized(tag(id), n); }
};

// 見えない親の窓と、そこに開いた画面。
struct Window : IPlugFrame {
    static constexpr int kFar = -30000;  // 表示しても見えない所
    bool isLate = false;  // resizeView を受けるだけで、窓は後から変えるホストの真似
    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"", WS_POPUP, kFar, kFar,
                                static_cast<int>(layout::kWidth), static_cast<int>(layout::kHeight), nullptr,
                                nullptr, GetModuleHandleW(nullptr), nullptr);
    IPtr<IPlugView> view;

    explicit Window(IPlugView* v, double scale = 0) : view(owned(v)) {
        REQUIRE((hwnd != nullptr));
        REQUIRE((view != nullptr));
        view->setFrame(this);
        if (scale > 0) setScale(scale);
        REQUIRE(view->attached(hwnd, kPlatformTypeHWND) == kResultTrue);
    }
    virtual ~Window() { close(); }
    void close() {
        if (!view) return;
        view->setFrame(nullptr);
        CHECK(view->removed() == kResultTrue);
        view = nullptr;
        DestroyWindow(hwnd);
    }
    void setScale(double scale) {
        FUnknownPtr<IPlugViewContentScaleSupport> support(view);
        REQUIRE((support != nullptr));
        CHECK(support->setContentScaleFactor(static_cast<float>(scale)) == kResultTrue);
    }
    // VSTGUI の窓。OS からのメッセージはここに来る。
    HWND child() const { return GetWindow(hwnd, GW_CHILD); }
    // 描き直しの印は、表示している窓にしか付かない。
    void show() {
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        UpdateWindow(child());
        REQUIRE(IsWindowVisible(child()));
    }
    void resize(int width, int height) {
        SetWindowPos(hwnd, nullptr, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    std::pair<int, int> size() const {
        ViewRect r;
        REQUIRE(view->getSize(&r) == kResultTrue);
        return {r.getWidth(), r.getHeight()};
    }
    VSTGUI::CFrame& frame() const {
        auto* editor = dynamic_cast<VSTGUI::VST3Editor*>(view.get());
        REQUIRE((editor != nullptr));
        REQUIRE((editor->getFrame() != nullptr));
        return *editor->getFrame();
    }
    VSTGUI::CViewContainer& root() const {
        auto* container = frame().getView(0)->asViewContainer();
        REQUIRE((container != nullptr));
        return *container;
    }

    tresult PLUGIN_API resizeView(IPlugView* v, ViewRect* r) override {
        if (isLate) return kResultTrue;
        resize(r->getWidth(), r->getHeight());
        return v->onSize(r);
    }
    tresult PLUGIN_API queryInterface(const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
};

// 入れ物の中まで、全部の部品をたどる。onlyVisible なら、見えていない部品と入れ物を飛ばす。
template <class F>
void forEachView(VSTGUI::CViewContainer& container, F& f, bool onlyVisible = false) {
    container.forEachChild([&](VSTGUI::CView* view) {
        if (onlyVisible && !view->isVisible()) return;
        if (auto* inner = view->asViewContainer()) forEachView(*inner, f, onlyVisible);
        else f(view);
    });
}

inline VSTGUI::CControl& control(const Window& w, ParamId id) {
    VSTGUI::CControl* found = nullptr;
    const auto look = [&](VSTGUI::CView* v) {
        auto* c = dynamic_cast<VSTGUI::CControl*>(v);
        if (c && c->getTag() == static_cast<int32_t>(tag(id))) {
            CHECK((found == nullptr));
            found = c;
        }
    };
    forEachView(w.root(), look);
    REQUIRE((found != nullptr));
    return *found;
}

// 絵の原本での場所(拡大前の座標)。
template <class Item, std::size_t N>
const Item* findItem(const Item (&items)[N], ParamId id) {
    for (const Item& i : items) if (i.param == static_cast<int>(id)) return &i;
    return nullptr;
}
inline CPoint center(ParamId id) {
    const auto of = [](const auto& i) { return CPoint(i.x + i.w / 2, i.y + i.h / 2); };
    if (const auto* h = findItem(layout::kHFader, id)) return of(*h);
    if (const auto* v = findItem(layout::kVFader, id)) return of(*v);
    if (const auto* m = findItem(layout::kMenu, id)) return of(*m);
    if (const auto* t = findItem(layout::kToggle, id)) return of(*t);
    if (const auto* p = findItem(layout::kPush, id)) return of(*p);
    if (const auto* c = findItem(layout::kCell, id)) return of(*c);
    if (const auto* e = findItem(layout::kCellMenu, id)) return of(*e);
    FAIL("部品が無い");
    return {};
}
// スライドスイッチの、n 番めの札の真ん中。
inline CPoint labelOf(ParamId id, int n) {
    const auto* i = findItem(layout::kSlide, id);
    REQUIRE((i != nullptr));
    double x = i->x;
    for (int k = 0; k < n; ++k) x += i->cuts[k];
    return CPoint(x + i->cuts[n] / 2, i->y + i->h / 2);
}
inline CPoint tabOf(int track) {
    const auto& i = layout::kTab[track];
    return CPoint(i.x + i.w / 2, i.y + i.h / 2);
}

// OS が持つ、左右のボタンの状態を作る。
inline void setButtons(bool isLeftDown, bool isRightDown) {
    // OS が本物の状態を後から書き戻すことがあるので、読んで合うまで書き直す。
    for (int i = 0; i < 100; ++i) {
        BYTE keys[256];
        GetKeyboardState(keys);
        keys[VK_LBUTTON] = isLeftDown ? 0x80 : 0;
        keys[VK_RBUTTON] = isRightDown ? 0x80 : 0;
        SetKeyboardState(keys);
        if ((GetKeyState(VK_LBUTTON) < 0) == isLeftDown && (GetKeyState(VK_RBUTTON) < 0) == isRightDown) return;
    }
    FAIL("ボタンの状態を作れない");
}

struct Mouse {
    VSTGUI::CFrame& frame;
    double scale = 1.0;
    VSTGUI::Modifiers modifiers{};

    template <class E>
    void send(E& e, CPoint at) {
        e.mousePosition = CPoint(at.x * scale, at.y * scale);
        e.modifiers = modifiers;
        frame.dispatchEvent(e);
    }
    bool down(CPoint at, uint32_t clicks = 1, VSTGUI::MouseButton b = VSTGUI::MouseButton::Left) {
        VSTGUI::MouseDownEvent e({}, b);
        e.clickCount = clicks;
        send(e, at);
        return e.consumed;
    }
    void move(CPoint at, VSTGUI::MouseButton b = VSTGUI::MouseButton::Left) {
        VSTGUI::MouseMoveEvent e({}, b);
        send(e, at);
    }
    void up(CPoint at) {
        setButtons(false, false);  // 画面は、左が離れたかを OS に聞く。人が本物の左を押していても離れたことにする
        VSTGUI::MouseUpEvent e({}, VSTGUI::MouseButton::Left);
        send(e, at);
    }
    void click(CPoint at, uint32_t clicks = 1) {
        CHECK(down(at, clicks));
        up(at);
    }
    void wheel(CPoint at, double delta) {
        VSTGUI::MouseWheelEvent e;
        e.deltaY = delta;
        send(e, at);
    }
};

// 溜まった遅延更新とタイマーを流す。
inline void pump(int ms) {
    const ULONGLONG until = GetTickCount64() + static_cast<ULONGLONG>(ms);
    do {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(5);
    } while (GetTickCount64() < until);
}
// 決まった時間ではなく、起きるまで待つ(混んだ機械では、タイマーが遅れる)。
inline bool isTrueSoon(const std::function<bool()>& condition) {
    for (const ULONGLONG until = GetTickCount64() + 5000; !condition();) {
        if (GetTickCount64() >= until) return false;
        pump(0);
    }
    return true;
}

struct Picture {
    VSTGUI::SharedPointer<VSTGUI::CBitmap> bitmap;
    std::vector<uint32_t> pixels;
    int width = 0;

    uint32_t at(double x, double y, double scale = 1) const {
        return pixels.at(static_cast<std::size_t>(static_cast<int>(y * scale) * width + static_cast<int>(x * scale)));
    }
    void save(const std::string& path) const {
        const auto png =
            VSTGUI::getPlatformFactory().createBitmapMemoryPNGRepresentation(bitmap->getPlatformBitmap());
        std::ofstream(path, std::ios::binary)
            .write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    }
};

inline uint32_t rgb(layout::Color c) {
    return (static_cast<uint32_t>(c.r) << 16) | (static_cast<uint32_t>(c.g) << 8) | c.b;
}

inline Picture paint(CPoint size, const std::function<void(VSTGUI::CDrawContext&)>& draw) {
    Picture p;
    p.bitmap = VSTGUI::renderBitmapOffscreen(size, 1.0, draw);
    REQUIRE((p.bitmap != nullptr));
    auto access = VSTGUI::owned(VSTGUI::CBitmapPixelAccess::create(p.bitmap, false));
    REQUIRE((access != nullptr));
    p.width = static_cast<int>(access->getBitmapWidth());
    bool isOpaque = true;
    for (uint32_t y = 0; y < access->getBitmapHeight(); ++y) {
        for (uint32_t x = 0; x < access->getBitmapWidth(); ++x) {
            VSTGUI::CColor c;
            access->setPosition(x, y);
            access->getColor(c);
            isOpaque = isOpaque && c.alpha == 255;
            p.pixels.push_back(rgb({c.red, c.green, c.blue}));
        }
    }
    CHECK(isOpaque);  // 塗り残しが無い
    return p;
}

inline Picture screenshot(const Window& w) {
    VSTGUI::CFrame& frame = w.frame();
    const CRect all(CPoint(0, 0), frame.getViewSize().getSize());
    return paint(all.getSize(), [&](VSTGUI::CDrawContext& c) { frame.drawRect(&c, all); });
}

inline std::size_t differences(const Picture& a, const Picture& b) {
    REQUIRE(a.pixels.size() == b.pixels.size());
    std::size_t n = 0;
    for (std::size_t i = 0; i < a.pixels.size(); ++i) n += a.pixels[i] != b.pixels[i];
    return n;
}

}  // namespace gui_host
