#include "oodle.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>

namespace {
void reject(std::span<const uint8_t> src, std::span<uint8_t> dst) {
    try {
        bg::decompress_oodle(src, dst);
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error("Invalid archive block accepted");
}
}

int main() try {
    std::array<uint8_t,4> data{};
    const std::array<uint8_t,6> raw{0x4c,0x06,1,2,3,4};
    bg::decompress_oodle(raw,data);
    if (data!=std::array<uint8_t,4>{1,2,3,4}) throw std::runtime_error("Stored block mismatch");
    const std::array<uint8_t,6> fill{0x8c,0x0c,0x07,0xff,0xff,42};
    bg::decompress_oodle(fill,data);
    if (!std::ranges::all_of(data,[](uint8_t b){return b==42;}))
        throw std::runtime_error("Repeated byte mismatch");
    for (size_t i=0;i<raw.size();++i) reject(std::span(raw).first(i),data);
    reject(raw,std::span(data).first(3)); // trailing input
    reject(raw,{});
    reject(std::array<uint8_t,2>{0x8c,0x7f},data);
    std::cout<<"Passed block decoding, truncation, size and format checks.\n";
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
