#pragma once
#include <compressapi.h>
#pragma comment(lib, "cabinet.lib")
// Lossless channel deltas give long runs in soft gradients. Raw tiles from earlier
// releases and user-supplied icon packs stay readable.
namespace tile {
using namespace std;
constexpr size_t side = 256, count = side * side;
bool automatic(const fs::path &p) {
    auto e = p.extension();
    return e == L".bgra" || e == L".x2" || e == L".layers";
}
vector<BYTE> pack(const vector<UINT32> &pixels) {
    auto n = pixels.size(), bytes = n * 4;
    if (n != count && n != count * 2)
        return {};
    vector<BYTE> planes(bytes), data(bytes - 1);
    for (size_t i = 0; i < n; ++i) {
        auto c = pixels[i], prev = i % side ? pixels[i - 1] : 0u;
        for (int k = 0; k < 4; k++) {
            planes[n * k + i] = BYTE(c - prev);
            c >>= 8;
            prev >>= 8;
        }
    }
    COMPRESSOR_HANDLE zip = nullptr;
    SIZE_T used = 0;
    if (!CreateCompressor(COMPRESS_ALGORITHM_XPRESS_HUFF, nullptr, &zip))
        return {};
    bool ok = Compress(zip, planes.data(), bytes, data.data() + 8, data.size() - 8, &used);
    CloseCompressor(zip);
    if (!ok)
        return {};
    memcpy(data.data(), "LANBGRA1", 8);
    data.resize(8 + used);
    return data;
}
bool load(const fs::path &p, vector<UINT32> &pixels) {
    const auto n = pixels.size(), bytes = n * 4;
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER length{};
    DWORD got = 0;
    bool ok = GetFileSizeEx(h, &length) && length.QuadPart > 8 && length.QuadPart <= LONGLONG(bytes) &&
              ReadFile(h, pixels.data(), DWORD(bytes), &got, nullptr) && got == length.QuadPart;
    CloseHandle(h);
    if (!ok || got == bytes)
        return ok;
    if (memcmp(pixels.data(), "LANBGRA1", 8))
        return false;
    vector<BYTE> planes(bytes);
    DECOMPRESSOR_HANDLE zip = nullptr;
    if (!CreateDecompressor(COMPRESS_ALGORITHM_XPRESS_HUFF, nullptr, &zip))
        return false;
    SIZE_T used = 0;
    ok = Decompress(zip, (BYTE *)pixels.data() + 8, got - 8, planes.data(), bytes, &used) && used == bytes;
    CloseDecompressor(zip);
    if (!ok)
        return false;
    for (size_t k = 0; k < 4; ++k) {
        BYTE v = 0;
        for (size_t i = 0; i < n; ++i) {
            if (i % side == 0)
                v = 0;
            v += planes[n * k + i];
            ((BYTE *)pixels.data())[4 * i + k] = v;
        }
    }
    return true;
}
} // namespace tile
