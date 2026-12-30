#pragma once

#include <cstdint>

namespace rpf {

// チップのレジスタに書く口。Driver はここにだけ書く(DESIGN §1.1)。
// 本物は Chip、テストでは書いた列を記録する偽物を差す。オーディオスレッドで呼ぶ。
class RegisterPort {
public:
    virtual ~RegisterPort() = default;
    virtual void write(std::uint8_t address, std::uint8_t data) noexcept = 0;
};

}  // namespace rpf
