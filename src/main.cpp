// The window, the writing area, commands and the start of the program.
#include "app.h"

HINSTANCE gInst;
HWND gFrame, gRibbon, gRuler, gWork, gClip, gEdit, gScroll, gStatus;
int gDpi = 96;
HFONT gUiFont;
FmtState gFmt;

static WNDPROC sEditProc;
static int sZoom = 100;
static HWND sFind;
static UINT sFindMsg;
static RECT sPage;                      // the white page inside the work area
static bool sEdgeHot;
static int sEdgeDrag;                   // 0 none, -1 left edge, 1 right edge
static std::wstring sMessage;

static LRESULT Ed(UINT m, WPARAM w = 0, LPARAM l = 0) { return SendMessageW(gEdit, m, w, l); }

FARPROC ComDlg(const char* name) {
    static HMODULE dll = LoadLibraryExW(L"comdlg32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    FARPROC p = dll ? GetProcAddress(dll, name) : nullptr;
    if (!p) ShowError(L"Windows couldn't open this dialog.");
    return p;
}
void ShowError(const std::wstring& text, DWORD err) {
    std::wstring t = text;
    if (err) {
        wchar_t* s = nullptr;
        FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                       nullptr, err, 0, (LPWSTR)&s, 0, nullptr);
        if (s) { t += L"\n\n"; t += s; LocalFree(s); }
    }
#ifdef SELFTEST
    extern std::wstring gTestError;
    gTestError = t;
    return;
#endif
    MessageBoxW(gFrame, t.c_str(), APP_NAME, MB_OK | MB_ICONWARNING);
}
bool HasMessage() { return !sMessage.empty(); }
void Message(const wchar_t* text) {
    sMessage = text;
    InvalidateRect(gStatus, nullptr, FALSE);
    SetTimer(gStatus, 1, 8000, nullptr);
}

// ---------------------------------------------------------------- layout
static void LayoutWork() {
    RECT rc;
    GetClientRect(gWork, &rc);
    int sb = GetSystemMetrics(SM_CXVSCROLL), room = rc.right - sb;
    if (room < 1 || rc.bottom < 1) return;
    int w = MulDiv(room, gSet.width, 1000);
    if (w < S(260)) w = S(260);
    if (w > room) w = room;
    int x = (room - w) / 2, pad = w < S(400) ? S(12) : S(28), top = S(10);
    RECT old = sPage;
    sPage = {x, 0, x + w, rc.bottom};
    int tw = w - 2 * pad, th = rc.bottom - top;
    if (tw < 20) tw = 20;
    if (th < 20) th = 20;
    // The text control is one scroll bar wider than the window that holds it. Its own scroll
    // bar is hidden that way, and the one at the edge of the window drives it instead.
    HDWP d = BeginDeferWindowPos(2);
    if (d) d = DeferWindowPos(d, gClip, nullptr, x + pad, top, tw, th, SWP_NOZORDER | SWP_NOACTIVATE);
    if (d) d = DeferWindowPos(d, gScroll, nullptr, room, 0, sb, rc.bottom, SWP_NOZORDER | SWP_NOACTIVATE);
    if (d) EndDeferWindowPos(d);
    SetWindowPos(gEdit, nullptr, 0, 0, tw + sb, th, SWP_NOZORDER | SWP_NOACTIVATE);
    if (!EqualRect(&old, &sPage)) InvalidateRect(gWork, nullptr, FALSE);
    SetTimer(gFrame, 2, 250, nullptr);                  // tables follow once the size settles
    InvalidateRect(gRuler, nullptr, FALSE);
    SyncScroll();
}
void LayoutAll() {
    RECT rc;
    GetClientRect(gFrame, &rc);
    if (!rc.right || !rc.bottom) return;
    int y = RibbonHeight(), rh = gSet.ruler ? S(24) : 0, sh = gSet.status ? S(24) : 0;
    MoveWindow(gRibbon, 0, 0, rc.right, y, TRUE);
    MoveWindow(gRuler, 0, y, rc.right, rh, TRUE);
    y += rh;
    int h = rc.bottom - y - sh;
    MoveWindow(gWork, 0, y, rc.right, h > 0 ? h : 0, TRUE);
    MoveWindow(gStatus, 0, rc.bottom - sh, rc.right, sh, TRUE);
    LayoutWork();
}
void SetWritingWidth(int v, bool final) {
    v = v < WIDTH_MIN ? WIDTH_MIN : v > WIDTH_MAX ? WIDTH_MAX : v;
    if (v != gSet.width) {
        gSet.width = v;
        LayoutWork();
        RibbonRefresh(false);
        UpdateWindow(gRibbon);
        UpdateWindow(gWork);
        UpdateWindow(gRuler);
    }
    if (final) SettingsSaveView();
}

void SyncScroll() {
    static SCROLLINFO last;
    SCROLLINFO si = {sizeof si, SIF_RANGE | SIF_PAGE | SIF_POS};
    SCROLLBARINFO bi = {sizeof bi};
    bool off = GetScrollBarInfo(gEdit, OBJID_VSCROLL, &bi) && (bi.rgstate[0] & STATE_SYSTEM_UNAVAILABLE);
    if (!GetScrollInfo(gEdit, SB_VERT, &si) || off || !si.nPage || si.nMax - si.nMin < (int)si.nPage) {
        si.nMin = si.nMax = si.nPos = 0;                // everything fits, nothing to scroll
        si.nPage = 1;
    }
    si.nTrackPos = 0;
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    if (!memcmp(&si, &last, sizeof si)) return;
    last = si;
    SetScrollInfo(gScroll, SB_CTL, &si, TRUE);
}

int GetZoom() { return sZoom; }
void SetZoom(int p) {
    p = p < 10 ? 10 : p > 500 ? 500 : p;
    sZoom = p;
    Ed(EM_SETZOOM, p == 100 ? 0 : p, p == 100 ? 0 : 100);
    SetTimer(gFrame, 2, 250, nullptr);
    InvalidateRect(gRuler, nullptr, FALSE);
    InvalidateRect(gStatus, nullptr, FALSE);
    SyncScroll();
}

// ---------------------------------------------------------------- work area: grey background, page, edges to drag
static int EdgeAt(int x) {
    int out = S(7), in = S(10);
    if (x >= sPage.left - out && x < sPage.left + in) return -1;
    if (x >= sPage.right - in && x < sPage.right + out) return 1;
    return 0;
}
static void PaintWork(HWND w) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(w, &ps);
    RECT rc;
    GetClientRect(w, &rc);
    const RECT& p = sPage;
    TRIVERTEX v[4] = {{0, 0, 0xC900, 0xD100, 0xE000, 0}, {p.left, rc.bottom, 0xDD00, 0xE600, 0xF200, 0},
                      {p.right, 0, 0xC900, 0xD100, 0xE000, 0}, {rc.right, rc.bottom, 0xDD00, 0xE600, 0xF200, 0}};
    GRADIENT_RECT g[2] = {{0, 1}, {2, 3}};
    GdiGradientFill(dc, v, 4, g, 2, GRADIENT_FILL_RECT_V);
    FillRect(dc, &p, (HBRUSH)GetStockObject(WHITE_BRUSH));
    bool hot = sEdgeHot || sEdgeDrag;
    HBRUSH line = CreateSolidBrush(hot ? RGB(25, 104, 190) : RGB(168, 180, 200)), grip = CreateSolidBrush(hot ? RGB(25, 104, 190) : RGB(178, 188, 204));
    int t = hot ? S(2) : 1, gh = S(44), cy = rc.bottom / 2;
    RECT l = {p.left, 0, p.left + t, rc.bottom}, r = {p.right - t, 0, p.right, rc.bottom};
    FillRect(dc, &l, line);
    FillRect(dc, &r, line);
    // small handles that show the page edge can be dragged
    HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN)), ob = SelectObject(dc, grip);
    RoundRect(dc, p.left + S(3), cy - gh / 2, p.left + S(8), cy + gh / 2, S(4), S(4));
    RoundRect(dc, p.right - S(8), cy - gh / 2, p.right - S(3), cy + gh / 2, S(4), S(4));
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(line);
    DeleteObject(grip);
    EndPaint(w, &ps);
}
static LRESULT CALLBACK WorkProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    int x = GET_X_LPARAM(lp);
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: PaintWork(w); return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && (HWND)wp == w) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(w, &p);
            bool page = p.x >= sPage.left && p.x < sPage.right;
            SetCursor(LoadCursor(nullptr, sEdgeDrag || EdgeAt(p.x) ? IDC_SIZEWE : page ? IDC_IBEAM : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE:
        if (sEdgeDrag) {
            RECT rc;
            GetClientRect(w, &rc);
            int room = rc.right - GetSystemMetrics(SM_CXVSCROLL), half = sEdgeDrag * (x - room / 2);
            if (half < 0) half = 0;
            int v = MulDiv(half * 2, 1000, room);
            if (v > 985) v = 1000;                      // easy to hit full width
            SetWritingWidth(v, false);
            wchar_t b[64];
            wsprintfW(b, L"Writing width %d%%", (gSet.width + 5) / 10);
            Message(b);
            return 0;
        } else {
            bool hot = EdgeAt(x) != 0;
            if (hot != sEdgeHot) { sEdgeHot = hot; InvalidateRect(w, nullptr, FALSE); }
            TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, w, 0};
            TrackMouseEvent(&t);
        }
        return 0;
    case WM_MOUSELEAVE: if (sEdgeHot) { sEdgeHot = false; InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_LBUTTONDOWN:
        if ((sEdgeDrag = EdgeAt(x)) != 0) SetCapture(w);
        else if (x >= sPage.left && x < sPage.right) {  // beside the text but on the page: go to that line
            RECT rc;
            GetClientRect(gClip, &rc);
            POINT p = {x, GET_Y_LPARAM(lp)};
            MapWindowPoints(w, gEdit, &p, 1);
            p.x = p.x < 0 ? 0 : p.x >= rc.right ? rc.right - 1 : p.x;
            p.y = p.y < 0 ? 0 : p.y;
            SetFocus(gEdit);
            Ed(WM_LBUTTONDOWN, wp, MAKELPARAM(p.x, p.y));
        }
        return 0;
    case WM_LBUTTONUP: if (sEdgeDrag) ReleaseCapture(); return 0;
    case WM_CAPTURECHANGED:
        if (sEdgeDrag) { sEdgeDrag = 0; sEdgeHot = false; SetWritingWidth(gSet.width, true); InvalidateRect(w, nullptr, FALSE); }
        return 0;
    case WM_VSCROLL:
        if ((HWND)lp == gScroll) { Ed(WM_VSCROLL, wp, 0); SyncScroll(); }
        return 0;
    case WM_MOUSEWHEEL: return Ed(m, wp, lp);
    case WM_CTLCOLORSCROLLBAR: break;
    }
    return DefWindowProcW(w, m, wp, lp);
}
// The window that holds the text control only passes its messages on.
static LRESULT CALLBACK ClipProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_COMMAND || m == WM_NOTIFY) return SendMessageW(gFrame, m, wp, lp);
    if (m == WM_ERASEBKGND) { RECT r; GetClientRect(w, &r); FillRect((HDC)wp, &r, (HBRUSH)GetStockObject(WHITE_BRUSH)); return 1; }
    return DefWindowProcW(w, m, wp, lp);
}

static void ContextMenu(int x, int y) {
    HMENU m = CreatePopupMenu();
    UINT sel = gFmt.canCut ? 0 : MF_GRAYED;
    AppendMenuW(m, sel, ID_CUT, L"Cu&t\tCtrl+X");
    AppendMenuW(m, sel, ID_COPY, L"&Copy\tCtrl+C");
    AppendMenuW(m, 0, ID_PASTE, L"&Paste\tCtrl+V");
    AppendMenuW(m, 0, ID_PASTETEXT, L"Paste as plain te&xt\tCtrl+Shift+V");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, 0, ID_SELECTALL, L"Select &all\tCtrl+A");
    if (InTable()) {
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_POPUP, (UINT_PTR)TableMenu(), L"&Table");
    }
    int id = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, x, y, 0, gFrame, nullptr);
    DestroyMenu(m);
    if (id) Cmd(id);
}
static LRESULT CALLBACK EditProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_PAINT: {
        LRESULT r = CallWindowProcW(sEditProc, w, m, wp, lp);
        SyncScroll();
        return r;
    }
    case WM_MOUSEWHEEL:
        if (wp & MK_CONTROL) { SetZoom(sZoom + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 10 : -10)); return 0; }
        break;
    case WM_RBUTTONUP: {
        POINT p = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ClientToScreen(w, &p);
        ContextMenu(p.x, p.y);
        return 0;
    }
    case WM_CONTEXTMENU: {
        if (GET_X_LPARAM(lp) != -1 || GET_Y_LPARAM(lp) != -1) return 0;
        CHARRANGE c;
        Ed(EM_EXGETSEL, 0, (LPARAM)&c);
        POINTL pl = {};
        Ed(EM_POSFROMCHAR, (WPARAM)&pl, c.cpMin);
        POINT p = {pl.x, pl.y + S(20)};
        ClientToScreen(w, &p);
        ContextMenu(p.x, p.y);
        return 0;
    }
    }
    return CallWindowProcW(sEditProc, w, m, wp, lp);
}

// ---------------------------------------------------------------- ruler
static int sRulerDrag;                  // 1 first line, 2 left, 3 right
static int TwipsPx(int t) { return MulDiv(t, gDpi * sZoom, 144000); }
static int PxTwips(int p) { return MulDiv(p, 144000, gDpi * sZoom); }
static void TextEdges(int* l, int* r) {
    RECT rc;
    Ed(EM_GETRECT, 0, (LPARAM)&rc);
    MapWindowPoints(gEdit, gRuler, (POINT*)&rc, 2);
    *l = rc.left;
    *r = rc.right;
}
static void Marker(HDC dc, int x, int y, bool up) {
    int s = S(5);
    POINT a[5] = {{x - s, y}, {x + s, y}, {x + s, y + S(3)}, {x, y + S(8)}, {x - s, y + S(3)}};
    if (up) for (auto& p : a) p.y = 2 * y - p.y;
    Polygon(dc, a, 5);
}
LRESULT CALLBACK RulerProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    int l, r, x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC wdc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        HDC dc = CreateCompatibleDC(wdc);
        HBITMAP bmp = CreateCompatibleBitmap(wdc, rc.right + 1, rc.bottom + 1);
        HGDIOBJ ob = SelectObject(dc, bmp), of = SelectObject(dc, gUiFont);
        TextEdges(&l, &r);
        HBRUSH back = CreateSolidBrush(RGB(201, 209, 224)), page = CreateSolidBrush(RGB(226, 232, 241));
        FillRect(dc, &rc, back);
        RECT p = {sPage.left, S(4), sPage.right, rc.bottom - S(4)}, t = {l, p.top, r, p.bottom};
        FillRect(dc, &p, page);
        FillRect(dc, &t, (HBRUSH)GetStockObject(WHITE_BRUSH));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(80, 92, 110));
        int cy = (p.top + p.bottom) / 2, step = sZoom < 50 ? 8 : sZoom < 80 ? 2 : 1;
        HBRUSH ink = CreateSolidBrush(RGB(130, 142, 160));
        for (int i = step;; i += step) {            // eighths of an inch
            int tx = l + TwipsPx(i * 180);
            if (tx >= r) break;
            if (i % 8 == 0) {
                wchar_t b[8];
                wsprintfW(b, L"%d", i / 8);
                RECT n = {tx - S(14), p.top, tx + S(14), p.bottom};
                DrawTextW(dc, b, -1, &n, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            } else {
                int h = i % 4 == 0 ? S(3) : S(1);
                RECT k = {tx, cy - h, tx + 1, cy + h};
                FillRect(dc, &k, ink);
            }
        }
        HBRUSH mb = CreateSolidBrush(RGB(250, 251, 253));
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(70, 86, 110));
        SelectObject(dc, mb);
        SelectObject(dc, pen);
        Marker(dc, l + TwipsPx(gFmt.first), S(2), false);
        Marker(dc, l + TwipsPx(gFmt.left), rc.bottom - S(2), true);
        Marker(dc, r - TwipsPx(gFmt.right), rc.bottom - S(2), true);
        BitBlt(wdc, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, ob);
        SelectObject(dc, of);
        DeleteDC(dc);
        DeleteObject(bmp); DeleteObject(back); DeleteObject(page); DeleteObject(ink); DeleteObject(mb); DeleteObject(pen);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        TextEdges(&l, &r);
        RECT rc;
        GetClientRect(w, &rc);
        int n = S(7);
        if (abs(x - (r - TwipsPx(gFmt.right))) <= n) sRulerDrag = 3;
        else if (y < rc.bottom / 2 && abs(x - (l + TwipsPx(gFmt.first))) <= n) sRulerDrag = 1;
        else if (abs(x - (l + TwipsPx(gFmt.left))) <= n) sRulerDrag = 2;
        if (sRulerDrag) SetCapture(w);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (sRulerDrag) {
            TextEdges(&l, &r);
            int width = PxTwips(r - l), v = PxTwips(sRulerDrag == 3 ? r - x : x - l);
            v = (v + (v < 0 ? -45 : 45)) / 90 * 90;                     // sixteenths of an inch
            int max = width - 720 - (sRulerDrag == 3 ? (gFmt.left > gFmt.first ? gFmt.left : gFmt.first) : gFmt.right);
            v = v > max ? max : v;
            v = v < 0 ? 0 : v;
            // only the marker moves now; the text follows on release, as one undo step
            int& at = sRulerDrag == 1 ? gFmt.first : sRulerDrag == 2 ? gFmt.left : gFmt.right;
            if (at != v) { at = v; InvalidateRect(w, nullptr, FALSE); }
        }
        return 0;
    case WM_LBUTTONUP:
        if (sRulerDrag) { SetIndents(gFmt.first, gFmt.left, gFmt.right); ReleaseCapture(); SetFocus(gEdit); }
        return 0;
    case WM_CAPTURECHANGED: sRulerDrag = 0; FmtRead(); InvalidateRect(w, nullptr, FALSE); return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

// ---------------------------------------------------------------- status bar with the zoom slider
static void ZoomRects(HWND w, RECT* text, RECT* minus, RECT* bar, RECT* plus) {
    RECT rc;
    GetClientRect(w, &rc);
    int x = rc.right - S(10);
    *plus = {x - S(22), 0, x, rc.bottom};
    *bar = {plus->left - S(116), 0, plus->left, rc.bottom};
    *minus = {bar->left - S(22), 0, bar->left, rc.bottom};
    *text = {minus->left - S(52), 0, minus->left - S(4), rc.bottom};
}
static double ZoomPos() { return sZoom <= 100 ? (sZoom - 10) / 180.0 : .5 + (sZoom - 100) / 800.0; }
static void ZoomFrom(const RECT& bar, int x) {
    double p = (x - bar.left - S(6)) / (double)(bar.right - bar.left - 2 * S(6));
    p = p < 0 ? 0 : p > 1 ? 1 : p;
    int z = p <= .5 ? (int)(10 + p * 180 + .5) : (int)(100 + (p - .5) * 800 + .5);
    z = (z + 5) / 10 * 10;
    if (z != sZoom) SetZoom(z);
}
static void Sign(HDC dc, const RECT& r, bool plus) {
    int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2, s = S(5), t = S(1);
    HBRUSH b = CreateSolidBrush(RGB(70, 80, 92));
    RECT h = {cx - s, cy - t / 2, cx + s, cy - t / 2 + t}, v = {cx - t / 2, cy - s, cx - t / 2 + t, cy + s};
    FillRect(dc, &h, b);
    if (plus) FillRect(dc, &v, b);
    DeleteObject(b);
}
LRESULT CALLBACK StatusProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    static bool drag;
    POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    RECT text, minus, bar, plus;
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC wdc = BeginPaint(w, &ps);
        RECT rc;
        GetClientRect(w, &rc);
        HDC dc = CreateCompatibleDC(wdc);
        HBITMAP bmp = CreateCompatibleBitmap(wdc, rc.right + 1, rc.bottom + 1);
        HGDIOBJ ob = SelectObject(dc, bmp), of = SelectObject(dc, gUiFont);
        HBRUSH bg = CreateSolidBrush(RGB(240, 241, 243)), ln = CreateSolidBrush(RGB(215, 217, 220));
        FillRect(dc, &rc, bg);
        RECT top = {0, 0, rc.right, 1};
        FillRect(dc, &top, ln);
        ZoomRects(w, &text, &minus, &bar, &plus);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(50, 58, 68));
        RECT t = {S(10), 0, text.left, rc.bottom};
        DrawTextW(dc, sMessage.c_str(), -1, &t, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        wchar_t b[16];
        wsprintfW(b, L"%d%%", sZoom);
        DrawTextW(dc, b, -1, &text, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        Sign(dc, minus, false);
        Sign(dc, plus, true);
        DrawSlider(dc, bar, ZoomPos(), drag);
        BitBlt(wdc, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, ob);
        SelectObject(dc, of);
        DeleteDC(dc);
        DeleteObject(bmp); DeleteObject(bg); DeleteObject(ln);
        EndPaint(w, &ps);
        return 0;
    }
    case WM_TIMER: KillTimer(w, 1); sMessage.clear(); InvalidateRect(w, nullptr, FALSE); return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
        ZoomRects(w, &text, &minus, &bar, &plus);
        if (PtInRect(&minus, pt)) SetZoom((sZoom - 1) / 10 * 10);
        else if (PtInRect(&plus, pt)) SetZoom(sZoom / 10 * 10 + 10);
        else if (PtInRect(&text, pt)) SetZoom(100);
        else if (PtInRect(&bar, pt)) { drag = true; SetCapture(w); ZoomFrom(bar, pt.x); }
        return 0;
    case WM_MOUSEMOVE:
        if (drag) { ZoomRects(w, &text, &minus, &bar, &plus); ZoomFrom(bar, pt.x); }
        return 0;
    case WM_LBUTTONUP: if (drag) ReleaseCapture(); return 0;
    case WM_CAPTURECHANGED: drag = false; InvalidateRect(w, nullptr, FALSE); return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

// ---------------------------------------------------------------- formatting
static void GetFormats(CHARFORMAT2W& c, PARAFORMAT2& p) {
    ZeroMemory(&c, sizeof c);
    c.cbSize = sizeof c;
    Ed(EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&c);
    ZeroMemory(&p, sizeof p);
    p.cbSize = sizeof p;
    Ed(EM_GETPARAFORMAT, 0, (LPARAM)&p);
}
static int SpacingOf(const PARAFORMAT2& p) {        // twentieths of a line, 0 = exact or mixed
    if (!(p.dwMask & PFM_LINESPACING)) return 0;
    switch (p.bLineSpacingRule) {
    case 0: return 20;
    case 1: return 30;
    case 2: return 40;
    case 5: return p.dyLineSpacing;
    }
    return 0;
}
void FmtRead() {
    CHARFORMAT2W c; PARAFORMAT2 p;
    GetFormats(c, p);
    FmtState f;
    ZeroMemory(&f, sizeof f);
    if (c.dwMask & CFM_FACE) lstrcpynW(f.face, c.szFaceName, LF_FACESIZE);
    if (c.dwMask & CFM_SIZE) f.twips = c.yHeight;
    auto on = [&](DWORD mask, DWORD eff) { return (c.dwMask & mask) && (c.dwEffects & eff); };
    f.bold = on(CFM_BOLD, CFE_BOLD);
    f.italic = on(CFM_ITALIC, CFE_ITALIC);
    f.underline = on(CFM_UNDERLINE, CFE_UNDERLINE);
    f.strike = on(CFM_STRIKEOUT, CFE_STRIKEOUT);
    f.sub = on(CFM_SUBSCRIPT, CFE_SUBSCRIPT);
    f.sup = on(CFM_SUPERSCRIPT, CFE_SUPERSCRIPT);
    f.color = !(c.dwMask & CFM_COLOR) || (c.dwEffects & CFE_AUTOCOLOR) ? CLR_AUTO : c.crTextColor;
    f.back = !(c.dwMask & CFM_BACKCOLOR) || (c.dwEffects & CFE_AUTOBACKCOLOR) ? CLR_AUTO : c.crBackColor;
    f.align = p.dwMask & PFM_ALIGNMENT ? p.wAlignment : 0;
    f.bullet = p.dwMask & PFM_NUMBERING ? p.wNumbering : 0;
    f.spacing = SpacingOf(p);
    f.first = p.dxStartIndent;
    f.left = p.dxStartIndent + p.dxOffset;
    f.right = p.dxRightIndent;
    CHARRANGE s;
    Ed(EM_EXGETSEL, 0, (LPARAM)&s);
    f.canCut = s.cpMin != s.cpMax;
    f.canUndo = Ed(EM_CANUNDO) != 0;
    f.canRedo = Ed(EM_CANREDO) != 0;
    if (!memcmp(&f, &gFmt, sizeof f)) return;
    bool ruler = f.first != gFmt.first || f.left != gFmt.left || f.right != gFmt.right;
    gFmt = f;
    RibbonRefresh(false);
    if (ruler) InvalidateRect(gRuler, nullptr, FALSE);
}
static void SetChar(CHARFORMAT2W& c) {
    c.cbSize = sizeof c;
    Ed(EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&c);
    DocMarkFormatted();
    FmtRead();
}
static void SetPara(PARAFORMAT2& p) {
    p.cbSize = sizeof p;
    Ed(EM_SETPARAFORMAT, 0, (LPARAM)&p);
    DocMarkFormatted();
    FmtRead();
}
static void Effect(DWORD mask, DWORD eff, bool on) {
    CHARFORMAT2W c = {};
    c.dwMask = mask;
    c.dwEffects = on ? eff : 0;
    SetChar(c);
}
void SetFontFace(const wchar_t* n) {
    CHARFORMAT2W c = {};
    c.dwMask = CFM_FACE | CFM_CHARSET;
    c.bCharSet = DEFAULT_CHARSET;
    lstrcpynW(c.szFaceName, n, LF_FACESIZE);
    SetChar(c);
}
void SetFontTwips(int t) {
    CHARFORMAT2W c = {};
    c.dwMask = CFM_SIZE;
    c.yHeight = t;
    SetChar(c);
}
static void SetAlign(int a) {
    PARAFORMAT2 p = {};
    p.dwMask = PFM_ALIGNMENT;
    p.wAlignment = (WORD)a;
    SetPara(p);
}
void SetIndents(int first, int left, int right) {
    PARAFORMAT2 p = {};
    p.dwMask = PFM_STARTINDENT | PFM_OFFSET | PFM_RIGHTINDENT;
    p.dxStartIndent = first;
    p.dxOffset = left - first;
    p.dxRightIndent = right;
    SetPara(p);
}
static void Indent(int by) {
    PARAFORMAT2 p = {};
    p.dwMask = PFM_OFFSETINDENT;
    p.dxStartIndent = gFmt.first + by < 0 ? -gFmt.first : by;
    if (p.dxStartIndent) SetPara(p);
}
static void SetList(int kind) {
    PARAFORMAT2 p = {};
    p.dwMask = PFM_NUMBERING | PFM_OFFSET | PFM_NUMBERINGSTYLE | PFM_NUMBERINGSTART | PFM_NUMBERINGTAB;
    p.wNumbering = (WORD)kind;
    if (kind) {
        p.dxOffset = 360;
        p.wNumberingTab = 360;
        p.wNumberingStyle = kind > 1 ? 0x200 : 0;       // "1."
        p.wNumberingStart = 1;
    }
    SetPara(p);
}
static void SetSpacing(int twentieths) {
    PARAFORMAT2 p = {};
    p.dwMask = PFM_LINESPACING;
    p.bLineSpacingRule = 5;
    p.dyLineSpacing = twentieths;
    SetPara(p);
}

void SaveCurrentAsDefault() {
    CHARFORMAT2W c; PARAFORMAT2 p;
    GetFormats(c, p);
    if (!(c.dwMask & CFM_FACE) || !(c.dwMask & CFM_SIZE)) {
        ShowError(L"The selected text has more than one font or size.\n\nClick in the text you like best, then save it as the default.");
        return;
    }
    Defaults& d = gSet.def;
    lstrcpynW(d.face, c.szFaceName, LF_FACESIZE);
    d.twips = c.yHeight;
    d.bold = (c.dwMask & CFM_BOLD) && (c.dwEffects & CFE_BOLD);
    d.italic = (c.dwMask & CFM_ITALIC) && (c.dwEffects & CFE_ITALIC);
    d.color = !(c.dwMask & CFM_COLOR) || (c.dwEffects & CFE_AUTOCOLOR) ? CLR_AUTO : c.crTextColor;
    if (p.dwMask & PFM_ALIGNMENT) d.align = p.wAlignment;
    if (int s = SpacingOf(p)) d.spacing = s;
    SettingsSaveDefaults();
    RibbonRefresh(false);
    Message((L"Saved. New files will start in " + DefaultsText() + L".").c_str());
}

// ---------------------------------------------------------------- "Change defaults" dialog
static void PreviewFont(HWND d) {
    static HFONT font;
    wchar_t face[LF_FACESIZE] = L"", size[32] = L"";
    int t = gSet.def.twips, i = (int)SendDlgItemMessageW(d, IDC_FACE, CB_GETCURSEL, 0, 0);
    if (i >= 0) {
        std::vector<wchar_t> b(SendDlgItemMessageW(d, IDC_FACE, CB_GETLBTEXTLEN, i, 0) + 1);
        SendDlgItemMessageW(d, IDC_FACE, CB_GETLBTEXT, i, (LPARAM)b.data());
        lstrcpynW(face, b.data(), LF_FACESIZE);
    }
    i = (int)SendDlgItemMessageW(d, IDC_FSIZE, CB_GETCURSEL, 0, 0);
    GetDlgItemTextW(d, IDC_FSIZE, size, 32);
    ParsePoints(size, &t);
    HFONT f = CreateFontW(-MulDiv(t, gDpi, 1440), 0, 0, 0, IsDlgButtonChecked(d, IDC_BOLD) ? FW_BOLD : FW_NORMAL,
                          IsDlgButtonChecked(d, IDC_ITALIC) ? TRUE : FALSE, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
    SendDlgItemMessageW(d, IDC_PREVIEW, WM_SETFONT, (WPARAM)f, TRUE);
    InvalidateRect(GetDlgItem(d, IDC_PREVIEW), nullptr, TRUE);
    if (font) DeleteObject(font);
    font = f;
}
static const int kSpacing[] = {20, 23, 30, 40};
static const wchar_t* const kSpacingText[] = {L"Single", L"1.15", L"1.5", L"Double"};
static INT_PTR CALLBACK DefaultsProc(HWND d, UINT m, WPARAM wp, LPARAM lp) {
    Defaults& v = gSet.def;
    switch (m) {
    case WM_INITDIALOG: {
        HWND face = GetDlgItem(d, IDC_FACE), size = GetDlgItem(d, IDC_FSIZE), sp = GetDlgItem(d, IDC_SPACING);
        FillFontCombo(face);
        if (SendMessageW(face, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)v.face) < 0) SendMessageW(face, CB_ADDSTRING, 0, (LPARAM)v.face);
        SendMessageW(face, CB_SETCURSEL, SendMessageW(face, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)v.face), 0);
        FillSizeCombo(size);
        SetWindowTextW(size, PointText(v.twips).c_str());
        int pick = -1;
        for (int i = 0; i < 4; i++) {
            SendMessageW(sp, CB_ADDSTRING, 0, (LPARAM)kSpacingText[i]);
            if (kSpacing[i] == v.spacing) pick = i;
        }
        SendMessageW(sp, CB_SETCURSEL, pick, 0);
        CheckDlgButton(d, IDC_BOLD, v.bold);
        CheckDlgButton(d, IDC_ITALIC, v.italic);
        PreviewFont(d);
        RECT o, r;                                      // in the middle of the main window
        GetWindowRect(gFrame, &o);
        GetWindowRect(d, &r);
        SetWindowPos(d, nullptr, (o.left + o.right - r.right + r.left) / 2, (o.top + o.bottom - r.bottom + r.top) / 3, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        return TRUE;
    }
    case WM_CTLCOLORSTATIC:
        if (GetDlgCtrlID((HWND)lp) == IDC_PREVIEW) {
            SetTextColor((HDC)wp, v.color == CLR_AUTO ? RGB(0, 0, 0) : (COLORREF)v.color);
            SetBkColor((HDC)wp, RGB(255, 255, 255));
            return (INT_PTR)GetStockObject(WHITE_BRUSH);
        }
        break;
    case WM_COMMAND:
        if ((LOWORD(wp) == IDC_FACE && HIWORD(wp) == CBN_SELCHANGE) || (LOWORD(wp) == IDC_FSIZE && HIWORD(wp) == CBN_EDITCHANGE) ||
            ((LOWORD(wp) == IDC_BOLD || LOWORD(wp) == IDC_ITALIC) && HIWORD(wp) == BN_CLICKED))
            PreviewFont(d);
        if (LOWORD(wp) == IDC_FSIZE && HIWORD(wp) == CBN_SELCHANGE) {     // the box shows the new size only after this message
            int i = (int)SendMessage((HWND)lp, CB_GETCURSEL, 0, 0);
            wchar_t b[32] = L"";
            if (i >= 0) SendMessageW((HWND)lp, CB_GETLBTEXT, i, (LPARAM)b);
            SetDlgItemTextW(d, IDC_FSIZE, b);
            PreviewFont(d);
        }
        if (LOWORD(wp) == IDCANCEL) EndDialog(d, 0);
        if (LOWORD(wp) == IDOK) {
            wchar_t b[32];
            int t;
            GetDlgItemTextW(d, IDC_FSIZE, b, 32);
            if (!ParsePoints(b, &t)) {
                MessageBoxW(d, L"Type a font size from 1 to 1638.", APP_NAME, MB_OK | MB_ICONINFORMATION);
                SetFocus(GetDlgItem(d, IDC_FSIZE));
                return TRUE;
            }
            int i = (int)SendDlgItemMessageW(d, IDC_FACE, CB_GETCURSEL, 0, 0);
            if (i >= 0) {
                std::vector<wchar_t> n(SendDlgItemMessageW(d, IDC_FACE, CB_GETLBTEXTLEN, i, 0) + 1);
                SendDlgItemMessageW(d, IDC_FACE, CB_GETLBTEXT, i, (LPARAM)n.data());
                lstrcpynW(v.face, n.data(), LF_FACESIZE);
            }
            v.twips = t;
            v.bold = IsDlgButtonChecked(d, IDC_BOLD) != 0;
            v.italic = IsDlgButtonChecked(d, IDC_ITALIC) != 0;
            i = (int)SendDlgItemMessageW(d, IDC_SPACING, CB_GETCURSEL, 0, 0);
            if (i >= 0) v.spacing = kSpacing[i];
            SettingsSaveDefaults();
            EndDialog(d, 1);
        }
        return TRUE;
    }
    return FALSE;
}
void DefaultsDialog() {
    SettingsLoadDefaults();
    if (DialogBoxParamW(gInst, MAKEINTRESOURCEW(IDD_DEFAULTS), gFrame, DefaultsProc, 0) != 1) return;
    // An empty, untouched document takes the new settings straight away.
    if (DocPath().empty() && !Ed(EM_GETMODIFY) && !GetWindowTextLengthW(gEdit)) DocBlank();
    RibbonRefresh(false);
    Message((L"Saved. New files will start in " + DefaultsText() + L".").c_str());
}

// ---------------------------------------------------------------- find and replace
static FINDREPLACEW sFr;
static wchar_t sFindText[256], sReplaceText[256];
static LONG FindIn(LONG from, LONG to, DWORD flags, CHARRANGE* hit) {
    FINDTEXTEXW f = {};
    f.chrg = {from, to};
    f.lpstrText = sFindText;
    LONG r = (LONG)Ed(EM_FINDTEXTEXW, flags & (FR_DOWN | FR_MATCHCASE | FR_WHOLEWORD), (LPARAM)&f);
    *hit = f.chrgText;
    return r;
}
static bool FindNext(DWORD flags) {
    if (!sFindText[0]) return false;
    CHARRANGE s, hit;
    Ed(EM_EXGETSEL, 0, (LPARAM)&s);
    bool down = flags & FR_DOWN;
    LONG r = down ? FindIn(s.cpMax, -1, flags, &hit) : FindIn(s.cpMin, 0, flags, &hit);
    if (r < 0) {
        r = down ? FindIn(0, -1, flags, &hit) : FindIn(GetWindowTextLengthW(gEdit), 0, flags, &hit);
        if (r >= 0) Message(down ? L"Reached the end, so the search went on from the top" : L"Reached the top, so the search went on from the end");
    }
    if (r < 0) {
        MessageBoxW(sFind ? sFind : gFrame, (std::wstring(L"Can't find \u201C") + sFindText + L"\u201D").c_str(), APP_NAME, MB_OK | MB_ICONINFORMATION);
        return false;
    }
    Ed(EM_EXSETSEL, 0, (LPARAM)&hit);
    Ed(EM_SCROLLCARET);
    return true;
}
static void ReplaceOne(DWORD flags) {
    CHARRANGE s, hit;
    Ed(EM_EXGETSEL, 0, (LPARAM)&s);
    if (s.cpMin != s.cpMax && FindIn(s.cpMin, s.cpMax, flags | FR_DOWN, &hit) >= 0 && hit.cpMin == s.cpMin && hit.cpMax == s.cpMax)
        Ed(EM_REPLACESEL, TRUE, (LPARAM)sReplaceText);
    FindNext(flags | FR_DOWN);
}
static int ReplaceAll(DWORD flags) {
    if (!sFindText[0]) return 0;
    HCURSOR old = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    SendMessage(gEdit, WM_SETREDRAW, FALSE, 0);
    Ed(EM_SETEVENTMASK, 0, 0);
    int n = 0;
    LONG at = 0;
    CHARRANGE hit;
    while (FindIn(at, -1, flags | FR_DOWN, &hit) >= 0 && hit.cpMax > hit.cpMin) {
        Ed(EM_EXSETSEL, 0, (LPARAM)&hit);
        Ed(EM_REPLACESEL, TRUE, (LPARAM)sReplaceText);
        CHARRANGE s;
        Ed(EM_EXGETSEL, 0, (LPARAM)&s);
        at = s.cpMax;
        n++;
    }
    Ed(EM_SETEVENTMASK, 0, EDIT_EVENTS);
    SendMessage(gEdit, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(gEdit, nullptr, TRUE);
    SetCursor(old);
    FmtRead();
    return n;
}
static void OpenFind(bool replace) {
    typedef HWND(WINAPI * Fn)(LPFINDREPLACEW);
    if (sFind) DestroyWindow(sFind);
    CHARRANGE s;
    Ed(EM_EXGETSEL, 0, (LPARAM)&s);
    if (s.cpMax > s.cpMin && s.cpMax - s.cpMin < 200) {
        wchar_t b[256] = L"";
        Ed(EM_GETSELTEXT, 0, (LPARAM)b);
        if (!wcspbrk(b, L"\r\n\v")) lstrcpynW(sFindText, b, 256);
    }
    DWORD keep = sFr.lStructSize ? sFr.Flags & (FR_DOWN | FR_MATCHCASE | FR_WHOLEWORD) : (DWORD)FR_DOWN;
    ZeroMemory(&sFr, sizeof sFr);
    sFr.lStructSize = sizeof sFr;
    sFr.hwndOwner = gFrame;
    sFr.Flags = replace ? keep | FR_DOWN : keep;
    sFr.lpstrFindWhat = sFindText;
    sFr.wFindWhatLen = 256;
    sFr.lpstrReplaceWith = sReplaceText;
    sFr.wReplaceWithLen = 256;
    Fn fn = (Fn)ComDlg(replace ? "ReplaceTextW" : "FindTextW");
    sFind = fn ? fn(&sFr) : nullptr;
}
static void OnFind(const FINDREPLACEW* f) {
    if (f->Flags & FR_DIALOGTERM) { sFind = nullptr; SetFocus(gEdit); return; }
    if (f->Flags & FR_FINDNEXT) FindNext(f->Flags);
    else if (f->Flags & FR_REPLACE) ReplaceOne(f->Flags);
    else if (f->Flags & FR_REPLACEALL) {
        int n = ReplaceAll(f->Flags);
        wchar_t b[64];
        wsprintfW(b, n == 1 ? L"Replaced %d time" : L"Replaced %d times", n);
        MessageBoxW(sFind ? sFind : gFrame, b, APP_NAME, MB_OK | MB_ICONINFORMATION);
    }
}

// ---------------------------------------------------------------- menus
static int MenuUnder(HMENU m, int id) {
    RECT r;
    POINT p;
    GetCursorPos(&p);
    if (RibbonItemRect(id, &r)) p = {r.left, r.bottom};
    int c = TrackPopupMenu(m, TPM_RETURNCMD, p.x, p.y, 0, gFrame, nullptr);
    DestroyMenu(m);
    return c;
}
static void FileMenu() {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, 0, ID_NEW, L"&New\tCtrl+N");
    AppendMenuW(m, 0, ID_OPEN, L"&Open...\tCtrl+O");
    AppendMenuW(m, 0, ID_SAVE, L"&Save\tCtrl+S");
    AppendMenuW(m, 0, ID_SAVEAS, L"Save &as...\tF12");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, 0, ID_PRINT, L"&Print...\tCtrl+P");
    AppendMenuW(m, 0, ID_PAGESETUP, L"Pa&ge setup...");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, 0, ID_EDITDEF, L"&Defaults for new files...");
    RecentRemove(L"");                      // reads the list
    if (!gSet.recent.empty()) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    for (size_t i = 0; i < gSet.recent.size(); i++) {
        std::wstring t = gSet.recent[i], e;
        if (t.size() > 64) t = t.substr(0, 20) + L"..." + t.substr(t.size() - 41);
        for (wchar_t c : t) { e += c; if (c == L'&') e += c; }
        AppendMenuW(m, 0, ID_RECENT0 + i, (L"&" + std::to_wstring(i + 1) + L"  " + e).c_str());
    }
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, 0, ID_ABOUT, L"A&bout " APP_NAME);
    AppendMenuW(m, 0, ID_EXIT, L"E&xit");
    if (int id = MenuUnder(m, ID_FILEMENU)) Cmd(id);
}
static void DateMenu() {
    static const wchar_t* const dates[] = {L"d MMMM yyyy", L"dddd, d MMMM yyyy", L"MMMM d, yyyy", L"dd/MM/yyyy", L"yyyy-MM-dd"};
    std::vector<std::wstring> v;
    wchar_t b[128];
    for (auto f : dates) if (GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, nullptr, f, b, 128, nullptr)) v.push_back(b);
    if (GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, nullptr, nullptr, b, 128)) v.push_back(b);
    HMENU m = CreatePopupMenu();
    for (size_t i = 0; i < v.size(); i++) {
        if (i == 5) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, 0, i + 1, v[i].c_str());
    }
    if (int i = MenuUnder(m, ID_DATETIME)) Ed(EM_REPLACESEL, TRUE, (LPARAM)v[i - 1].c_str());
}
static void TableButton() {
    int rows, cols;
    if (InTable()) { if (int id = MenuUnder(TableMenu(), ID_TABLE)) Cmd(id); }
    else if (PickTable(&rows, &cols)) TableInsert(rows, cols);
}
static void ListMenu() {
    static const wchar_t* const names[] = {L"None", L"\u2022   Bullets", L"1.  Numbers", L"a.  Small letters", L"A.  Capital letters",
                                           L"i.  Small Roman numerals", L"I.  Roman numerals"};
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < 7; i++) AppendMenuW(m, gFmt.bullet == i ? MF_CHECKED : 0, i + 1, names[i]);
    if (int i = MenuUnder(m, ID_BULLETS)) SetList(i - 1);
}
static void SpacingMenu() {
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < 4; i++) AppendMenuW(m, gFmt.spacing == kSpacing[i] ? MF_CHECKED : 0, i + 1, kSpacingText[i]);
    if (int i = MenuUnder(m, ID_SPACING)) SetSpacing(kSpacing[i - 1]);
}
static void ColorCmd(int id) {
    bool hl = id == ID_HILITE;
    DWORD col = hl ? gFmt.back : gFmt.color;
    int r = PickColor(id, hl, &col);
    if (!r) return;
    CHARFORMAT2W c = {};
    c.dwMask = hl ? CFM_BACKCOLOR : CFM_COLOR;
    if (r == 2) c.dwEffects = hl ? CFE_AUTOBACKCOLOR : CFE_AUTOCOLOR;
    else if (hl) c.crBackColor = col;
    else c.crTextColor = col;
    SetChar(c);
}

void Cmd(int id) {
    switch (id) {
    case ID_FILEMENU: FileMenu(); break;
    case ID_NEW: DocNew(); break;
    case ID_OPEN: DocOpen(); break;
    case ID_SAVE: DocSave(); break;
    case ID_SAVEAS: DocSaveAs(); break;
    case ID_PRINT: DocPrint(); break;
    case ID_PAGESETUP: DocPageSetup(); break;
    case ID_EXIT: PostMessage(gFrame, WM_CLOSE, 0, 0); return;
    case ID_ABOUT:
        MessageBoxW(gFrame, APP_NAME L" " APP_VERSION L"\n\nA small, fast rich text editor.\nOpens and saves .rtf and .txt files.", L"About " APP_NAME, MB_OK);
        break;
    case ID_UNDO: Ed(EM_UNDO); FmtRead(); break;
    case ID_REDO: Ed(EM_REDO); FmtRead(); break;
    case ID_CUT: Ed(WM_CUT); break;
    case ID_COPY: Ed(WM_COPY); break;
    case ID_PASTE: if (DocIsText()) Ed(EM_PASTESPECIAL, CF_UNICODETEXT); else { Ed(WM_PASTE); TablesRefit(true); } break;
    case ID_PASTETEXT: Ed(EM_PASTESPECIAL, CF_UNICODETEXT); break;
    case ID_SELECTALL: { CHARRANGE a = {0, -1}; Ed(EM_EXSETSEL, 0, (LPARAM)&a); break; }
    case ID_GROW: Ed(EM_SETFONTSIZE, 1); DocMarkFormatted(); FmtRead(); break;
    case ID_SHRINK: Ed(EM_SETFONTSIZE, (WPARAM)-1); DocMarkFormatted(); FmtRead(); break;
    case ID_BOLD: Effect(CFM_BOLD, CFE_BOLD, !gFmt.bold); break;
    case ID_ITALIC: Effect(CFM_ITALIC, CFE_ITALIC, !gFmt.italic); break;
    case ID_UNDERLINE: Effect(CFM_UNDERLINE, CFE_UNDERLINE, !gFmt.underline); break;
    case ID_STRIKE: Effect(CFM_STRIKEOUT, CFE_STRIKEOUT, !gFmt.strike); break;
    case ID_SUB: Effect(CFM_SUBSCRIPT, CFE_SUBSCRIPT, !gFmt.sub); break;
    case ID_SUP: Effect(CFM_SUPERSCRIPT, CFE_SUPERSCRIPT, !gFmt.sup); break;
    case ID_COLOR: case ID_HILITE: ColorCmd(id); break;
    case ID_OUTDENT: Indent(-720); break;
    case ID_INDENT: Indent(720); break;
    case ID_BULLETS: ListMenu(); break;
    case ID_SPACING: SpacingMenu(); break;
    case ID_LEFT: SetAlign(PFA_LEFT); break;
    case ID_CENTER: SetAlign(PFA_CENTER); break;
    case ID_RIGHT: SetAlign(PFA_RIGHT); break;
    case ID_JUSTIFY: SetAlign(PFA_JUSTIFY); break;
    case ID_NARROWER: SetWritingWidth((gSet.width - 1) / 50 * 50, true); break;
    case ID_WIDER: SetWritingWidth(gSet.width / 50 * 50 + 50, true); break;
    case ID_WNARROW: SetWritingWidth(550, true); break;
    case ID_WWIDE: SetWritingWidth(WIDTH_START, true); break;
    case ID_WFULL: SetWritingWidth(WIDTH_MAX, true); break;
    case ID_SAVEDEF: SaveCurrentAsDefault(); break;
    case ID_EDITDEF: DefaultsDialog(); break;
    case ID_PICTURE: DocInsertPicture(); break;
    case ID_DATETIME: DateMenu(); break;
    case ID_TABLE: TableButton(); break;
    case ID_TROWABOVE: case ID_TROWBELOW: case ID_TCOLLEFT: case ID_TCOLRIGHT: case ID_TWIDER: case ID_TNARROWER:
    case ID_TEQUAL: case ID_TDELROW: case ID_TDELCOL: case ID_TDELTABLE: TableCommand(id); break;
    case ID_FIND: OpenFind(false); return;
    case ID_REPLACE: OpenFind(true); return;
    case ID_FINDNEXT: if (sFindText[0]) FindNext(sFr.Flags | FR_DOWN); else OpenFind(false); return;
    case ID_ZOOMIN: SetZoom(sZoom / 10 * 10 + 10); break;
    case ID_ZOOMOUT: SetZoom((sZoom - 1) / 10 * 10); break;
    case ID_ZOOM100: SetZoom(100); break;
    case ID_SHOWRULER: gSet.ruler = !gSet.ruler; SettingsSaveView(); LayoutAll(); RibbonRefresh(false); break;
    case ID_SHOWSTATUS: gSet.status = !gSet.status; SettingsSaveView(); LayoutAll(); RibbonRefresh(false); break;
    default:
        if (id >= ID_RECENT0 && id < ID_RECENT0 + (int)gSet.recent.size()) {
            std::wstring p = gSet.recent[id - ID_RECENT0];
            if (DocMayClose()) DocLoad(p);
        }
    }
    if (GetActiveWindow() == gFrame) SetFocus(gEdit);
}

// ---------------------------------------------------------------- frame
static LRESULT CALLBACK FrameProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == sFindMsg && sFindMsg) { OnFind((FINDREPLACEW*)lp); return 0; }
    switch (m) {
    case WM_CREATE: {
        gFrame = w;
        DWORD ch = WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
        CreateWindowW(L"WidePadRibbon", nullptr, ch, 0, 0, 0, 0, w, nullptr, gInst, nullptr);
        gRuler = CreateWindowW(L"WidePadRuler", nullptr, ch, 0, 0, 0, 0, w, nullptr, gInst, nullptr);
        gWork = CreateWindowW(L"WidePadWork", nullptr, ch, 0, 0, 0, 0, w, nullptr, gInst, nullptr);
        gStatus = CreateWindowW(L"WidePadStatus", nullptr, ch, 0, 0, 0, 0, w, nullptr, gInst, nullptr);
        gClip = CreateWindowW(L"WidePadClip", nullptr, ch, 0, 0, 0, 0, gWork, nullptr, gInst, nullptr);
        gScroll = CreateWindowW(L"SCROLLBAR", nullptr, ch | SBS_VERT, 0, 0, 0, 0, gWork, nullptr, gInst, nullptr);
        gEdit = CreateWindowW(MSFTEDIT_CLASS, nullptr, WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL |
                              ES_WANTRETURN | ES_NOHIDESEL | ES_DISABLENOSCROLL, 0, 0, 100, 100, gClip, nullptr, gInst, nullptr);
        if (!gEdit) return -1;
        sEditProc = (WNDPROC)SetWindowLongPtrW(gEdit, GWLP_WNDPROC, (LONG_PTR)EditProc);
        DocInit();
        return 0;
    }
    case WM_APP: SetFocus(gEdit); return 0;
    case WM_APP + 1: LinkOpen(); return 0;
    case WM_TIMER:
        if (wp == 2 && !GetCapture()) { KillTimer(w, 2); TablesRefit(false); }     // not in the middle of a drag
        return 0;
    case WM_SIZE: if (wp != SIZE_MINIMIZED) LayoutAll(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SETFOCUS: SetFocus(gEdit); return 0;
    case WM_ACTIVATE: if (LOWORD(wp) != WA_INACTIVE && !HIWORD(wp)) SetFocus(gEdit); return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO*)lp)->ptMinTrackSize = {S(480), S(320)}; return 0;
    case WM_NOTIFY:
        if (((NMHDR*)lp)->hwndFrom == gEdit && ((NMHDR*)lp)->code == EN_SELCHANGE) FmtRead();
        if (((NMHDR*)lp)->hwndFrom == gEdit && ((NMHDR*)lp)->code == EN_LINK) LinkNotify((const ENLINK*)lp);
        return 0;
    case WM_COMMAND:
        if ((HWND)lp == gEdit && lp) { if (HIWORD(wp) == EN_CHANGE) FmtRead(); return 0; }
        if (!lp) Cmd(LOWORD(wp));
        return 0;
    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_KEYMENU && (lp == L'f' || lp == L'F')) { FileMenu(); return 0; }
        if ((wp & 0xFFF0) == SC_KEYMENU && !lp) return 0;     // Alt alone, as in Alt+Shift to switch keyboards
        break;
    case WM_QUERYENDSESSION: return DocMayClose();
    case WM_CLOSE:
        if (!DocMayClose()) return 0;
        SettingsSaveWindow(w);
        DestroyWindow(w);
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static void Register(const wchar_t* name, WNDPROC p, bool frame = false) {
    WNDCLASSEXW c = {sizeof c};
    c.style = frame ? 0 : CS_DBLCLKS;
    c.lpfnWndProc = p;
    c.hInstance = gInst;
    c.hCursor = LoadCursor(nullptr, IDC_ARROW);
    c.lpszClassName = name;
    if (frame) {
        c.hIcon = (HICON)LoadImageW(gInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
        c.hIconSm = (HICON)LoadImageW(gInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    }
    RegisterClassExW(&c);
}

static std::wstring FileArgument() {
    const wchar_t* p = GetCommandLineW();
    bool q = false;
    for (; *p && (q || (*p != L' ' && *p != L'\t')); p++) if (*p == L'"') q = !q;     // skip the program name
    while (*p == L' ' || *p == L'\t') p++;
    std::wstring a = p;
    if (!a.empty() && a[0] == L'"') a = a.substr(1, a.find(L'"', 1) == std::wstring::npos ? std::wstring::npos : a.find(L'"', 1) - 1);
    while (!a.empty() && a.back() == L' ') a.pop_back();
    return a;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int show) {
    gInst = inst;
    if (FAILED(OleInitialize(nullptr))) return 1;
    if (!LoadLibraryExW(L"Msftedit.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        MessageBoxW(nullptr, L"Msftedit.dll, a part of Windows, couldn't be loaded.", APP_NAME, MB_ICONERROR);
        return 1;
    }
    HDC dc = GetDC(nullptr);
    gDpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(nullptr, dc);
    NONCLIENTMETRICSW nm = {sizeof nm};
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof nm, &nm, 0);
    gUiFont = CreateFontIndirectW(&nm.lfMessageFont);
    SettingsLoad();
    sFindMsg = RegisterWindowMessageW(FINDMSGSTRINGW);
    Register(L"WidePadFrame", FrameProc, true);
    Register(L"WidePadRuler", RulerProc);
    Register(L"WidePadWork", WorkProc);
    Register(L"WidePadClip", ClipProc);
    Register(L"WidePadStatus", StatusProc);
    RibbonRegister();
    if (!CreateWindowExW(0, L"WidePadFrame", L"Document - " APP_NAME, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                         S(1160), S(760), nullptr, nullptr, inst, nullptr)) {
        MessageBoxW(nullptr, L"The window couldn't be created.", APP_NAME, MB_ICONERROR);
        return 1;
    }
    DocBlank();
    ShowWindow(gFrame, SettingsWindowShow(gFrame, show));
    UpdateWindow(gFrame);
    std::wstring file = FileArgument();
#ifdef SELFTEST
    if (file.compare(0, 10, L"--selftest") == 0) return RunSelfTest();
#endif
    if (!file.empty()) DocLoad(file);

    HACCEL keys = LoadAcceleratorsW(inst, MAKEINTRESOURCEW(IDA_MAIN));
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (sFind && IsDialogMessageW(sFind, &m)) continue;
        if (RibbonKey(&m)) continue;
        // While typing in a font box, Ctrl+C and friends belong to that box.
        bool mine = !RibbonHasFocus() || (m.message == WM_KEYDOWN && wcschr(L"NOSPFH", (wchar_t)m.wParam) && m.wParam);
        if (mine && TranslateAcceleratorW(gFrame, keys, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    OleUninitialize();
    return (int)m.wParam;
}
