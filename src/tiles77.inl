// A folder's four thumbnails share one transparent atlas tile. The background
// lens and the tilt transform stay live, so they can move independently.
struct Tile {
    array<Bitmap, 4> sources;
    Bitmap image;
};
map<wstring, Tile> tiles;
bool folderTile(const wstring &group, const array<wstring, 4> &names, Box b, float opacity,
                const D2D1_MATRIX_4X4_F *tilt) {
    array<Bitmap, 4> sources{};
    for (int i = 0; i < 4; ++i) {
        if (names[i].empty())
            continue;
        auto it = icons.find(names[i]);
        if (it == icons.end() || !it->second)
            return false;
        lastDraw[names[i]] = drawStamp;
        sources[i] = it->second;
    }
    if (tiles.size() >= 16 && !tiles.contains(group))
        tiles.erase(tiles.begin());
    auto &tile = tiles[group];
    if (!tile.image || tile.sources != sources) {
        if (mipBudget <= 0)
            return false;
        --mipBudget;
        constexpr float side = 192;
        tile.image = target(192, 192);
        tile.sources = sources;
        resizeDC->SetTarget(tile.image.Get());
        resizeDC->BeginDraw();
        resizeDC->Clear(ColorF(0u, 0.f));
        for (int i = 0; i < 4; ++i)
            if (sources[i]) {
                auto dest = centered(side * (.5f + (i % 2 - .5f) * .405f),
                                     side * (.5f + (i / 2 - .5f) * .405f), side * .357f, side * .357f);
                resizeDC->DrawBitmap(sources[i].Get(), &dest, 1, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC,
                                     nullptr, nullptr);
            }
        check(resizeDC->EndDraw());
        resizeDC->SetTarget(nullptr);
    }
    dc->DrawBitmap(tile.image.Get(), &b, clamp1(opacity), D2D1_INTERPOLATION_MODE_LINEAR, nullptr, tilt);
    return true;
}
