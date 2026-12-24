// "Check Asaph Choir": loads the installed plugin the way a DAW does and says
// in plain words what is wrong. Reads only; writes one report to the desktop.
//   /quiet  no window and no report file (used by CI); exit code 0 = healthy
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static fs::path folder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    fs::path out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) out = p;
    CoTaskMemFree(p);
    return out;
}

static std::string utf8(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

static std::string explain(DWORD e) {
    switch (e) {
        case 4551: case 1260: case 577:
            return "Windows is blocking the plugin because it is not signed yet (Smart App Control or a security policy).";
        case 225: case 226: return "Your antivirus blocked the plugin.";
        case 5: return "Windows refused access to the plugin. Antivirus or folder permissions may be the cause.";
        case 126: return "A Windows component the plugin needs is missing.";
        case 193: return "The plugin file is damaged or is the wrong type for this PC.";
        default: return "Windows could not load the plugin.";
    }
}

static std::string version(const fs::path& exe) {
    DWORD zero = 0;
    const DWORD n = GetFileVersionInfoSizeW(exe.c_str(), &zero);
    if (!n) return "unknown version";
    std::vector<char> data(n);
    VS_FIXEDFILEINFO* f = nullptr;
    UINT len = 0;
    if (!GetFileVersionInfoW(exe.c_str(), 0, n, data.data()) || !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&f), &len) || !f) return "unknown version";
    return std::to_string(HIWORD(f->dwFileVersionMS)) + "." + std::to_string(LOWORD(f->dwFileVersionMS)) + "." + std::to_string(HIWORD(f->dwFileVersionLS));
}

// Lines in Studio One's own settings that mention this plugin (its scan results and blocklist).
static int mentions(const fs::path& root, std::ostringstream& log) {
    int found = 0, files = 0;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end && files < 5000; it.increment(ec)) {
        std::error_code e2;
        if (!it->is_regular_file(e2) || it->file_size(e2) > 8u << 20) continue;
        ++files;
        std::ifstream f(it->path(), std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(f)), {});
        text.erase(std::remove(text.begin(), text.end(), '\0'), text.end());
        for (size_t at = 0; found < 40 && (at = text.find("Asaph", at)) != std::string::npos;) {
            const size_t a = text.rfind('\n', at) + 1, b = std::min(text.find('\n', at), text.size());
            log << "  " << utf8(it->path().filename().wstring()) << ": " << text.substr(std::max(a, at > 150 ? at - 150 : 0), 300).substr(0, std::min<size_t>(300, b - a)) << "\r\n";
            ++found;
            at = b;
        }
    }
    return found;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int) {
    const bool quiet = std::wstring(args).find(L"/quiet") != std::wstring::npos;
    SetErrorMode(SEM_FAILCRITICALERRORS);
    std::ostringstream log;
    std::string verdict;
    bool ok = false;

    const fs::path vst = folder(FOLDERID_ProgramFilesCommonX64) / "VST3" / "Asaph Choir.vst3" / "Contents" / "x86_64-win" / "Asaph Choir.vst3";
    std::error_code ec;
    log << "Plugin: " << utf8(vst.wstring()) << "\r\n";
    if (!fs::is_regular_file(vst, ec)) {
        verdict = "The plugin is not installed. Run the Asaph Choir installer again.";
    } else if (HMODULE m = LoadLibraryW(vst.c_str()); !m) {
        const DWORD e = GetLastError();
        verdict = explain(e) + " (code " + std::to_string(e) + ")";
    } else {
        using Init = bool (*)();
        using Factory = void* (*)();
        const auto init = reinterpret_cast<Init>(GetProcAddress(m, "InitDll"));
        const auto factory = reinterpret_cast<Factory>(GetProcAddress(m, "GetPluginFactory"));
        ok = factory && (!init || init()) && factory();
        verdict = ok ? "The plugin is installed and works on this PC." : "The plugin loaded but did not start.";
    }
    const fs::path voices = folder(FOLDERID_ProgramFilesX64) / "Aquarii Audio" / "Asaph Choir" / "Voices";
    LoadLibraryExW((voices / "DirectML.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (ok && !LoadLibraryExW((voices / "onnxruntime.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH)) {
        ok = false;
        verdict = "The plugin works, but its voice engine did not load: " + explain(GetLastError());
    }
    bool singers = false;
    for (fs::directory_iterator it(voices, ec), end; !ec && it != end; it.increment(ec)) singers |= it->path().extension() == L".asaphvoices";
    log << "Singers installed: " << (singers ? "yes" : "no") << "\r\n";
    if (ok && !singers) verdict += "\n\nThe singers are not installed yet: save \"Asaph Voices.zip\" in the same folder as the installer, right-click it, choose Extract All, then run the installer again.";
    log << "Result: " << verdict << "\r\n\r\nStudio One programs found:\r\n";

    bool studio = false;
    for (const wchar_t* maker : {L"PreSonus", L"Fender"})
        for (fs::directory_iterator it(folder(FOLDERID_ProgramFilesX64) / maker, ec), end; !ec && it != end; it.increment(ec))
            for (const wchar_t* exe : {L"Studio One.exe", L"Studio Pro.exe", L"Fender Studio Pro.exe"}) {
                std::error_code e2;
                if (!fs::exists(it->path() / exe, e2)) continue;
                studio = true;
                log << "  " << utf8(it->path().wstring()) << " " << version(it->path() / exe) << "\r\n";
            }
    if (!studio) log << "  none in the usual place\r\n";
    log << "\r\nWhat Studio One has recorded about this plugin:\r\n";
    int seen = 0;
    for (const wchar_t* maker : {L"PreSonus", L"Fender"}) {
        const auto root = folder(FOLDERID_RoamingAppData) / maker;
        if (fs::is_directory(root, ec)) seen += mentions(root, log);
    }
    if (!seen) log << "  nothing: it has not scanned the plugin yet\r\n";

    if (quiet) return ok ? 0 : 1;
    const fs::path report = folder(FOLDERID_Desktop) / "Asaph Choir check.txt";
    std::ofstream(report, std::ios::binary) << log.str();
    const std::string text = verdict + (ok
        ? "\n\nNow close Studio One completely and open it again.\nPress F5, choose Instruments, and search for Asaph."
        : "") + "\n\nIf it still does not show, send Claude the file\n\"Asaph Choir check.txt\" from your desktop.";
    MessageBoxA(nullptr, text.c_str(), "Asaph Choir check", ok ? MB_ICONINFORMATION : MB_ICONWARNING);
    return ok ? 0 : 1;
}
