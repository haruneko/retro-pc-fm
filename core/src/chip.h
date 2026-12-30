#pragma once

#include <cstdint>
#include <vector>

#include "register_port.h"
#include "ymfm_opn.h"

namespace rpf {

// ymfm の YM2203 の包み。RegisterPort の本物(DESIGN §2.2)。
//
// 作った時点で「作りたて」の状態にある。生成だけがメモリを確保するので、オーディオスレッド以外で作る。
class Chip final : public RegisterPort {
public:
    // clock() の値の最大の大きさ。これで割ると 0 dBFS がチップの最大になる(DESIGN §2.5)。
    static constexpr double kFullScale = 32768.0;

    Chip();
    Chip(const Chip&) = delete;
    Chip& operator=(const Chip&) = delete;

    void write(std::uint8_t address, std::uint8_t data) noexcept override;
    int clock() noexcept;          // FM の 1 サンプルぶん進め、3 チャンネルの和を返す
    void restoreFresh() noexcept;  // 作りたての状態に戻す。レジスタも消える

private:
    ymfm::ymfm_interface interface_;
    ymfm::ym2203 chip_{interface_};
    std::vector<std::uint8_t> fresh_;
};

}  // namespace rpf
