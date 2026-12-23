#include "platform/gpu.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dxgi.h>
// Laptops with two cards look for these two names in a program, and give it the
// faster one if they are there.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

namespace cityscape::gpu {
namespace {

std::string lower(std::string s) { for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c))); return s; }
bool has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }
// The first number of three or more figures after `mark`.
int numberAfter(const std::string& s, const char* mark) {
    size_t at = s.find(mark); if (at == std::string::npos) return 0;
    for (at += std::string(mark).size(); at < s.size(); ++at) if (std::isdigit(static_cast<unsigned char>(s[at]))) { int n = 0, figures = 0; while (at < s.size() && std::isdigit(static_cast<unsigned char>(s[at]))) { n = n * 10 + (s[at++] - '0'); ++figures; } if (figures >= 3) return n; }
    return 0;
}
void sortBest(std::vector<Card>& cards) { std::stable_sort(cards.begin(), cards.end(), [](const Card& a, const Card& b) { if (a.builtIn != b.builtIn) return !a.builtIn; const int x = suits(a.name), y = suits(b.name); return x != y ? x > y : a.memoryMb > b.memoryMb; }); }

} // namespace

int suits(const std::string& name) {
    const std::string s = lower(name);
    if (has(s, "llvmpipe") || has(s, "swiftshader") || has(s, "softpipe") || has(s, "basic render") || has(s, "software")) return 0;
    if (const int n = numberAfter(s, "rtx"); n > 0) {
        if (has(s, "quadro") || has(s, " a") ) return n >= 2000 && !has(s, "quadro") ? 3 : 2;      // workstation cards
        return n >= 3000 ? (n % 100 >= 60 || n % 100 == 0 ? 3 : 2) : n >= 2000 ? 2 : 3;            // a 3050 or 4050 is happier a step down
    }
    if (const int n = numberAfter(s, "gtx"); n > 0) return n >= 1660 || n == 1080 || n == 1070 ? 2 : 1;
    if (has(s, "geforce")) return 1;
    if (const int n = numberAfter(s, " rx "); n > 0) return n >= 9000 || (n >= 6000 && n % 1000 >= 600) ? 3 : n >= 5600 || (n >= 6000) || has(s, "vega") ? 2 : 1;
    if (has(s, "arc") && (has(s, " a7") || has(s, " b5") || has(s, " b7"))) return 3;
    if (has(s, "arc")) return 2;
    if (has(s, "apple")) return has(s, "max") || has(s, "ultra") ? 3 : has(s, "pro") || has(s, "m3") || has(s, "m4") || has(s, "m5") ? 2 : 1;
    if (has(s, "radeon pro") || has(s, "radeon(tm) 7") || has(s, "radeon 7") || has(s, "radeon 8") || has(s, "iris")) return 1;
    return has(s, "nvidia") || has(s, "quadro") ? 1 : has(s, "uhd") || has(s, "hd graphics") ? 0 : 1;
}

int match(const std::vector<Card>& cards, const std::string& renderer) {
    const std::string r = lower(renderer); int best = -1; size_t most = 0;
    for (size_t i = 0; i < cards.size(); ++i) {
        // Count the words they share; the number is the one that tells them apart.
        const std::string n = lower(cards[i].name); size_t score = 0; std::string word;
        for (size_t k = 0; k <= n.size(); ++k) if (k < n.size() && std::isalnum(static_cast<unsigned char>(n[k]))) word += n[k]; else { if (word.size() > 1 && has(r, word.c_str())) score += std::isdigit(static_cast<unsigned char>(word[0])) ? 10 : 1; word.clear(); }
        if (score > most) { most = score; best = int(i); }
    }
    return best;
}

#ifdef _WIN32

std::vector<Card> list() {
    std::vector<Card> out; HMODULE dll = LoadLibraryW(L"dxgi.dll"); if (!dll) return out;
    using Create = HRESULT(WINAPI*)(REFIID, void**); const Create create = reinterpret_cast<Create>(reinterpret_cast<void*>(GetProcAddress(dll, "CreateDXGIFactory1")));
    static const GUID kFactory1 = {0x770aae78, 0xf26f, 0x4dba, {0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1, 0xb3, 0x87}}; IDXGIFactory1* factory = nullptr;
    if (create && SUCCEEDED(create(kFactory1, reinterpret_cast<void**>(&factory))) && factory) {
        IDXGIAdapter1* card = nullptr;
        for (UINT i = 0; factory->EnumAdapters1(i, &card) != DXGI_ERROR_NOT_FOUND && card; ++i) {
            DXGI_ADAPTER_DESC1 d{};
            if (SUCCEEDED(card->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
                char name[256] = {}; WideCharToMultiByte(CP_UTF8, 0, d.Description, -1, name, sizeof name - 1, nullptr, nullptr);
                Card c; c.name = name; c.memoryMb = int(d.DedicatedVideoMemory / (1024 * 1024)); c.builtIn = d.DedicatedVideoMemory < SIZE_T(1024) * 1024 * 1024 && d.VendorId != 0x10DE; c.id = c.builtIn ? "1" : "2";
                bool seen = false; for (const Card& o : out) seen |= o.name == c.name && o.memoryMb == c.memoryMb; if (!seen) out.push_back(std::move(c));
            }
            card->Release(); card = nullptr;
        }
        factory->Release();
    }
    FreeLibrary(dll); sortBest(out); return out;
}

// The same setting as Settings, System, Display, Graphics in Windows.
bool prefer(const Card* card) {
    wchar_t exe[MAX_PATH * 4] = {}; if (!GetModuleFileNameW(nullptr, exe, DWORD(sizeof exe / sizeof *exe) - 1)) return false;
    HKEY key = nullptr; if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\DirectX\\UserGpuPreferences", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) return false;
    LSTATUS done; if (!card) { done = RegDeleteValueW(key, exe); if (done == ERROR_FILE_NOT_FOUND) done = ERROR_SUCCESS; }
    else { const std::wstring value = card->builtIn ? L"GpuPreference=1;" : L"GpuPreference=2;"; done = RegSetValueExW(key, exe, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), DWORD((value.size() + 1) * sizeof(wchar_t))); }
    RegCloseKey(key); return done == ERROR_SUCCESS;
}
void applyPreference(const std::string&) {}

#elif defined(__linux__)

namespace {
std::string line(const std::filesystem::path& p) { std::ifstream in(p); std::string s; std::getline(in, s); return s; }
std::string named(const std::string& vendor, const std::string& device) {
    // The list that lspci reads, if there is one.
    for (const char* path : {"/usr/share/hwdata/pci.ids", "/usr/share/misc/pci.ids"}) {
        std::ifstream in(path); std::string s; bool ours = false;
        while (std::getline(in, s)) {
            if (s.empty() || s[0] == '#') continue;
            if (s[0] != '\t') { if (ours) break; ours = s.compare(0, 4, vendor) == 0; }
            else if (ours && s[1] != '\t' && s.compare(1, 4, device) == 0) { std::string n = s.substr(7); const size_t a = n.find('['), b = n.find(']'); if (a != std::string::npos && b > a) n = n.substr(a + 1, b - a - 1); return n; }
        }
    }
    return "";
}
}

std::vector<Card> list() {
    std::vector<Card> out; std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator("/sys/class/drm", ec)) {
        const std::string n = e.path().filename().string(); if (n.compare(0, 4, "card") != 0 || n.find('-') != std::string::npos) continue;
        const auto dev = e.path() / "device"; std::string vendor = line(dev / "vendor"), device = line(dev / "device"); if (vendor.size() < 6 || device.size() < 6) continue; vendor = vendor.substr(2); device = device.substr(2);
        Card c; const std::string make = vendor == "10de" ? "NVIDIA " : vendor == "1002" ? "AMD " : vendor == "8086" ? "Intel " : ""; const std::string model = named(vendor, device); c.name = make + (model.empty() ? "graphics card " + device : model);
        c.memoryMb = int(std::strtoull(line(dev / "mem_info_vram_total").c_str(), nullptr, 10) / (1024 * 1024)); c.builtIn = vendor == "8086" ? !has(lower(model), "arc") : vendor == "1002" && c.memoryMb > 0 && c.memoryMb < 1100;
        const std::string slot = std::filesystem::canonical(dev, ec).filename().string(); c.id = (vendor == "10de" ? "nvidia:" : "pci:") + slot; out.push_back(std::move(c));
    }
    sortBest(out); return out;
}
bool prefer(const Card*) { return true; }                          // remembered in our own settings and applied below
void applyPreference(const std::string& id) {
    if (id.compare(0, 7, "nvidia:") == 0) { setenv("__NV_PRIME_RENDER_OFFLOAD", "1", 0); setenv("__GLX_VENDOR_LIBRARY_NAME", "nvidia", 0); }
    else if (id.compare(0, 4, "pci:") == 0) { std::string tag = "pci-" + id.substr(4); for (char& c : tag) if (c == ':' || c == '.') c = '_'; setenv("DRI_PRIME", tag.c_str(), 0); }
}

#else

// macOS shares the work out between cards itself.
std::vector<Card> list() { return {}; }
bool prefer(const Card*) { return false; }
void applyPreference(const std::string&) {}

#endif

} // namespace cityscape::gpu
