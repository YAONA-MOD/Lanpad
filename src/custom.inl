// 从用户选中的图像读取像素。ICO 取最大帧，原文件不需要一直留在原处。
bool readArtwork(const wchar_t *path, IconPixels &src) {
    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(wic->CreateDecoderFromFilename(path, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                              &decoder)))
        return false;
    UINT count = 0, w = 0, h = 0;
    if (FAILED(decoder->GetFrameCount(&count)))
        return false;
    ComPtr<IWICBitmapFrameDecode> chosen;
    for (UINT i = 0; i < min(count, 128u); i++) {
        ComPtr<IWICBitmapFrameDecode> frame;
        UINT x = 0, y = 0;
        if (SUCCEEDED(decoder->GetFrame(i, &frame)) && SUCCEEDED(frame->GetSize(&x, &y)) && x && y &&
            x <= 8192 && y <= 8192 && x * y > w * h) {
            chosen = frame;
            w = x;
            h = y;
        }
    }
    if (!chosen)
        return false;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> converter;
    double scale = min(1., 512. / max(w, h));
    w = max(1u, UINT(w * scale));
    h = max(1u, UINT(h * scale));
    if (FAILED(wic->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(chosen.Get(), w, h, WICBitmapInterpolationModeFant)) ||
        FAILED(wic->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(scaler.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                     nullptr, 0, WICBitmapPaletteTypeCustom)))
        return false;

    src.w = w;
    src.h = h;
    src.pixels.resize(w * h);
    if (FAILED(converter->CopyPixels(nullptr, w * 4, w * h * 4, (BYTE *)src.pixels.data())))
        return false;
    src.measure();
    if (src.extent() < 8)
        return false;
    return true;
}
bool importIcon(const App &a, const wchar_t *path) {
    IconPixels src;
    return readArtwork(path, src) && glass::write(a, glass::finish(src), true);
}
