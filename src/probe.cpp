#define NOMINMAX
#include <windows.h>
#include "glass.h"
#include <iostream>
int main() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    dataDir = L"Lanpad/data";
    Catalog c;
    c.load();
    int hi = 0, lo = 0, none = 0;
    ofstream report("checks/sources.tsv");
    report << "\xef\xbb\xbf" << "应用\t画布像素\t图案有效边长\t满版" << endl;
    for (auto &[k, a] : c.apps) {
        auto s = extractArt(a);
        report << utf8(a.name) << "\t" << s.w << "\t" << max(0, s.extent()) << "\t" << s.solid() << endl;
        if (s.extent() < 16) {
            none++;
            continue;
        }
        if (s.extent() >= 144)
            hi++;
        else
            lo++;
        if (!glass::write(a, glass::finish(s)))
            return 3;
    }
    cout << "large " << hi << " small " << lo << " missing " << none << endl;
    CoUninitialize();
}
