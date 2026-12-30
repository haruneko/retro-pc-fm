#include "doctest.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>

#include "ymfm_opn.h"

// 取り込んだ ymfm がリンクでき、動くことだけを見る。包み方のテストは test_chip.cpp。

namespace {

struct Ym {
    ymfm::ymfm_interface intf;
    ymfm::ym2203 chip{intf};

    Ym() {
        chip.set_fidelity(ymfm::OPN_FIDELITY_MIN);
        chip.reset();
    }
    void write(std::uint8_t address, std::uint8_t data) {
        chip.write_address(address);
        chip.write_data(data);
    }
    int clock() {
        ymfm::ym2203::output_data out[3];
        chip.generate(out, 3);
        return out[0].data[0];
    }
};

}  // namespace

TEST_CASE("ymfm: 作りたては、1 サンプル進めても 0") {
    Ym ym;
    CHECK(ym.clock() == 0);
}

TEST_CASE("ymfm: 鍵を押すと音が出る") {
    Ym ym;
    ym.write(0xB0, 0x07);  // 4 つともキャリア
    for (int slot = 0; slot < 16; slot += 4) {
        ym.write(static_cast<std::uint8_t>(0x30 + slot), 0x01);
        ym.write(static_cast<std::uint8_t>(0x40 + slot), slot == 0 ? 0x00 : 0x7F);
        ym.write(static_cast<std::uint8_t>(0x50 + slot), 0x1F);
        ym.write(static_cast<std::uint8_t>(0x80 + slot), 0x0F);
    }
    ym.write(0xA4, 0x24);
    ym.write(0xA0, 0x10);
    ym.write(0x28, 0xF0);
    int peak = 0;
    for (int i = 0; i < 5000; ++i) peak = std::max(peak, std::abs(ym.clock()));
    CHECK(peak == 8176);  // キャリア 1 つの最大(DESIGN §2.1)
}
