#include "chip.h"

namespace rpf {

Chip::Chip() {
    chip_.set_fidelity(ymfm::OPN_FIDELITY_MIN);
    chip_.reset();
    ymfm::ymfm_saved_state state(fresh_, true);
    chip_.save_restore(state);
}

void Chip::write(std::uint8_t address, std::uint8_t data) noexcept {
    chip_.write_address(address);
    chip_.write_data(data);
}

int Chip::clock() noexcept {
    // この精度では、FM の 1 サンプルが同じ値の 3 個になって出る。[1]〜[3] は使わない SSG。
    ymfm::ym2203::output_data out[3];
    chip_.generate(out, 3);
    return out[0].data[0];
}

void Chip::restoreFresh() noexcept {
    // ym2203::reset() ではエンベロープの刻みの数えが戻らない(DESIGN §2.1)。
    ymfm::ymfm_saved_state state(fresh_, false);
    chip_.save_restore(state);
}

}  // namespace rpf
