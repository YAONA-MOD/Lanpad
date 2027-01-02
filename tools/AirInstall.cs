// Lanpad Air setup and local transport policy. SPDX-License-Identifier: GPL-3.0-only
using Microsoft.Win32;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Security.Principal;

[assembly: DefaultDllImportSearchPaths(DllImportSearchPath.System32)]

namespace WPods.Service;

// Never write device identifiers or Bluetooth packets to a shared log.
internal static class Log
{
    [Conditional("AIR_DIAGNOSTICS")]
    public static void Info(string area, string text) { }
    [Conditional("AIR_DIAGNOSTICS")]
    public static void Warn(string area, string text) { }
    [Conditional("AIR_DIAGNOSTICS")]
    public static void Error(string area, string text, Exception error) { }
}

internal static partial class AirInstall
{
    const string Digest = "38CAD6D4432B52D5BB9409D9AD03B72FDFFC4ADA4CD3A48FBECA1A2752A8518A";
    const string Services = @"SYSTEM\CurrentControlSet\Services\";
    const string Product = @"SOFTWARE\LanpadAir";
    const string Removal = @"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\LanpadAir";
    static readonly string Folder = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles), "LanpadAir");
    public static readonly string Binary = Path.Combine(Folder, "LanpadAir.exe");

    [LibraryImport("user32.dll", EntryPoint="MessageBoxW", StringMarshalling=StringMarshalling.Utf16)]
    private static partial int Box(nint owner, string text, string title, uint flags);

    static int Show(string text, uint flags = 0x40) => Box(0, text, "岚 · AirPods 增强", flags | 0x10000);
    static bool Exists(string path)
    {
        using var key = Registry.LocalMachine.OpenSubKey(path);
        return key != null;
    }
    static bool OwnService()
    {
        using var svc = Registry.LocalMachine.OpenSubKey(Services + ServiceSetup.Name);
        return string.Equals(svc?.GetValue("ImagePath") as string, "\"" + Binary + "\"", StringComparison.OrdinalIgnoreCase);
    }

    public static bool CanGuard() => OwnService() && Environment.ProcessPath == Binary && WindowsIdentity.GetCurrent().IsSystem;

    public static bool Permitted(ReadOnlySpan<byte> p)
    {
        if (p.SequenceEqual((ReadOnlySpan<byte>)[0,0,4,0,1,0,2,0,0,0,0,0,0,0,0,0]) ||
            p.SequenceEqual((ReadOnlySpan<byte>)[4,0,4,0,77,0,255,0,0,0,0,0,0,0]) ||
            p.SequenceEqual((ReadOnlySpan<byte>)[4,0,4,0,15,0,255,255,255,255])) return true;
        return p.Length == 11 && p[..6].SequenceEqual((ReadOnlySpan<byte>)[4,0,4,0,9,0]) &&
            p[8] == 0 && p[9] == 0 && p[10] == 0 && (p[6] switch
            {
                13 => p[7] is >= 1 and <= 4,
                0x28 or 0x26 => p[7] is 1 or 2,
                _ => false
            });
    }

    static string PayloadPath => Path.Combine(AppContext.BaseDirectory, "USBip-0.9.8.1-x64.exe");
    public static int CheckDriver()
    {
        try
        {
            using var data = File.OpenRead(PayloadPath);
            return Valid(data) ? 0 : 1;
        }
        catch { return 1; }
    }

    // A non-elevated, read-only preflight. Never download anything while
    // disabling, on unsupported systems or when a compatible driver is present.
    public static int NeedsDriver()
    {
        try { return !OwnService() && Probe() == 0 && !UsbIpServer.ClientInstalled ? 20 : 0; }
        catch { return 1; }
    }
    static bool Valid(Stream data) => Convert.ToHexString(SHA256.HashData(data)) == Digest;
    public static int Check()
    {
        return Permitted([4,0,4,0,9,0,13,2,0,0,0]) &&
            !Permitted([4,0,4,0,9,0,13,7,0,0,0]) && !Permitted([4,0,4,0,9,0,0,2,0,0,0]) && !Permitted([]) ? 0 : 1;
    }

    public static int Probe()
    {
        try
        {
            if (RuntimeInformation.OSArchitecture != Architecture.X64 || !OperatingSystem.IsWindowsVersionAtLeast(10,0,19041)) return 11;
            if (Exists(Services + ServiceSetup.Name) || Exists(Services + "WPodsService") ||
                Exists(Services + "NTPodsAAP") || Exists(Services + "MagicAAP") || Exists(Services + "ntpodsd")) return 12;
            if (RadioDriver.Find(out var reason) is not { } id) return reason == RadioDriver.NotUsb ? 16 : 13;
            if (RadioDriver.IsDisabled(id) || RadioDriver.IsOnWinUsb(id)) return 13;
            using var product = Registry.LocalMachine.OpenSubKey(Product);
            if (UsbIpServer.ClientInstalled && product?.GetValue("UsbIp") as string != Digest) return 14;
            return 0;
        }
        catch { return 15; }
    }

    public static int Manage()
    {
        try
        {
            bool disable = OwnService();
            int result = disable ? 0 : Probe();
            if (result == 0)
            {
                if (Show(disable ?
                    "关闭增强并恢复 Windows 原生蓝牙？\n\n将移除岚的耳机服务。蓝牙设备可能短暂断开，请准备有线输入设备。共享的 USB/IP 驱动将保留，可在系统应用中单独卸载。" :
                    "启用 AirPods 增强？\n\n需要管理员授权。将安装 USB/IP 驱动和随系统启动的岚耳机服务，由虚拟适配器转接此电脑的蓝牙。无需关闭安全启动。\n\n蓝牙键鼠和耳机可能断开，请先准备有线输入设备。首次使用可能需要重启或重新配对。可从此处关闭并恢复原生蓝牙。", 0x134) != 6) return 0;
                using var process = Process.Start(new ProcessStartInfo(Environment.ProcessPath!, disable ? "--disable" : "--enable")
                {
                    WorkingDirectory = Environment.SystemDirectory, UseShellExecute = true, Verb = "runas"
                })!;
                process.WaitForExit();
                result = process.ExitCode;
            }
            Show(result switch
            {
                0 => disable ? "耳机服务已移除。若蓝牙未恢复，请重新连接适配器或重启电脑。" : "增强服务已启动。请在岚中打开蓝牙提醒，连接 AirPods 后展开灵动岛。",
                3010 => "组件已安装。请保存工作，稍后自行重启电脑，再连接 AirPods。",
                11 => "仅支持 Windows 10 2004 及以上的 x64 系统。",
                12 => "检测到已有耳机服务。请使用现有服务，避免两个服务同时接管蓝牙。",
                13 => "未找到唯一可用的 USB 蓝牙适配器。请确认已打开蓝牙，且只连接了一个支持的适配器。",
                14 => "检测到独立安装的 USB/IP。为保护正在使用的设备，已跳过安装。",
                15 => "无法确认适配器状态，已跳过安装。",
                16 => "此蓝牙适配器未使用 USB 总线，目前仅支持蓝牙电量和系统声音设置。",
                _ => disable ? "恢复未完成。请连接原蓝牙适配器后重试，必要时重启电脑。" : "增强服务无法启用。请检查系统驱动策略和蓝牙状态，已安装的 USB/IP 可在系统应用中单独卸载。"
            }, result is 0 or 3010 ? 0x40u : 0x30u);
            return result;
        }
        catch (System.ComponentModel.Win32Exception e) when (e.NativeErrorCode == 1223) { return 0; }
        catch { Show("无法管理增强服务，请检查管理员权限。", 0x30); return 1; }
    }

    static void InstallUsb()
    {
        string setup = Path.Combine(Folder, "USBip-0.9.8.1-x64.exe");
        using var data = File.OpenRead(PayloadPath);
        if (!Valid(data)) throw new InvalidDataException();
        data.Position = 0;
        using var dest = new FileStream(setup, FileMode.CreateNew, FileAccess.Write, FileShare.None);
        try
        {
            data.CopyTo(dest);
            dest.Close();
            using var file = File.OpenRead(setup);
            if (!Valid(file)) throw new InvalidDataException();
            using var child = Process.Start(new ProcessStartInfo(setup, "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /MERGETASKS=\"!desktopicon\"")
            {
                UseShellExecute = false, WorkingDirectory = Folder
            })!;
            child.WaitForExit();
            if (child.ExitCode is not (0 or 3010) || !UsbIpServer.ClientInstalled) throw new InvalidOperationException();
            using var product = Registry.LocalMachine.CreateSubKey(Product);
            product.SetValue("UsbIp", Digest);
        }
        finally { dest.Dispose(); File.Delete(setup); }
    }

    [LibraryImport("kernel32.dll", EntryPoint="MoveFileExW", StringMarshalling=StringMarshalling.Utf16)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static partial bool MoveFileEx(string existing, string? destination, uint flags);

    static void Cleanup()
    {
        Registry.LocalMachine.DeleteSubKey(Removal, false);
        if (!Directory.Exists(Folder)) return;
        if (File.Exists(Binary))
        {
            // Windows Settings can start removal from the protected copy itself.
            // Retire just that file under a fresh name, never a future installation.
            try { File.Delete(Binary); }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException)
            {
                string retired = Path.Combine(Folder, Guid.NewGuid().ToString("N") + ".old");
                File.Move(Binary, retired);
                MoveFileEx(retired, null, 4); // MOVEFILE_DELAY_UNTIL_REBOOT
            }
        }
        if (!Directory.EnumerateFileSystemEntries(Folder).Any()) Directory.Delete(Folder);
    }

    public static int Change(bool enable)
    {
        if (!new WindowsPrincipal(WindowsIdentity.GetCurrent()).IsInRole(WindowsBuiltInRole.Administrator)) return 1;
        using var mutex = new Mutex(true, @"Global\LanpadAir-Setup", out bool created);
        if (!created) return 1;
        bool copied = false;
        try
        {
            if (Directory.Exists(Folder) && File.GetAttributes(Folder).HasFlag(FileAttributes.ReparsePoint)) return 1;
            if (!enable)
            {
                if (!OwnService() || ServiceSetup.Uninstall() != 0) return 1;
                Cleanup();
                return 0;
            }
            int rc = Probe();
            if (rc != 0) return rc;
            if (Check() != 0 || RadioDriver.Find(out _) is not { } radio || Exists(Removal) ||
                !radio.StartsWith(@"USB\VID_", StringComparison.OrdinalIgnoreCase)) return 1;
            Directory.CreateDirectory(Folder);
            if (File.Exists(Binary))
            {
                using var prior = File.OpenRead(Binary);
                using var self = File.OpenRead(Environment.ProcessPath!);
                if (!SHA256.HashData(prior).AsSpan().SequenceEqual(SHA256.HashData(self))) return 1;
            }
            else File.Copy(Environment.ProcessPath!, Binary);
            copied = true;
            bool fresh = !UsbIpServer.ClientInstalled;
            if (fresh) InstallUsb();
            if (!RadioDriver.IsPresent(radio) || RadioDriver.IsDisabled(radio))
                throw new InvalidOperationException();
            using (var key = Registry.LocalMachine.CreateSubKey(RadioDriver.StateKey))
                key.SetValue("ApprovedRadio", radio);
            using (var key = Registry.LocalMachine.CreateSubKey(Removal))
            {
                key.SetValue("DisplayName", "岚 · AirPods 增强");
                key.SetValue("UninstallString", "\"" + Binary + "\" --manage");
                key.SetValue("DisplayIcon", Binary);
            }
            if (ServiceSetup.Install(start: !fresh) != 0) throw new InvalidOperationException();
            return fresh ? 3010 : 0;
        }
        catch
        {
            try
            {
                if (copied && (!OwnService() || ServiceSetup.Uninstall() == 0)) Cleanup();
            }
            catch { /* Leave the service and recovery entry intact for retry. */ }
            return 1;
        }
    }
}
