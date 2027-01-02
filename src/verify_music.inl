{
    using namespace playing;
    expect(identify(L"QQMusic.exe") == QQ && identify(L"NetEase.CloudMusic!App") == Cloud &&
               identify(L"KuGou.exe") == Kugou && identify(L"bodian_pc.exe") == Bodian &&
               identify(L"com.bytedance.soda") == Soda && identify(L"汽水音乐.exe") == Soda &&
               identify(L"kwmusic.exe") == Kuwo,
           "Chinese players and packaged IDs");
    MusicOptions opt;
    expect(score(Cloud, true, false, false, opt) > score(Web, true, true, false, opt),
           "music wins over web video");
    opt.preferred = Kugou;
    expect(score(Bodian, true, false, false, opt) > score(Kugou, false, true, true, opt) &&
               score(Kugou, true, false, false, opt) > score(QQ, true, true, true, opt),
           "active preference only");
    opt.web = false;
    expect(score(Web, true, true, true, opt) < 0, "browser filter");
    opt.load(L"93 0 0 0 1 1 1 1 1");
    expect(opt.preferred == Kugou && !opt.online, "invalid settings ignored");
    Track testSong;
    testSong.title = L"Test 2027";
    testSong.artist = L"Lanpad";
    testSong.duration = 128;
    wstring fixture =
        LR"([{"trackName":"Test 2027","artistName":"Lanpad","duration":129,"syncedLyrics":"[00:01]fixture","plainLyrics":null}])";
    auto matched = matchLyrics(fixture, testSong);
    expect(matched.duration == 129 && matched.synced == "[00:01]fixture", "LRCLIB exact title artist duration");
    testSong.duration = 190;
    expect(matchLyrics(fixture, testSong).synced.empty(), "wrong recording rejected");
    testSong.duration = 0;
    expect(
        matchLyrics(
            fixture.substr(0, fixture.size() - 1) +
                LR"(,{"trackName":"Test 2027","artistName":"Lanpad","duration":150,"syncedLyrics":"[00:01]other"}])",
            testSong)
            .synced.empty(),
        "no ambiguous match");
    testSong.artist = L"..\\Test";
    expect(notch::localSong(testSong, fs::path(L"C:\\test")).empty(), "unsafe names never used as local paths");
    auto timed = notch::timedLyrics(
        "[length:02:00]\n[offset:100]\n[00:01]<00:01>A<00:01.30>B<00:02>\n[00:01]译文\n[00:04]C");
    expect(timed.lines.size() == 2 && timed.lines[0].second == L"AB" && timed.detail[0].starts.size() == 3 &&
               abs(timed.detail[0].starts[1].first - 1.2) < .001 && timed.detail[0].translation == L"译文",
           "enhanced LRC and bilingual timing");
    Island musicTest;
    auto copy = sample;
    musicTest.receive(copy, 1);
    musicTest.applyLyrics(timed, 1);
    musicTest.tick(2);
    expect(musicTest.compactWords.to && musicTest.lyricIndex >= 0, "compact sync follows time");
    musicTest.workerGeneration = musicTest.lyricGeneration;
    promise<notch::LyricResult> reply;
    musicTest.lookupJob = reply.get_future();
    copy.track.title = L"next";
    ++copy.track.revision;
    musicTest.receive(copy, 3);
    reply.set_value(timed);
    musicTest.pumpLyrics(3);
    expect(musicTest.lyrics.empty() && !musicTest.compactWords.to, "ignore stale lyric completion");
    copy.track.duration = 0;
    copy.track.fraction = .25;
    musicTest.receive(copy, 4);
    expect(timed.duration == 120, "local LRC length hint for percentage-only clients");
    musicTest.applyLyrics(timed, 4);
    expect(musicTest.hasClock() && musicTest.linePosition(4) == 30,
           "percentage position with matched duration");
    auto plain = notch::textLyrics({"", "one\ntwo", 120, false});
    musicTest.applyLyrics(plain, 5);
    musicTest.tick(5);
    expect(!musicTest.hasClock() && !musicTest.compactWords.to && musicTest.lyrics.size() == 2,
           "manual reading without timestamps");
}
