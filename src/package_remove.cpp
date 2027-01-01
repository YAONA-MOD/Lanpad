#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.Management.Deployment.h>
#include <string>
#pragma comment(lib, "windowsapp.lib")

namespace removal {
// Only the current user's exact main package may be removed. A family can contain several launchers.
std::wstring packageFor(const std::wstring &aumid, const std::wstring &confirmed = {}) {
    using namespace winrt::Windows::Management::Deployment;
    const auto at = aumid.find(L'!');
    if (at == std::wstring::npos || !at)
        return {};
    PackageManager manager;
    std::wstring full;
    for (auto const &pkg :
         manager.FindPackagesForUserWithPackageTypes(L"", aumid.substr(0, at), PackageTypes::Main)) {
        if (!full.empty() || pkg.IsFramework() || pkg.IsResourcePackage() || pkg.IsDevelopmentMode() ||
            pkg.SignatureKind() == winrt::Windows::ApplicationModel::PackageSignatureKind::System)
            return {};
        auto entries = pkg.GetAppListEntriesAsync().get();
        if (entries.Size() != 1 || _wcsicmp(entries.GetAt(0).AppUserModelId().c_str(), aumid.c_str()))
            return {};
        full = pkg.Id().FullName().c_str();
    }
    if (!confirmed.empty()) {
        if (full != confirmed)
            return {};
        auto result = manager.RemovePackageAsync(full).get();
        winrt::check_hresult(result.ExtendedErrorCode());
        auto remaining = manager.FindPackagesForUserWithPackageTypes(L"", aumid.substr(0, at), PackageTypes::Main);
        if (remaining.First().HasCurrent())
            return {};
    }
    return full;
}
} // namespace removal
