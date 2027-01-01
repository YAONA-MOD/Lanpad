#pragma once
#include <string>
#include <atomic>
#include <array>
#include <vector>
#include <memory>
#include <cstdint>
struct IDXGISurface;
namespace preview {
struct Image {
    unsigned w = 0, h = 0;
    std::vector<uint32_t> pixels;
};
Image vectorImage(const std::wstring &path, unsigned edge);
Image clipboardImage(const std::wstring &path);
std::wstring details(const std::wstring &, bool);
bool pack90(const std::vector<std::wstring> &,const std::wstring &,std::atomic<int> *percent=nullptr);
bool convert90(const std::wstring &,const std::wstring &);
struct Content {
    std::wstring path, description, detail;
    std::vector<std::wstring> lines;
    std::vector<uint32_t> palette;
    bool code=false;
    std::vector<std::array<float,3>> mesh;
    std::vector<Image> images;
    std::vector<unsigned> delays;
    std::vector<float> wave;
    unsigned pages = 0, position = 0;
};
Content load(const std::wstring &path, int page, bool folder, bool audio, bool reduced);
struct Status {
    double pos = 0, length = 0;
    unsigned width = 0, height = 0;
    bool playing = false, muted = true, error = false;
};
struct Player {
    virtual Status status() noexcept = 0;
    virtual bool frame(IDXGISurface *surface) noexcept = 0;
    virtual void toggle() noexcept = 0;
    virtual void sound() noexcept = 0;
    virtual void seek(double seconds) noexcept = 0;
    virtual void stop() noexcept = 0;
    virtual ~Player() = default;
};
std::shared_ptr<Player> open(const std::wstring &path, bool video, bool autoplay = true);
} // namespace preview
