#pragma once
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
namespace release {
constexpr DWORD current = 40300;
using Bytes = vector<unsigned char>;
Bytes read(const fs::path &file) {
    ifstream f(file, ios::binary | ios::ate);
    if (!f || f.tellg() < 80 || f.tellg() > 64 * 1024 * 1024)
        return {};
    Bytes data(static_cast<size_t>(f.tellg()));
    f.seekg(0);
    if (!f.read((char *)data.data(), data.size()))
        return {};
    return data;
}
// 使用 Windows CNG 验证完整版本头和程序，拒绝未签名、截断及旧版本。
DWORD verify(const Bytes &data) {
    if (data.size() < 80 || memcmp(data.data(), "LANPAD01", 8) || data[12] != 'M' || data[13] != 'Z')
        return 0;
    auto resource = FindResourceW(nullptr, MAKEINTRESOURCE(102), RT_RCDATA);
    if (!resource)
        return 0;
    auto blob = (PUCHAR)LockResource(LoadResource(nullptr, resource));
    if (!blob)
        return 0;
    DWORD v = 0;
    size_t len = data.size() - 64;
    BCRYPT_ALG_HANDLE sha = nullptr, ecdsa = nullptr;
    BCRYPT_KEY_HANDLE key = nullptr;
    UCHAR digest[32] = {};
    auto ptr = const_cast<PUCHAR>(data.data());
    if (BCryptOpenAlgorithmProvider(&sha, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 &&
        BCryptHash(sha, nullptr, 0, ptr, ULONG(len), digest, 32) >= 0 &&
        BCryptOpenAlgorithmProvider(&ecdsa, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) >= 0 &&
        BCryptImportKeyPair(ecdsa, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key, blob,
                            SizeofResource(nullptr, resource), 0) >= 0 &&
        BCryptVerifySignature(key, nullptr, digest, 32, ptr + len, 64, 0) >= 0)
        memcpy(&v, data.data() + 8, sizeof(v));
    if (key)
        BCryptDestroyKey(key);
    if (ecdsa)
        BCryptCloseAlgorithmProvider(ecdsa, 0);
    if (sha)
        BCryptCloseAlgorithmProvider(sha, 0);
    return v;
}
bool swapPayload(const fs::path &dir, const Bytes &bytes, DWORD version) {
    if (verify(bytes) <= version)
        return false;
    auto exe = dir / L"Lanpad.exe", backup = dir / L"Lanpad.previous.exe", stage = dir / L"Lanpad.staged";
    ofstream f(stage, ios::binary | ios::trunc);
    f.write((const char *)bytes.data() + 12, bytes.size() - 76);
    f.close();
    if (!f.good())
        return false;
    if (!MoveFileExW(exe.c_str(), backup.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return false;
    if (MoveFileExW(stage.c_str(), exe.c_str(), MOVEFILE_WRITE_THROUGH))
        return true;
    MoveFileExW(backup.c_str(), exe.c_str(), MOVEFILE_WRITE_THROUGH);
    return false;
}
bool upgrade(const fs::path &exe, bool tray) {
    if (exe.filename() != L"Lanpad.exe")
        return false;
    auto file = home / L"Updates" / L"Lanpad.lpu";
    if (!swapPayload(home, read(file), current))
        return false;
    if (INT_PTR(ShellExecuteW(nullptr, L"open", exe.c_str(), tray ? L"--tray" : nullptr, home.c_str(),
                              SW_SHOWNORMAL)) > 32)
        return true;
    MoveFileExW((home / L"Lanpad.previous.exe").c_str(), exe.c_str(), MOVEFILE_REPLACE_EXISTING);
    return false;
}
} // namespace release
