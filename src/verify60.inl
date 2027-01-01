{
    u.reset();
    u.quick = true;
    u.visible = true;
    u.opening.set(1);
    auto dir60 = fs::absolute(home.parent_path() / L"docs" / L"assets");
    if (fs::exists(dir60 / L"demo.mp4")) {
        u.files60 = make_shared<finder::Store>();
        u.files60->scope = {{dir60}, {}, {}};
        u.files60->rebuild({});
        u.engine60.start(nullptr);
        auto search60 = [&](wstring term, int tab) {
            u.query = term;
            u.resultGroup = tab;
            u.positionText(term.size());
            u.search();
            for (int i = 0; i < 260 && u.filePending; i++) {
                Sleep(5);
                u.receiveFiles();
            }
            u.t += .55;
            u.draw();
        };
        for (auto term : {L"demo", L"grid", L"not-found", L"demo", L"appearance"}) {
            u.query = term;
            u.search();
        }
        search60(L"@图片", 0);
        expect(!u.filePending && u.galleryOn() && u.results.size() >= 5,
               "live indexed gallery and async reply");
        for (int i = 0; i < min(8, int(u.results.size())); i++) {
            auto path = u.index.extra.at(u.results[i]).path;
            auto mini60 = async(launch::async, Pad::thumbnail, path, false).get();
            if (!mini60.pixels.empty())
                u.minis[path] = u.r.bitmap(mini60.w, mini60.h, mini60.pixels.data());
        }
        expect(u.minis.contains((dir60 / L"lan.svg").wstring()), "SVG with local references");
        auto selectFile60 = [&](wstring name) {
            for (int j = 0; j < int(u.results.size()); j++)
                if (u.index.extra.at(u.results[j]).title == name)
                    u.selected = j;
            u.draw();
        };
        selectFile60(L"lan.webp");
        auto loaded60 =
            async(launch::async, Pad::load60, u.previewPath, finder::Picture, 0, false, true, u.files60)
                .get();
        expect(!loaded60.content.images.empty(), "WebP or shell thumbnail");
        u.mediaData = move(loaded60);
        u.artShow.set(1);
        shot(L"gallery60.png");
        shot(L"gallery66.png");
        auto previousOffset = u.quickOffset;
        u.attached96 = true;
        u.quickOffset = {0, 58};
        shot(L"island-gallery.png");
        auto wide = u.searchShape96(u.outerSpot(), 1);
        expect(wide.half == 560 && wide.height == u.spotBox().bottom - 58 && u.sidePanel(),
               "island search expanded with picture preview");
        u.attached96 = false;
        u.quickOffset = previousOffset;
        u.layout66 = 2;
        shot(L"flow66.png");
        u.choose66(3, false);
        u.choose66(4, false);
        u.openFileMenu(3, {u.cx() + 55, 310});
        shot(L"actions66.png");
        expect(u.actionPaths(3).size() == 2 && u.actionOpen.to, "multi-select file menu");
        auto saved66 = u.fileStars;
        u.fileAction(4);
        expect(u.fileStars.size() >= 2, "batch favorite without filesystem changes");
        u.query = L"@收藏";
        Keys starResults;
        u.addSaved66(starResults, true);
        expect(starResults.size() == 2, "favorite file filter");
        u.query = L"@图片";
        u.fileStars = saved66;
        u.pickedFiles66.clear();
        u.layout66 = 1;
        u.actionOpen.set(0);
        u.pinQuery();
        expect(u.savedFilters.size() == 1, "pin search");
        u.pinQuery();
        expect(u.savedFilters.empty(), "unpin search");
        u.noticeEnd = 0;
        expect(!u.validLeaf(L"../bad") && !u.validLeaf(L"con.txt") && u.validLeaf(L"设计 02.psd"),
               "rename validation");
        u.selected = 3;
        u.togglePhoto();
        u.t += .12;
        u.draw();
        expect(u.photoShow.active(u.t) && u.transitionImage, "shared image animation");
        u.t += .5;
        u.draw();
        u.togglePhoto();
        u.t += .5;
        u.draw();
        expect(u.hit({Chrome::midX(u.tileBox(2)), Chrome::midY(u.tileBox(2))}) == 2, "gallery hit test");
        selectFile60(L"lan.svg");
        u.mediaData =
            async(launch::async, Pad::load60, u.previewPath, finder::Picture, 0, false, true, u.files60)
                .get();
        u.artShow.set(1);
        shot(L"vector60.png");
        expect(u.photoArt && u.photoArt->GetSize().width == 1280, "high resolution SVG preview");
        selectFile60(L"appearance.webp");
        u.key(VK_SPACE);
        u.skipSpace = false;
        expect(!u.photoPath.empty(), "space opens Quick Look");
        // Gallery order depends on the assets and their timestamps.
        const int next60 = u.selected + 1;
        expect(u.photoPath == (dir60 / L"appearance.webp").wstring() && next60 < int(u.results.size()),
               "preview starts on the settings screenshot with a following image");
        const auto nextPath60 = u.index.extra.at(u.results[next60]).path;
        u.key(VK_RIGHT);
        expect(u.selected == next60 && u.photoPath == nextPath60, "adjacent file in preview");
        u.key(VK_ESCAPE);
        expect(u.photoPath.empty() && u.query == L"@图片", "return to gallery");
        expect(!u.transitionImage || abs(Chrome::midX(u.flightTo) - u.r.W * .5f) < 1,
               "return from original preview center");
        u.t += .5;
        u.draw();
        search60(L"webp", 2);
        u.t += .6;
        u.draw();
        u.mediaData =
            async(launch::async, Pad::load60, u.previewPath, finder::Picture, 0, false, true, u.files60)
                .get();
        u.artShow.set(1);
        u.draw();
        shot(L"list66.png");
        expect(!u.results.empty() && !u.galleryOn(), "list view and real thumbnails");
        search60(L"demo", 6);
        expect(u.results.size() == 1 && u.previewPath.ends_with(L"demo.mp4"), "video search");
        u.test = false;
        u.t += .2;
        u.draw();
        for (int i = 0; i < 80 && !u.frameReady; i++) {
            Sleep(35);
            u.t += .035;
            u.draw();
        }
        u.test = true;
        expect(u.frameReady && u.mediaData.player && u.mediaData.player->status().muted,
               "muted video decoded to D3D");
        expect(u.solo60() && !u.sidePanel(), "single media uses full width");
        if (u.mediaData.player) {
            u.mediaData.player->seek(4);
            Sleep(250);
            u.draw();
            Sleep(80);
        }
        shot(L"movie60.png");
        u.key(VK_F3);
        shot(L"look60.png");
        u.key(VK_ESCAPE);
        u.reset();
        expect(!u.mediaData.player && !u.surface60 && !u.videoArt && !u.photoArt && u.minis.empty(),
               "release playback and cached textures");
        u.query = L"@图片";
        u.results.reserve(65536);
        u.baseResults.reserve(4096);
        u.metadata.reserve(65536);
        u.index.extra[L"discard"] = {L"result", L"file", L"", 0};
        u.releaseSearchView();
        expect(u.index.extra.empty() && u.results.capacity() < 100 && u.metadata.bucket_count() < 100 &&
                   u.baseResults.capacity() < 100,
               "hidden search frees high-water allocations");
        u.engine60.retireCache();
        search60(L"@图片", 0);
        expect(u.galleryOn() && u.results.size() >= 5 && !u.filePending,
               "wake from idle and immediate indexed query");
        u.reset();
        u.files60.reset();
        expect(lookup::Term(L"Adobe Photoshop 2025").score(L"photoshp") > 0, "application typo ranking");
        {
            auto obj =
                Pad::data66({(dir60 / L"lan.svg").wstring(), (home.parent_path() / L"README.md").wstring()});
            FORMATETC fmt{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
            STGMEDIUM data{};
            bool ready = obj && SUCCEEDED(obj->GetData(&fmt, &data));
            auto payloadCount =
                ready ? DragQueryFileW(static_cast<HDROP>(data.hGlobal), 0xffffffff, nullptr, 0) : 0;
            if (ready)
                ReleaseStgMedium(&data);
            expect(payloadCount == 2, "cross-folder drag payload");
        }
        auto scratch = home.parent_path() / L"build" / (L"verify66-" + to_wstring(GetTickCount64()));
        if (fs::create_directory(scratch)) {
            auto testSource = scratch / L"testSource.txt", after = scratch / L"after.txt";
            ofstream(testSource) << "rename isolated";
            u.test = false;
            bool changed = u.changeFiles66({testSource.wstring()}, 5, L"after.txt");
            u.test = true;
            string line66;
            getline(ifstream(after), line66);
            expect(changed && !fs::exists(testSource) && line66 == "rename isolated",
                   "isolated shell rename");
            auto sample = scratch / L"sample.blend";
            {
                ofstream out(sample, ios::binary);
                out.write("BLENDER-v300TEST", 16);
                uint32_t header[] = {12, 0, 0, 0, 0, 1, 1, 0xff332211};
                out.write(reinterpret_cast<char *>(header), sizeof(header));
            }
            auto content66 =
                async(launch::async, preview::load, sample.wstring(), 0, false, false, false).get();
            expect(!content66.images.empty() && content66.images.front().pixels.at(0) == 0xff112233,
                   "Blender embedded preview");
            fs::remove(sample);
            fs::remove(testSource);
            fs::remove(after);
            fs::remove(scratch);
        }
    }
    u.quick = false;
    u.reset();
    u.openSettings();
    u.setHub(17);
    u.hubAction(730);
    shot(L"settings60.png");
    expect(u.hub == 28 && u.section(28) == 7, "search settings");
    u.hubAction(226);
    expect(u.hub == 17, "search settings return");
    u.setHub(8);
    u.hubAction(739);
    expect(u.hub == 29 && u.section(29) == 8, "resource page under system");
    auto prevMode = u.fileMode;
    auto forecast = u.anticipate;
    u.hubAction(734);
    u.t += .09;
    auto mid = u.speedChoice.value(u.t);
    u.hubAction(732);
    expect(abs(mid - u.speedChoice.value(u.t)) < .001 && !u.canPredict(), "reversible preset and eco");
    u.hubAction(733);
    u.hubAction(740);
    u.hubAction(740);
    expect(u.anticipate == forecast && u.fileMode == 1, "prediction toggle reverses");
    shot(L"performance77.png");
    u.hubAction(732 + prevMode);
    u.hubAction(226);
    expect(u.hub == 8, "resource page return");
    u.closeChrome(true);
    u.reset();
}
