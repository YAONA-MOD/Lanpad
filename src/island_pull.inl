wake::Options wakeOptions;
Motion pullStretch;
P pullOrigin{};
bool pullTracking = false, pullMoved = false, pullRejected = false;
double lastPullWheel = -1;
int pullWheelAmount = 0;
bool pullSurface(double at) const {
    return visible && !dialog && !track.playing && !media.to && media.value(at) < .01f && !shelfEnabled() &&
           !activityMotion.to && live(at) < .01f && !alertMotion.to && banner(at) < .01f && !taskCount &&
           !shelfOpen && !airView.to && !taskTab && !shelfDragging;
}
bool beginPull(P point, double at) {
    if (wakeOptions.values[wake::Pull] == wake::Action::Off || !pullSurface(at) || point.y > 12 ||
        abs(point.x - cx) > 50 || !shape(at).contains(point) || down != Outside || pullTracking)
        return false;
    if (flow.to || flow.active(at))
        expand(false, at);
    enterAt = leaveAt = 0;
    pullTracking = true;
    pullMoved = pullRejected = false;
    pullOrigin = point;
    down = pressed = Body;
    insideIsland = true;
    dirty = true;
    if (window) {
        revealPlayer(at);
        SetCapture(window);
        // Non-activating windows can lose pointer messages outside their bounds.
        SetTimer(window, 4, 24, nullptr);
    }
    return true;
}
void movePull(P pt, double at) {
    if (!pullTracking)
        return;
    float x = abs(pt.x - pullOrigin.x), y = pt.y - pullOrigin.y;
    if (!pullSurface(at) || y < -9 || (x > 14 && x > max(0.f, y) * .85f))
        pullRejected = true;
    if (x >= 6 || abs(y) >= 6)
        pullMoved = true;
    float amount = pullRejected || !pullMoved ? 0.f : clamp(y / wakeOptions.distance(), 0.f, 1.15f);
    if (reduced)
        amount = amount >= 1.f ? 1.f : amount > 0 ? .60f : 0;
    if (amount != pullStretch.to) {
        pullStretch.set(amount);
        dirty = true;
    }
}
void stopPull(double at, bool immediate = false) {
    if (window && pullTracking)
        KillTimer(window, 4);
    pullTracking = false;
    pullRejected = pullMoved = false;
    if (immediate || reduced)
        pullStretch.set(0);
    else
        go(pullStretch, 0, at, .245f, 4);
}
void endPull(P pt, double at, bool abort = false) {
    if (!pullTracking)
        return;
    if (!abort)
        movePull(pt, at);
    bool valid = !abort && !pullRejected && pullSurface(at);
    bool clickSearch = valid && !pullMoved && shape(at).contains(pt);
    bool launch = valid && pullMoved && pt.y - pullOrigin.y >= wakeOptions.distance();
    stopPull(at);
    cancel(at);
    leave(at);
    if (launch && owner)
        PostMessageW(owner, wake::Request, wake::Pull, 0);
    else if (clickSearch && owner)
        requestSearch();
}
bool scrollPull(int delta, double at) {
    if (wakeOptions.values[wake::Wheel] == wake::Action::Off || !pullSurface(at) || pullTracking ||
        down != Outside || flow.to || flow.active(at))
        return false;
    if (delta >= 0 || at - lastPullWheel > .32)
        pullWheelAmount = 0;
    lastPullWheel = at;
    if (delta >= 0)
        return false;
    enterAt = 0;
    pullWheelAmount -= delta;
    if (pullWheelAmount >= array{360, 240, 120}[wakeOptions.sensitivity]) {
        pullWheelAmount = 0;
        if (owner)
            PostMessageW(owner, wake::Request, wake::Wheel, 0);
    }
    return true;
}
void paintPull(Renderer &r, const Shape &b, double at) {
    float amount = clamp1(pullStretch.value(at));
    float a = smooth((amount - .21f) / .48f) * (1 - smooth(b.open * 3));
    if (!pullSurface(at))
        return;
    if (a <= .001f)
        return;
    bool ready = pullTracking && amount >= 1.f;
    float y = b.bodyHeight() * .5f;
    UINT tint = ready ? 0x80e6b5 : 0x9dd9ff;
    float x = cx - 51;
    r.symbol(ready ? 0xe73e : 0xe74b, x, y - 2, 16, a, tint);
    wstring label = ready ? L"松开打开" : L"继续下拉";
    if (b.half >= 102)
        label = wstring(ready ? L"松开 · " : L"下拉 · ") + wake::label(wakeOptions.values[wake::Pull]);
    r.caption(label, cx + 13, y - 2, 122, 14, a, 530);
    if (amount > .45f) {
        a *= smooth((amount - .45f) / .17f);
        auto bar = centered(cx, y + 14, 98, 3);
        r.roundBox(bar, 1.5f, 0xffffff, .18f * a);
        bar.right = bar.left + 98 * amount;
        r.roundBox(bar, 1.5f, tint, a);
    }
}
