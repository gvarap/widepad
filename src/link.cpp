// Clickable web and mail addresses.
//
// The text control finds addresses by itself, shows them blue and underlined, and tells us when the mouse is on one.
// A document can come from anyone, so only http, https and mail addresses are ever opened, and the status bar shows
// where a link really goes before it is clicked.
#include "app.h"
#include <shellapi.h>

static LRESULT Ed(UINT m, WPARAM w = 0, LPARAM l = 0) { return SendMessageW(gEdit, m, w, l); }
static std::wstring sUrl;               // waiting to be opened
static CHARRANGE sHover = {-1, -1}, sDown = {-1, -1};
static POINT sDownAt;
#ifdef SELFTEST
std::wstring gTestUrl;
#endif

void LinksInit() {
    // newer versions also find mail addresses without "mailto:"
    if (Ed(EM_AUTOURLDETECT, AURL_ENABLEURL | AURL_ENABLEEMAILADDR, 0)) Ed(EM_AUTOURLDETECT, AURL_ENABLEURL, 0);
}

static bool StartsNoCase(const std::wstring& s, const wchar_t* p) { return !_wcsnicmp(s.c_str(), p, wcslen(p)); }

// Turns the text of a link into an address that is safe to hand to Windows, or nothing.
std::wstring SafeUrl(std::wstring s) {
    while (!s.empty() && (s.back() <= L' ' || s.back() == L'>')) s.pop_back();
    while (!s.empty() && (s[0] <= L' ' || s[0] == L'<')) s.erase(0, 1);
    if (s.empty() || s.size() > 2000) return L"";
    for (wchar_t c : s) if (c <= L' ' || c == L'"' || c == L'<' || c == L'>' || c == 0x7F || (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069)) return L"";
    for (auto p : {L"http://", L"https://", L"mailto:"}) if (StartsNoCase(s, p)) return s.size() > wcslen(p) ? s : L"";
    if (StartsNoCase(s, L"www.") && s.size() > 4) return L"http://" + s;
    size_t at = s.find(L'@');
    if (at != std::wstring::npos && at > 0 && s.find(L'@', at + 1) == std::wstring::npos && s.find(L'.', at) != std::wstring::npos &&
        s.find_first_of(L":/\\") == std::wstring::npos) return L"mailto:" + s;
    return L"";
}

static std::wstring TextAt(LONG a, LONG b) {
    if (a < 0) a = 0;
    if (b <= a || b - a > 8000) return L"";
    std::wstring s(b - a + 1, 0);
    TEXTRANGEW t = {{a, b}, &s[0]};
    s.resize(Ed(EM_GETTEXTRANGE, 0, (LPARAM)&t));
    return s;
}
// Reads the address out of: HYPERLINK "address". Links whose text differs from their address are kept that way, hidden before the text.
// With `whole`, nothing may follow the address.
std::wstring FieldTarget(const std::wstring& s, bool whole) {
    size_t p = s.rfind(L"HYPERLINK ");
    if (p == std::wstring::npos) return L"";
    p += 10;
    while (p < s.size() && s[p] == L' ') p++;
    bool quoted = p < s.size() && s[p] == L'"';
    if (quoted) p++;
    size_t e = s.find(quoted ? L'"' : L' ', p);
    if (e == std::wstring::npos) { if (quoted) return L""; e = s.size(); }
    size_t rest = e + 1;
    while (rest < s.size() && s[rest] == L' ') rest++;
    if (whole && rest < s.size()) return L"";
    return s.substr(p, e - p);
}
static std::wstring LinkTarget(const CHARRANGE& r) {
    std::wstring t = TextAt(r.cpMin, r.cpMax);
    if (t.find(L"HYPERLINK ") != std::wstring::npos) return FieldTarget(t, false);
    std::wstring hidden = FieldTarget(TextAt(r.cpMin - 2100, r.cpMin), true);
    return hidden.empty() ? t : hidden;
}

void LinkOpen() {                       // runs once the control is done with the click
    std::wstring url;
    url.swap(sUrl);
    if (url.empty()) return;
#ifdef SELFTEST
    gTestUrl = url;
    return;
#endif
    typedef HINSTANCE(WINAPI * Fn)(HWND, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, INT);
    static Fn fn = (Fn)GetProcAddress(LoadLibraryExW(L"shell32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), "ShellExecuteW");
    Message((L"Opening " + url).c_str());
    if (!fn || (INT_PTR)fn(gFrame, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32) ShowError(L"Windows couldn't open this link:\n\n" + url);
}

// Returns nothing that stops the control: a click still puts the cursor there, and dragging still selects.
void LinkNotify(const ENLINK* e) {
    POINT at = {GET_X_LPARAM(e->lParam), GET_Y_LPARAM(e->lParam)};
    bool same = e->chrg.cpMin == sHover.cpMin && e->chrg.cpMax == sHover.cpMax;
    switch (e->msg) {
    case WM_MOUSEMOVE:
        if (!(e->wParam & MK_LBUTTON) && (!same || !HasMessage())) {
            sHover = e->chrg;
            std::wstring url = SafeUrl(LinkTarget(e->chrg));
            Message(url.empty() ? L"WidePad only opens web and mail links" : (L"Click to open " + url).c_str());
        }
        break;
    case WM_LBUTTONDOWN:
        sDown = e->chrg;
        sDownAt = at;
        break;
    case WM_LBUTTONUP: {
        bool click = sDown.cpMin == e->chrg.cpMin && sDown.cpMax == e->chrg.cpMax && !(e->wParam & MK_SHIFT) &&
                     abs(at.x - sDownAt.x) <= GetSystemMetrics(SM_CXDRAG) && abs(at.y - sDownAt.y) <= GetSystemMetrics(SM_CYDRAG);
        sDown = {-1, -1};
        CHARRANGE s;
        Ed(EM_EXGETSEL, 0, (LPARAM)&s);
        if (!click || s.cpMin != s.cpMax) break;
        sUrl = SafeUrl(LinkTarget(e->chrg));
        if (sUrl.empty()) Message(L"WidePad only opens web and mail links");
        else PostMessage(gFrame, WM_APP + 1, 0, 0);
        break;
    }
    }
}
