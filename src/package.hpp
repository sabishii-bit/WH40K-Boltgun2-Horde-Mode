#pragma once
#include "pak.hpp"
#include <cstring>
#include <span>
#include <stdexcept>
#include <type_traits>

namespace bg {
using Bytes = std::span<const uint8_t>;

template<class T> T read(Bytes b, size_t offset = 0) {
    static_assert(std::is_arithmetic_v<T>);
    if (offset > b.size() || sizeof(T) > b.size() - offset)
        throw std::runtime_error("Truncated field in UE4 package");
    T v;
    std::memcpy(&v, b.data() + offset, sizeof v);
    return v;
}

struct Prop {
    std::string name, type, inner;
    Bytes data;
};

// This reader targets UE4.27 cooked, tagged, split packages on little-endian Windows.
// Object indices are signed. Imports count down from -1, exports up from 1.
class Package {
    struct Object {
        std::string name;
        int32_t cls, parent;
        size_t start, length;
    };
    std::vector<std::string> names;
    std::vector<Object> imports, exports;
    std::vector<uint8_t> payload;
    const Object& get(int32_t index) const;
public:
    Package(const Pak&, const std::string& fullPath);
    size_t count() const { return exports.size(); }
    std::string object(int32_t index) const;
    std::string type(int32_t index) const;
    int32_t outer(int32_t index) const;
    Bytes serial(int32_t index) const;
    std::string fname(Bytes data) const;
    std::vector<Prop> properties(int32_t index, size_t* end = nullptr) const;
    std::vector<Prop> tags(Bytes data, size_t& offset) const;
    int32_t find(const std::string& name) const;
};
inline constexpr char arenaPath[] = "Boltgun/Content/Maps/_DLC/Horde/Horde_1.umap";
}
