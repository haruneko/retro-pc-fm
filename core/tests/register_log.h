#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "register_port.h"

// レジスタに書かれた列を記録する、RegisterPort の偽物(DESIGN §10.1)。
struct RegisterWrite {
    int address;
    int data;
    long host;  // ホストの何サンプルめ
    long chip;  // チップの何回め
};

// 時刻は比べない。
inline bool operator==(const RegisterWrite& a, const RegisterWrite& b) {
    return a.address == b.address && a.data == b.data;
}

class RegisterLog final : public rpf::RegisterPort {
public:
    // 時刻は、使う側が進める。
    long host = 0;
    long chip = 0;
    std::vector<RegisterWrite> writes;

    void write(std::uint8_t address, std::uint8_t data) noexcept override {
        writes.push_back({address, data, host, chip});
    }

    std::vector<RegisterWrite> take() { return std::exchange(writes, {}); }
};
