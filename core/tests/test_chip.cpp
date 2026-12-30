#include "doctest.h"

#include "alloc_counter.h"
#include "chip.h"
#include "chip_rate.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <random>
#include <vector>

using rpf::Chip;

namespace {

constexpr int kSlots[] = {0, 8, 4, 12};  // オペレーター 1〜4 の番地の差

void writeReg(Chip& chip, int address, int data) {
    chip.write(static_cast<std::uint8_t>(address), static_cast<std::uint8_t>(data));
}

void writePitch(Chip& chip, int channel, int block, int fnum) {
    writeReg(chip, 0xA4 + channel, (block << 3) | (fnum >> 8));
    writeReg(chip, 0xA0 + channel, fnum & 0xFF);
}

// 4 つともキャリアの正弦波。carriers 個だけ最大の音量で、残りは聞こえない。
void writeSines(Chip& chip, int channel, int carriers) {
    writeReg(chip, 0xB0 + channel, 0x07);
    for (int op = 0; op < 4; ++op) {
        const int a = kSlots[op] + channel;
        writeReg(chip, 0x30 + a, 0x01);
        writeReg(chip, 0x40 + a, op < carriers ? 0x00 : 0x7F);
        writeReg(chip, 0x50 + a, 0x1F);
        writeReg(chip, 0x80 + a, 0x0F);
    }
}

void keyOn(Chip& chip, int channel) { writeReg(chip, 0x28, 0xF0 | channel); }
void keyOff(Chip& chip, int channel) { writeReg(chip, 0x28, channel); }

std::vector<int> record(Chip& chip, int n) {
    std::vector<int> x(static_cast<std::size_t>(n));
    for (int& v : x) v = chip.clock();
    return x;
}

int peakOf(const std::vector<int>& x) {
    int peak = 0;
    for (int v : x) peak = std::max(peak, std::abs(v));
    return peak;
}

// 上向きの 0 交差の間隔から測る
double frequencyOf(const std::vector<int>& x) {
    int first = -1, last = -1, count = 0;
    for (std::size_t i = 1; i < x.size(); ++i) {
        if (x[i - 1] >= 0 || x[i] < 0) continue;
        last = static_cast<int>(i);
        if (first < 0) first = last;
        ++count;
    }
    return count > 1 ? (count - 1) * rpf::kChipRate / (last - first) : 0.0;
}

// 減衰のある、変調の深い音。刻みの数えのずれが波形に出る
std::vector<int> playPiano(Chip& chip) {
    constexpr int kAttack[] = {31, 25, 31, 18}, kDecay[] = {8, 7, 14, 9}, kLevel[] = {38, 2, 45, 10};
    writeReg(chip, 0xB0, (5 << 3) | 4);
    for (int op = 0; op < 4; ++op) {
        writeReg(chip, 0x30 + kSlots[op], op == 2 ? 14 : 1);
        writeReg(chip, 0x40 + kSlots[op], kLevel[op]);
        writeReg(chip, 0x50 + kSlots[op], (1 << 6) | kAttack[op]);
        writeReg(chip, 0x60 + kSlots[op], kDecay[op]);
        writeReg(chip, 0x70 + kSlots[op], 2);
        writeReg(chip, 0x80 + kSlots[op], (2 << 4) | 7);
    }
    writePitch(chip, 0, 4, 618);
    keyOn(chip, 0);
    return record(chip, 30000);
}

}  // namespace

TEST_CASE("Chip: 番地と値がそのまま届き、1 回進めると ymfm の FM の 1 サンプル") {
    ymfm::ymfm_interface intf;
    ymfm::ym2203 bare(intf);
    bare.set_fidelity(ymfm::OPN_FIDELITY_MIN);
    bare.reset();
    Chip chip;

    std::mt19937 random(1);
    int peak = 0;
    for (int i = 0; i < 100000; ++i) {
        if (random() % 4 == 0) {
            // $30〜$B2 の全部と、鍵、チャンネル 3 のモード
            const unsigned pick = random() % 16;
            const unsigned address = pick == 0 ? 0x27 : pick < 5 ? 0x28 : 0x30 + random() % 0x83;
            const unsigned data = address == 0x27 ? (random() & 0x40) : (random() & 0xFF);
            bare.write_address(static_cast<std::uint8_t>(address));
            bare.write_data(static_cast<std::uint8_t>(data));
            writeReg(chip, static_cast<int>(address), static_cast<int>(data));
        }
        ymfm::ym2203::output_data out[3];
        bare.generate(out, 3);
        const int got = chip.clock();
        REQUIRE(got == out[0].data[0]);
        peak = std::max(peak, std::abs(got));
    }
    CHECK(peak > 1000);  // 無音どうしの一致でない
}

TEST_CASE("Chip: 作りたては、進めても 0 のまま") {
    Chip chip;
    CHECK(peakOf(record(chip, 10000)) == 0);
}

TEST_CASE("Chip: A4(BLOCK 4、F-Number 1040)が 440.1 Hz。3 チャンネルとも") {
    for (int channel = 0; channel < 3; ++channel) {
        Chip chip;
        writeSines(chip, channel, 1);
        writePitch(chip, channel, 4, 1040);
        keyOn(chip, channel);
        CAPTURE(channel);
        CHECK(frequencyOf(record(chip, 55467 * 4)) == doctest::Approx(440.104).epsilon(2e-5));
    }
}

TEST_CASE("Chip: 正弦波 1 つの山は 8176、12 個重ねると kFullScale で頭打ち") {
    Chip one;
    writeSines(one, 0, 1);
    writePitch(one, 0, 4, 618);
    keyOn(one, 0);
    CHECK(peakOf(record(one, 5000)) == 8176);

    Chip all;
    for (int channel = 0; channel < 3; ++channel) {
        writeSines(all, channel, 4);
        writePitch(all, channel, 4, 618);
        keyOn(all, channel);
    }
    CHECK(peakOf(record(all, 5000)) == static_cast<int>(Chip::kFullScale));
}

TEST_CASE("Chip: 読み戻した後の同じ音は、前に何を鳴らしていても初回とビット単位で同じ") {
    Chip chip;
    const std::vector<int> first = playPiano(chip);
    CHECK(peakOf(first) > 4000);

    for (int length : {0, 1, 2, 777, 5000}) {
        CAPTURE(length);
        record(chip, length);
        keyOff(chip, 0);
        for (int zeros = 0; zeros < 8192;) zeros = chip.clock() == 0 ? zeros + 1 : 0;  // 無音まで待つ
        chip.restoreFresh();
        CHECK(playPiano(chip) == first);
    }

    // 鳴っている途中、押さえたまま、ほかのチャンネルやモードを触った後でも
    writeSines(chip, 2, 4);
    writeReg(chip, 0x90, 0x0E);
    writeReg(chip, 0x27, 0x40);
    writePitch(chip, 2, 6, 1000);
    keyOn(chip, 2);
    record(chip, 1234);
    writeReg(chip, 0xA5, 0x3F);  // 上位の控えだけ残す
    chip.restoreFresh();
    CHECK(playPiano(chip) == first);
}

TEST_CASE("Chip: 読み戻すと、レジスタも消えて無音になる") {
    Chip chip;
    playPiano(chip);
    chip.restoreFresh();
    CHECK(peakOf(record(chip, 1000)) == 0);
    keyOn(chip, 0);
    Chip fresh;
    keyOn(fresh, 0);
    CHECK(record(chip, 1000) == record(fresh, 1000));
}

TEST_CASE("Chip: 書く、進める、読み戻すの間、メモリを確保しない") {
    Chip chip;
    const long before = allocationCount();
    for (int i = 0; i < 3; ++i) {
        writeSines(chip, 0, 4);
        writePitch(chip, 0, 4, 618);
        keyOn(chip, 0);
        for (int n = 0; n < 5000; ++n) chip.clock();
        chip.restoreFresh();
    }
    CHECK(allocationCount() == before);
}
