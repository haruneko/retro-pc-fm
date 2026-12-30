#include "gui/editor.h"

#define NOMINMAX
#include <windows.h>

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gui/canvas.h"
#include "gui/clipboard.h"
#include "gui/fm_views.h"
#include "gui/value_entry.h"
#include "gui/views.h"
#include "gui/voice_list.h"
#include "rpf/tones.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/events.h"
#include "vstgui/lib/platform/iplatformframe.h"
#include "vstgui/plugin-bindings/vst3editor.h"
#include "vstgui/uidescription/uiattributes.h"

using namespace VSTGUI;

namespace rpf::gui {

namespace {

constexpr char kTemplate[] = "view";
constexpr std::uint32_t kRedrawMs = 100;  // 【仮】倍率が変わった後、もう一度描き直すまで(前作の DESIGN §7.4)
constexpr std::uint32_t kTickMs = 33;     // 明かりと、値の写しを見る間隔
constexpr ULONGLONG kStrayMs = 500;       // CH 4-16 の印が点いている長さ

// 部品とパラメータの結び付けは VST3Editor がする。ここは部品の生成、薄い表示と明かりの更新、
// マウスの振り分け、数値の入力欄と音色の一覧の開け閉め、描き直し。
class Editor final : public VST3Editor, public PartHost, private DetailHost {
public:
    explicit Editor(Plugin& plugin)
        : VST3Editor(&plugin, kTemplate, "editor.uidesc"), plugin_(plugin) {}

    bool isValid() const { return getUIDescription()->getViewAttributes(kTemplate) != nullptr; }

    CView* createView(const UIAttributes& attributes, const IUIDescription*) override {
        const std::string* name = attributes.getAttributeValue(IUIDescription::kCustomViewName);
        CPoint origin, size;
        if (!name || !attributes.getPointAttribute("origin", origin) ||
            !attributes.getPointAttribute("size", size)) {
            return nullptr;
        }
        int32_t index = 0;
        attributes.getIntegerAttribute("index", index);
        const CRect area(origin, size);
        CView* view = createPart(*name, index, area, this, *this);
        return view ? view : createFmPart(*name, index, area, this, *this, *this);
    }

    // どこから変わった値も、部品に写った時にここに来る。基底に任せると、掴んでいる間に音色変更などで
    // 変わった値まで、利用者の編集としてホストへ送ってしまう。送るのは sendValue だけ。
    void valueChanged(CControl*) override { refreshParts(); }

    bool PLUGIN_API open(void* parent, const PlatformType& type) override {
        // 閉じた画面を、ホストがそのまま開き直すことがある。閉じる前と閉じていた間のことは見せない。
        ignoredNotes_ = plugin_.ignoredNoteCount();
        isStray_ = false;
        message_.clear();
        readLights();
        if (!VST3Editor::open(parent, type)) return false;
        CView* root = getFrame()->getView(0);
        if (auto* container = root ? root->asViewContainer() : nullptr) {
            entry_ = std::make_unique<ValueEntry>(*getController(), *container, static_cast<HWND>(parent),
                                                  [this] { refreshParts(); },
                                                  [this](ParamId id, bool isBackward) { moveEntry(id, isBackward); });
            // 一番上に重ねる。
            list_ = new VoiceList(CRect(0, 0, layout::kWidth, layout::kHeight), [this, parent] {
                getFrame()->doAfterEventProcessing([parent] { SetFocus(static_cast<HWND>(parent)); });
            });
            container->addView(list_);
        }
        tick_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) { tick(); }, kTickMs);
        return true;
    }

    void PLUGIN_API close() override {
        tick_ = nullptr;
        entry_ = nullptr;  // 開いていれば確定する
        if (list_) list_->close();
        list_ = nullptr;
        redraw_ = nullptr;
        endGrab();
        // 基底は先に結び付きを切るので、操作の途中で閉じると終わりがホストに伝わらない。
        forEachPart([](CView* view) {
            auto* control = dynamic_cast<CControl*>(view);
            while (control && control->isEditing()) control->endEdit();
        });
        VST3Editor::close();
    }

    Steinberg::tresult PLUGIN_API setContentScaleFactor(ScaleFactor factor) override {
        if (entry_) entry_->commitAndReturnFocus();  // OS の入力欄は大きさの変更に追従しない
        const Steinberg::tresult result = VST3Editor::setContentScaleFactor(factor);
        // 窓を作る前に大きさを尋ねるホストにも、拡大後の大きさを答える。
        if (!getFrame()) {
            CPoint size, unused;
            getEditorSizeConstrains(size, unused);
            rect.right = rect.left + static_cast<Steinberg::int32>(size.x * getAbsScaleFactor());
            rect.bottom = rect.top + static_cast<Steinberg::int32>(size.y * getAbsScaleFactor());
        }
        redrawAll();
        return result;
    }

    Steinberg::tresult PLUGIN_API onSize(Steinberg::ViewRect* newSize) override {
        const Steinberg::tresult result = VST3Editor::onSize(newSize);
        redrawAll();
        return result;
    }

    // フレームは、部品より先にここへ渡す。位置は表示倍率を戻した後の座標。
    void onMouseEvent(MouseEvent& event, CFrame* source) override {
        // 窓の上に物が出ただけでも、OS は「動いた」を同じ位置で送る。鍵で選んだ行の色を消さないよう、捨てる。
        const bool isStill = event.type == EventType::MouseMove && event.mousePosition == mouse_;
        mouse_ = event.mousePosition;
        const bool isPress = event.type == EventType::MouseDown;
        if (list_ && list_->isOpen()) {
            if (isPress) isListPressed_ = true;
            event.consumed = isStill;
            return;  // 一覧が受ける。ホストのメニューも出さない
        }
        // 一覧を閉じた押しがダブルクリックの 1 回めなら、2 回めを下の部品に渡さない。
        if (isPress && std::exchange(isListPressed_, false) && castMouseDownEvent(event).clickCount > 1) {
            event.consumed = true;
            castMouseDownEvent(event).ignoreFollowUpMoveAndUpEvents(true);
            return;
        }
        if (grabbed_ && handleGrab(event)) return;
        if (event.type == EventType::MouseDown) showMessage({});
        if (entry_ && event.type == EventType::MouseDown && handlePress(event)) return;
        VST3Editor::onMouseEvent(event, source);
    }

private:
    // 掴んでいる間のマウスは、フレームに任せずここで受けて部品へ渡す。フレームは、どのボタンが
    // 離れても掴みを終えてしまうため(前作の DESIGN §7.4「掴んでいる間」)。
    bool handleGrab(MouseEvent& event) {
        const bool hasLeft = event.buttonState.has(MouseButton::Left);
        if (event.type == EventType::MouseMove) {
            // 窓の外などで離されると、離れた通知が来ないことがある。
            if (!hasLeft) {
                endGrab();
                return false;
            }
            grabbed_->dragTo(event.mousePosition, event.modifiers.has(ModifierKey::Shift));
        } else if (event.type == EventType::MouseDown) {
            if (event.buttonState.isLeft()) {  // 離れた通知が来ていなかった
                endGrab();
                return false;
            }
        } else if (event.type == EventType::MouseUp) {
            // 離れたボタンも buttonState に入っているが、サイドボタンだけは入らない。左だけに見えても
            // 左が離れたとは限らないので、まだ押されているかを OS に聞く。
            if (hasLeft && GetKeyState(VK_LBUTTON) < 0) {
                // この後 VSTGUI が窓のマウスの捕まえを外すので、済んでから捕まえ直す。
                recapture_ = makeOwned<CVSTGUITimer>(
                    [this](CVSTGUITimer* self) {
                        self->stop();
                        if (grabbed_) SetCapture(window());
                    },
                    1);
            } else {
                endGrab();
            }
        } else {
            return false;
        }
        event.consumed = true;
        return true;
    }

    // どのボタンでも、まず欄を確定する。その後は普通の扱い(前作の DESIGN §7.5「マウスを押した時」)。
    bool handlePress(MouseEvent& event) {
        entry_->commit();
        if (event.buttonState.isRight()) {
            if (NumberView* view = numberAt(event.mousePosition)) {
                openEntry(*view);
                event.consumed = true;
                castMouseDownEvent(event).ignoreFollowUpMoveAndUpEvents(true);  // 窓にマウスを捕まえさせない
                return true;
            }
        }
        entry_->returnFocusAfterPress();
        return false;
    }

    void showMessage(std::string message) {
        message_ = std::move(message);
        refreshParts();
    }

    // ---- 音色の一覧、登録、戻す
    std::string voiceText(int track) const override { return plugin_.voiceText(track - 1); }
    void openVoices(int track, const layout::Rect& anchor) override { openList(track, anchor, false); }

    void openList(int track, const layout::Rect& anchor, bool isStore) {
        finishEdits();
        VoiceList::Content content;
        content.isStore = isStore;
        content.current = plugin_.toneNumber(track - 1);
        if (!isStore) {
            for (int n = 0; n < kFirstUserTone; ++n)
                if (presetTone(n)) content.presets.push_back(n);
            if (const auto& before = plugin_.toneBeforePick(track - 1)) content.back = plugin_.voiceText(*before);
        }
        const StoredMarks isStored = plugin_.storedMarks();
        content.isStored.assign(isStored.begin(), isStored.end());
        listTrack_ = track;
        // 押したことで閉じた入力欄が、この後でキーの行き先を親の窓へ戻す。それが済んでから開く。
        getFrame()->doAfterEventProcessing([this, list = shared(list_), track, anchor, content = std::move(content)] {
            if (!list->isAttached()) return;
            SetFocus(window());
            list->open(anchor, content, [this, track, anchor, isStore = content.isStore](int picked) {
                onPick(track, anchor, isStore, picked);
            });
        });
    }

    void onPick(int track, const layout::Rect& anchor, bool isStore, int picked) {
        if (picked == VoiceList::kStore) {
            openList(track, anchor, true);
        } else if (picked == VoiceList::kBack) {
            const auto& before = plugin_.toneBeforePick(track - 1);
            if (!before) return;  // もう 1 つの画面で戻した
            std::string message = "Back to " + plugin_.voiceText(*before);
            plugin_.restoreTone(track - 1);
            showMessage(std::move(message));
        } else if (isStore) {
            plugin_.storeTone(track - 1, picked - kFirstUserTone);
            showMessage("Stored TRACK " + std::to_string(track) + " to " + voiceDigits(picked));
        } else {
            plugin_.pickTone(track - 1, picked);
            refreshParts();
        }
    }

    // ---- 詳細のボタン(FM だけ)
    void onButton(const layout::ScreenButton& button) override {
        const int track = button.part.track;
        const std::string_view action = button.action;
        finishEdits();
        if (action == "store") {
            openList(track, {button.x, button.y, button.w, button.h}, true);
        } else if (action == "copy") {
            const bool isCopied = writeClipboard(window(), plugin_.copyTone(track - 1));
            showMessage(isCopied ? "Copied the voice as text" : "Could not open the clipboard. Nothing was copied");
        } else {
            const std::optional<std::string> text = readClipboard(window());
            const bool isPasted = text && plugin_.pasteTone(track - 1, *text);
            showMessage(isPasted ? "Pasted the voice"
                                 : "Could not read a voice from the clipboard. Nothing was changed");
        }
    }

    // 続いているホイールの操作を終える。音色が変わるより前に、終わりをホストへ伝える。
    void finishEdits() {
        forEachPart([](CView* view) {
            if (auto* number = dynamic_cast<NumberView*>(view)) number->finishEdit();
        });
    }

    void openEntry(NumberView& view) {
        view.finishEdit();
        entry_->open(view.id(), view.entryRect());
        refreshParts();
    }

    // 入力欄の Tab。確定して、見えている次(前)の欄へ進む。端では反対の端へ回る。
    void moveEntry(ParamId from, bool isBackward) {
        std::vector<NumberView*> stops;
        std::size_t at = 0;
        bool isFound = false;
        forEachPart(
            [&](CView* view) {
                auto* number = dynamic_cast<NumberView*>(view);
                if (!number || !number->isTabStop()) return;
                if (number->id() == from) {
                    at = stops.size();
                    isFound = true;
                }
                stops.push_back(number);
            },
            true);
        if (isFound) openEntry(*stops[(at + (isBackward ? stops.size() - 1 : 1)) % stops.size()]);
    }

    void endGrab() {
        if (!grabbed_) return;
        NumberView* view = grabbed_;
        grabbed_ = nullptr;
        recapture_ = nullptr;
        if (GetCapture() == window()) ReleaseCapture();
        view->finishEdit();
        showCursor(cursor_);
    }

    void onGrab(NumberView& view) override {
        grabbed_ = &view;
        SetCapture(window());
    }

    void showCursor(CCursorType cursor) override {
        cursor_ = cursor;
        if (!grabbed_ && getFrame()) getFrame()->setCursor(cursor);
    }

    HWND window() const {
        return static_cast<HWND>(getFrame()->getPlatformFrame()->getPlatformRepresentation());
    }

    // 倍率や窓の大きさが変わったら、全体を描き直す。ホストが窓を後から変えることがあるので、少し後にもう一度。
    void redrawAll() {
        if (!getFrame()) return;
        getFrame()->invalid();
        redraw_ = makeOwned<CVSTGUITimer>(
            [this](CVSTGUITimer* self) {
                self->stop();
                getFrame()->invalid();
            },
            kRedrawMs);
    }

    void sendValue(CControl& control) override {
        VST3Editor::valueChanged(&control);
        refreshParts();
    }

    const std::string& message() const override { return message_; }
    bool ignoresWheel() const override { return grabbed_ || (entry_ && entry_->isOpen()); }
    bool isTyped(ParamId id) const override { return entry_ && entry_->isOpenFor(id); }

    double valueOf(ParamId id) const override {
        return plugin_.getParamNormalized(static_cast<Steinberg::Vst::ParamID>(id));
    }

    int shownTrack() const override { return plugin_.shownTrack() + 1; }
    void showTrack(int track) override {
        plugin_.showTrack(track - 1);
        followTrack();
        refreshParts();
    }

    // 見ているトラックが変わったら、隠れる欄の入力を確定し、一覧を閉じる。同じプラグインのほかの画面からも変わる。
    void followTrack() {
        if (track_ == plugin_.shownTrack()) return;
        track_ = plugin_.shownTrack();
        if (entry_) entry_->commit();
        if (list_) list_->close();
    }

    bool isLit(layout::LampKind lamp, int track) const override {
        switch (lamp) {
            case layout::LampKind::Stray: return isStray_;
            case layout::LampKind::Track: return isTrackLit_[static_cast<std::size_t>(track - 1)];
            case layout::LampKind::Slot: break;
        }
        // 値が変われば、待たずに描き直しの印が付くので、今の値を見る。
        // Slot Detune が 1 つでも 0 でないか。Track 3 にしか無い。
        for (int op = 0; op < kNumOps; ++op) {
            const ParamId id = slotDetuneParam(op);
            if (normalizedToPlain(id, valueOf(id)) != 0.0) return true;
        }
        return false;
    }

    // 音の側から来るものは、知らせが来ないので、決まった間隔で見に行く。
    void tick() {
        plugin_.syncTones();
        readLights();
        followTrack();
        if (list_ && list_->isOpen()) list_->setCurrent(plugin_.toneNumber(listTrack_ - 1));
        refreshParts();
    }

    // 描く時に毎回読みに行くと、描き直しの印を付けた時と違う明かりを描き、そのまま残ることがある。
    void readLights() {
        for (int t = 0; t < kNumTracks; ++t) isTrackLit_[static_cast<std::size_t>(t)] = plugin_.isTrackActive(t);
        const unsigned ignored = plugin_.ignoredNoteCount();
        if (ignored > ignoredNotes_) {
            strayAt_ = GetTickCount64();
            isStray_ = true;
        } else if (isStray_ && GetTickCount64() - strayAt_ >= kStrayMs) {
            isStray_ = false;
        }
        ignoredNotes_ = ignored;
    }

    // 入れ物も、その中の部品もたどる。onlyVisible なら、見えていない部品と入れ物を飛ばす。
    template <class F>
    static void forEachIn(CViewContainer& container, bool onlyVisible, F& f) {
        container.forEachChild([&](CView* view) {
            if (onlyVisible && !view->isVisible()) return;
            f(view);
            if (auto* inner = view->asViewContainer()) forEachIn(*inner, onlyVisible, f);
        });
    }
    template <class F>
    void forEachPart(F f, bool onlyVisible = false) {
        CView* root = getFrame() ? getFrame()->getView(0) : nullptr;
        if (auto* container = root ? root->asViewContainer() : nullptr) forEachIn(*container, onlyVisible, f);
    }

    void refreshParts() {
        forEachPart([](CView* view) {
            if (auto* part = dynamic_cast<PartView*>(view)) part->refresh();
        });
    }

    NumberView* numberAt(const CPoint& at) {
        NumberView* found = nullptr;
        forEachPart(
            [&](CView* view) {
                auto* number = dynamic_cast<NumberView*>(view);
                if (number && toRect(number->typingArea()).pointInside(at)) found = number;
            },
            true);
        return found;
    }

    Plugin& plugin_;
    std::unique_ptr<ValueEntry> entry_;  // 画面が開いている間だけある
    VoiceList* list_ = nullptr;          // 同じ。持ち主はフレーム
    int listTrack_ = 1;                  // 一覧が開いているトラック
    bool isListPressed_ = false;         // 前の押しは、一覧が受けた
    std::string message_;
    CPoint mouse_;  // 前のマウスの通知の位置
    NumberView* grabbed_ = nullptr;
    CCursorType cursor_ = kCursorDefault;
    SharedPointer<CVSTGUITimer> recapture_;
    SharedPointer<CVSTGUITimer> redraw_;
    SharedPointer<CVSTGUITimer> tick_;
    std::array<bool, kNumTracks> isTrackLit_{};
    unsigned ignoredNotes_ = 0;  // 前に見た時の数
    int track_ = plugin_.shownTrack();
    ULONGLONG strayAt_ = 0;
    bool isStray_ = false;
};

}  // namespace

Steinberg::IPlugView* createEditor(Plugin& plugin) {
    auto* editor = new Editor(plugin);
    if (editor->isValid()) return editor;
    editor->release();
    return nullptr;
}

}  // namespace rpf::gui
