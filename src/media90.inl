#include "archive90.inl"
using Point90 = std::array<float, 3>;
static void shape90(Content &out, const std::wstring &ext) {
    std::ifstream f(out.path, std::ios::binary);
    std::vector<Point90> vertices;
    auto &mesh = out.mesh;
    auto face = [&](Point90 a, Point90 b, Point90 c) {
        if (mesh.size() >= 3600)
            return;
        for (auto p : {a, b, c})
            for (float n : p)
                if (!std::isfinite(n) || std::abs(n) > 1.e12f)
                    return;
        mesh.insert(mesh.end(), {a, b, c});
    };
    if (ext == L".glb") {
        auto word = [&]() {
            uint32_t x = 0;
            f.read((char *)&x, 4);
            return x;
        };
        if (word() != 0x46546c67 || word() != 2)
            return;
        word();
        auto len = word();
        if (len > 1024 * 1024 || word() != 0x4e4f534a)
            return;
        std::string buf(len, 0);
        if (!f.read(buf.data(), len))
            return;
        auto total = word();
        if (word() != 0x004e4942)
            return;
        auto obj = Data::Json::JsonObject::Parse(winrt::to_hstring(buf));
        auto integer = [](double v) -> size_t {
            if (!(v >= 0 && v < 1.e9))
                throw E_FAIL;
            return size_t(v);
        };
        auto primitive =
            obj.GetNamedArray(L"meshes").GetObjectAt(0).GetNamedArray(L"primitives").GetObjectAt(0);
        if (primitive.GetNamedNumber(L"mode", 4) != 4)
            return;
        auto accessor = [&](double index, bool position) {
            auto a = obj.GetNamedArray(L"accessors").GetObjectAt(unsigned(integer(index)));
            auto v = obj.GetNamedArray(L"bufferViews")
                         .GetObjectAt(unsigned(integer(a.GetNamedNumber(L"bufferView"))));
            auto type = integer(a.GetNamedNumber(L"componentType"));
            if (position ? (type != 5126 || a.GetNamedString(L"type") != L"VEC3")
                         : (type != 5121 && type != 5123 && type != 5125))
                throw E_FAIL;
            size_t width = position ? 12 : type == 5121 ? 1 : type == 5123 ? 2 : 4;
            auto stride = integer(v.GetNamedNumber(L"byteStride", double(width)));
            auto offset =
                integer(v.GetNamedNumber(L"byteOffset", 0)) + integer(a.GetNamedNumber(L"byteOffset", 0));
            auto count = std::min<size_t>(integer(a.GetNamedNumber(L"count")), position ? 65536 : 3600);
            if (!count || stride < width || stride > 256 || offset + stride * (count - 1) + width > total)
                throw E_FAIL;
            f.seekg(28ull + len + offset);
            std::vector<char> bytes(stride * (count - 1) + width);
            if (!f.read(bytes.data(), bytes.size()))
                throw E_FAIL;
            Point90 tri[3];
            for (size_t j = 0; j < count; j++) {
                if (position) {
                    Point90 pt;
                    memcpy(pt.data(), bytes.data() + stride * j, width);
                    vertices.push_back(pt);
                } else {
                    unsigned k = 0;
                    memcpy(&k, bytes.data() + stride * j, width);
                    if (k >= vertices.size())
                        throw E_FAIL;
                    tri[j % 3] = vertices[k];
                    if (j % 3 == 2)
                        face(tri[0], tri[1], tri[2]);
                }
            }
        };
        accessor(primitive.GetNamedObject(L"attributes").GetNamedNumber(L"POSITION"), true);
        if (primitive.HasKey(L"indices"))
            accessor(primitive.GetNamedNumber(L"indices"), false);
        else
            for (size_t i = 2; i < vertices.size() && mesh.size() < 3600; i += 3)
                face(vertices[i - 2], vertices[i - 1], vertices[i]);
    } else {
        if (ext == L".stl") {
            f.seekg(80);
            uint32_t n = 0;
            f.read((char *)&n, 4);
            if (n && 84ull + 50ull * n <= fs::file_size(out.path)) {
                for (unsigned i = 0; i < std::min(n, 1200u); i++) {
                    char record[50];
                    if (!f.read(record, 50))
                        break;
                    Point90 tri[3];
                    memcpy(tri, record + 12, 36);
                    face(tri[0], tri[1], tri[2]);
                }
            }
            f.clear();
            f.seekg(0);
        }
        if (mesh.empty()) {
            std::string buf(4 * 1024 * 1024, 0);
            f.read(buf.data(), buf.size());
            buf.resize(f.gcount());
            std::istringstream in(std::move(buf));
            for (std::string line; mesh.size() < 3600 && vertices.size() < 65536 && std::getline(in, line);) {
                std::istringstream row(line);
                std::string op;
                row >> op;
                if (op == "v" || op == "vertex") {
                    Point90 p{};
                    if (row >> p[0] >> p[1] >> p[2])
                        vertices.push_back(p);
                    if (op == "vertex" && vertices.size() == 3) {
                        face(vertices[0], vertices[1], vertices[2]);
                        vertices.clear();
                    }
                } else if (op == "f") {
                    std::string index;
                    size_t first = 0, prev = 0, count = 0;
                    while (row >> index && mesh.size() < 3600) {
                        auto n = strtoul(index.c_str(), nullptr, 10);
                        if (!n || n > vertices.size())
                            break;
                        if (!count)
                            first = n - 1;
                        if (count >= 2)
                            face(vertices[first], vertices[prev], vertices[n - 1]);
                        prev = n - 1;
                        count++;
                    }
                }
            }
        }
    }
    if (mesh.empty())
        return;
    Point90 lo = mesh[0], hi = lo;
    for (auto &pt : mesh)
        for (int j = 0; j < 3; j++) {
            lo[j] = std::min(lo[j], pt[j]);
            hi[j] = std::max(hi[j], pt[j]);
        }
    float width = std::max({hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2], .00000001f});
    for (auto &pt : mesh)
        for (int j = 0; j < 3; j++)
            pt[j] = (pt[j] - (lo[j] + hi[j]) * .5f) / width;
    out.description = L"线框 · " + std::to_wstring(mesh.size() / 3) + L" 个三角面";
    out.detail = L"滚轮旋转  ·  最多预览 1200 面";
}
static void layers90(Content &out) {
    std::ifstream in(out.path, std::ios::binary);
    auto read = [&](int n) {
        uint32_t x = 0;
        while (n--) {
            int c = in.get();
            if (c < 0)
                throw E_FAIL;
            x = x * 256 + c;
        }
        return x;
    };
    if (read(4) != 0x38425053 || read(2) != 1)
        return;
    in.seekg(26);
    auto skip = [&]() {
        auto n = read(4);
        if (n > 128 * 1024 * 1024)
            throw E_FAIL;
        in.seekg(n, std::ios::cur);
    };
    skip();
    skip();
    if (!read(4) || !read(4))
        return;
    int count = std::abs(int(int16_t(read(2))));
    if (!count || count > 30000)
        return;
    out.description = std::to_wstring(count) + L" 个图层";
    for (int i = 0; i < std::min(count, 64); i++) {
        in.seekg(16, std::ios::cur);
        auto channels = read(2);
        if (channels > 64)
            return;
        in.seekg(channels * 6 + 12, std::ios::cur);
        auto len = read(4);
        if (len > 16777216)
            return;
        auto end = in.tellg() + std::streamoff(len);
        skip();
        skip();
        auto n = read(1);
        std::wstring name;
        for (unsigned j = 0; j < n; j++)
            name += wchar_t(read(1));
        in.seekg((4 - (n + 1) % 4) % 4, std::ios::cur);
        for (int j = 0; j < 100 && in.tellg() < end; j++) {
            if (read(4) != 0x3842494d)
                break;
            auto tag = read(4), bytes = read(4);
            if (bytes > len)
                break;
            if (tag == 0x6c756e69 && bytes >= 4) {
                auto chars = std::min({read(4), (bytes - 4) / 2, 80u});
                name.clear();
                for (unsigned z = 0; z < chars; z++)
                    name += wchar_t(read(2));
                break;
            }
            in.seekg(bytes + (bytes & 1), std::ios::cur);
        }
        if (!name.empty())
            out.lines.push_back(name);
        in.seekg(end);
    }
}
static void font90(Content &out) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IDWriteFactory> factory;
    winrt::check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory),
                                             (IUnknown **)factory.GetAddressOf()));
    ComPtr<IDWriteFontFile> file;
    winrt::check_hresult(factory->CreateFontFileReference(out.path.c_str(), nullptr, &file));
    BOOL ok = FALSE;
    DWRITE_FONT_FILE_TYPE ft{};
    DWRITE_FONT_FACE_TYPE type{};
    UINT32 count = 0;
    if (FAILED(file->Analyze(&ok, &ft, &type, &count)) || !ok || !count)
        return;
    ComPtr<IDWriteFontFace> face;
    winrt::check_hresult(
        factory->CreateFontFace(type, 1, file.GetAddressOf(), 0, DWRITE_FONT_SIMULATIONS_NONE, &face));
    ComPtr<IDWriteGdiInterop> gdi;
    winrt::check_hresult(factory->GetGdiInterop(&gdi));
    ComPtr<IDWriteBitmapRenderTarget> target;
    winrt::check_hresult(gdi->CreateBitmapRenderTarget(nullptr, 900, 540, &target));
    auto dc = target->GetMemoryDC();
    PatBlt(dc, 0, 0, 900, 540, BLACKNESS);
    target->SetPixelsPerDip(1);
    ComPtr<IDWriteRenderingParams> params;
    winrt::check_hresult(factory->CreateRenderingParams(&params));
    int row = 0;
    for (std::wstring s : {L"Aa  岚", L"ABCDEFGHIJKLM", L"nopqrstuvwxyz", L"0123456789  & ?!"}) {
        std::vector<UINT32> code(s.begin(), s.end());
        std::vector<UINT16> glyphs(s.size());
        face->GetGlyphIndices(code.data(), UINT32(code.size()), glyphs.data());
        DWRITE_GLYPH_RUN run{face.Get(), row ? 68.f : 145.f, UINT32(code.size()), glyphs.data()};
        target->DrawGlyphRun(45, 170.f + row * 103, DWRITE_MEASURING_MODE_NATURAL, &run, params.Get(),
                             RGB(229, 242, 255), nullptr);
        row++;
    }
    Image image{900, 540, {}};
    image.pixels.resize(900 * 540);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), 900, -540, 1, 32, BI_RGB};
    if (GetDIBits(dc, (HBITMAP)GetCurrentObject(dc, OBJ_BITMAP), 0, 540, image.pixels.data(), &bi,
                  DIB_RGB_COLORS)) {
        for (auto &pixel : image.pixels)
            pixel |= 0xff000000;
        out.images.push_back(std::move(image));
        out.description = L"字体样张";
    }
}
