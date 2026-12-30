#include "scripts.hpp"

#include <fstream>
#include <stdexcept>
#include <vector>

namespace bg {
namespace {

template<class T>
T readScalar(std::istream& in) {
    // Both Windows builds use little endian scalar fields.
    T value{};
    if (!in.read(reinterpret_cast<char*>(&value), sizeof(value)))
        throw std::runtime_error("Truncated global script table");
    return value;
}

} // namespace
std::vector<std::string> readNames(std::istream& in) {
    const auto count = readScalar<std::uint32_t>(in);
    const auto bytes = readScalar<std::uint32_t>(in);
    if (!count || count > 200000 || bytes > 16 * 1024 * 1024)
        throw std::runtime_error("Unsupported global script name batch");

    // Skip the hash version and one 64-bit hash per name. Name headers
    // are big endian and precede the entire concatenated character buffer.
    in.seekg(8 + 8 * count, std::ios::cur);
    std::vector<std::string> names(count);
    std::uint32_t total = 0;
    for (auto& name : names) {
        const auto high = readScalar<std::uint8_t>(in);
        const auto low = readScalar<std::uint8_t>(in);
        const auto size = (std::uint32_t(high) << 8) | low;
        // The supported game build uses narrow script names exclusively.
        if (!size || size > 1024 || size > bytes - total)
            throw std::runtime_error("Invalid or unsupported global script name");
        name.resize(size);
        total += size;
    }
    if (total != bytes)
        throw std::runtime_error("Global script name byte count mismatch");
    for (auto& name : names) {
        if (!in.read(name.data(), static_cast<std::streamsize>(name.size())) ||
            name.find('\0') != std::string::npos)
            throw std::runtime_error("Malformed global script name data");
    }
    return names;
}

namespace {
struct Object {
    std::uint32_t name, number;
    std::uint64_t outer;
};

} // namespace

Scripts::Scripts(const std::filesystem::path& global_ucas) {
    std::ifstream in(global_ucas, std::ios::binary);
    if (!in)
        throw std::runtime_error("Cannot open global.ucas");
    const auto batch = readNames(in);
    const auto count = readScalar<std::uint32_t>(in);
    if (!count || count > 250000)
        throw std::runtime_error("Invalid global script object count");

    std::unordered_map<std::uint64_t, Object> objects;
    objects.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto mapped = readScalar<std::uint32_t>(in);
        const auto number = readScalar<std::uint32_t>(in);
        const auto id = readScalar<std::uint64_t>(in);
        const auto outer = readScalar<std::uint64_t>(in);
        readScalar<std::uint64_t>(in); // class default object
        const auto index = mapped & 0x3fffffffu;
        if ((mapped >> 30) != 2 || index >= batch.size() || id == UINT64_MAX ||
            !objects.emplace(id, Object{index, number, outer}).second)
            throw std::runtime_error("Invalid global script object record");
    }

    // An object's outer can occur later in the table. Resolve in a second
    // pass, bounding the chain length for corrupt or cyclic references.
    names_.reserve(count);
    paths_.reserve(count);
    for (const auto& [id, object] : objects) {
        std::string path;
        auto current = &object;
        for (unsigned depth = 0; ; ++depth) {
            if (depth >= 32 || path.size() + batch[current->name].size() > 2048)
                throw std::runtime_error("Invalid global script object hierarchy");
            auto part = batch[current->name];
            if (current->number)
                part += "_" + std::to_string(current->number - 1);
            path = path.empty() ? part : part + "." + path;
            if (current->outer == UINT64_MAX)
                break;
            const auto parent = objects.find(current->outer);
            if (parent == objects.end())
                throw std::runtime_error("Missing global script object outer");
            current = &parent->second;
        }
        paths_.insert(path);
        names_.emplace(id, std::move(path));
    }
}

} // namespace bg
