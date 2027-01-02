#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <d2d1_3.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <propkey.h>
#include <propvarutil.h>
#pragma comment(lib, "propsys.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "shlwapi.lib")
#include <windows.graphics.directx.direct3d11.interop.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mfapi.h>
#include <mferror.h>
#include <wrl/client.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Data.Json.h>
#include <dwrite.h>
#include <set>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Core.h>
#include <winrt/Windows.Media.Playback.h>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <atomic>
#include <sstream>
#include "media.h"
#include "nowplaying.h"
#include <winrt/Windows.Media.Control.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <oleacc.h>
#include <map>
#include <winhttp.h>
#pragma comment(lib,"oleacc.lib")
#pragma comment(lib,"winhttp.lib")
#pragma comment(lib,"oleaut32.lib")
#include <wrl/implements.h>
#include <winrt/Windows.UI.Notifications.h>
#include <winrt/Windows.UI.Notifications.Management.h>
#include <winrt/Windows.ApplicationModel.h>
#include "island_notifications.h"
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <deque>
#pragma comment(lib, "windowsapp.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfuuid.lib")
namespace preview {
using namespace winrt::Windows;
using namespace Graphics::Imaging;
using namespace Storage;
namespace fs = std::filesystem;
struct Apartment {
    Apartment() { winrt::init_apartment(winrt::apartment_type::multi_threaded); }
    ~Apartment() { winrt::uninit_apartment(); }
};
static bool readable(const std::wstring &path) {
    auto flags = GetFileAttributesW(path.c_str());
    return path.size() >= 3 && path[1] == ':' && path[2] == '\\' && path.find(L':', 2) == path.npos &&
           !(flags & (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_REPARSE_POINT |
                      FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN));
}
// Render a bounded static vector document on the thumbnail worker. Do not use
// the application's live drawing context or a browser for untrusted SVGs.
Image vectorImage(const std::wstring &path, unsigned edge) {
    using Microsoft::WRL::ComPtr;
    try {
        Apartment apt;
        if (!readable(path) || fs::file_size(path) > 1024 * 1024)
            return {};
        std::ifstream in(path, std::ios::binary);
        std::string raw((std::istreambuf_iterator<char>(in)), {});
        if (raw.empty() || raw.size() > 1024 * 1024 || raw.find("<!DOCTYPE") != raw.npos ||
            raw.find("<image") != raw.npos || raw.find("<script") != raw.npos)
            return {};
        if (!edge || edge > 4096)
            return {};
        // D2D uses the SVG 1.1 spelling for local <use> references.
        auto svg = raw.find("<svg ");
        if (svg != raw.npos && raw.find("xmlns:xlink") == raw.npos && raw.find(" href=\"#") != raw.npos) {
            raw.insert(svg + 5, "xmlns:xlink=\"http://www.w3.org/1999/xlink\" ");
            size_t i = 0;
            while ((i = raw.find(" href=\"#", i)) != raw.npos) {
                raw.insert(i + 1, "xlink:");
                i += 13;
            }
        }
        ComPtr<IStream> stream;
        stream.Attach(SHCreateMemStream((const BYTE *)raw.data(), UINT(raw.size())));
        if (!stream)
            return {};
        ComPtr<ID3D11Device> gpu;
        winrt::check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                                               D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                               D3D11_SDK_VERSION, &gpu, nullptr, nullptr));
        ComPtr<IDXGIDevice> dx;
        winrt::check_hresult(gpu.As(&dx));
        ComPtr<ID2D1Device> dev;
        winrt::check_hresult(D2D1CreateDevice(dx.Get(), nullptr, &dev));
        ComPtr<ID2D1DeviceContext> base;
        winrt::check_hresult(dev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &base));
        ComPtr<ID2D1DeviceContext5> dc;
        winrt::check_hresult(base.As(&dc));
        ComPtr<ID2D1SvgDocument> doc;
        winrt::check_hresult(
            dc->CreateSvgDocument(stream.Get(), D2D1::SizeF(float(edge), float(edge)), &doc));
        ComPtr<ID2D1SvgElement> root;
        doc->GetRoot(&root);
        if (!root)
            return {};
        D2D1_SVG_VIEWBOX view{};
        if (FAILED(root->GetAttributeValue(L"viewBox", D2D1_SVG_ATTRIBUTE_POD_TYPE_VIEWBOX, &view,
                                           sizeof(view))) ||
            view.width <= 0 || view.height <= 0) {
            D2D1_SVG_LENGTH x{}, y{};
            if (SUCCEEDED(root->GetAttributeValue(L"width", &x)) &&
                SUCCEEDED(root->GetAttributeValue(L"height", &y)) &&
                x.units == D2D1_SVG_LENGTH_UNITS_NUMBER && y.units == D2D1_SVG_LENGTH_UNITS_NUMBER &&
                x.value > 0 && y.value > 0) {
                view = {0, 0, x.value, y.value};
                root->SetAttributeValue(L"viewBox", D2D1_SVG_ATTRIBUTE_POD_TYPE_VIEWBOX, &view, sizeof(view));
            } else
                view = {0, 0, float(edge), float(edge)};
        }
        if (!std::isfinite(view.width) || !std::isfinite(view.height))
            return {};
        auto span = std::max(view.width, view.height);
        unsigned width = std::max(1u, unsigned(.5f + edge * (view.width / span)));
        unsigned height = std::max(1u, unsigned(.5f + edge * (view.height / span)));
        doc->SetViewportSize(D2D1::SizeF(float(width), float(height)));
        root->SetAttributeValue(L"width", float(width));
        root->SetAttributeValue(L"height", float(height));
        auto format = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
        auto size = D2D1::SizeU(width, height);
        auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, format);
        ComPtr<ID2D1Bitmap1> bmp, cpu;
        winrt::check_hresult(dc->CreateBitmap(size, nullptr, 0, &props, &bmp));
        dc->SetTarget(bmp.Get());
        dc->BeginDraw();
        dc->Clear(D2D1::ColorF(0u, 0.f));
        dc->DrawSvgDocument(doc.Get());
        winrt::check_hresult(dc->EndDraw());
        dc->SetTarget(nullptr);
        props.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
        winrt::check_hresult(dc->CreateBitmap(size, nullptr, 0, &props, &cpu));
        winrt::check_hresult(cpu->CopyFromBitmap(nullptr, bmp.Get(), nullptr));
        Image image{width, height, {}};
        image.pixels.resize(width * height);
        D2D1_MAPPED_RECT m{};
        winrt::check_hresult(cpu->Map(D2D1_MAP_OPTIONS_READ, &m));
        for (unsigned j = 0; j < height; j++)
            memcpy(image.pixels.data() + j * width, m.bits + m.pitch * j, width * 4);
        cpu->Unmap();
        if (std::any_of(image.pixels.begin(), image.pixels.end(), [](auto p) { return p >> 24; }))
            return image;
    } catch (...) {
    }
    return {};
}

struct Session final : Player {
    Media::Playback::MediaPlayer player{nullptr};
    Media::Core::MediaSource source{nullptr};
    struct Info {
        std::atomic<bool> ready = false, failed = false;
    };
    std::shared_ptr<Info> info = std::make_shared<Info>();
    bool video = false;
    Session(const std::wstring &file, bool movie, bool autoplay) : video(movie) {
        auto local = StorageFile::GetFileFromPathAsync(file).get();
        source = Media::Core::MediaSource::CreateFromStorageFile(local);
        player = Media::Playback::MediaPlayer();
        player.AutoPlay(false);
        player.IsMuted(true);
        player.IsLoopingEnabled(movie);
        player.CommandManager().IsEnabled(false);
        player.MediaFailed([s = info](auto &&, auto &&) { s->failed = true; });
        if (movie) {
            player.IsVideoFrameServerEnabled(true);
            player.VideoFrameAvailable([s = info](auto &&, auto &&) { s->ready = true; });
        }
        player.Source(source);
        if (movie && autoplay)
            player.Play();
    }
    Status status() noexcept override {
        Status s;
        try {
            auto session = player.PlaybackSession();
            s.pos = session.Position().count() / 1e7;
            s.length = session.NaturalDuration().count() / 1e7;
            s.width = session.NaturalVideoWidth();
            s.height = session.NaturalVideoHeight();
            s.playing = session.PlaybackState() == Media::Playback::MediaPlaybackState::Playing;
            s.muted = player.IsMuted();
            s.error = info->failed.load();
        } catch (...) {
            s.error = true;
        }
        return s;
    }
    bool frame(IDXGISurface *surface) noexcept override {
        if (!surface || !info->ready.exchange(false))
            return false;
        try {
            Graphics::DirectX::Direct3D11::IDirect3DSurface target{nullptr};
            winrt::check_hresult(CreateDirect3D11SurfaceFromDXGISurface(
                surface, reinterpret_cast<::IInspectable **>(winrt::put_abi(target))));
            player.CopyFrameToVideoSurface(target);
            return true;
        } catch (...) {
            return false;
        }
    }
    void toggle() noexcept override {
        try {
            if (status().playing)
                player.Pause();
            else {
                if (!video)
                    player.IsMuted(false);
                player.Play();
            }
        } catch (...) {
        }
    }
    void sound() noexcept override {
        try {
            player.IsMuted(!player.IsMuted());
        } catch (...) {
        }
    }
    void seek(double seconds) noexcept override {
        try {
            player.PlaybackSession().Position(Foundation::TimeSpan{int64_t(seconds * 1e7)});
        } catch (...) {
        }
    }
    void stop() noexcept override {
        try {
            if (player) {
                player.IsMuted(true);
                player.Pause();
            }
        } catch (...) {
        }
    }
    ~Session() {
        try {
            if (player)
                player.Close();
            if (source)
                source.Close();
        } catch (...) {
        }
    }
};
std::shared_ptr<Player> open(const std::wstring &path, bool video, bool autoplay) {
    try {
        Apartment apt;
        if (readable(path))
            return std::make_shared<Session>(path, video, autoplay);
    } catch (...) {
    }
    return {};
}
static void decode(Content &out, Streams::IRandomAccessStream stream, bool animate, unsigned edge = 1920) {
    auto decoder = BitmapDecoder::CreateAsync(stream).get();
    auto w = decoder.OrientedPixelWidth(), h = decoder.OrientedPixelHeight();
    if (!w || !h || uint64_t(w) * h > 140000000)
        return;
    if (out.description.empty())
        out.description = std::to_wstring(w) + L" × " + std::to_wstring(h);
    unsigned count = animate ? std::min(120u, decoder.FrameCount()) : 1;
    double ratio = std::min(
        1.,
        (count > 1 ? 640. : std::min(double(edge), std::sqrt(24000000. / (double(w) * h)) * std::max(w, h))) /
            std::max(w, h));
    unsigned x = std::max(1u, unsigned(w * ratio)), y = std::max(1u, unsigned(h * ratio));
    for (unsigned i = 0; i < count && uint64_t(i) * x * y < 6 * 1024 * 1024; i++) {
        auto frame = decoder.GetFrameAsync(i).get();
        BitmapTransform tr;
        tr.ScaledWidth(x);
        tr.ScaledHeight(y);
        auto bytes = frame
                         .GetPixelDataAsync(BitmapPixelFormat::Bgra8, BitmapAlphaMode::Premultiplied, tr,
                                            ExifOrientationMode::RespectExifOrientation,
                                            ColorManagementMode::ColorManageToSRgb)
                         .get()
                         .DetachPixelData();
        if (bytes.size() != uint64_t(x) * y * 4)
            break;
        Image image{x, y, {}};
        image.pixels.resize(size_t(x) * y);
        memcpy(image.pixels.data(), bytes.data(), bytes.size());
        out.images.push_back(std::move(image));
        unsigned delay = 100;
        if (count > 1)
            try {
                auto keys = winrt::single_threaded_vector<winrt::hstring>();
                keys.Append(L"/grctlext/Delay");
                auto properties = frame.BitmapProperties().GetPropertiesAsync(keys).get();
                delay = std::clamp(
                    10u * winrt::unbox_value<uint16_t>(properties.Lookup(L"/grctlext/Delay").Value()), 30u,
                    2000u);
            } catch (...) {
            }
        out.delays.push_back(delay);
    }
}
// Decode a bounded PCM excerpt on a worker. Silence stays flat.
static void waveform(Content &out) {
    using Microsoft::WRL::ComPtr;
    if (FAILED(MFStartup(MF_VERSION)))
        return;
    struct End {
        ~End() { MFShutdown(); }
    } end;
    ComPtr<IMFSourceReader> reader;
    ComPtr<IMFMediaType> type;
    if (FAILED(MFCreateSourceReaderFromURL(out.path.c_str(), nullptr, &reader)) ||
        FAILED(MFCreateMediaType(&type)))
        return;
    type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
    if (FAILED(reader->SetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, type.Get())))
        return;
    std::vector<float> peaks;
    auto start = GetTickCount64();
    for (int i = 0; i < 4096 && GetTickCount64() - start < 450; i++) {
        DWORD flags = 0;
        ComPtr<IMFSample> sample;
        if (FAILED(reader->ReadSample(DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, nullptr, &flags, nullptr,
                                      &sample)) ||
            flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR))
            break;
        ComPtr<IMFMediaBuffer> buffer;
        if (!sample || FAILED(sample->ConvertToContiguousBuffer(&buffer)))
            continue;
        BYTE *raw = nullptr;
        DWORD n = 0;
        if (FAILED(buffer->Lock(&raw, nullptr, &n)))
            continue;
        auto data = (float *)raw;
        float peak = 0;
        for (DWORD j = 0; j < n / 4; j += 4)
            peak = std::max(peak, std::abs(data[j]));
        buffer->Unlock();
        peaks.push_back(std::min(1.f, peak));
    }
    if (peaks.empty())
        return;
    out.wave.assign(64, 0);
    for (size_t i = 0; i < peaks.size(); i++) {
        auto &p = out.wave[i * 64 / peaks.size()];
        p = std::max(p, peaks[i]);
    }
}
Image clipboardImage(const std::wstring &path) {
    try {
        if (!readable(path))
            return {};
        auto ext = fs::path(path).extension().wstring();
        CharLowerBuffW(ext.data(), DWORD(ext.size()));
        if (ext == L".svg")
            return vectorImage(path, 2048);
        Apartment apt;
        Content out;
        auto file = StorageFile::GetFileFromPathAsync(path).get();
        decode(out, file.OpenAsync(FileAccessMode::Read).get(), false, 8192);
        if (!out.images.empty())
            return std::move(out.images.front());
    } catch (...) {
    }
    return {};
}
std::wstring details(const std::wstring &path, bool video) {
    using Microsoft::WRL::ComPtr;
    std::wstring result;
    try {
        Apartment apt;
        ComPtr<IPropertyStore> store;
        if (FAILED(SHGetPropertyStoreFromParsingName(path.c_str(), nullptr, GPS_BESTEFFORT,
                                                     IID_PPV_ARGS(&store))))
            return {};
        auto add = [&](std::wstring value) {
            if (value.empty())
                return;
            if (!result.empty())
                result += L"  ·  ";
            result += value;
        };
        auto get = [&](const PROPERTYKEY &key) {
            PROPVARIANT v{};
            store->GetValue(key, &v);
            wchar_t text[140]{};
            if (key == PKEY_Video_FrameRate) {
                unsigned fps = PropVariantToUInt32WithDefault(v, 0);
                if (fps)
                    swprintf_s(text, L"%.2f fps", fps / 1000.);
            } else if (key == PKEY_Photo_DateTaken && v.vt == VT_FILETIME) {
                FILETIME ft{};
                SYSTEMTIME st{};
                if (FileTimeToLocalFileTime(&v.filetime, &ft) && FileTimeToSystemTime(&ft, &st))
                    swprintf_s(text, L"%04u-%02u-%02u %02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour,
                               st.wMinute);
            } else if (v.vt == VT_LPWSTR && v.pwszVal)
                wcsncpy_s(text, v.pwszVal, _TRUNCATE);
            PropVariantClear(&v);
            add(text);
        };
        if (video) {
            get(PKEY_Video_FrameRate);
            get(PKEY_Video_Compression);
        } else {
            get(PKEY_Photo_CameraModel);
            get(PKEY_Photo_DateTaken);
        }
    } catch (...) {
    }
    return result;
}
// Blender TEST block stores an uncompressed bottom-up RGBA thumbnail.
static void blendThumbnail(Content &out) {
    std::ifstream in(out.path, std::ios::binary);
    char header[12]{};
    if (!in.read(header, 12) || memcmp(header, "BLENDER", 7) || header[8] != 'v')
        return;
    unsigned stride = header[7] == '-' ? 24 : 20;
    for (int j = 0; j < 8; j++) {
        char b[24]{};
        if (!in.read(b, stride))
            return;
        uint32_t len;
        memcpy(&len, b + 4, 4);
        if (len > 16 * 1024 * 1024)
            return;
        if (memcmp(b, "TEST", 4)) {
            in.seekg(len, std::ios::cur);
            continue;
        }
        uint32_t w = 0, h = 0;
        if (!in.read((char *)&w, 4) || !in.read((char *)&h, 4) || !w || !h || w > 2048 || h > 2048 ||
            8 + 4 * w * h != len)
            return;
        Image img{w, h, {}};
        img.pixels.resize(w * h);
        for (unsigned i = 0; i < h; i++)
            if (!in.read((char *)&img.pixels[(h - i - 1) * w], 4 * w))
                return;
        for (auto &c : img.pixels)
            c = 0xff000000 | ((c & 255) << 16) | (c & 0xff00) | ((c >> 16) & 255);
        out.images.push_back(std::move(img));
        out.description = L"Blender  ·  内嵌预览";
        return;
    }
}
static void psdThumbnail(Content &out) {
    std::ifstream in(out.path, std::ios::binary);
    auto read = [&](unsigned n) {
        uint32_t v = 0;
        for (unsigned j = 0; j < n; j++)
            v = (v << 8) | uint8_t(in.get());
        return v;
    };
    if (read(4) != 0x38425053)
        return;
    in.seekg(26);
    auto colors = read(4);
    if (colors > 16777216)
        return;
    in.seekg(colors, std::ios::cur);
    auto resources = read(4);
    if (resources > 67108864)
        return;
    auto end = uint64_t(in.tellg()) + resources;
    for (int j = 0; j < 2048 && in && uint64_t(in.tellg()) < end; ++j) {
        if (read(4) != 0x3842494d)
            return;
        auto id = read(2), name = read(1);
        in.seekg(name + ((name + 1) & 1), std::ios::cur);
        auto len = read(4);
        if (len > resources || uint64_t(in.tellg()) + len > end)
            return;
        if (id != 1036 || len < 29 || len > 8 * 1024 * 1024) {
            in.seekg(len + (len & 1), std::ios::cur);
            continue;
        }
        if (read(4) != 1)
            return;
        in.seekg(24, std::ios::cur);
        std::vector<uint8_t> jpg(len - 28);
        if (!in.read((char *)jpg.data(), jpg.size()))
            return;
        Streams::InMemoryRandomAccessStream stream;
        Streams::DataWriter writer(stream);
        writer.WriteBytes(jpg);
        writer.StoreAsync().get();
        writer.DetachStream();
        stream.Seek(0);
        out.description = L"Photoshop  ·  内嵌预览";
        decode(out, stream, false);
        return;
    }
}
#include "media90.inl"
Content load(const std::wstring &path, int page, bool folder, bool audio, bool reduced) {
    Content out;
    out.path = path;
    if (!readable(path))
        return out;
    try {
        Apartment apt;
        if (folder) {
            std::error_code ec;
            unsigned n = 0;
            for (fs::directory_iterator it(path, ec), end; !ec && it != end && n < 5000; it.increment(ec)) {
                DWORD attr = GetFileAttributesW(it->path().c_str());
                if (attr & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_REPARSE_POINT))
                    continue;
                if (n++ < 14)
                    out.lines.push_back((attr & FILE_ATTRIBUTE_DIRECTORY ? L"▸  " : L"·   ") +
                                        it->path().filename().wstring());
            }
            out.description = std::to_wstring(n) + (n >= 5000 ? L"+ 项" : L" 项");
            return out;
        }
        auto ext = fs::path(path).extension().wstring();
        CharLowerBuffW(ext.data(), DWORD(ext.size()));
        if(ext==L".eps"){
            std::ifstream in(path,std::ios::binary);
            uint32_t head[7]={};
            if(!in.read((char*)head,sizeof(head))||head[0]!=0xc6d3d0c5||!head[6]||head[6]>8388608)return out;
            in.seekg(head[5]);
            std::vector<uint8_t> tif(head[6]);
            if(!in.read((char*)tif.data(),tif.size()))return out;
            Streams::InMemoryRandomAccessStream stream;
            Streams::DataWriter writer(stream);writer.WriteBytes(tif);
            writer.StoreAsync().get(); writer.DetachStream();stream.Seek(0);
            decode(out,stream,false);out.description=L"EPS · 内嵌 TIFF";
            return out;
        }
        if(ext==L".obj"||ext==L".glb"||ext==L".stl"){
            try{shape90(out,ext);}catch(...){out.mesh.clear();}
            return out;
        }
        if(ext==L".ttf"||ext==L".otf"||ext==L".ttc"){font90(out);return out;}
        bool office=ext==L".docx"||ext==L".xlsx"||ext==L".pptx";
        if(office||ext==L".zip"||ext==L".rar"||ext==L".7z"){Archive90 a;a.load(out,office);return out;}
        static const std::set<std::wstring> code={L".py",L".js",L".ts",L".cpp",L".c",L".cs",L".h",L".html",L".json",L".css",L".rs",L".java",L".xml",L".go",L".tsx",L".ps1",L".inl"};
        out.code=code.contains(ext);
        if (out.code || ext == L".md" || ext == L".txt" || ext == L".log" || ext == L".csv") {
            std::ifstream file(path, std::ios::binary);
            std::string buf(65536, 0);
            file.read(buf.data(), buf.size());
            buf.resize(size_t(file.gcount()));
            std::wstring text;
            if (buf.starts_with("\xff\xfe")) {
                text.resize((buf.size() - 2) / 2);
                memcpy(text.data(), buf.data() + 2, text.size() * 2);
            } else {
                text.resize(buf.size());
                int n = MultiByteToWideChar(CP_UTF8, 0, buf.data(), int(buf.size()), text.data(),
                                            int(text.size()));
                text.resize(n);
            }
            if (text.starts_with(0xfeff))
                text.erase(0, 1);
            std::wistringstream lines(text);
            for (std::wstring line; out.lines.size() < 400 && getline(lines, line);) {
                if (line.ends_with(L'\r'))
                    line.pop_back();
                if (line.empty())
                    out.lines.emplace_back();
                for (size_t j = 0; j < line.size() && out.lines.size() < 400; j += 52)
                    out.lines.push_back(line.substr(j, 52));
            }
            out.description = out.code?L"源代码预览":L"文本预览";
            return out;
        }
        if (audio) {
            waveform(out);
            return out;
        }
        if (ext == L".blend") {
            blendThumbnail(out);
            return out;
        }
        if (ext == L".psd" || ext == L".psb") {
            psdThumbnail(out);
            if(ext==L".psd")layers90(out);
            return out;
        }
        if (ext == L".pdf" || ext == L".ai") {
            auto file = StorageFile::GetFileFromPathAsync(path).get();
            auto pdf = Data::Pdf::PdfDocument::LoadFromFileAsync(file).get();
            if (!pdf.PageCount())
                return out;
            out.pages = pdf.PageCount();
            out.position = std::clamp(page, 0, int(out.pages - 1));
            auto sheet = pdf.GetPage(out.position);
            Streams::InMemoryRandomAccessStream stream;
            Data::Pdf::PdfPageRenderOptions options;
            auto sz = sheet.Size();
            float ratio = 1600.f / std::max(sz.Width, sz.Height);
            options.DestinationWidth(std::max(1u, unsigned(sz.Width * ratio)));
            options.DestinationHeight(std::max(1u, unsigned(sz.Height * ratio)));
            sheet.RenderToStreamAsync(stream, options).get();
            stream.Seek(0);
            out.description =
                L"第 " + std::to_wstring(out.position + 1) + L" / " + std::to_wstring(out.pages) + L" 页";
            decode(out, stream, false);
            sheet.Close();
        } else if (ext == L".gif" || ext == L".webp" || ext == L".jpg" || ext == L".jpeg" || ext == L".bmp" ||
                   ext == L".png" || ext == L".heic" || ext == L".avif" || ext == L".tif" ||
                   ext == L".tiff" || ext == L".dng" || ext == L".nef" || ext == L".arw" || ext == L".cr2" ||
                   ext == L".cr3" || ext == L".raf" || ext == L".raw") {
            auto file = StorageFile::GetFileFromPathAsync(path).get();
            decode(out, file.OpenAsync(FileAccessMode::Read).get(),
                   !reduced && (ext == L".gif" || ext == L".webp"));
        }
    } catch (...) {
    }
    return out;
}
} // namespace preview
#include "nowplaying.inl"
#include "lyric_service.inl"
#include "notification_listener.inl"
#include "bluetooth_listener.inl"
#include "airpods_control.inl"
