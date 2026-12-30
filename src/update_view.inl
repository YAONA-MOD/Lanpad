const bool busy = updateTask.valid(), available = hasOffer();
const float cxCard = 509;
group(106, 366);
brand(cxCard, 170, 76, a);
auto status = downloading ? L"正在下载更新"
              : busy      ? L"正在检查更新"
              : available ? L"发现新版本"
                          : L"岚 · 启动台";
r.caption(status, cxCard, 237, 462, 23, a, 640);
wstring detail = L"当前版本 " + release::label(release::current);
if (available) {
    wchar_t sizeText[40]{};
    swprintf_s(sizeText, L"   ·   %.2f MiB", offered.size / 1048576.);
    detail += L"   →   " + release::label(offered.version) + sizeText;
}
r.caption(detail, cxCard, 274, 490, 16, a * .85f, 490);
if (available) {
    for (size_t i = 0; i < offered.notes.size() && i < 3; i++) {
        float y = 312 + float(i) * 29;
        r.circle(283, y, 2.7f, a * .9f);
        r.caption(offered.notes[i], 298, y, 441, 15, a * .94f, 450, 0xffffff, -1);
    }
} else {
    r.caption(L"从 lanpad.yhclai.cn 获取正式版本。", cxCard, 324, 490, 16, a * .85f, 460);
    r.caption(L"确认更新后会自动重启，保留布局和个人设置。", cxCard, 357, 490, 15, a * .76f, 440);
}
if (downloading) {
    float fraction = clamp1(float(download.received.load()) / max(1UL, offered.size));
    r.roundBox(RectF(272, 421, 571, 429), 4, 0xffffff, .16f * a);
    if (fraction > .01f)
        r.roundBox(RectF(272, 421, 272 + 299 * fraction, 429), 4, 0x64ceff, a);
    r.caption(to_wstring(int(fraction * 100)) + L"%", 611, 425, 72, 15, a);
    button(546, 697, 425, 98, download.cancel ? L"取消中" : L"取消");
} else if (!busy && available) {
    button(545, 332, 425, 129, L"跳过此版本");
    button(544, 472, 425, 125, L"稍后提醒");
    button(543, 647, 425, 199, L"立即更新并重启", true);
} else if (!busy)
    button(542, cxCard, 425, 202, L"检查更新", true);
else
    r.caption(L"正在验证版本信息…", cxCard, 425, 469, 16, a * .87f);
group(490, 77);
r.caption(L"自动检查更新", 265, 529, 310, 17, a, 510, 0xffffff, -1);
auto sw = centered(721, 529, 51, 29);
bool hot = zone(541, centered(510, 529, 510, 54));
r.roundBox(sw, 15, updatePrefs.enabled ? 0x27c77d : 0xffffff,
           (updatePrefs.enabled ? .98f
            : hot               ? .36f
                                : .22f) *
               a);
r.circle(710 + 22 * updateToggle.value(t), 529, 11.8f, a);
if (available && !busy)
    button(542, 686, 614, 148, L"重新检查");
wstring message = busy                    ? L"请保持网络连接"
                  : updateMessage.empty() ? L"下载后自动校验，安装失败将恢复原版本"
                                          : updateMessage;
r.caption(message, 250, 614, available && !busy ? 351 : 514, 15, a * .86f, 450, 0xffffff, -1);
