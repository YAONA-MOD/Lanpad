{
    using Shelf = notch::Island;
    using Op = Shelf::ShelfOp;
    using Opt = notch::ShelfOptions;
    Keys requested;
    Op lastOp = Op::Locate;
    s->shelfAction = [&](Op op, const Keys &paths) {
        requested = paths;
        lastOp = op;
        return u.islandShelfAction(op, paths);
    };
    auto t0 = playing::clock();
    s->click(Shelf::OpenShelf, t0);
    expect(s->shelfOpen && s->flow.to && u.hub == 37 && s->shelfItems == u.shelf90,
           "drop receipt expands in place, settings unchanged");
    auto firstCell = s->shelfBox(0);
    P point{firstCell.left + 20, firstCell.top + 20};
    expect(s->hit(point, t0) == Shelf::ShelfItem0, "shelf cell geometry matches rendering");
    s->click(Shelf::ShelfItem1, t0);
    s->click(Shelf::ShelfCopy, t0);
    expect(lastOp == Op::Copy && requested == Keys{second}, "copy uses selected references only");
    s->click(Shelf::ShelfItem0, t0);
    s->shelfPress = s->shelfRevision;
    s->shelfOrigin = point;
    s->down = Shelf::ShelfItem0;
    s->dragFromShelf({point.x + 2, point.y}, t0);
    expect(lastOp == Op::Copy, "small pointer movement stays a click");
    s->dragFromShelf({point.x + 12, point.y}, t0);
    expect(lastOp == Op::Drag && requested == u.shelf90 && !s->dialog, "multi-select drag payload");
    u.shelfDragFinished(requested, DRAGDROP_S_DROP, DROPEFFECT_COPY);
    expect(u.shelf90.size() == 2, "drag out retains references by default");
    u.shelfOptions.flags[Opt::Remove] = true;
    u.shelfDragFinished(requested, DRAGDROP_S_CANCEL, DROPEFFECT_COPY);
    u.shelfDragFinished(requested, DRAGDROP_S_DROP, DROPEFFECT_NONE);
    expect(u.shelf90.size() == 2, "cancelled and refused drags keep references");
    u.shelfDragFinished({second}, DRAGDROP_S_DROP, DROPEFFECT_COPY);
    expect(s->shelfItems == Keys{file} && fs::exists(second),
           "opt-in removes only successfully delivered references");
    u.shelfOptions = {};
    auto temp = dir / (L"pack-" + to_wstring(GetCurrentProcessId()) + L"-" + to_wstring(GetTickCount64()));
    fs::create_directories(temp);
    auto nested = (temp / L"图像.png").wstring();
    fs::copy_file(file, nested);
    auto mixed = u.data66({nested, second});
    FORMATETC fmt{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM medium{};
    bool multiple = mixed && SUCCEEDED(mixed->GetData(&fmt, &medium));
    if (multiple) {
        multiple = DragQueryFileW((HDROP)medium.hGlobal, 0xffffffff, nullptr, 0) == 2;
        ReleaseStgMedium(&medium);
    }
    expect(multiple, "Windows CF_HDROP contains files from different folders");
    u.shelf90 = {nested, second, file};
    u.syncShelf();
    s->click(Shelf::ShelfZip, t0);
    expect(lastOp == Op::Pack && requested == u.shelf90, "pack uses entire tray when nothing selected");
    auto zip = (temp / L"Lanpad.zip").wstring();
    u.beginShelfJob(824, requested, L"", true);
    u.task90.wait();
    u.finishShelf90();
    expect(fs::exists(zip) && u.shelf90.back() == zip && s->shelfTargets() == Keys{zip},
           "generated ZIP ready to drag");
    auto bytes = fs::file_size(zip);
    u.beginShelfJob(824, {nested}, L"", true);
    u.task90.wait();
    u.finishShelf90();
    expect(bytes && fs::file_size(zip) == bytes && s->shelfProgress == -1 && u.shelf90.size() == 4 &&
               u.shelfPercent96->load() != 100,
           "ZIP never replaces an existing file");
    for (int i = 0; i < 5; ++i)
        u.shelf90.push_back((temp / to_wstring(i)).wstring());
    u.syncShelf();
    expect(s->shelfPage == 2 && s->shelfIndex(Shelf::ShelfItem1) == -1, "new additions reveal last page");
    s->click(Shelf::ShelfItem0, t0);
    s->click(Shelf::ShelfBack, t0);
    s->click(Shelf::ShelfItem1, t0);
    expect(s->shelfPage == 1 && s->shelfTargets() == Keys{u.shelf90[5], u.shelf90[8]},
           "selection spans pages in tray order");
    s->click(Shelf::ShelfAll, t0);
    expect(s->shelfSelection.size() == 9, "select all pages");
    s->click(Shelf::ShelfClear, t0);
    expect(s->shelfItems.size() == 9, "clear requires confirmation");
    s->click(Shelf::ShelfClear, t0 + 4);
    expect(s->shelfItems.size() == 9, "clear confirmation times out");
    s->click(Shelf::ShelfClear, t0 + 5);
    expect(s->shelfItems.empty() && !s->shelfOpen && !s->shelfEnabled() && fs::exists(nested) &&
               fs::exists(zip),
           "clear only releases references");
    u.shelfOptions.flags[Opt::HideEmpty] = false;
    u.syncShelf(false);
    expect(s->shelfEnabled(), "optional empty tray stays reachable");
    u.shelfOptions = {};
    s->shelfAction = {};
    u.shelf90 = {file, second};
    u.syncShelf(false);
}
