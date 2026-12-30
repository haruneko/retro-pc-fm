// 画面の部品、薄い表示、明かり、絵、表示倍率、開閉。数値の入力欄は test_gui_entry.cpp。
#include "gui_host.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string_view>

#include "gui/views.h"
#include "ids.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "tone_params.h"
#include "vstgui/lib/controls/ctextedit.h"

using namespace gui_host;

namespace {

namespace color = layout::color;

constexpr std::pair<int, int> kSize(static_cast<int>(layout::kWidth), static_cast<int>(layout::kHeight));
const CPoint kNowhere(400, 30);  // 部品の無い所

const ParamId kArpTime = ParamId::ArpTime, kBend = ParamId::BendRange;
using rpf::OpParam;
// track は 0〜2、op は 0〜3。
ParamId op(int track, int n, OpParam p) { return rpf::opParam(track, n, p); }
const ParamId kDelay = local(0, TrackParam::VibDelay), kLevel = local(0, TrackParam::EchoLevel);

using Plains = std::vector<std::pair<ParamId, double>>;

// 画面に出る値を全部、初めとも mock の既定とも違う値にしたもの。
Plains movedState() {
    Plains s{{ParamId::ArpMode, 0},   {ParamId::ArpTime, 87.5}, {ParamId::ArpSync, 3},  {ParamId::ArpOrder, 1},
             {ParamId::BendRange, 12}, {ParamId::VolumeSteps, 1}, {ParamId::Velocity, 0}, {ParamId::EchoTime, 1234.5},
             {ParamId::EchoEnd, 1}};
    for (int t = 0; t < 3; ++t) {
        const auto add = [&](TrackParam p, double v) { s.emplace_back(local(t, p), v); };
        add(TrackParam::Volume, 100 - 30 * t);
        add(TrackParam::Brightness, 12 - 20 * t);
        add(TrackParam::Attack, -31 + 8 * t);
        add(TrackParam::Decay, 7 * t - 3);
        add(TrackParam::Release, 15 - 5 * t);
        add(TrackParam::Vib, t != 1);
        add(TrackParam::VibDelay, 150 + 900 * t);
        add(TrackParam::VibRate, 2.5 + 7 * t);
        add(TrackParam::VibDepth, 35 + 60 * t);
        add(TrackParam::DetuneSw, t != 2);
        add(TrackParam::Detune, -64 + 50 * t);
        add(TrackParam::Echo, t != 0);
        add(TrackParam::EchoLevel, -12.5 + 5 * t);
        add(TrackParam::Arp, t == 0);
        add(TrackParam::Alg, 5 + t);
        add(TrackParam::Fb, 3 - t);
        for (int n = 0; n < 4; ++n) {
            const auto addOp = [&](OpParam p, double v) { s.emplace_back(op(t, n, p), v); };
            addOp(OpParam::Ar, 28 - 5 * n - t);
            addOp(OpParam::Dr, 3 * n + 4 * t);
            addOp(OpParam::Sr, 11 + n - 3 * t);
            addOp(OpParam::Rr, 4 * n + t);
            addOp(OpParam::Sl, 15 - 4 * n - t);
            addOp(OpParam::Tl, 20 + 30 * n + 5 * t);
            addOp(OpParam::Ks, (n + t) % 4);
            addOp(OpParam::Ml, 3 * n + 2 * t);
            addOp(OpParam::Dt, (n + t) % 7 - 3);
            addOp(OpParam::SsgEg, (3 * n + 2 * t) % 9);
        }
    }
    s.emplace_back(rpf::slotDetuneParam(1), -40);
    s.emplace_back(rpf::slotDetuneParam(2), 200);
    return s;
}
// 表示の文字が一番長くなる値。
Plains longestState() {
    Plains s{{ParamId::ArpTime, 200}, {ParamId::BendRange, 24}, {ParamId::EchoTime, 2000}};
    for (int t = 0; t < 3; ++t) {
        for (auto [p, v] : {std::pair{TrackParam::Brightness, -32.}, {TrackParam::Attack, -31.}, {TrackParam::Decay, -31.},
                            {TrackParam::Release, -15.}, {TrackParam::VibDelay, 2000.}, {TrackParam::VibRate, 20.},
                            {TrackParam::VibDepth, 200.}, {TrackParam::Detune, -64.}, {TrackParam::EchoLevel, -15.},
                            {TrackParam::Vib, 1.}, {TrackParam::Echo, 1.}, {TrackParam::DetuneSw, 1.}}) {
            s.emplace_back(local(t, p), v);
        }
        for (int n = 0; n < 4; ++n) {
            for (auto [p, v] : {std::pair{OpParam::Ar, 31.}, {OpParam::Dr, 31.}, {OpParam::Sr, 31.}, {OpParam::Rr, 15.},
                                {OpParam::Sl, 15.}, {OpParam::Tl, 127.}, {OpParam::Ks, 3.}, {OpParam::Ml, 15.},
                                {OpParam::Dt, -3.}, {OpParam::SsgEg, 0.}}) {
                s.emplace_back(op(t, n, p), v);
            }
        }
    }
    for (int n = 0; n < 4; ++n) s.emplace_back(rpf::slotDetuneParam(n), -255);
    return s;
}
Plains polyState() {
    Plains s = movedState();
    s.emplace_back(ParamId::Mode, 1);
    return s;
}

// 利用者に見せた絵(ui/compare-mock.png)の値。Track 2 は 004 Brass、Track 3 は 014 Pluck。
Plains pictureState() {
    Plains s;
    for (const auto& [track, number] : {std::pair{1, 3}, std::pair{2, 13}}) {
        const rpf::TrackTone called = rpf::calledTone(track, number, *rpf::presetTone(number));
        s.emplace_back(local(track, TrackParam::Program), number);
        for (int i = 0; i < rpf::toneParamCount(track); ++i)
            s.emplace_back(rpf::toneParam(track, i), called.values[static_cast<std::size_t>(i)]);
    }
    s.insert(s.end(), {{local(0, TrackParam::Volume), 121},   {local(0, TrackParam::Brightness), 8},
                       {local(0, TrackParam::Decay), -10},    {local(0, TrackParam::Release), 6},
                       {local(0, TrackParam::Vib), 1},        {op(0, 3, OpParam::Ml), 2},
                       {local(1, TrackParam::Volume), 112},   {local(1, TrackParam::Attack), 6},
                       {local(1, TrackParam::DetuneSw), 1},   {local(1, TrackParam::Detune), 3},
                       {local(2, TrackParam::Volume), 118},   {local(2, TrackParam::Arp), 1},
                       {local(2, TrackParam::Echo), 1},       {rpf::slotDetuneParam(1), 24}});
    return s;
}

void setAll(Synth& s, const Plains& values) {
    for (const auto& p : rpf::paramTable()) s.set(p.id, p.defaultPlain);
    for (const auto& [id, v] : values) s.set(id, v);
}

// 薄いか。つまみ、札、面の、文字に重ならない所の色で見る。
struct Eye {
    const Window& w;
    Synth& s;
    bool isDim(ParamId id) const {
        const Picture p = screenshot(w);
        if (const auto* i = findItem(layout::kHFader, id))
            return p.at(i->x + 7 + (i->w - 14) * s.get(id) - 4, i->y + i->h / 2) == rgb(color::knobOff);
        if (const auto* i = findItem(layout::kVFader, id))
            return p.at(i->x + i->w / 2 - 8, i->y + 8 + (i->h - 16) * (1 - s.get(id)) + 3) == rgb(color::knobOff);
        if (const auto* i = findItem(layout::kSlide, id)) return p.at(i->x, i->y + 1) == rgb(color::knobOffEdge);
        if (const auto* i = findItem(layout::kToggle, id)) return p.at(i->x, i->y + 1) == rgb(color::bodyShade);
        const auto* i = findItem(layout::kMenu, id);
        REQUIRE((i != nullptr));
        return p.at(i->x + 2, i->y + 2) == rgb(color::knobOff);
    }
    // 文字のある範囲に、その色の画素があるか。
    bool hasInk(CRect area, layout::Color c) const {
        const Picture p = screenshot(w);
        for (double y = area.top; y < area.bottom; ++y)
            for (double x = area.left; x < area.right; ++x)
                if (p.at(x, y) == rgb(c)) return true;
        return false;
    }
};

bool isTabLit(const Window& w, int track) {
    const auto& i = layout::kTab[track];
    return screenshot(w).at(i.x + 13, i.y + 12) == rgb(color::ledOn);
}
bool isTabPicked(const Window& w, int track) {
    const auto& i = layout::kTab[track];
    return screenshot(w).at(i.x + 2, i.y + 2) == rgb(color::slot);
}
bool isLampLit(const Window& w, layout::LampKind kind) {
    const auto* i = std::find_if(std::begin(layout::kLamp), std::end(layout::kLamp),
                                 [&](const auto& l) { return l.lamp == kind; });
    REQUIRE((i != std::end(layout::kLamp)));
    return screenshot(w).at(i->x + 4, i->y + 4) == rgb(color::ledOn);
}

}  // namespace

// ---- 部品とパラメータ

TEST_CASE("画面: 開くと原本の大きさで、全部の部品がパラメータに結び付く") {
    Synth s;
    CHECK((s.plugin->createView("other") == nullptr));
    setAll(s, movedState());
    Window w(s.createView());
    CHECK(w.size() == kSize);
    std::set<int> tags;
    const auto collect = [&](VSTGUI::CView* v) {
        auto* c = dynamic_cast<VSTGUI::CControl*>(v);
        if (!c || c->getTag() < 0) return;
        const int id = c->getTag();
        CAPTURE(id);
        CHECK(tags.insert(id).second);
        REQUIRE((rpf::findParam(global(id)) != nullptr));
        CHECK(c->getValueNormalized() == doctest::Approx(s.get(global(id))));
    };
    forEachView(w.root(), collect);
    CHECK(tags.size() == 10 + 3 * 15 + 3 * 42 + 4);  // 全体、Simple、音色、Slot Detune
    pump(60);
    CHECK(s.log.edits.empty());  // 開いただけでは何も書き込まない
}

TEST_CASE("画面: 原本のパラメータの番号は、詳細も含めて全部、中核の表にある") {
    const auto check = [](const auto& items) {
        for (const auto& i : items) {
            CAPTURE(i.param);
            CHECK((rpf::findParam(global(i.param)) != nullptr));
        }
    };
    check(layout::kHFader);
    check(layout::kVFader);
    check(layout::kSlide);
    check(layout::kMenu);
    check(layout::kToggle);
    check(layout::kPush);
    check(layout::kVoice);
    check(layout::kCell);
    check(layout::kCellMenu);
    check(layout::kAlgorithm);
    for (const auto& i : layout::kSlide) CHECK(rpf::findParam(global(i.param))->stepCount == i.count - 1);
    const auto conditions = [](const auto& items) {
        for (const auto& i : items) {
            for (const auto& c : i.part.dim) {
                CAPTURE(c.param);
                CHECK((rpf::findParam(global(c.param + (c.isEveryTrack ? 1000 : 0))) != nullptr));
            }
        }
    };
    conditions(layout::kText);
    conditions(layout::kHFader);
    conditions(layout::kVFader);
    conditions(layout::kCell);
}

// 原本とは別に書いた対応表。画面のほかのテストは場所も番号も原本から取るので、原本の取り違えはここで見つける。
TEST_CASE("画面: 見出しと名前の所にある部品が、その名前のパラメータを動かす") {
    // その場所にある部品の番号。無ければ -1
    const auto paramAt = [](int track, bool isDetail, double x, double y) {
        int found = -1;
        const auto look = [&](const auto& items) {
            for (const auto& i : items) {
                if (i.part.track == track && i.part.isDetail == isDetail && x >= i.x && x < i.x + i.w && y >= i.y &&
                    y < i.y + i.h) {
                    found = i.param;
                }
            }
        };
        look(layout::kHFader);
        look(layout::kSlide);
        look(layout::kMenu);
        look(layout::kPush);
        look(layout::kCell);
        look(layout::kCellMenu);
        return found;
    };
    const auto textOf = [](int track, bool isDetail, std::string_view text) {
        const auto* found = std::find_if(std::begin(layout::kText), std::end(layout::kText), [&](const auto& i) {
            return i.part.track == track && i.part.isDetail == isDetail && i.text == text;
        });
        REQUIRE((found != std::end(layout::kText)));
        return CPoint(found->x, found->y);
    };
    // 見出しから見た、部品の中の 1 点
    const struct {
        const char* text;
        CPoint offset;
        ParamId id;
    } heads[] = {{"MODE", {5, 10}, ParamId::Mode},
                 {"ARP SPEED", {5, 10}, ParamId::ArpMode},
                 {"ARP SPEED", {5, 45}, ParamId::ArpTime},
                 {"Sync", {95, -5}, ParamId::ArpSync},
                 {"BEND RANGE", {5, 10}, ParamId::BendRange},
                 {"ECHO", {60, -5}, ParamId::EchoEnd},
                 {"ECHO", {5, 20}, ParamId::EchoTime},
                 {"VELOCITY", {5, 10}, ParamId::Velocity},
                 {"VOLUME STEPS", {5, 10}, ParamId::VolumeSteps}};
    for (const auto& h : heads) {
        CAPTURE(h.text);
        const CPoint at = textOf(0, false, h.text) + h.offset;
        CHECK(paramAt(0, false, at.x, at.y) == static_cast<int>(h.id));
    }

    const std::map<std::string_view, TrackParam> names{
        {"Brightness", TrackParam::Brightness}, {"Attack", TrackParam::Attack},   {"Decay", TrackParam::Decay},
        {"Release", TrackParam::Release},       {"Delay", TrackParam::VibDelay},  {"Rate", TrackParam::VibRate},
        {"Depth", TrackParam::VibDepth},        {"Amount", TrackParam::Detune},   {"Level", TrackParam::EchoLevel},
        {"VIB", TrackParam::Vib},               {"DETUNE", TrackParam::DetuneSw}, {"ECHO", TrackParam::Echo},
        {"ARP", TrackParam::Arp}};
    const auto checkNames = [&](const auto& items) {
        for (const auto& i : items) {
            CAPTURE(i.label);
            REQUIRE(names.count(i.label) == 1);
            CHECK(i.param == static_cast<int>(local(i.part.track - 1, names.at(i.label))));
        }
    };
    checkNames(layout::kVFader);
    checkNames(layout::kToggle);

    const std::pair<const char*, OpParam> columns[] = {
        {"AR", OpParam::Ar}, {"DR", OpParam::Dr}, {"SR", OpParam::Sr}, {"RR", OpParam::Rr}, {"SL", OpParam::Sl},
        {"TL", OpParam::Tl}, {"KS", OpParam::Ks}, {"ML", OpParam::Ml}, {"DT", OpParam::Dt}, {"SSG-EG", OpParam::SsgEg}};
    for (int t = 0; t < 3; ++t) {
        CAPTURE(t);
        const CPoint volume = textOf(t + 1, false, "Volume"), alg = textOf(t + 1, true, "ALG"),
                     fb = textOf(t + 1, true, "FB");
        CHECK(paramAt(t + 1, false, volume.x + 60, volume.y - 5) == static_cast<int>(local(t, TrackParam::Volume)));
        CHECK(paramAt(t + 1, true, alg.x + 40, alg.y - 5) == static_cast<int>(local(t, TrackParam::Alg)));
        CHECK(paramAt(t + 1, true, fb.x + 40, fb.y - 5) == static_cast<int>(local(t, TrackParam::Fb)));
        CHECK(layout::kVoice[t].param == static_cast<int>(local(t, TrackParam::Program)));
        CHECK(layout::kAlgorithm[t].param == static_cast<int>(local(t, TrackParam::Alg)));
    }
    int rows = 0;
    for (const auto& tag : layout::kOpTag) {  // 行の頭の札 OP1〜OP4
        const int t = tag.part.track - 1;
        CAPTURE(t);
        CAPTURE(tag.op);
        const double y = tag.y + tag.h / 2;
        CHECK(tag.y == layout::kOpTag[0].y + 30 * (tag.op - 1));  // 上から番号順
        for (const auto& [text, p] : columns) {
            CAPTURE(text);
            CHECK(paramAt(t + 1, true, textOf(t + 1, true, text).x, y) == static_cast<int>(op(t, tag.op - 1, p)));
        }
        if (t == 2) {
            CHECK(paramAt(3, true, textOf(3, true, "SLOT DT").x, y) ==
                  static_cast<int>(rpf::slotDetuneParam(tag.op - 1)));
        }
        ++rows;
    }
    CHECK(rows == 12);
}

TEST_CASE("画面: スライドスイッチの札が、中核の選択肢の番号の順に並ぶ") {
    const auto label = [](ParamId id, auto choice) {
        const auto* i = findItem(layout::kSlide, id);
        REQUIRE((i != nullptr));
        return std::string(i->labels[static_cast<int>(choice)]);
    };
    CHECK(std::size(layout::kSlide) == 5);
    CHECK(label(ParamId::Mode, rpf::Mode::Track) == "Track");
    CHECK(label(ParamId::Mode, rpf::Mode::Poly) == "Poly");
    CHECK(label(ParamId::ArpMode, rpf::ArpMode::Time) == "Time");
    CHECK(label(ParamId::ArpMode, rpf::ArpMode::Sync) == "Sync");
    CHECK(label(ParamId::ArpOrder, rpf::ArpOrder::LowFirst) == "Low First");
    CHECK(label(ParamId::ArpOrder, rpf::ArpOrder::PressOrder) == "Press Order");
    CHECK(label(ParamId::EchoEnd, rpf::EchoEnd::Time) == "Time");
    CHECK(label(ParamId::EchoEnd, rpf::EchoEnd::NextNote) == "Next Note");
    CHECK(label(ParamId::VolumeSteps, rpf::VolumeSteps::Sixteen) == "16 Steps");
    CHECK(label(ParamId::VolumeSteps, rpf::VolumeSteps::Smooth) == "Smooth");
}

// これも原本とは別に書いた表(DESIGN §8.3)。
TEST_CASE("薄い表示: 部品ごとの条件が、設計の表のとおり") {
    using Conditions = std::set<std::pair<int, int>>;  // 番号と、薄くなる値。3 トラックともの条件は番号を負にする
    const auto has = [](const layout::Part& part) {
        Conditions c;
        for (const auto& i : part.dim) c.emplace(i.isEveryTrack ? -i.param : i.param, i.is);
        return c;
    };
    const std::pair<int, int> poly{100, 1};
    // Poly の間は、Track 2 と 3 の列の全部。詳細では SLOT DT だけ
    const auto inColumn = [&](const layout::Part& part, Conditions c) {
        if (part.track > 1 && !part.isDetail) c.insert(poly);
        return c;
    };
    const auto local3 = [](int track, TrackParam p) { return static_cast<int>(local(track - 1, p)); };
    const auto want = [&](const layout::Part& part, int param) {
        Conditions c;
        if (part.track == 0) {
            switch (global(param)) {
                case ParamId::ArpMode:
                case ParamId::ArpOrder: c = {poly}; break;
                case ParamId::ArpTime: c = {poly, {110, 1}}; break;
                case ParamId::ArpSync: c = {poly, {110, 0}}; break;
                case ParamId::EchoTime: c = {{171, 1}}; break;
                case ParamId::VolumeSteps: c = {{150, 0}}; break;
                default: break;
            }
            return c;
        }
        if (param >= 3900) return Conditions{poly};
        switch (static_cast<TrackParam>(param % 1000)) {
            case TrackParam::Brightness: c = {{local3(part.track, TrackParam::Alg), 7}}; break;
            case TrackParam::VibDelay:
            case TrackParam::VibRate:
            case TrackParam::VibDepth: c = {{local3(part.track, TrackParam::Vib), 0}}; break;
            case TrackParam::Detune: c = {{local3(part.track, TrackParam::DetuneSw), 0}}; break;
            case TrackParam::EchoLevel: c = {{local3(part.track, TrackParam::Echo), 0}}; break;
            case TrackParam::Arp: c = {poly}; break;
            default: break;
        }
        return inColumn(part, c);
    };
    const auto check = [&](const auto& items) {
        for (const auto& i : items) {
            CAPTURE(i.param);
            CHECK((has(i.part) == want(i.part, i.param)));
        }
    };
    check(layout::kHFader);
    check(layout::kVFader);
    check(layout::kSlide);
    check(layout::kMenu);
    check(layout::kToggle);
    check(layout::kPush);
    check(layout::kVoice);
    check(layout::kCell);
    check(layout::kCellMenu);
    for (const auto& i : layout::kText) {
        CAPTURE(i.text);
        CAPTURE(i.part.track);
        const std::string_view text = i.text;
        Conditions c;
        if (i.part.track == 0) {
            if (text == "ARP SPEED") c = {poly, {-40, 0}};
            else if (text == "Sync") c = {poly, {110, 0}};
            else if (text == "ECHO") c = {{-60, 0}};
            else if (text == "VOLUME STEPS" || text == "almost same on FM") c = {{150, 0}};
        } else if (text == "SLOT DT" && i.part.isDetail) {
            c = {poly};
        } else if (text == "Speed") {
            c = {poly, {local3(i.part.track, TrackParam::Arp), 0}};
        }
        CHECK((has(i.part) == inColumn(i.part, c)));
    }
    for (const auto& i : layout::kSpeed) {
        CHECK((has(i.part) == Conditions{poly, {local3(i.part.track, TrackParam::Arp), 0}}));
    }
}

TEST_CASE("画面: ホストが問い合わせた位置のパラメータを答える") {
    Synth s;
    Window w(s.createView());
    FUnknownPtr<IParameterFinder> finder(w.view);
    REQUIRE((finder != nullptr));
    const auto at = [&](const CPoint& c) {
        ParamID found = 0;
        const tresult r = finder->findParameter(static_cast<int32>(c.x), static_cast<int32>(c.y), found);
        return r == kResultTrue ? static_cast<int>(found) : -1;
    };
    for (const auto& i : layout::kVFader) CHECK(at(center(global(i.param))) == i.param);
    for (const auto& i : layout::kHFader) CHECK(at(center(global(i.param))) == i.param);
    for (const auto& i : layout::kToggle) CHECK(at(center(global(i.param))) == i.param);
    for (const auto& i : layout::kSlide) CHECK(at(labelOf(global(i.param), 0)) == i.param);
    for (const auto& i : layout::kVoice) CHECK(at(CPoint(i.x + 5, i.y + 5)) == i.param);
    CHECK(at(kNowhere) == -1);
}

// ---- フェーダー

TEST_CASE("縦のフェーダー: 縦ドラッグと Shift で変わり、開始・変更・終了が伝わる") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    const CPoint c = center(kDelay);
    s.setNormalized(kDelay, 0);
    CHECK(m.down(c));
    CHECK(s.log.kinds(kDelay) == "b");
    m.move(c - CPoint(0, 38));  // 溝の長さ 76 で全範囲
    CHECK(s.get(kDelay) == doctest::Approx(0.5));
    m.modifiers.add(VSTGUI::ModifierKey::Shift);
    m.move(c - CPoint(0, 76));
    CHECK(s.get(kDelay) == doctest::Approx(0.55));
    m.move(c + CPoint(30, -76));  // 横の動きは関係ない
    CHECK(s.get(kDelay) == doctest::Approx(0.55));
    m.up(c);
    CHECK(s.log.kinds(kDelay) == "bpe");
    CHECK(s.log.edits[s.log.edits.size() - 2].value == s.get(kDelay));
    m.move(c - CPoint(0, 200));  // 離した後は動かない
    CHECK(s.get(kDelay) == doctest::Approx(0.55));
}

TEST_CASE("横のフェーダー: 右へ動かすと増え、つまみがマウスに付いてくる") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    s.setNormalized(kArpTime, 0);
    const CPoint c = center(kArpTime);
    m.down(c);
    m.move(c + CPoint(52, 0));  // 溝の長さ 104 で全範囲
    CHECK(s.get(kArpTime) == doctest::Approx(0.5));
    m.move(c + CPoint(52, 40));  // 縦の動きは関係ない
    CHECK(s.get(kArpTime) == doctest::Approx(0.5));
    m.move(c + CPoint(26, 0));
    CHECK(s.get(kArpTime) == doctest::Approx(0.25));
    m.up(c);
    CHECK(s.log.kinds(kArpTime) == "bpe");
}

TEST_CASE("フェーダー: 範囲の端で止まり、ボタンの離れを見逃しても終わる") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    const CPoint c = center(kDelay);
    m.down(c);
    m.move(c - CPoint(0, 1000));
    CHECK(s.get(kDelay) == 1.0);
    m.move(c - CPoint(0, 962));  // 行き過ぎた分は溜めない
    CHECK(s.get(kDelay) == doctest::Approx(0.5));
    m.move(c, VSTGUI::MouseButton::None);
    CHECK(s.get(kDelay) == doctest::Approx(0.5));
    CHECK(s.log.kinds(kDelay) == "bpe");
}

TEST_CASE("フェーダー: 段のあるものは段の値だけを送り、ゆっくり動かしても進む") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    const CPoint c = center(kBend);
    m.down(c);
    for (int x = 1; x <= 13; ++x) m.move(c + CPoint(x, 0));  // 13 / 104 = 3 段
    m.up(c);
    CHECK(s.plain(kBend) == 5.0);
    for (const auto& e : s.log.edits) {
        if (e.kind == 'p') CHECK(e.value * 24 == doctest::Approx(std::round(e.value * 24)).epsilon(1e-6));
    }
    // 符号のある段も同じ
    const ParamId brightness = local(1, TrackParam::Brightness);
    m.down(center(brightness));
    m.move(center(brightness) + CPoint(0, 76));
    CHECK(s.plain(brightness) == -32.0);
    m.move(center(brightness));
    CHECK(s.plain(brightness) == 32.0);
    m.up(center(brightness));
}

TEST_CASE("フェーダー: ダブルクリックで初期値。全部のフェーダーが受ける") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    const auto check = [&](const auto& items) {
        for (const auto& i : items) {
            const ParamId id = global(i.param);
            CAPTURE(i.param);
            const double initial = rpf::findParam(id)->defaultPlain;
            s.setNormalized(id, s.get(id) > 0.5 ? 0.1 : 0.9);
            s.log.edits.clear();
            m.click(center(id), 2);
            CHECK(s.plain(id) == doctest::Approx(initial));
            CHECK(s.log.kinds(id) == "bpe");
        }
    };
    check(layout::kHFader);
    check(layout::kVFader);
}

TEST_CASE("フェーダー: ホイール 1 刻みと Shift、しばらくすると操作が終わる") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    const CPoint c = center(kDelay);
    s.setNormalized(kDelay, 0);
    m.wheel(c, 1);
    m.wheel(c, 1);
    CHECK(s.get(kDelay) == doctest::Approx(0.04));
    m.modifiers.add(VSTGUI::ModifierKey::Shift);
    m.wheel(c, -1);
    CHECK(s.get(kDelay) == doctest::Approx(0.038));
    CHECK(s.log.kinds(kDelay) == "bp");
    CHECK(isTrueSoon([&] { return s.log.kinds(kDelay) == "bpe"; }));

    for (int i = 0; i < 4; ++i) m.wheel(center(kBend), 0.5);  // 細かい刻みは溜める
    CHECK(s.plain(kBend) == 4.0);
    s.set(kBend, 12);  // 外から変わったら、そこから
    m.wheel(center(kBend), 1);
    CHECK(s.plain(kBend) == 13.0);
}

TEST_CASE("フェーダー: ホイールの直後につかんでも、開始と終了が対になる。掴んでいる間のホイールは無視") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    const CPoint c = center(kDelay);
    s.setNormalized(kDelay, 0);
    m.wheel(c, 1);
    m.down(c);
    m.wheel(c, 1);
    m.wheel(center(kBend), 1);  // ほかのフェーダーの上でも
    CHECK(s.get(kDelay) == doctest::Approx(0.02));
    pump(600);
    m.move(c - CPoint(0, 19));
    m.up(c);
    CHECK(s.get(kDelay) == doctest::Approx(0.27));
    CHECK(s.log.kinds(kDelay) == "bpebpe");
}

// ---- スイッチ、一覧、札

TEST_CASE("掴んでいる間: 外から値が変わっても、その値はホストへ送らない。次の動きは変わった値から進む") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    const ParamId tl = op(0, 0, OpParam::Tl);
    const CPoint c = center(tl);
    const auto change = [&](int number) {  // 今の値を process に届けてから、音色変更を送る
        s.param(0, tl, s.plain(tl));
        s.process(64);
        s.log.edits.clear();
        s.param(0, program(0), number);
        s.process(64);
        CHECK(isTrueSoon([&] { return s.plain(tl) == 38.0; }));
        CHECK(s.log.edits.empty());
    };
    m.down(c);
    m.move(c - CPoint(0, 60));
    REQUIRE(s.plain(tl) == 76.0);
    change(64);
    m.move(c - CPoint(0, 62));  // 2 / 200 × 127 = 1.27 段
    CHECK(s.plain(tl) == 39.0);
    m.up(c);
    CHECK(s.log.kinds(tl) == "pe");

    m.wheel(c, 5);  // ホイールの操作が終わるまでの間も同じ
    REQUIRE(s.plain(tl) == 44.0);
    change(65);
    m.wheel(c, 1);
    CHECK(s.plain(tl) == 39.0);
    CHECK(isTrueSoon([&] { return s.log.kinds(tl) == "pe"; }));

    // 段の無いものが、オートメーションで動いた時
    s.setNormalized(kDelay, 0);
    m.down(center(kDelay));
    m.move(center(kDelay) - CPoint(0, 38));
    s.log.edits.clear();
    s.setNormalized(kDelay, 0.2);
    CHECK(s.log.edits.empty());
    CHECK(control(w, kDelay).getValueNormalized() == doctest::Approx(0.2));
    m.move(center(kDelay) - CPoint(0, 57));
    CHECK(s.get(kDelay) == doctest::Approx(0.45));
    m.up(center(kDelay));
}

TEST_CASE("押しボタン: クリックで入れ替わる") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    std::vector<ParamId> ids{ParamId::Velocity};
    for (const auto& i : layout::kToggle) ids.push_back(global(i.param));
    CHECK(ids.size() == 13);
    for (ParamId id : ids) {
        CAPTURE(tag(id));
        const double before = s.get(id);
        s.log.edits.clear();
        m.click(center(id));
        CHECK(s.get(id) == 1.0 - before);
        CHECK(s.log.kinds(id) == "bpe");
        m.click(center(id), 2);  // 速い 2 回目も 1 回と数える
        CHECK(s.get(id) == before);
    }
}

TEST_CASE("スライドスイッチ: 押した側の札を選ぶ。今の札なら何も伝えない") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    for (const auto& i : layout::kSlide) {
        const ParamId id = global(i.param);
        CAPTURE(i.param);
        s.set(id, 0);
        s.log.edits.clear();
        m.click(labelOf(id, 0));
        CHECK(s.log.edits.empty());
        m.click(CPoint(i.x + i.cuts[0], i.y + 1));  // 境目は右の札
        CHECK(s.plain(id) == 1.0);
        CHECK(s.log.kinds(id) == "bpe");
        m.click(labelOf(id, 1));
        CHECK(s.log.edits.size() == 3);
        m.click(CPoint(i.x + i.cuts[0] - 1, i.y + 1));
        CHECK(s.plain(id) == 0.0);
    }
}

TEST_CASE("操作できるのは部品の上だけ") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    for (const auto& i : layout::kVFader) CHECK_FALSE(m.down(CPoint(i.x + i.w / 2, i.y + i.h + 12)));
    for (const auto& i : layout::kHFader) CHECK_FALSE(m.down(CPoint(i.valueX - 10, i.valueY - 5)));
    for (const auto& i : layout::kPush) CHECK_FALSE(m.down(CPoint(i.ledX + 5, i.ledY + 4)));
    for (const auto& i : layout::kText) if (!i.part.isDetail) CHECK_FALSE(m.down(CPoint(i.x, i.y - 4)));
#if !defined(VSTGUI_LIVE_EDITING)  // Debug では SDK の画面編集用のメニューが出る
    CHECK_FALSE(m.down(center(ParamId::Velocity), 1, VSTGUI::MouseButton::Right));
#endif
    CHECK(s.log.edits.empty());
}

TEST_CASE("Sync: 一覧は中核の表のとおりで、今の値に印が付く") {
    Synth s;
    Window w(s.createView());
    auto* menu = dynamic_cast<rpf::gui::MenuView*>(&control(w, ParamId::ArpSync));
    REQUIRE((menu != nullptr));
    const auto list = menu->createMenu();
    REQUIRE(list->getNbEntries() == 13);
    CHECK(list->getEntry(0)->getTitle().getString() == "1/4");
    CHECK(list->getEntry(12)->getTitle().getString() == "1/256T");
    CHECK(list->getCurrentIndex() == 8);
}

TEST_CASE("トラックの札: 押すと見るトラックが変わり、閉じて開き直しても残る。ホストには何も伝えない") {
    Synth s;
    {
        Window w(s.createView()), other(s.createView());
        CHECK(isTabPicked(w, 0));
        const auto hasMark = [&](int track) {
            const auto& i = layout::kSelection[track];
            const Picture p = screenshot(w);
            const bool top = p.at(i.x + 5, i.y + 2) == rgb(color::slot);
            CHECK((p.at(i.x + i.jointX + 5, i.jointY + 4) == rgb(color::groove)) == top);
            return top;
        };
        Mouse m{w.frame()};
        for (int track : {2, 1, 0, 2}) {
            m.click(tabOf(track));
            for (int t = 0; t < 3; ++t) {
                CHECK(isTabPicked(w, t) == (t == track));
                CHECK(hasMark(t) == (t == track));
            }
        }
        CHECK(isTrueSoon([&] { return isTabPicked(other, 2); }));  // 同じプラグインのもう 1 つの画面も
    }
    Window w(s.createView());
    CHECK(isTabPicked(w, 2));
    CHECK(s.log.edits.empty());
    CHECK(s.plugin->shownTrack() == 2);
}

// ---- 詳細

namespace {

// 詳細の部品の真ん中が、画面でどのパラメータか。無ければ -1。
int paramAt(const Window& w, const CPoint& at) {
    FUnknownPtr<IParameterFinder> finder(w.view);
    ParamID found = 0;
    const tresult r = finder->findParameter(static_cast<int32>(at.x), static_cast<int32>(at.y), found);
    return r == kResultTrue ? static_cast<int>(found) : -1;
}

// 数の欄の下の細い棒の、横の位置 part(0〜1)の色。
uint32_t barAt(const Picture& p, ParamId id, double part) {
    const auto* i = findItem(layout::kCell, id);
    REQUIRE((i != nullptr));
    return p.at(i->x + 4 + (i->w - 8) * part, i->y + i->h - 4);
}

}  // namespace

TEST_CASE("詳細: 見ているトラックの部品だけが見え、操作できる。SLOT DT の列は Track 3 だけ") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    for (int track : {0, 2, 1, 0}) {
        CAPTURE(track);
        m.click(tabOf(track));
        const int base = 1000 * (track + 1);
        int cells = 0;
        const auto check = [&](const auto& items) {
            for (const auto& i : items) {
                if (i.part.track != track + 1) continue;
                CAPTURE(i.param);
                ++cells;
                const ParamId id = global(i.param);
                CHECK(paramAt(w, center(id)) == i.param);
            }
        };
        check(layout::kCell);
        check(layout::kCellMenu);
        CHECK(cells == (track == 2 ? 46 : 42));
        if (track != 2) CHECK(paramAt(w, center(rpf::slotDetuneParam(0))) == -1);
        // 値が変わるのは、見ているトラックの分だけ
        for (int t = 0; t < 3; ++t) s.set(op(t, 2, OpParam::Ml), 5);
        s.log.edits.clear();
        m.wheel(center(op(track, 2, OpParam::Ml)), 1);
        for (int t = 0; t < 3; ++t) CHECK(s.plain(op(t, 2, OpParam::Ml)) == (t == track ? 6 : 5));
        for (const auto& e : s.log.edits) {
            if (e.kind != 'e') CHECK(static_cast<int>(e.id) == base + 247);  // 前の欄のホイールの終わりは、遅れて来る
        }
        // 右の外の、全体の部品と、上の Simple は今までどおり
        CHECK(paramAt(w, center(ParamId::Velocity)) == 150);
        CHECK(paramAt(w, center(local(1, TrackParam::Volume))) == 2001);
    }
}

TEST_CASE("詳細: 見出し、名前、行の札、凡例の色と文") {
    Synth s;
    Window w(s.createView());
    const Eye eye{w, s};
    const auto carriers = [&](int track) {
        const Picture p = screenshot(w);
        std::string found;
        for (const auto& i : layout::kOpTag) {
            if (i.part.track != track + 1) continue;
            const uint32_t c = p.at(i.x + 2, i.y + 2);
            CHECK((c == rgb(color::accent) || c == rgb(color::screenBox)));
            if (c == rgb(color::accent)) found += static_cast<char>('0' + i.op);
        }
        return found;
    };
    for (int track = 0; track < 3; ++track) {
        Mouse{w.frame()}.click(tabOf(track));
        const char* const want[] = {"4", "4", "4", "4", "24", "234", "234", "1234"};
        for (int alg = 0; alg < 8; ++alg) {
            CAPTURE(alg);
            s.set(local(track, TrackParam::Alg), alg);
            CHECK(carriers(track) == want[alg]);
        }
        const auto& chip = layout::kTrackChip[track];
        CHECK(screenshot(w).at(chip.x + 2, chip.y + 2) == rgb(color::screenBox));
        CHECK(eye.hasInk(CRect(chip.x, chip.y, chip.x + chip.w, chip.y + chip.h), color::bodyLight));
        const auto& name = layout::kVoiceName[track];
        const CRect nameArea(name.x, name.y - 12, name.x + 130, name.y + 3);
        CHECK(eye.hasInk(nameArea, color::screenText));
        const Picture before = screenshot(w);
        s.set(program(track), 70);
        const Picture after = screenshot(w);
        bool isChanged = false;
        for (double y = nameArea.top; y < nameArea.bottom; ++y)
            for (double x = nameArea.left; x < nameArea.right; ++x)
                isChanged = isChanged || before.at(x, y) != after.at(x, y);
        CHECK(isChanged);
    }
    const auto& swatch = layout::kSwatch[0];
    CHECK(screenshot(w).at(swatch.x + 4, swatch.y + 4) == rgb(color::accent));
}

TEST_CASE("詳細: 数の欄の棒は、符号の無い値は左から、符号のある値は中央から伸びる") {
    Synth s;
    Window w(s.createView());
    Mouse{w.frame()}.click(tabOf(2));
    const ParamId tl = op(2, 1, OpParam::Tl), dt = op(2, 1, OpParam::Dt), slot = rpf::slotDetuneParam(3);
    const uint32_t lit = rgb(color::screenHead), off = rgb(color::screenBox);
    s.set(tl, 0);
    s.set(dt, 0);
    s.set(slot, 0);
    Picture p = screenshot(w);
    for (ParamId id : {tl, dt, slot})
        for (double part : {.1, .4, .6, .9}) CHECK(barAt(p, id, part) == off);
    s.set(tl, 64);
    s.set(dt, -3);
    s.set(slot, 255);
    p = screenshot(w);
    CHECK(barAt(p, tl, .05) == lit);
    CHECK(barAt(p, tl, .45) == lit);
    CHECK(barAt(p, tl, .55) == off);
    CHECK(barAt(p, dt, .05) == lit);
    CHECK(barAt(p, dt, .45) == lit);
    CHECK(barAt(p, dt, .55) == off);
    CHECK(barAt(p, slot, .45) == off);
    CHECK(barAt(p, slot, .55) == lit);
    CHECK(barAt(p, slot, .95) == lit);
}

TEST_CASE("薄い表示: Poly の間は SLOT DT の列が薄い。薄い間も操作できる") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    m.click(tabOf(2));
    const Eye eye{w, s};
    const auto* head = std::find_if(std::begin(layout::kText), std::end(layout::kText), [](const auto& i) {
        return i.part.isDetail && std::string(i.text) == "SLOT DT";
    });
    REQUIRE((head != std::end(layout::kText)));
    const CRect headArea(head->x - 25, head->y - 9, head->x + 25, head->y + 1);
    for (int n = 0; n < 4; ++n) s.set(rpf::slotDetuneParam(n), 255);
    for (int mode : {0, 1, 0}) {
        s.set(ParamId::Mode, mode);
        const Picture p = screenshot(w);
        for (int n = 0; n < 4; ++n)
            CHECK(barAt(p, rpf::slotDetuneParam(n), .8) == rgb(mode ? color::screenFaded : color::screenHead));
        CHECK(barAt(p, op(2, 0, OpParam::Ar), .1) == rgb(color::screenHead));
        CHECK(eye.hasInk(headArea, color::screenHead) == (mode == 0));
    }
    s.set(ParamId::Mode, 1);
    m.wheel(center(rpf::slotDetuneParam(1)), -1);
    CHECK(s.plain(rpf::slotDetuneParam(1)) == 254.0);
}

TEST_CASE("数の欄: 200 ピクセルで全範囲。段の多い SLOT DT は 1 ピクセル 1 段。Shift で細かく") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    m.click(tabOf(2));
    const ParamId tl = op(2, 0, OpParam::Tl), slot = rpf::slotDetuneParam(0);
    s.set(tl, 0);
    m.down(center(tl));
    m.move(center(tl) - CPoint(0, 100));
    CHECK(s.plain(tl) == 64.0);
    m.move(center(tl) - CPoint(40, 100));  // 横の動きは関係ない
    CHECK(s.plain(tl) == 64.0);
    m.move(center(tl) - CPoint(0, 200));
    CHECK(s.plain(tl) == 127.0);
    m.up(center(tl));
    CHECK(s.log.kinds(tl) == "bpe");
    s.log.edits.clear();
    m.down(center(slot));
    m.move(center(slot) - CPoint(0, 1));
    CHECK(s.plain(slot) == 1.0);
    m.move(center(slot) + CPoint(0, 36));
    CHECK(s.plain(slot) == -36.0);
    m.modifiers.add(VSTGUI::ModifierKey::Shift);
    m.move(center(slot) + CPoint(0, 16));
    CHECK(s.plain(slot) == -34.0);
    m.up(center(slot));
    CHECK(s.log.kinds(slot) == "bpe");
}

TEST_CASE("数の欄: どの欄も、ダブルクリックで初期値、ホイール 1 刻みで 1 段") {
    Synth s;
    Window w(s.createView());
    Mouse m{w.frame()};
    for (const auto& i : layout::kCell) {
        const ParamId id = global(i.param);
        CAPTURE(i.param);
        if (s.plugin->shownTrack() != i.part.track - 1) m.click(tabOf(i.part.track - 1));
        const auto& info = *rpf::findParam(id);
        s.set(id, info.minPlain);
        m.wheel(center(id), 1);
        CHECK(s.plain(id) == info.minPlain + 1);
        pump(0);
        s.set(id, info.defaultPlain == info.maxPlain ? info.minPlain : info.maxPlain);
        s.log.edits.clear();
        m.click(center(id), 2);
        CHECK(s.plain(id) == info.defaultPlain);
        const std::string kinds = s.log.kinds(id);
        CHECK((kinds == "bpe" || kinds == "ebpe"));  // 直前のホイールの終わりが先に来る
    }
}

TEST_CASE("SSG-EG: 一覧は Off と 0〜7 で、今の値に印が付く。色は Off だけ薄い") {
    Synth s;
    Window w(s.createView());
    const Eye eye{w, s};
    const ParamId id = op(0, 2, OpParam::SsgEg);
    s.set(id, 3);
    auto* menu = dynamic_cast<rpf::gui::MenuView*>(&control(w, id));
    REQUIRE((menu != nullptr));
    const auto list = menu->createMenu();
    REQUIRE(list->getNbEntries() == 9);
    CHECK(list->getEntry(0)->getTitle().getString() == "Off");
    CHECK(list->getEntry(8)->getTitle().getString() == "7");
    CHECK(list->getCurrentIndex() == 3);
    const auto* i = findItem(layout::kCellMenu, id);
    CHECK(screenshot(w).at(i->x + 2, i->y + 2) == rgb(color::screenCell));
    const auto brightest = [&] {
        const Picture p = screenshot(w);
        uint32_t most = 0;
        for (double y = i->y + 6; y < i->y + 20; ++y)
            for (double x = i->x + 6; x < i->x + 40; ++x) most = std::max(most, p.at(x, y) >> 16);
        return most;
    };
    CHECK(brightest() > color::screenSoft.r + 20u);
    s.set(id, 0);
    CHECK(brightest() <= color::screenSoft.r);
}

// ---- 薄い表示

TEST_CASE("薄い表示: 初めの状態") {
    Synth s;
    Window w(s.createView());
    const Eye eye{w, s};
    CHECK_FALSE(eye.isDim(ParamId::Mode));
    CHECK_FALSE(eye.isDim(ParamId::ArpMode));
    CHECK(eye.isDim(kArpTime));
    CHECK_FALSE(eye.isDim(ParamId::ArpSync));
    CHECK_FALSE(eye.isDim(ParamId::EchoTime));
    CHECK_FALSE(eye.isDim(ParamId::VolumeSteps));
    for (int t = 0; t < 3; ++t) {
        CHECK_FALSE(eye.isDim(local(t, TrackParam::Volume)));
        CHECK_FALSE(eye.isDim(local(t, TrackParam::Brightness)));
        CHECK_FALSE(eye.isDim(local(t, TrackParam::Vib)));
        for (TrackParam p : {TrackParam::VibDelay, TrackParam::VibRate, TrackParam::VibDepth, TrackParam::Detune,
                             TrackParam::EchoLevel}) {
            CHECK(eye.isDim(local(t, p)));
        }
    }
}

TEST_CASE("薄い表示: 工夫のスイッチ、ALG 7、Arp Mode、Echo End、Velocity に付いてくる") {
    Synth s;
    Window w(s.createView());
    const Eye eye{w, s};
    const struct {
        ParamId source;
        double on;  // この値で薄くなる
        double off;
        std::vector<ParamId> targets;
    } cases[] = {
        {local(1, TrackParam::Vib), 0, 1,
         {local(1, TrackParam::VibDelay), local(1, TrackParam::VibRate), local(1, TrackParam::VibDepth)}},
        {local(0, TrackParam::DetuneSw), 0, 1, {local(0, TrackParam::Detune)}},
        {local(2, TrackParam::Echo), 0, 1, {local(2, TrackParam::EchoLevel)}},
        {local(0, TrackParam::Alg), 7, 6, {local(0, TrackParam::Brightness)}},  // 詳細の値
        {ParamId::ArpMode, 1, 0, {kArpTime}},
        {ParamId::ArpMode, 0, 1, {ParamId::ArpSync}},
        {ParamId::EchoEnd, 1, 0, {ParamId::EchoTime}},
        {ParamId::Velocity, 0, 1, {ParamId::VolumeSteps}},
    };
    for (const auto& c : cases) {
        CAPTURE(tag(c.source));
        for (double value : {c.on, c.off, c.on}) {
            s.set(c.source, value);  // ホストから
            for (ParamId id : c.targets) CHECK(eye.isDim(id) == (value == c.on));
        }
    }
    // ほかのトラックには効かない
    s.set(local(0, TrackParam::Vib), 1);
    CHECK_FALSE(eye.isDim(kDelay));
    CHECK(eye.isDim(local(1, TrackParam::VibDelay)));
}

TEST_CASE("薄い表示: Poly の間は、Track 2、3 の列全体と、Track 1 の ARP、ARP SPEED") {
    Synth s;
    Window w(s.createView());
    const Eye eye{w, s};
    for (int t = 0; t < 3; ++t)
        for (TrackParam p : {TrackParam::Vib, TrackParam::DetuneSw, TrackParam::Echo, TrackParam::Arp})
            s.set(local(t, p), 1);
    Mouse m{w.frame()};
    m.click(labelOf(ParamId::Mode, 1));  // 画面から
    for (const auto& i : layout::kVFader) CHECK(eye.isDim(global(i.param)) == (i.part.track > 1));
    for (int t = 0; t < 3; ++t) CHECK(eye.isDim(local(t, TrackParam::Volume)) == (t > 0));
    for (const auto& i : layout::kToggle) CHECK(eye.isDim(global(i.param)) == (i.part.track > 1 || i.param == 1040));
    for (ParamId id : {ParamId::ArpMode, kArpTime, ParamId::ArpSync, ParamId::ArpOrder}) CHECK(eye.isDim(id));
    CHECK_FALSE(eye.isDim(ParamId::Mode));
    CHECK_FALSE(eye.isDim(kBend));
    m.click(labelOf(ParamId::Mode, 0));
    for (const auto& i : layout::kToggle) CHECK_FALSE(eye.isDim(global(i.param)));
}

TEST_CASE("薄い表示: ARP SPEED と ECHO の見出しは、どのトラックもオフの時だけ薄い") {
    Synth s;
    Window w(s.createView());
    const Eye eye{w, s};
    const auto headDim = [&](const char* text) {
        for (const auto& i : layout::kText) {
            if (i.part.isDetail || std::string(i.text) != text) continue;
            const CRect area(i.x, i.y - 10, i.x + 30, i.y);
            const bool isDim = !eye.hasInk(area, color::print);
            CHECK(eye.hasInk(area, color::dimText) == isDim);
            return isDim;
        }
        FAIL("見出しが無い");
        return false;
    };
    CHECK(headDim("ARP SPEED"));
    CHECK(headDim("ECHO"));
    for (int t = 0; t < 3; ++t) {
        s.set(local(t, TrackParam::Arp), 1);
        s.set(local(t, TrackParam::Echo), 1);
        CHECK_FALSE(headDim("ARP SPEED"));
        CHECK_FALSE(headDim("ECHO"));
        s.set(local(t, TrackParam::Arp), 0);
        s.set(local(t, TrackParam::Echo), 0);
    }
    CHECK(headDim("ARP SPEED"));
    CHECK(headDim("ECHO"));
}

TEST_CASE("薄い表示: 薄い間も操作できる") {
    Synth s;
    s.set(ParamId::Mode, 1);
    Window w(s.createView());
    Mouse m{w.frame()};
    const ParamId volume = local(2, TrackParam::Volume);
    s.set(volume, 0);
    m.down(center(volume));
    m.move(center(volume) + CPoint(69, 0));
    m.up(center(volume));
    CHECK(s.plain(volume) == doctest::Approx(64).epsilon(0.02));
    m.click(center(local(1, TrackParam::Vib)));
    CHECK(s.plain(local(1, TrackParam::Vib)) == 1.0);
}

// ---- 明かりと、音の側から来るもの

TEST_CASE("明かり: 鍵が押されている間、そのトラックの明かりが点く") {
    Synth s;
    Window w(s.createView());
    for (int track = 0; track < 3; ++track) {
        const auto channel = static_cast<int16>(track);
        s.on(0, 60, 1.0f, channel);
        s.process(480);
        CHECK(isTrueSoon([&] { return isTabLit(w, track); }));
        for (int t = 0; t < 3; ++t) CHECK(isTabLit(w, t) == (t == track));
        s.off(0, 60, channel);
        s.process(480);
        CHECK(isTrueSoon([&] { return !isTabLit(w, track); }));
    }
}

TEST_CASE("明かり: チャンネル 4〜16 のノートで CH 4-16 の印が少しの間点く。開く前の分では点かない") {
    Synth s;
    s.on(0, 60, 1.0f, 8);
    s.process(64);
    Window w(s.createView());
    pump(100);
    CHECK_FALSE(isLampLit(w, layout::LampKind::Stray));
    s.on(0, 60, 1.0f, 3);
    s.process(64);
    const ULONGLONG start = GetTickCount64();
    CHECK(isTrueSoon([&] { return isLampLit(w, layout::LampKind::Stray); }));
    CHECK(isTrueSoon([&] { return !isLampLit(w, layout::LampKind::Stray); }));
    CHECK(GetTickCount64() - start >= 450);
    s.on(0, 60, 1.0f, 0);  // 鳴るチャンネルでは点かない
    s.process(64);
    pump(100);
    CHECK_FALSE(isLampLit(w, layout::LampKind::Stray));
}

TEST_CASE("明かり: 同じ画面を閉じて開き直しても、閉じていた間の分では CH 4-16 の印が点かず、鳴っている明かりは初めから点く") {
    Synth s;
    Window w(s.createView());
    SUBCASE("閉じた時は点いていない") {}
    SUBCASE("点いたまま閉じる") {
        s.on(0, 60, 1.0f, 8);
        s.process(64);
        CHECK(isTrueSoon([&] { return isLampLit(w, layout::LampKind::Stray); }));
    }
    REQUIRE(w.view->removed() == kResultTrue);
    s.on(0, 60, 1.0f, 8);
    s.on(0, 60, 1.0f, 1);
    s.process(480);
    REQUIRE(w.view->attached(w.hwnd, kPlatformTypeHWND) == kResultTrue);
    CHECK(isTabLit(w, 1));
    CHECK_FALSE(isLampLit(w, layout::LampKind::Stray));
    pump(100);
    CHECK_FALSE(isLampLit(w, layout::LampKind::Stray));
}

TEST_CASE("明かり: 見に行ってから次に見に行くまでは、同じ明かりを描く") {
    // 印を付けずに違う明かりを描くと、次に見に行った時に元へ戻っていれば、描いたものがそのまま残る。
    Synth s;
    Window w(s.createView());
    s.on(0, 60);
    s.on(0, 60, 1.0f, 3);
    s.process(480);
    CHECK_FALSE(isTabLit(w, 0));
    CHECK(isTrueSoon([&] { return isTabLit(w, 0); }));
}

TEST_CASE("明かり: 画面を開いた時に鳴っているトラックは、初めから点いている") {
    Synth s;
    s.on(0, 60, 1.0f, 1);
    s.process(480);
    Window w(s.createView());
    CHECK(isTabLit(w, 1));
    CHECK_FALSE(isTabLit(w, 0));
}

TEST_CASE("明かり: 音声処理が止まると消える") {
    Synth s;
    Window w(s.createView());
    s.on(0, 60);
    s.process(480);
    CHECK(isTrueSoon([&] { return isTabLit(w, 0); }));
    SUBCASE("setActive") { s.plugin->setActive(false); }
    SUBCASE("setProcessing だけ") {
        s.plugin->setProcessing(true);
        CHECK(s.plugin->isTrackActive(0));
        s.plugin->setProcessing(false);
    }
    CHECK(isTrueSoon([&] { return !isTabLit(w, 0); }));
}

TEST_CASE("明かり: SLOT DT は、4 つのどれかが 0 でない時に点く") {
    Synth s;
    Window w(s.createView());
    CHECK_FALSE(isLampLit(w, layout::LampKind::Slot));
    for (int n = 0; n < 4; ++n) {
        s.set(rpf::slotDetuneParam(n), n % 2 ? 1 : -1);
        CHECK(isTrueSoon([&] { return isLampLit(w, layout::LampKind::Slot); }));
        s.set(rpf::slotDetuneParam(n), 0);
        CHECK(isTrueSoon([&] { return !isLampLit(w, layout::LampKind::Slot); }));
    }
}

TEST_CASE("音色変更: 音の側で書き換わった値が、画面を開いている間に写る") {
    Synth s;
    Window w(s.createView());
    const ParamId brightness = local(0, TrackParam::Brightness);
    s.turn(brightness, 9);
    s.process(64);
    s.param(0, program(0), 70);
    s.process(64);
    CHECK(isTrueSoon([&] { return s.plain(brightness) == 0.0 && s.plain(program(0)) == 70.0; }));
    CHECK(control(w, brightness).getValueNormalized() == doctest::Approx(0.5));
    CHECK(s.log.edits.empty());
}

TEST_CASE("音色変更: 閉じていた間の分は、開いた時から見える") {
    Synth s;
    const ParamId brightness = local(0, TrackParam::Brightness);
    s.turn(brightness, 9);
    s.process(64);
    s.param(0, program(0), 70);
    s.process(64);
    Window w(s.createView());
    CHECK(s.plain(brightness) == 0.0);
}

TEST_CASE("描き直し: 明かり、薄い表示、速さの写しが変わったら、窓に印が付く") {
    Synth s;
    Window w(s.createView());
    w.show();
    pump(60);
    const auto dirty = [&](const CPoint& at) {
        // 印の付いた範囲を取り出し、消す。
        const HRGN region = CreateRectRgn(0, 0, 0, 0);
        GetUpdateRgn(w.child(), region, FALSE);
        const bool has = PtInRegion(region, static_cast<int>(at.x), static_cast<int>(at.y)) != 0;
        DeleteObject(region);
        return has;
    };
    const auto clean = [&] {
        UpdateWindow(w.child());
        REQUIRE_FALSE(dirty(tabOf(0)));
    };
    clean();
    s.set(local(0, TrackParam::Vib), 1);
    CHECK(dirty(center(kDelay)));
    clean();
    s.set(ParamId::ArpSync, 2);
    CHECK(dirty(CPoint(layout::kSpeed[0].x - 5, layout::kSpeed[0].y - 4)));
    clean();
    s.on(0, 60);
    s.process(480);
    const auto dirtySoon = [&](const CPoint& at) {
        // 印が付いたまま残るよう、描く知らせは流さない。
        for (int i = 0; i < 200 && !dirty(at); ++i) {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, WM_TIMER, WM_TIMER, PM_REMOVE)) DispatchMessageW(&msg);
            Sleep(5);
        }
        return dirty(at);
    };
    CHECK(dirtySoon(tabOf(0)));
    clean();
    s.set(rpf::slotDetuneParam(0), 5);
    const auto& slot = layout::kLamp[1];
    REQUIRE((slot.lamp == layout::LampKind::Slot));
    CHECK(dirty(CPoint(slot.x + 3, slot.y + 3)));  // つまみの値から決まるので、見に行くのを待たない
    clean();
    Mouse{w.frame()}.click(tabOf(1));
    CHECK(dirty(CPoint(layout::kSelection[1].x + 5, layout::kSelection[1].y + 2)));
    CHECK(dirty(CPoint(layout::kSelection[0].x + 5, layout::kSelection[0].y + 2)));
    CHECK(dirty(center(op(1, 0, OpParam::Ar))));
    clean();
    s.set(op(1, 0, OpParam::Ar), 7);
    CHECK(dirty(center(op(1, 0, OpParam::Ar))));
    clean();
    s.set(local(1, TrackParam::Alg), 7);
    CHECK(dirty(CPoint(layout::kOpTag[4].x + 2, layout::kOpTag[4].y + 2)));
    clean();
    s.set(op(2, 0, OpParam::Ar), 7);  // 見えていないトラックの分では、描き直さない
    CHECK_FALSE(dirty(center(op(1, 0, OpParam::Ar))));
}

// ---- 絵

TEST_CASE("絵: 部品の範囲で切り取っても、切り取らずに描いたものと同じ") {
    Synth s;
    Window w(s.createView());
    int track = 0;
    for (const Plains& state : {Plains{}, movedState(), polyState(), longestState()}) {
        setAll(s, state);
        Mouse{w.frame()}.click(tabOf(track++ % 3));
        const Picture actual = screenshot(w);
        const Picture expected = paint(CPoint(layout::kWidth, layout::kHeight), [&](VSTGUI::CDrawContext& c) {
            const auto draw = [&](VSTGUI::CView* v) { v->draw(&c); };
            forEachView(w.root(), draw, true);
        });
#if !defined(VSTGUI_LIVE_EDITING)  // Debug では SDK の画面編集用のボタンが重なる
        CHECK(differences(actual, expected) == 0);
#endif
    }
}

TEST_CASE("絵: 値の文字は、DAW の表示と同じ元から作り、マイナスだけ原本の字にする") {
    using rpf::gui::shownValue;
    const auto shown = [](ParamId id, double plain, bool withUnit = true) {
        return shownValue(id, norm(id, plain), withUnit);
    };
    CHECK(shown(local(0, TrackParam::Brightness), -5) == "\xE2\x88\x92" "5");
    CHECK(shown(local(0, TrackParam::Brightness), 5) == "+5");
    CHECK(shown(kLevel, -4) == "\xE2\x88\x92" "4.0");
    CHECK(shown(kBend, 2) == "\xC2\xB1" "2 st");
    CHECK(shown(kDelay, 300, false) == "300.0");
    CHECK(shown(program(0), 0) == "001 E.Piano");
}

TEST_CASE("絵: 色は生成物のとおり") {
    Synth s;
    Window w(s.createView());
    const Picture p = screenshot(w);
    CHECK(p.at(400, 45) == rgb(color::body));
    CHECK(p.at(12, 760) == rgb(color::lower));
    CHECK(p.at(layout::kPanel[0].x + 5, layout::kPanel[0].y + 5) == rgb(color::panel));
    CHECK(p.at(center(ParamId::Velocity).x, center(ParamId::Velocity).y) == rgb(color::button));
    CHECK(p.at(layout::kScreen[0].x + 9, layout::kScreen[0].y + 9) == rgb(color::screen));
}

TEST_CASE("表示倍率: 開く前でも後でも、大きさ・絵・操作の位置が追従する") {
    Synth s;
    const ParamId velocity = ParamId::Velocity;
    for (double scale : {1.25, 1.5, 2.0}) {
        CAPTURE(scale);
        const std::pair<int, int> size(static_cast<int>(kSize.first * scale), static_cast<int>(kSize.second * scale));
        s.set(velocity, 0);
        {
            IPtr<IPlugView> view = owned(s.createView());
            FUnknownPtr<IPlugViewContentScaleSupport> support(view);
            support->setContentScaleFactor(static_cast<float>(scale));
            ViewRect r;
            view->getSize(&r);
            CHECK(std::pair<int, int>(r.getWidth(), r.getHeight()) == size);  // 窓を作る前に尋ねるホスト
        }
        Window before(s.createView(), scale);
        Window after(s.createView());
        after.setScale(scale);
        for (Window* w : {&before, &after}) {
            CHECK(w->size() == size);
            const Picture p = screenshot(*w);
            CHECK(p.width == size.first);
            CHECK(p.at(1060, 770, scale) == rgb(color::lower));
            Mouse{w->frame(), scale}.click(center(velocity));
        }
        CHECK(s.get(velocity) == 0.0);
        after.setScale(1.0);
        CHECK(after.size() == kSize);
    }
}

namespace {

// 窓に、描き直しの印が付いている範囲。
CRect dirtyArea(const Window& w) {
    RECT r{};
    GetUpdateRect(w.child(), &r, FALSE);
    return CRect(r.left, r.top, r.right, r.bottom);
}
bool isAllDirty(const Window& w) {
    return dirtyArea(w) == CRect(CPoint(0, 0), CPoint(w.size().first, w.size().second));
}

// 描かずにタイマーだけを進め、全体の描き直しが求められた回数を数える。enough 回になるか、時間が来たら返す。
int countRedraws(const Window& w, int ms, int enough) {
    int count = 0;
    const ULONGLONG until = GetTickCount64() + static_cast<ULONGLONG>(ms);
    do {
        MSG msg;
        while (count < enough && PeekMessageW(&msg, nullptr, WM_TIMER, WM_TIMER, PM_REMOVE)) {
            DispatchMessageW(&msg);
            if (isAllDirty(w)) ++count;
            ValidateRect(w.child(), nullptr);
        }
        Sleep(2);
    } while (count < enough && GetTickCount64() < until);
    return count;
}
// 起きるまで待ち(混んだ機械ではタイマーが遅れる)、その後しばらく見て、2 回目が無いことを確かめる。
bool isRedrawnOnceLater(const Window& w) {
    return countRedraws(w, 5000, 1) == 1 && countRedraws(w, 400, 1) == 0;
}

}  // namespace

TEST_CASE("描き直し: 倍率を変えた直後に、新しい大きさの全体を描き直す") {
    Synth s;
    Window w(s.createView()), fresh(s.createView(), 1.5);
    w.show();
    REQUIRE(dirtyArea(w).isEmpty());
    w.setScale(1.5);
    CHECK(isAllDirty(w));
    UpdateWindow(w.child());
    CHECK(dirtyArea(w).isEmpty());
    CHECK(differences(screenshot(w), screenshot(fresh)) == 0);
}

TEST_CASE("描き直し: ホストが後から窓を変えて onSize を呼んだ時も、全体を描き直す") {
    Synth s;
    Window w(s.createView()), fresh(s.createView(), 1.5);
    w.show();
    w.isLate = true;
    w.setScale(1.5);
    const int width = kSize.first * 3 / 2, height = kSize.second * 3 / 2;
    w.resize(width, height);
    ValidateRect(w.child(), nullptr);  // 窓を広げただけでは描き直しが起きない場合
    ViewRect r(0, 0, width, height);
    CHECK(w.view->onSize(&r) == kResultTrue);
    CHECK(isAllDirty(w));
    ValidateRect(w.child(), nullptr);
    CHECK(isRedrawnOnceLater(w));
    CHECK(differences(screenshot(w), screenshot(fresh)) == 0);
}

TEST_CASE("描き直し: 印を消されても、少し後にもう一度だけ描き直す。待っている間に閉じても落ちない") {
    Synth s;
    Window w(s.createView());
    w.show();
    w.setScale(1.5);
    w.setScale(1.25);  // 続けて変わっても、後からの描き直しは最後の変更の 1 回
    ValidateRect(w.child(), nullptr);
    CHECK(isRedrawnOnceLater(w));
    w.setScale(1.5);
    w.close();
    pump(200);
}

// ---- 開閉

TEST_CASE("複数: 2 つの画面と 2 つのインスタンスが混ざらない") {
    Synth a, b;
    const ParamId id = ParamId::ArpOrder;
    Window a1(a.createView()), a2(a.createView()), b1(b.createView());
    Mouse{a1.frame()}.click(labelOf(id, 1));
    CHECK(control(a2, id).getValueNormalized() == 1.0f);
    CHECK(control(b1, id).getValueNormalized() == 0.0f);
    CHECK(b.get(id) == 0.0);
    CHECK(b.log.edits.empty());
    a1.close();
    a.set(id, 0);
    CHECK(control(a2, id).getValueNormalized() == 0.0f);
}

TEST_CASE("開閉: 操作の途中で閉じても、操作の終わりが伝わる") {
    Synth s;
    {
        Window w(s.createView());
        Mouse m{w.frame()};
        m.down(center(kDelay));
        m.move(center(kDelay) - CPoint(0, 20));
    }
    CHECK(s.log.kinds(kDelay) == "bpe");
    s.log.edits.clear();
    {
        Window w(s.createView());
        Mouse{w.frame()}.wheel(center(kDelay), 1);
    }
    CHECK(s.log.kinds(kDelay) == "bpe");
    pump(600);  // 閉じた後にタイマーが動いても何も起きない
    CHECK(s.log.kinds(kDelay) == "bpe");
}

TEST_CASE("開閉: 何度も開閉しても、窓や描画の資源が増えない") {
    Synth s;
    const auto cycle = [&] {
        Window w(s.createView());
        s.set(ParamId::ArpMode, 1 - s.plain(ParamId::ArpMode));
        screenshot(w);
        pump(0);
    };
    const auto resources = [](DWORD kind) { return GetGuiResources(GetCurrentProcess(), kind); };
    for (int i = 0; i < 5; ++i) cycle();
    const DWORD gdi = resources(GR_GDIOBJECTS), user = resources(GR_USEROBJECTS);
    for (int i = 0; i < 30; ++i) cycle();
    CHECK(resources(GR_GDIOBJECTS) <= gdi);
    CHECK(resources(GR_USEROBJECTS) <= user);
}

// できあがったバンドルを、ホストと同じ手順で読み込む。
TEST_CASE("バンドル: Contents/Resources の uidesc で画面が開き、何度開閉しても落ちない") {
    std::string error;
    const auto module = VST3::Hosting::Module::create(RPF_BUNDLE, error);
    const bool isLoaded = module != nullptr;
    REQUIRE_MESSAGE(isLoaded, error);
    const auto uid = VST3::UID::fromTUID(rpf::kPluginUid.toTUID());
    HostApplication application;
    std::vector<IPtr<IComponent>> components;
    for (int i = 0; i < 2; ++i) {
        components.push_back(module->getFactory().createInstance<IComponent>(uid));
        REQUIRE((components.back() != nullptr));
        REQUIRE(components.back()->initialize(&application) == kResultOk);
    }
    for (int i = 0; i < 10; ++i) {
        std::vector<std::unique_ptr<Window>> windows;
        for (const auto& c : components) {
            FUnknownPtr<IEditController> controller(c);
            REQUIRE((controller != nullptr));
            windows.push_back(std::make_unique<Window>(controller->createView(ViewType::kEditor), i % 2 ? 1.5 : 0));
            CHECK(windows.back()->size().first == (i % 2 ? 1608 : 1072));
            CHECK((windows.back()->child() != nullptr));
        }
        pump(40);
    }
    for (const auto& c : components) c->terminate();
    components.clear();
}

// RPF_GUI_SHOTS にフォルダーを渡した時だけ、mock と比べるための PNG と、その時の値を書く(tools/compare-gui.sh)。
TEST_CASE("PNG: 撮影") {
    char* folder = nullptr;
    std::size_t length = 0;
    _dupenv_s(&folder, &length, "RPF_GUI_SHOTS");
    const std::unique_ptr<char, decltype(&std::free)> guard(folder, &std::free);
    if (!folder) return;
    struct Shot {
        const char* name;
        Plains values;
        int track;     // 見ているトラック
        int channels;  // 押さえている鍵。1 = チャンネル 1、2 = 2、4 = 3、8 = 4(CH 4-16 の印)
        std::vector<CPoint> clicks{};  // 左で順に押す所。mock でも同じ所を押す
        CPoint pointer{};              // 最後にマウスを置く所
        int rights = 0;                // その後に右矢印の鍵を押す回数
    };
    Plains copied = movedState();
    copied.emplace_back(local(0, TrackParam::Alg), 2);
    Plains picturePoly = pictureState();
    picturePoly.emplace_back(ParamId::Mode, 1);
    const CPoint store(922, 602), voice1(100, 116), voice3(700, 116);
    const Shot shots[] = {{"default", {}, 0, 0}, {"moved", movedState(), 2, 1 | 4 | 8}, {"poly", polyState(), 1, 2},
                 {"poly3", polyState(), 2, 0}, {"longest", longestState(), 2, 0},
                 // ALG 2 にして、COPY を押す
                 {"copied", copied, 0, 0, {CPoint(972, 602)}},
                 // Track 1 を 081 に登録し、001 を選び、もう一度開く。一番下に「戻す」の行
                 {"voices", movedState(), 0, 0, {store, CPoint(800, 260), voice1, CPoint(60, 165), voice1}, CPoint(300, 260)},
                 // Track 3 の名前から 068 を選び、登録先の一覧を開く
                 {"store", movedState(), 2, 0, {voice3, CPoint(760, 225), store}, CPoint(1000, 400)},
                 {"picture", pictureState(), 0, 1 | 4}, {"picture-poly", picturePoly, 0, 1},
                 {"picture-voices", pictureState(), 0, 1 | 4, {voice1}, CPoint(300, 260)},
                 // マウスを 014 に置き、右矢印で 030 へ(一覧の外に置くと選択が消え、先頭の 001 から動く)
                 {"picture-voices3", pictureState(), 2, 1 | 4, {voice3}, CPoint(500, 423), 1}};
    for (const auto& shot : shots) {
        Synth s;
        setAll(s, shot.values);
        s.plugin->showTrack(shot.track);
        Window w(s.createView());
        for (int16 channel = 0; channel < 4; ++channel) {
            if (shot.channels >> channel & 1) s.on(0, 60, 1.0f, channel);
        }
        s.process(480);
        pump(100);
        bool lit[3];
        for (int t = 0; t < 3; ++t) lit[t] = s.plugin->isTrackActive(t);
        const bool isStray = isLampLit(w, layout::LampKind::Stray);
        Mouse mouse{w.frame()};
        for (const CPoint& at : shot.clicks) {
            mouse.click(at);
            s.process(64);
            pump(60);
        }
        mouse.move(shot.pointer, VSTGUI::MouseButton::None);
        for (int n = 0; n < shot.rights; ++n) {
            PostMessageW(GetFocus(), WM_KEYDOWN, VK_RIGHT, 1);
            pump(20);
        }
        const std::string base = std::string(folder) + "/" + shot.name;
        for (int percent : {100, 125, 150}) {
            w.setScale(percent / 100.0);
            screenshot(w).save(base + "-" + std::to_string(percent) + "-plugin.png");
        }
        std::ofstream json(base + ".json");
        json.precision(17);
        json << "{\"track\": " << 1000 * (shot.track + 1) << ", \"lamps\": {\"track\": [" << std::boolalpha << lit[0]
             << ", " << lit[1] << ", " << lit[2] << "], \"stray\": " << isStray
             << "}, \"pointer\": [" << shot.pointer.x << ", " << shot.pointer.y << "], \"clicks\": [";
        for (const CPoint& at : shot.clicks) json << (&at == shot.clicks.data() ? "[" : ", [") << at.x << ", " << at.y << "]";
        json << "], \"rights\": " << shot.rights << ", \"values\": {";
        const char* comma = "";
        for (const auto& [id, value] : shot.values) {
            json << comma << "\"" << tag(id) << "\": " << value;
            comma = ", ";
        }
        json << "}}\n";
    }
}
