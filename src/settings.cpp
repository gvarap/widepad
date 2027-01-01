// Settings live in HKCU\Software\WidePad and are written the moment they change.
#include "app.h"

Settings gSet;

static int ReadInt(const wchar_t* name, int fallback) {
    DWORD v = 0, cb = sizeof v;
    if (RegGetValueW(HKEY_CURRENT_USER, APP_REGKEY, name, RRF_RT_REG_DWORD, nullptr, &v, &cb)) return fallback;
    return (int)v;
}
static int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static HKEY OpenKey() {
    HKEY k = nullptr;
    RegCreateKeyExW(HKEY_CURRENT_USER, APP_REGKEY, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr);
    return k;
}
static bool WriteInt(HKEY k, const wchar_t* name, int v) {
    return RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE*)&v, sizeof v) == ERROR_SUCCESS;
}
static bool WriteStr(HKEY k, const wchar_t* name, const wchar_t* s) {
    return RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)s, (DWORD)((wcslen(s) + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}

void SettingsLoadDefaults() {
    Defaults& d = gSet.def;
    DWORD cb = sizeof d.face;
    if (RegGetValueW(HKEY_CURRENT_USER, APP_REGKEY, L"DefaultFont", RRF_RT_REG_SZ, nullptr, d.face, &cb) || !d.face[0])
        lstrcpynW(d.face, L"Segoe UI", LF_FACESIZE);
    d.twips = Clamp(ReadInt(L"DefaultSize", 14 * 20), 20, 1638 * 20);
    d.bold = ReadInt(L"DefaultBold", 0) != 0;
    d.italic = ReadInt(L"DefaultItalic", 0) != 0;
    d.color = (DWORD)ReadInt(L"DefaultColor", (int)CLR_AUTO);
    d.align = Clamp(ReadInt(L"DefaultAlign", PFA_LEFT), PFA_LEFT, PFA_JUSTIFY);
    d.spacing = Clamp(ReadInt(L"DefaultSpacing", 20), 10, 100);
}

void SettingsLoad() {
    SettingsLoadDefaults();
    gSet.width = Clamp(ReadInt(L"WritingWidth", WIDTH_START), WIDTH_MIN, WIDTH_MAX);
    gSet.ruler = ReadInt(L"Ruler", 1) != 0;
    gSet.status = ReadInt(L"StatusBar", 1) != 0;
    gSet.margins.left = Clamp(ReadInt(L"MarginLeft", 1000), 0, 20000);
    gSet.margins.right = Clamp(ReadInt(L"MarginRight", 1000), 0, 20000);
    gSet.margins.top = Clamp(ReadInt(L"MarginTop", 1000), 0, 20000);
    gSet.margins.bottom = Clamp(ReadInt(L"MarginBottom", 1000), 0, 20000);
}

void SettingsSaveDefaults() {
    HKEY k = OpenKey();
    const Defaults& d = gSet.def;
    bool ok = k && WriteStr(k, L"DefaultFont", d.face) && WriteInt(k, L"DefaultSize", d.twips) &&
              WriteInt(k, L"DefaultBold", d.bold) && WriteInt(k, L"DefaultItalic", d.italic) &&
              WriteInt(k, L"DefaultColor", (int)d.color) && WriteInt(k, L"DefaultAlign", d.align) &&
              WriteInt(k, L"DefaultSpacing", d.spacing);
    if (k) RegCloseKey(k);
    if (!ok) ShowError(L"Your defaults couldn't be saved.");
}

void SettingsSaveView() {
    if (HKEY k = OpenKey()) {
        WriteInt(k, L"WritingWidth", gSet.width);
        WriteInt(k, L"Ruler", gSet.ruler);
        WriteInt(k, L"StatusBar", gSet.status);
        RegCloseKey(k);
    }
}

void SettingsSaveMargins() {
    if (HKEY k = OpenKey()) {
        WriteInt(k, L"MarginLeft", gSet.margins.left);
        WriteInt(k, L"MarginRight", gSet.margins.right);
        WriteInt(k, L"MarginTop", gSet.margins.top);
        WriteInt(k, L"MarginBottom", gSet.margins.bottom);
        RegCloseKey(k);
    }
}

void SettingsSaveWindow(HWND w) {
    WINDOWPLACEMENT p = {sizeof p};
    if (!GetWindowPlacement(w, &p)) return;
    if (HKEY k = OpenKey()) {
        RegSetValueExW(k, L"Window", 0, REG_BINARY, (const BYTE*)&p, sizeof p);
        RegCloseKey(k);
    }
}

// Puts the window where it was last time. Returns the show command to use.
int SettingsWindowShow(HWND w, int nCmdShow) {
    WINDOWPLACEMENT p = {};
    DWORD cb = sizeof p;
    if (RegGetValueW(HKEY_CURRENT_USER, APP_REGKEY, L"Window", RRF_RT_REG_BINARY, nullptr, &p, &cb) ||
        cb != sizeof p || p.length != sizeof p)
        return nCmdShow == SW_SHOWDEFAULT || nCmdShow == SW_SHOWNORMAL ? SW_SHOWMAXIMIZED : nCmdShow;
    if (!MonitorFromRect(&p.rcNormalPosition, MONITOR_DEFAULTTONULL)) return nCmdShow;
    bool maxed = p.showCmd == SW_SHOWMAXIMIZED || (p.showCmd == SW_SHOWMINIMIZED && (p.flags & WPF_RESTORETOMAXIMIZED));
    p.showCmd = SW_HIDE;
    p.flags = 0;
    SetWindowPlacement(w, &p);
    if (nCmdShow != SW_SHOWNORMAL && nCmdShow != SW_SHOWDEFAULT) return nCmdShow;
    return maxed ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
}

// Recent files are read only when the File menu opens.
static void RecentLoad() {
    gSet.recent.clear();
    DWORD cb = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, APP_REGKEY, L"Recent", RRF_RT_REG_MULTI_SZ, nullptr, nullptr, &cb) || cb < 4) return;
    std::vector<wchar_t> b(cb / 2 + 2);
    if (RegGetValueW(HKEY_CURRENT_USER, APP_REGKEY, L"Recent", RRF_RT_REG_MULTI_SZ, nullptr, b.data(), &cb)) return;
    for (const wchar_t* p = b.data(); *p && gSet.recent.size() < 9; p += wcslen(p) + 1) gSet.recent.push_back(p);
}
static void RecentStore() {
    std::wstring b;
    for (auto& r : gSet.recent) { b += r; b.push_back(0); }
    b.push_back(0);
    if (HKEY k = OpenKey()) {
        RegSetValueExW(k, L"Recent", 0, REG_MULTI_SZ, (const BYTE*)b.data(), (DWORD)(b.size() * sizeof(wchar_t)));
        RegCloseKey(k);
    }
}
void RecentRemove(const std::wstring& path) {
    RecentLoad();
    for (size_t i = 0; i < gSet.recent.size();)
        if (!lstrcmpiW(gSet.recent[i].c_str(), path.c_str())) gSet.recent.erase(gSet.recent.begin() + i);
        else i++;
    if (!path.empty()) RecentStore();
}
void RecentAdd(const std::wstring& path) {
    RecentRemove(path);
    gSet.recent.insert(gSet.recent.begin(), path);
    if (gSet.recent.size() > 9) gSet.recent.resize(9);
    RecentStore();
}

std::wstring PointText(int twips) {
    wchar_t b[32];
    if (twips % 20 == 0) wsprintfW(b, L"%d", twips / 20);
    else wsprintfW(b, L"%d.%d", twips / 20, (twips % 20) / 2);
    return b;
}
std::wstring DefaultsText() {
    std::wstring s = std::wstring(gSet.def.face) + L", " + PointText(gSet.def.twips);
    if (gSet.def.bold) s += L", bold";
    if (gSet.def.italic) s += L", italic";
    return s;
}
