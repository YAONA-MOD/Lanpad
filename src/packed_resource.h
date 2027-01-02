#pragma once
#include <compressapi.h>
#include <vector>
#pragma comment(lib, "cabinet.lib")

// Length-prefixed Windows Compression API data produced by tools/build_air.py.
inline bool unpackResource(const BYTE *bytes, DWORD n, DWORD maximum, std::vector<BYTE> &out) {
    if (!bytes || n <= 4)
        return false;
    DWORD size;
    memcpy(&size, bytes, sizeof(size));
    if (size < 1024 || size > maximum)
        return false;
    out.resize(size);
    DECOMPRESSOR_HANDLE decoder{};
    if (!CreateDecompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &decoder))
        return false;
    SIZE_T used = 0;
    bool ok = Decompress(decoder, bytes + 4, n - 4, out.data(), size, &used) && used == size;
    CloseDecompressor(decoder);
    return ok;
}
