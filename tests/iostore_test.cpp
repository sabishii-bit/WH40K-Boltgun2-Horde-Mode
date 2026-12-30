#include "iostore.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

static void writeFile(const fs::path& path, const Bytes& data) {
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(data.data()), data.size());
    if (!file) throw std::runtime_error("Test fixture write failed");
}

template<class F> void expectFailure(F f) {
    try { f(); }
    catch (const std::runtime_error&) { return; }
    throw std::runtime_error("Invalid data accepted");
}

static void test(const fs::path& toc, const fs::path& cas) {
    // An unnamed chunk precedes a two-block map. Physical padding does not
    // contribute to the map's logical size.
    Bytes b;
    auto put = [&](uint64_t v, unsigned width = 4) {
        for (unsigned i = 0; i < width; ++i) b.push_back(static_cast<uint8_t>(v >> (8 * i)));
    };
    auto name = [&](const std::string& s) {
        put(s.size() + 1);
        b.insert(b.end(), s.begin(), s.end());
        b.push_back(0);
    };
    std::string magic = "-==--==--==--==-";
    b.insert(b.end(), magic.begin(), magic.end());
    put(8); put(144); put(2); put(3); put(12); put(0); put(32); put(4);
    put(0); put(1);
    b.resize(80);
    put(8); put(1);
    b.resize(144 + 2 * 12); // Header + chunk IDs
    put(0, 5); put(4ull << 32, 5);
    put(4ull << 32, 5); put(7ull << 32, 5);
    put(0); // One perfect hash seed
    auto block = [&](uint64_t offset, uint32_t size) {
        put(offset, 5); put(size, 3); put(size, 3); put(0, 1);
    };
    block(0, 4); block(4, 4); block(12, 3);
    const auto start = b.size();
    name("../../../");
    put(2);
    put(UINT32_MAX); put(1); put(UINT32_MAX); put(UINT32_MAX);
    put(0); put(UINT32_MAX); put(UINT32_MAX); put(0);
    put(1);
    put(1);
    const auto nextFile = b.size();
    put(UINT32_MAX); put(1);
    put(2); name("Game"); name("Map.umap");
    b[48] = static_cast<uint8_t>(b.size() - start);
    b.resize(b.size() + 2 * 24);
    writeFile(toc, b);
    writeFile(cas, {0,0,0,0,1,2,3,4,0,0,0,0,5,6,7});

    bg::IoStore io(toc);
    if (io.files().size() != 1) throw std::runtime_error("Unexpected file count");
    auto c = io.files().front();
    if (c.path != "Game/Map.umap" || c.index != 1 || c.offset != 4 || c.size != 7 ||
        io.read(c) != Bytes{1,2,3,4,5,6,7}) throw std::runtime_error("Incorrect map data");
    ++c.offset;
    expectFailure([&] { io.read(c); });

    auto reject = [&] { writeFile(toc, b); expectFailure([&] { bg::IoStore invalid(toc); }); };
    b[80] |= 2; // Encrypted
    reject();
    b[80] = 8;
    for (size_t i = 0; i < 4; ++i) b[nextFile + i] = 0; // Self-link
    reject();
    b.resize(160);
    reject();
}

int main() {
    auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    auto dir = fs::temp_directory_path() / ("boltgun-test-" + std::to_string(unique));
    if (!fs::create_directory(dir)) return 1;
    const auto toc = dir / "test.utoc", cas = dir / "test.ucas";
    int result = 0;
    try { test(toc, cas); }
    catch (const std::exception& ex) { std::cerr << ex.what() << '\n'; result = 1; }
    fs::remove(toc);
    fs::remove(cas);
    fs::remove(dir);
    return result;
}
