"""Create a separate, opt-in GPLv3 Bluetooth transport, including corresponding source."""
import ctypes as ct
import struct
import sys
import hashlib
import os
from pathlib import Path
import re
import subprocess
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
STAGE = ROOT / "build" / "air-integration"
REPO = STAGE / "wpods"
FORK = STAGE / "service"
TAG = "v0.4.5"
COMMIT = "06671c10a2beb8c8179cb21a697dad31a618c5e8"
USB = "USBip-0.9.8.1-x64.exe"
DIGEST = "38cad6d4432b52d5bb9409d9ad03b72fdffc4ada4cd3a48fbeca1a2752a8518a"
USB_URL = "https://github.com/vadimgrn/usbip-win2/releases/download/v.0.9.8.1/" + USB
SOURCE = "https://github.com/FPNDev/wpods"
NOTICE = "// Lanpad Air, modified 2027-01-02 from WPods v0.4.5. SPDX-License-Identifier: GPL-3.0-only\n"


def check_driver(folder):
    driver = folder / USB
    if not driver.exists():
        with urllib.request.urlopen(USB_URL, timeout=60) as response:
            data = response.read(32 * 1024 * 1024)
        if hashlib.sha256(data).hexdigest() != DIGEST:
            raise ValueError("USB/IP payload mismatch")
        driver.write_bytes(data)
    if hashlib.sha256(driver.read_bytes()).hexdigest() != DIGEST:
        raise ValueError("Incorrect USB/IP payload")
    subprocess.run(["powershell.exe", "-NoProfile", "-NonInteractive", "-Command",
                    f"if ((Get-AuthenticodeSignature -LiteralPath '.\\{USB}').Status -ne 'Valid') {{exit 1}}"],
                   cwd=folder, check=True, env={k: v for k, v in os.environ.items() if k.upper() != "PSMODULEPATH"})


def read(path):
    return subprocess.check_output(["git", "-C", REPO, "show", COMMIT + ":" + path]).decode("utf-8-sig").replace("\r\n", "\n")


def cut(s, start, end, replacement=""):
    a = s.index(start)
    return s[:a] + replacement + s[s.index(end, a):]


def adapt(file, s):
    if file == "Program.cs":
        s = cut(s, '    "--install"', '    "--guard"', '''    "--manage" => AirInstall.Manage(),
    "--enable" => AirInstall.Change(true),
    "--disable" => AirInstall.Change(false),
    "--probe" => AirInstall.Probe(),
    "--check" => AirInstall.Check(),
    "--check-usb" => AirInstall.CheckDriver(),
    "--needs-driver" => AirInstall.NeedsDriver(),
''')
        s = cut(s, "static int Usage()", "internal sealed class WPodsService", "static int Usage() => 2;\n\n")
        s = s.replace('    null => RunService(),', '    null => Environment.UserInteractive ? AirInstall.Manage() : RunService(),')
        s = s.replace("private static string Exe => Environment.ProcessPath!;", "private static string Exe => AirInstall.Binary;")
        s = s.replace('"--guard" => Guard()', '"--guard" => AirInstall.CanGuard() ? Guard() : 1')
        s = cut(s, "internal static partial class Timing", "internal static class ServiceSetup")
        s = s.replace('    bool restored = Engine.RestoreNative();', '    bool restored = Engine.RestoreNative();\n    UsbIpServer.SetShutdownTask(true);')
        s = s.replace("Timing.BeginPeriod();", "").replace('"WPodsService"', '"LanpadAir"')
        s = s.replace('"WPods Bluetooth Service"', '"Lanpad AirPods"').replace(
            'Runs the Bluetooth adapter for WPods: the AirPods control channel and the WPods microphone.',
            'Optional AirPods listening mode transport for Lanpad.')
        s = s.replace('new ProcessStartInfo("sc.exe")','new ProcessStartInfo(Path.Combine(Environment.SystemDirectory,"sc.exe"))')
        s = cut(s, "        int r = Sc(exists", '        if (r != 0)', '''        if (exists) return 1;
        int r = Sc("create", Name, "binPath=", bin, "start=", "auto", "obj=", "LocalSystem", "DisplayName=", "Lanpad AirPods");
''')
        s = s.replace("return 0; // not installed", "return 1; // Keep the recovery entry if the service could not be stopped.")
        # Only restore shared shutdown behavior when this instance had already started.
        s = s.replace('        UsbIpServer.SetShutdownTask(false);', '')
        s = s.replace('        UsbIpServer.SetShutdownTask(true);', '        if (!Engine.WaitsForRestart) UsbIpServer.SetShutdownTask(true);')
        delete = '        if (exists && Sc("delete", Name) != 0)\n        {\n            return 1;\n        }\n'
        assert delete in s
        s = s.replace(delete,"").replace('        Registry.LocalMachine.DeleteSubKeyTree',delete+'        Registry.LocalMachine.DeleteSubKeyTree')
    elif file == "Engine.cs":
        s = cut(s, "        _hci.HdVoiceOn = HdVoiceOn;", "    public (ServiceState State, string Detail) State",
                "        _aapPipe = new AapPipeServer(_hci);\n    }\n\n")
        s = cut(s, '        WPods.Service.Updater.ProtectDataFolder();', '        // A device removed in Settings')
        s = cut(s, '        if (state is not (ServiceState.Starting', '    // True when a retry', '    }\n\n')
        s = re.sub(r'^.*(?:\bUpdater\b|_micThread|_micPipe|_status\b|_relaunched).*?\n', '', s, flags=re.M)
        s = cut(s, "    public void AppStarted()", "    private void SetState(")
        s = s[:s.index("    // Keeps the mic of the wanted pair")] + "}\n"
        s = re.sub(r'^.*(?:_mic\w*|MicDevice|DetachMic|MicCapturing|// Hd:).*\n', '', s, flags=re.M)
        s = s.replace('                    RestoreNative();\n                    GuardTripped',
                      '                    RestoreNative();\n                    UsbIpServer.SetShutdownTask(true);\n                    GuardTripped')
    elif file == "Pipes.cs":
        s = s[:s.index('internal sealed class MicPipeServer')].rsplit('/// <summary>', 1)[0]
        s = s.replace("Protocol.AapPipe, NamedPipeServerStream.MaxAllowedServerInstances", "Protocol.AapPipe, 2")
        s = s.replace(', Priority = ThreadPriority.Highest', '')
        s = s.replace('        // Reads on during the open', '''        if (address == 0 || address >= 0xffffffffffffUL) return;
        // Reads on during the open''')

        s = cut(s, '                if (buffer[0] is Protocol.VoiceControl', '                next = Pipes.ReadMessageAsync',
                '''                if (!AirInstall.Permitted(buffer.AsSpan(0, n)) || !hci.Send(ch, buffer.AsSpan(0, n)))
                {
                    break;
                }
''')
    elif file == "Protocol.cs":
        s = s.replace('WPods.Aap','LanpadAir.Aap')
    elif file == "RadioDriver.cs":
        s = s.replace('SOFTWARE\\WPods\\Service', 'SOFTWARE\\LanpadAir\\Service')
        s = cut(s, "        if (StoredInstance is", "        List<string> candidates", '''        using var settings = Registry.LocalMachine.OpenSubKey(StateKey);
        if (settings?.GetValue("ApprovedRadio") is string approved)
        {
            // Never take over a second radio when the selected USB device disappears.
            reason = NoAdapter;
            return approved.StartsWith(@"USB\\VID_", StringComparison.OrdinalIgnoreCase) &&
                IsPresent(approved) && !IsVirtual(approved) ? approved : null;
        }
        if (System.Security.Principal.WindowsIdentity.GetCurrent().IsSystem)
        {
            reason = NoAdapter;
            return null;
        }
''')
        s = cut(s,'        // Whole USB devices first;', '    /// <summary>The adapter is one function', '''        return candidates.Count == 1 ? candidates[0] : null;
    }

''')
    return NOTICE+s


def compressed(data):
    """Use the inbox Windows Compression API. Decoding is only needed for AirPods setup."""
    dll = ct.WinDLL("cabinet", use_last_error=True)
    handle = ct.c_void_p()
    if not dll.CreateCompressor(5, None, ct.byref(handle)):  # COMPRESS_ALGORITHM_LZMS
        raise ct.WinError(ct.get_last_error())
    try:
        size = ct.c_size_t()
        if dll.Compress(handle, data, len(data), None, 0, ct.byref(size)) or ct.get_last_error() != 122:
            raise ct.WinError(ct.get_last_error())
        buf = ct.create_string_buffer(size.value)
        if not dll.Compress(handle, data, len(data), buf, len(buf), ct.byref(size)):
            raise ct.WinError(ct.get_last_error())
        return struct.pack("<I", len(data)) + buf.raw[:size.value]
    finally:
        dll.CloseCompressor(handle)


def embed(shipping, out):
    # Change only the unsigned staging copy, before the release signature is made.
    kernel = ct.WinDLL("kernel32", use_last_error=True)
    begin = kernel.BeginUpdateResourceW
    begin.argtypes, begin.restype = [ct.c_wchar_p, ct.c_int], ct.c_void_p
    update = kernel.UpdateResourceW
    update.argtypes = [ct.c_void_p, ct.c_void_p, ct.c_void_p, ct.c_ushort, ct.c_void_p, ct.c_ulong]
    end = kernel.EndUpdateResourceW
    end.argtypes = [ct.c_void_p, ct.c_int]
    handle = begin(str(shipping), 0)
    if not handle:
        raise ct.WinError(ct.get_last_error())
    try:
        for number, file in [(204, "LanpadAir.exe"), (205, "LanpadAir-source.zip")]:
            payload = (out / file).read_bytes()
            if number == 204:
                payload = compressed(payload)
                print(f"AirPods helper, compressed: {len(payload):,} bytes")
            if not update(handle, 10, number, 0, payload, len(payload)):
                raise ct.WinError(ct.get_last_error())
    except BaseException:
        end(handle, 1)
        raise
    if not end(handle, 0):
        raise ct.WinError(ct.get_last_error())
    subprocess.run([shipping, "--verify-air"], check=True, timeout=60)


def build():
    STAGE.mkdir(parents=True, exist_ok=True)
    if "--offline" in sys.argv:
        check_driver(STAGE)
    if not (REPO / ".git").exists():
        subprocess.run(["git","clone","--depth=1","--branch",TAG,SOURCE+".git",str(REPO)],check=True)
    if subprocess.check_output(["git","-C",REPO,"rev-parse","HEAD"],text=True).strip()!=COMMIT:
        raise ValueError("Unexpected WPods revision")
    FORK.mkdir(exist_ok=True)
    files = {"LICENSE":read("LICENSE"),"AirInstall.cs":(ROOT/"tools"/"AirInstall.cs").read_text(encoding="utf-8")}
    names = subprocess.check_output(["git","-C",REPO,"ls-tree","--name-only",COMMIT+":src/WPods.Service"],text=True)
    for name in names.splitlines():
        if not name.endswith(".cs") or name in ("SessionLauncher.cs","Updater.cs","Log.cs","MicDevice.cs"):
            continue
        files[name]=adapt(name, read("src/WPods.Service/"+name))
    files['LanpadAir.csproj'] = '''<Project Sdk="Microsoft.NET.Sdk">
<PropertyGroup>
<TargetFramework>net10.0-windows</TargetFramework><RuntimeIdentifier>win-x64</RuntimeIdentifier>
<PublishAot>true</PublishAot><OptimizationPreference>Size</OptimizationPreference>
<UseSystemResourceKeys>true</UseSystemResourceKeys><StackTraceSupport>false</StackTraceSupport>
<DebuggerSupport>false</DebuggerSupport><EventSourceSupport>false</EventSourceSupport>
<InvariantGlobalization>true</InvariantGlobalization><PlatformTarget>x64</PlatformTarget>
<ImplicitUsings>enable</ImplicitUsings><Nullable>enable</Nullable><AllowUnsafeBlocks>true</AllowUnsafeBlocks>
<OutputType>WinExe</OutputType><EnableDefaultItems>false</EnableDefaultItems>
<RestorePackagesWithLockFile>true</RestorePackagesWithLockFile>
</PropertyGroup>
<ItemGroup>
<PackageReference Include="System.ServiceProcess.ServiceController" Version="10.0.0"/>
<Content Include="$(NuGetPackageRoot)system.serviceprocess.servicecontroller\\10.0.0\\THIRD-PARTY-NOTICES.TXT" Link="dotnet-THIRD-PARTY-NOTICES.txt" CopyToOutputDirectory="PreserveNewest"/>
''' + ''.join(f'    <Compile Include="{n}"/>\n' for n in files if n.endswith(".cs"))+'''</ItemGroup>
</Project>
'''
    files["BUILD.txt"] = f"""Lanpad Air - independent GPLv3 Bluetooth transport, modified 2027-01-02.
Original WPods {TAG}, {SOURCE}/tree/{COMMIT}. License: see LICENSE.
Changed: separate service and pipe names, opt-in installer, restricted USB adapter selection and
messages. No application updater, UI launcher, microphone pipe or recording device.
Build on Windows x64 with .NET 10 SDK and Visual Studio C++ tools.
Extract this archive. Building does not require any USB/IP payload. For standalone setup place\nthe verified USB/IP redistributable beside the built helper. Lanpad supplies it on demand.
{USB_URL}
SHA-256 {DIGEST}
Run dotnet restore --locked-mode followed by dotnet publish --no-restore -c Release.
Open LanpadAir.exe --manage for setup or removal. --check runs the offline self-test.\n--check-usb verifies an adjacent USB/IP file without starting it.
The separate USB/IP redistribution retains its own license. See USBIP-LICENSE.
"""
    for name,s in files.items():
        (FORK/name).write_text(s,encoding='utf-8',newline='\n')
    out=STAGE/"out"
    subprocess.run(["dotnet","publish","LanpadAir.csproj","-c","Release","-o",out],cwd=FORK,check=True)
    subprocess.run([out/"LanpadAir.exe","--check"],check=True)
    with zipfile.ZipFile(out/"LanpadAir-source.zip","w",zipfile.ZIP_DEFLATED) as z:
        for name in list(files)+["packages.lock.json"]:
            z.write(FORK/name,name)
        z.write(out/"dotnet-THIRD-PARTY-NOTICES.txt","dotnet-THIRD-PARTY-NOTICES.txt")
        z.write(ROOT/"third_party"/"USBIP-LICENSE.txt","USBIP-LICENSE")
        z.write(__file__,"build_air.py")
    if "--embed" in sys.argv:
        shipping = ROOT / "build" / "shipping.exe"
        embed(shipping, out)
        # Compress only the copy inside Setup. Keep the update payload a normal PE.
        shipping.with_suffix(".lzms").write_bytes(compressed(shipping.read_bytes()))


if __name__=="__main__":
    build()
