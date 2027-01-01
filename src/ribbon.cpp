// The toolbar at the top: tabs, groups and buttons, drawn directly with GDI.
#include "app.h"
#include <set>

enum Icon {     // same order as tools/make_icons.py
    IC_NONE = -1,
    IC_CUT, IC_COPY, IC_GROW, IC_SHRINK, IC_BOLD, IC_ITALIC, IC_UNDERLINE, IC_STRIKE, IC_SUB, IC_SUP, IC_COLOR,
    IC_HILITE, IC_OUTDENT, IC_INDENT, IC_BULLETS, IC_SPACING, IC_LEFT, IC_CENTER, IC_RIGHT, IC_JUSTIFY, IC_FIND,
    IC_REPLACE, IC_SELALL, IC_SAVE, IC_UNDO, IC_REDO, IC_NARROWER, IC_WIDER, IC_SAVEDEF, IC_EDITDEF, IC_SMALLCOUNT,
    IL_PASTE = 0, IL_PICTURE, IL_DATETIME, IL_ZOOMIN, IL_ZOOMOUT, IL_ZOOM100, IL_TABLE, IL_LARGECOUNT
};
enum Kind { ICON, ICONTEXT, LARGE, BUTTON, CHECK, SLIDER, LABEL, COMBO };

struct Item {
    int id; Kind kind; int x, y, w, h; int icon; const wchar_t* text; const wchar_t* tip; bool drop;
};
struct Group { const wchar_t* name; int w; const Item* items; int n; };

static const Item gClipboard[] = {
    {ID_PASTE, LARGE, 4, 3, 48, 68, IL_PASTE, L"Paste", L"Paste (Ctrl+V)", false},
    {ID_CUT, ICONTEXT, 55, 8, 60, 24, IC_CUT, L"Cut", L"Cut (Ctrl+X)", false},
    {ID_COPY, ICONTEXT, 55, 36, 60, 24, IC_COPY, L"Copy", L"Copy (Ctrl+C)", false},
};
static const Item gFont[] = {
    {ID_FACE, COMBO, 6, 8, 138, 24, IC_NONE, L"", L"Font", false},
    {ID_SIZE, COMBO, 147, 8, 54, 24, IC_NONE, L"", L"Font size", false},
    {ID_GROW, ICON, 205, 7, 26, 26, IC_GROW, L"Larger text", L"Larger text (Ctrl+Shift+.)", false},
    {ID_SHRINK, ICON, 232, 7, 26, 26, IC_SHRINK, L"Smaller text", L"Smaller text (Ctrl+Shift+,)", false},
    {ID_BOLD, ICON, 5, 38, 26, 26, IC_BOLD, L"Bold", L"Bold (Ctrl+B)", false},
    {ID_ITALIC, ICON, 32, 38, 26, 26, IC_ITALIC, L"Italic", L"Italic (Ctrl+I)", false},
    {ID_UNDERLINE, ICON, 59, 38, 26, 26, IC_UNDERLINE, L"Underline", L"Underline (Ctrl+U)", false},
    {ID_STRIKE, ICON, 86, 38, 26, 26, IC_STRIKE, L"Strikethrough", L"Strikethrough", false},
    {ID_SUB, ICON, 113, 38, 26, 26, IC_SUB, L"Subscript", L"Subscript", false},
    {ID_SUP, ICON, 140, 38, 26, 26, IC_SUP, L"Superscript", L"Superscript", false},
    {ID_COLOR, ICON, 172, 38, 40, 26, IC_COLOR, L"Text colour", L"Text colour", true},
    {ID_HILITE, ICON, 214, 38, 40, 26, IC_HILITE, L"Highlight", L"Highlight colour", true},
};
static const Item gPara[] = {
    {ID_OUTDENT, ICON, 6, 7, 26, 26, IC_OUTDENT, L"Decrease indent", L"Decrease indent", false},
    {ID_INDENT, ICON, 33, 7, 26, 26, IC_INDENT, L"Increase indent", L"Increase indent", false},
    {ID_BULLETS, ICON, 61, 7, 40, 26, IC_BULLETS, L"List", L"Bullets and numbering", true},
    {ID_SPACING, ICON, 102, 7, 40, 26, IC_SPACING, L"Line spacing", L"Line spacing", true},
    {ID_LEFT, ICON, 6, 38, 26, 26, IC_LEFT, L"Align left", L"Align left (Ctrl+L)", false},
    {ID_CENTER, ICON, 33, 38, 26, 26, IC_CENTER, L"Centre", L"Centre (Ctrl+E)", false},
    {ID_RIGHT, ICON, 60, 38, 26, 26, IC_RIGHT, L"Align right", L"Align right (Ctrl+R)", false},
    {ID_JUSTIFY, ICON, 87, 38, 26, 26, IC_JUSTIFY, L"Justify", L"Justify (Ctrl+J)", false},
};
static const Item gWidth[] = {
    {ID_NARROWER, ICON, 5, 7, 26, 26, IC_NARROWER, L"Less room to write", L"Less room to write", false},
    {ID_WIDTHSLIDER, SLIDER, 33, 7, 116, 26, IC_NONE, L"", L"Drag to set how wide the writing area is", false},
    {ID_WIDER, ICON, 151, 7, 26, 26, IC_WIDER, L"More room to write", L"More room to write", false},
    {ID_WIDTHTEXT, LABEL, 179, 7, 40, 26, IC_NONE, L"", nullptr, false},
    {ID_WNARROW, BUTTON, 6, 39, 66, 24, IC_NONE, L"Narrow", L"A narrow column in the middle", false},
    {ID_WWIDE, BUTTON, 75, 39, 66, 24, IC_NONE, L"Wide", L"Most of the window", false},
    {ID_WFULL, BUTTON, 144, 39, 72, 24, IC_NONE, L"Full width", L"Use the whole window for writing", false},
};
static const Item gDefs[] = {
    {ID_SAVEDEF, ICONTEXT, 5, 4, 172, 23, IC_SAVEDEF, L"Save current as default", L"New files will start with the font, size and spacing you are using now", false},
    {ID_EDITDEF, ICONTEXT, 5, 28, 172, 23, IC_EDITDEF, L"Change defaults...", L"Choose the font and size for new files", false},
    {ID_DEFTEXT, LABEL, 9, 52, 166, 19, IC_NONE, L"", nullptr, false},
};
static const Item gInsert[] = {
    {ID_PICTURE, LARGE, 4, 3, 52, 68, IL_PICTURE, L"Picture", L"Insert a picture", false},
    {ID_TABLE, LARGE, 57, 3, 52, 68, IL_TABLE, L"Table", L"Insert a table, or change the one you are in", true},
    {ID_DATETIME, LARGE, 110, 3, 56, 68, IL_DATETIME, L"Date", L"Insert the date or time", true},
};
static const Item gEditing[] = {
    {ID_FIND, ICONTEXT, 4, 4, 82, 22, IC_FIND, L"Find", L"Find (Ctrl+F)", false},
    {ID_REPLACE, ICONTEXT, 4, 27, 82, 22, IC_REPLACE, L"Replace", L"Replace (Ctrl+H)", false},
    {ID_SELECTALL, ICONTEXT, 4, 50, 82, 22, IC_SELALL, L"Select all", L"Select all (Ctrl+A)", false},
};
static const Item gZoom[] = {
    {ID_ZOOMIN, LARGE, 4, 3, 56, 68, IL_ZOOMIN, L"Zoom in", L"Zoom in", false},
    {ID_ZOOMOUT, LARGE, 61, 3, 60, 68, IL_ZOOMOUT, L"Zoom out", L"Zoom out", false},
    {ID_ZOOM100, LARGE, 122, 3, 52, 68, IL_ZOOM100, L"100%", L"Back to normal size", false},
};
static const Item gShow[] = {
    {ID_SHOWRULER, CHECK, 8, 8, 96, 24, IC_NONE, L"Ruler", nullptr, false},
    {ID_SHOWSTATUS, CHECK, 8, 34, 96, 24, IC_NONE, L"Status bar", nullptr, false},
};
#define G(name, w, a) {name, w, a, (int)(sizeof a / sizeof *a)}
static const Group gHome[] = {
    G(L"Clipboard", 119, gClipboard), G(L"Font", 263, gFont), G(L"Paragraph", 147, gPara), G(L"Writing width", 222, gWidth),
    G(L"Defaults for new files", 182, gDefs), G(L"Insert", 170, gInsert), G(L"Editing", 90, gEditing),
};
static const Group gView[] = {G(L"Zoom", 178, gZoom), G(L"Writing width", 222, gWidth), G(L"Show", 110, gShow)};

static const Item gTabItems[] = {   // the row of tabs, plus save / undo / redo
    {ID_FILEMENU, BUTTON, 0, 0, 58, 28, IC_NONE, L"File", nullptr, false},
    {1, BUTTON, 58, 0, 62, 28, IC_NONE, L"Home", nullptr, false},
    {2, BUTTON, 120, 0, 58, 28, IC_NONE, L"View", nullptr, false},
    {ID_SAVE, ICON, 190, 1, 26, 26, IC_SAVE, L"Save", L"Save (Ctrl+S)", false},
    {ID_UNDO, ICON, 217, 1, 26, 26, IC_UNDO, L"Undo", L"Undo (Ctrl+Z)", false},
    {ID_REDO, ICON, 244, 1, 26, 26, IC_REDO, L"Redo", L"Redo (Ctrl+Y)", false},
};
static const Item gMore = {ID_MORE, BUTTON, 0, 3, 20, 68, IC_NONE, L"\u00BB", L"More buttons", false};

const int TABS_H = 28, BODY_H = 94, LABEL_H = 19;
static const COLORREF C_BODY = RGB(245, 246, 247), C_LINE = RGB(218, 219, 220), C_BLUE = RGB(25, 104, 190),
    C_HOVER = RGB(229, 240, 251), C_HOVERLINE = RGB(152, 197, 240), C_ON = RGB(200, 223, 246), C_ONLINE = RGB(98, 162, 228),
    C_TEXT = RGB(38, 46, 56), C_SOFT = RGB(96, 104, 114);

static int sTab = 1;                // 1 = Home, 2 = View
static int sHot = 0, sDown = 0;
static HWND sFace, sSize, sTip;
static bool sFontsFilled, sTracking;
static std::wstring sTipText;

struct Placed { const Item* it; RECT rc; };
static std::vector<Placed> sPlaced;
struct GroupAt { const Group* g; int x; };
static std::vector<GroupAt> sGroups, sHidden;

int RibbonHeight() { return S(TABS_H + BODY_H); }

// ---------------------------------------------------------------- icons
static HBITMAP sSheet[2];
static int sCell[2];
static void LoadSheet(int large) {
    static const int scales[] = {100, 125, 150, 175, 200, 300};
    int want = MulDiv(gDpi, 100, 96), pick = 5;
    for (int i = 0; i < 6; i++) if (scales[i] >= want) { pick = i; break; }
    if (want < 125 && want > 100) pick = 0;
    int count = large ? (int)IL_LARGECOUNT : (int)IC_SMALLCOUNT;
    HRSRC r = FindResourceW(gInst, MAKEINTRESOURCEW((large ? IDB_LARGE : IDB_SMALL) + pick), RT_RCDATA);
    if (!r) return;
    int cell = (large ? 32 : 16) * scales[pick] / 100;
    if (SizeofResource(gInst, r) != (DWORD)(count * cell * cell * 4)) return;
    BITMAPINFO bi = {{sizeof(BITMAPINFOHEADER), count * cell, -cell, 1, 32, BI_RGB}};
    void* bits = nullptr;
    sSheet[large] = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!sSheet[large]) return;
    memcpy(bits, LockResource(LoadResource(gInst, r)), count * cell * cell * 4);
    sCell[large] = cell;
}
void DrawIcon(HDC dc, int icon, int x, int y, bool large, bool enabled) {
    if (icon < 0) return;
    if (!sSheet[large]) LoadSheet(large);
    if (!sSheet[large]) return;
    int cell = sCell[large], size = S(large ? 32 : 16);
    if (size - cell <= 2 && cell - size <= 2) size = cell;          // stay pixel sharp
    HDC mem = CreateCompatibleDC(dc);
    HGDIOBJ old = SelectObject(mem, sSheet[large]);
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)(enabled ? 255 : 90), AC_SRC_ALPHA};
    GdiAlphaBlend(dc, x, y, size, size, mem, icon * cell, 0, cell, cell, bf);
    SelectObject(mem, old);
    DeleteDC(mem);
}

static void Fill(HDC dc, const RECT& r, COLORREF c) {
    SetBkColor(dc, c);
    ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &r, nullptr, 0, nullptr);
}
static void Frame(HDC dc, const RECT& r, COLORREF line, COLORREF fill) {
    Fill(dc, r, line);
    RECT i = {r.left + 1, r.top + 1, r.right - 1, r.bottom - 1};
    Fill(dc, i, fill);
}
static void Text(HDC dc, const wchar_t* s, RECT r, COLORREF c, UINT f) {
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    DrawTextW(dc, s, -1, &r, f | DT_NOPREFIX | DT_SINGLELINE);
}
static void Arrow(HDC dc, int cx, int cy, COLORREF c) {
    int n = S(3) > 3 ? S(3) : 3;
    for (int i = 0; i < n; i++) {
        RECT r = {cx - (n - 1 - i), cy + i, cx + (n - i), cy + i + 1};
        Fill(dc, r, c);
    }
}
void DrawSlider(HDC dc, const RECT& r, double pos, bool hot) {
    int pad = S(6), cy = (r.top + r.bottom) / 2, x0 = r.left + pad, x1 = r.right - pad;
    int x = x0 + (int)((x1 - x0) * pos + .5);
    RECT a = {x0, cy - S(1), x, cy + S(1)}, b = {x, cy - S(1), x1, cy + S(1)};
    Fill(dc, b, RGB(190, 196, 203));
    Fill(dc, a, C_BLUE);
    RECT k = {x - S(4), cy - S(8), x + S(4), cy + S(8)};
    Fill(dc, k, hot ? RGB(16, 78, 148) : C_BLUE);
}

// ---------------------------------------------------------------- layout
static void Place(const Item& it, int ox, int oy) {
    RECT r = {ox + S(it.x), oy + S(it.y), ox + S(it.x + it.w), oy + S(it.y + it.h)};
    sPlaced.push_back({&it, r});
}
static void Layout() {
    sPlaced.clear(); sGroups.clear(); sHidden.clear();
    for (auto& t : gTabItems) Place(t, 0, 0);
    RECT rc;
    GetClientRect(gRibbon, &rc);
    const Group* g = sTab == 1 ? gHome : gView;
    int n = sTab == 1 ? sizeof gHome / sizeof *gHome : sizeof gView / sizeof *gView;
    int total = 0;
    for (int i = 0; i < n; i++) total += S(g[i].w) + 1;
    int room = total <= rc.right ? rc.right : rc.right - S(22), x = 0;
    for (int i = 0; i < n; i++) {
        if (!sHidden.empty() || x + S(g[i].w) > room) { sHidden.push_back({&g[i], 0}); continue; }
        sGroups.push_back({&g[i], x});
        for (int k = 0; k < g[i].n; k++) Place(g[i].items[k], x, S(TABS_H));
        x += S(g[i].w) + 1;
    }
    if (!sHidden.empty()) Place(gMore, x + S(1), S(TABS_H));
    bool face = false, size = false;
    for (auto& p : sPlaced) {
        if (p.it->kind != COMBO) continue;
        HWND c = p.it->id == ID_FACE ? sFace : sSize;
        (p.it->id == ID_FACE ? face : size) = true;
        SetWindowPos(c, nullptr, p.rc.left, p.rc.top, p.rc.right - p.rc.left, S(380), SWP_NOZORDER | SWP_NOACTIVATE);
    }
    ShowWindow(sFace, face ? SW_SHOWNA : SW_HIDE);
    ShowWindow(sSize, size ? SW_SHOWNA : SW_HIDE);
}

static bool Checked(int id) {
    switch (id) {
    case ID_BOLD: return gFmt.bold;
    case ID_ITALIC: return gFmt.italic;
    case ID_UNDERLINE: return gFmt.underline;
    case ID_STRIKE: return gFmt.strike;
    case ID_SUB: return gFmt.sub;
    case ID_SUP: return gFmt.sup;
    case ID_LEFT: return gFmt.align == PFA_LEFT;
    case ID_CENTER: return gFmt.align == PFA_CENTER;
    case ID_RIGHT: return gFmt.align == PFA_RIGHT;
    case ID_JUSTIFY: return gFmt.align == PFA_JUSTIFY;
    case ID_BULLETS: return gFmt.bullet > 0;
    case ID_WNARROW: return gSet.width == 550;
    case ID_WWIDE: return gSet.width == WIDTH_START;
    case ID_WFULL: return gSet.width == WIDTH_MAX;
    case ID_SHOWRULER: return gSet.ruler;
    case ID_SHOWSTATUS: return gSet.status;
    }
    return false;
}
static bool Enabled(int id) {
    switch (id) {
    case ID_CUT: case ID_COPY: return gFmt.canCut;
    case ID_UNDO: return gFmt.canUndo;
    case ID_REDO: return gFmt.canRedo;
    case ID_PICTURE: case ID_TABLE: return !DocIsText();
    case ID_NARROWER: return gSet.width > WIDTH_MIN;
    case ID_WIDER: return gSet.width < WIDTH_MAX;
    }
    return true;
}

// ---------------------------------------------------------------- painting
static void PaintItem(HDC dc, const Placed& p) {
    const Item& it = *p.it;
    RECT r = p.rc;
    bool on = Checked(it.id), en = Enabled(it.id), hot = sHot == it.id && en, down = sDown == it.id && hot;
    COLORREF ink = en ? C_TEXT : RGB(160, 166, 173);
    if (it.id == 1 || it.id == 2 || it.id == ID_FILEMENU) {
        if (it.id == ID_FILEMENU) {
            Fill(dc, r, hot ? RGB(18, 84, 158) : C_BLUE);
            Text(dc, it.text, r, RGB(255, 255, 255), DT_CENTER | DT_VCENTER);
        } else {
            if (sTab == it.id) {
                Fill(dc, r, C_LINE);
                RECT i = {r.left + 1, r.top + 1, r.right - 1, r.bottom};
                Fill(dc, i, C_BODY);
            }
            Text(dc, it.text, r, hot || sTab == it.id ? C_BLUE : C_TEXT, DT_CENTER | DT_VCENTER);
        }
        return;
    }
    if (it.kind == COMBO) return;
    if (it.kind == SLIDER) {
        DrawSlider(dc, r, (gSet.width - WIDTH_MIN) / (double)(WIDTH_MAX - WIDTH_MIN), sHot == it.id || sDown == it.id);
        return;
    }
    if (it.kind == LABEL) {
        if (it.id == ID_WIDTHTEXT) {
            wchar_t b[16];
            wsprintfW(b, L"%d%%", (gSet.width + 5) / 10);
            Text(dc, b, r, C_TEXT, DT_LEFT | DT_VCENTER);
        } else if (it.id == ID_DEFTEXT) {
            Text(dc, (L"Now: " + DefaultsText()).c_str(), r, C_SOFT, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        }
        return;
    }
    if (it.kind == CHECK) {
        int s = S(13), y = (r.top + r.bottom - s) / 2;
        RECT b = {r.left, y, r.left + s, y + s};
        Frame(dc, b, hot || on ? C_BLUE : RGB(130, 138, 147), on ? C_BLUE : RGB(255, 255, 255));
        if (on) {
            HPEN pen = CreatePen(PS_SOLID, S(2), RGB(255, 255, 255));
            HGDIOBJ op = SelectObject(dc, pen);
            MoveToEx(dc, b.left + S(3), y + S(6), nullptr);
            LineTo(dc, b.left + S(5), y + S(9));
            LineTo(dc, b.left + S(10), y + S(3));
            SelectObject(dc, op);
            DeleteObject(pen);
        }
        r.left += s + S(7);
        Text(dc, it.text, r, ink, DT_LEFT | DT_VCENTER);
        return;
    }
    if (on || down) Frame(dc, r, C_ONLINE, C_ON);
    else if (hot) Frame(dc, r, C_HOVERLINE, C_HOVER);
    else if (it.kind == BUTTON && it.id != ID_MORE) Frame(dc, r, RGB(200, 204, 209), RGB(255, 255, 255));
    if (it.kind == BUTTON) {
        Text(dc, it.text, r, ink, DT_CENTER | DT_VCENTER);
    } else if (it.kind == LARGE) {
        int s = S(32);
        DrawIcon(dc, it.icon, (r.left + r.right - s) / 2, r.top + S(4), true, en);
        RECT t = {r.left, r.top + S(40), r.right, r.top + S(56)};
        Text(dc, it.text, t, ink, DT_CENTER | DT_VCENTER);
        if (it.drop) Arrow(dc, (r.left + r.right) / 2, r.top + S(60), ink);
    } else {
        int s = S(16), y = (r.top + r.bottom - s) / 2;
        int x = it.kind == ICONTEXT ? r.left + S(4) : it.drop ? r.left + S(5) : (r.left + r.right - s) / 2;
        bool bar = it.id == ID_COLOR || it.id == ID_HILITE;
        DrawIcon(dc, it.icon, x, bar ? y - S(1) : y, false, en);
        if (bar) {
            RECT b = {x, y + s - S(3), x + s, y + s};
            DWORD c = it.id == ID_COLOR ? gFmt.color : gFmt.back;
            if (it.id == ID_HILITE && c == CLR_AUTO) Frame(dc, b, RGB(150, 156, 163), RGB(255, 255, 255));
            else Fill(dc, b, c == CLR_AUTO ? RGB(0, 0, 0) : (COLORREF)c);
        }
        if (it.drop) Arrow(dc, r.right - S(8), (r.top + r.bottom) / 2 - S(1), ink);
        if (it.kind == ICONTEXT) {
            r.left = x + s + S(6);
            Text(dc, it.text, r, ink, DT_LEFT | DT_VCENTER);
        }
    }
}

static void Paint(HWND w) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(w, &ps);
    RECT rc;
    GetClientRect(w, &rc);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right > 0 ? rc.right : 1, rc.bottom > 0 ? rc.bottom : 1);
    HGDIOBJ ob = SelectObject(mem, bmp), of = SelectObject(mem, gUiFont);
    RECT top = {0, 0, rc.right, S(TABS_H)}, body = {0, S(TABS_H), rc.right, rc.bottom};
    Fill(mem, top, RGB(255, 255, 255));
    Fill(mem, body, C_BODY);
    RECT l1 = {0, S(TABS_H) - 1, rc.right, S(TABS_H)}, l2 = {0, rc.bottom - 1, rc.right, rc.bottom};
    Fill(mem, l1, C_LINE);
    Fill(mem, l2, C_LINE);
    for (auto& g : sGroups) {
        int x = g.x + S(g.g->w);
        RECT sep = {x, S(TABS_H + 4), x + 1, rc.bottom - S(5)};
        Fill(mem, sep, C_LINE);
        RECT t = {g.x, rc.bottom - S(LABEL_H), x, rc.bottom - S(2)};
        Text(mem, g.g->name, t, C_SOFT, DT_CENTER | DT_VCENTER);
    }
    for (auto& p : sPlaced) PaintItem(mem, p);
    BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, ob);
    SelectObject(mem, of);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(w, &ps);
}

// ---------------------------------------------------------------- font boxes
static int CALLBACK AddFont(const LOGFONTW* lf, const TEXTMETRICW*, DWORD, LPARAM p) {
    if (lf->lfFaceName[0] != L'@') ((std::set<std::wstring>*)p)->insert(lf->lfFaceName);
    return 1;
}
bool FillFontCombo(HWND c) {
    std::set<std::wstring> names;
    LOGFONTW lf = {};
    lf.lfCharSet = DEFAULT_CHARSET;
    HDC dc = GetDC(nullptr);
    EnumFontFamiliesExW(dc, &lf, AddFont, (LPARAM)&names, 0);
    ReleaseDC(nullptr, dc);
    SendMessage(c, WM_SETREDRAW, FALSE, 0);
    for (auto& n : names) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)n.c_str());
    SendMessage(c, WM_SETREDRAW, TRUE, 0);
    return !names.empty();
}
void FillSizeCombo(HWND c) {
    static const int sizes[] = {8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 26, 28, 36, 48, 72};
    for (int s : sizes) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)PointText(s * 20).c_str());
}
bool ParsePoints(const wchar_t* s, int* twips) {
    while (*s == L' ') s++;
    int whole = 0, frac = 0, digits = 0;
    for (; *s >= L'0' && *s <= L'9' && digits < 5; s++, digits++) whole = whole * 10 + (*s - L'0');
    if (!digits) return false;
    if (*s == L'.' || *s == L',') {
        s++;
        if (*s >= L'0' && *s <= L'9') frac = *s++ - L'0';
        while (*s >= L'0' && *s <= L'9') s++;
    }
    while (*s == L' ') s++;
    if (*s) return false;
    int half = whole * 2 + (frac >= 8 ? 2 : frac >= 3 ? 1 : 0);     // Windows text uses half points
    if (half < 2 || half > 1638 * 2) return false;
    *twips = half * 10;
    return true;
}
static void EnsureFonts() {
    if (sFontsFilled) return;
    sFontsFilled = true;
    FillFontCombo(sFace);
    SetWindowTextW(sFace, gFmt.face);
}
static void ShowComboText() {
    wchar_t b[LF_FACESIZE];
    GetWindowTextW(sFace, b, LF_FACESIZE);
    if (wcscmp(b, gFmt.face)) SetWindowTextW(sFace, gFmt.face);
    std::wstring s = gFmt.twips ? PointText(gFmt.twips) : L"";
    GetWindowTextW(sSize, b, LF_FACESIZE);
    if (s != b) SetWindowTextW(sSize, s.c_str());
}
static void ApplyFace() {
    wchar_t b[LF_FACESIZE];
    GetWindowTextW(sFace, b, LF_FACESIZE);
    EnsureFonts();
    int i = (int)SendMessageW(sFace, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)b);
    if (i < 0 && b[0]) i = (int)SendMessageW(sFace, CB_FINDSTRING, (WPARAM)-1, (LPARAM)b);
    if (i < 0) { Message((std::wstring(L"There's no font called ") + b).c_str()); SetWindowTextW(sFace, gFmt.face); return; }
    std::vector<wchar_t> n(SendMessageW(sFace, CB_GETLBTEXTLEN, i, 0) + 1);
    SendMessageW(sFace, CB_GETLBTEXT, i, (LPARAM)n.data());
    SetFontFace(n.data());
}
static void ApplySize() {
    wchar_t b[32];
    int t;
    GetWindowTextW(sSize, b, 32);
    if (ParsePoints(b, &t)) SetFontTwips(t);
    else { Message(L"Font size must be a number from 1 to 1638"); ShowComboText(); }
}
bool RibbonHasFocus() {
    HWND f = GetFocus();
    return f && (IsChild(sFace, f) || IsChild(sSize, f) || f == sFace || f == sSize);
}
bool RibbonKey(MSG* m) {
    if (m->message != WM_KEYDOWN || !RibbonHasFocus()) return false;
    bool face = GetFocus() == sFace || IsChild(sFace, GetFocus());
    HWND c = face ? sFace : sSize;
    if (m->wParam == VK_RETURN || m->wParam == VK_TAB) {
        if (SendMessage(c, CB_GETDROPPEDSTATE, 0, 0) && m->wParam == VK_RETURN) return false;   // the list handles it
        face ? ApplyFace() : ApplySize();
        SetFocus(gEdit);
        return true;
    }
    if (m->wParam == VK_ESCAPE && !SendMessage(c, CB_GETDROPPEDSTATE, 0, 0)) {
        ShowComboText();
        SetFocus(gEdit);
        return true;
    }
    return false;
}

void RibbonRefresh(bool layout) {
    if (layout) Layout();
    if (!RibbonHasFocus()) ShowComboText();
    InvalidateRect(gRibbon, nullptr, FALSE);
}
bool RibbonItemRect(int id, RECT* r) {
    for (auto& p : sPlaced)
        if (p.it->id == id) {
            *r = p.rc;
            MapWindowPoints(gRibbon, nullptr, (POINT*)r, 2);
            return true;
        }
    return false;
}

// ---------------------------------------------------------------- mouse
static const Item* HitTest(POINT pt) {
    for (auto& p : sPlaced)
        if (p.it->kind != LABEL && p.it->kind != COMBO && PtInRect(&p.rc, pt)) return p.it;
    return nullptr;
}
static void ShowTip(const Item* it) {
    if (!sTip) {
        // user32 only knows the tooltip class once comctl32 is in memory
        LoadLibraryW(L"comctl32.dll");
        sTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX, 0, 0, 0, 0, gRibbon, nullptr, gInst, nullptr);
        if (!sTip) return;
        TOOLINFOW t = {};
        t.cbSize = TTTOOLINFOW_V1_SIZE;
        t.uFlags = TTF_SUBCLASS;
        t.hwnd = gRibbon;
        t.uId = 1;
        t.lpszText = (LPWSTR)L"";
        SendMessageW(sTip, TTM_ADDTOOLW, 0, (LPARAM)&t);
        SendMessageW(sTip, TTM_SETMAXTIPWIDTH, 0, S(260));
    }
    TOOLINFOW t = {};
    t.cbSize = TTTOOLINFOW_V1_SIZE;
    t.hwnd = gRibbon;
    t.uId = 1;
    sTipText = it && it->tip ? it->tip : L"";
    t.lpszText = &sTipText[0];
    SendMessageW(sTip, TTM_POP, 0, 0);
    SendMessageW(sTip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&t);
    if (it) for (auto& p : sPlaced) if (p.it == it) t.rect = p.rc;
    SendMessageW(sTip, TTM_NEWTOOLRECTW, 0, (LPARAM)&t);
}
static void SliderTo(int x, bool final) {
    for (auto& p : sPlaced)
        if (p.it->id == ID_WIDTHSLIDER) {
            int x0 = p.rc.left + S(6), x1 = p.rc.right - S(6);
            int v = WIDTH_MIN + MulDiv(x - x0, WIDTH_MAX - WIDTH_MIN, x1 - x0);
            SetWritingWidth((v + 5) / 10 * 10, final);
        }
}
static void MoreMenu() {
    HMENU m = CreatePopupMenu();
    for (auto& g : sHidden) {
        if (GetMenuItemCount(m)) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        for (int i = 0; i < g.g->n; i++) {
            const Item& it = g.g->items[i];
            if (it.kind == LABEL || it.kind == SLIDER || it.kind == COMBO) continue;
            AppendMenuW(m, MF_STRING | (Checked(it.id) ? MF_CHECKED : 0) | (Enabled(it.id) ? 0 : MF_GRAYED), it.id, it.text);
        }
    }
    RECT r;
    RibbonItemRect(ID_MORE, &r);
    int id = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTALIGN, r.right, r.bottom, 0, gFrame, nullptr);
    DestroyMenu(m);
    if (id) Cmd(id);
}

static LRESULT CALLBACK RibbonProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_CREATE: {
        gRibbon = w;
        DWORD st = WS_CHILD | WS_CLIPSIBLINGS | WS_VSCROLL | CBS_DROPDOWN | CBS_AUTOHSCROLL | CBS_HASSTRINGS;
        sFace = CreateWindowW(L"COMBOBOX", L"", st | CBS_SORT, 0, 0, 10, 10, w, (HMENU)ID_FACE, gInst, nullptr);
        sSize = CreateWindowW(L"COMBOBOX", L"", st, 0, 0, 10, 10, w, (HMENU)ID_SIZE, gInst, nullptr);
        SendMessage(sFace, WM_SETFONT, (WPARAM)gUiFont, 0);
        SendMessage(sSize, WM_SETFONT, (WPARAM)gUiFont, 0);
        SendMessage(sFace, CB_SETDROPPEDWIDTH, S(240), 0);
        FillSizeCombo(sSize);
        return 0;
    }
    case WM_SIZE: Layout(); InvalidateRect(w, nullptr, FALSE); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: Paint(w); return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == ID_FACE || LOWORD(wp) == ID_SIZE) {
            bool face = LOWORD(wp) == ID_FACE;
            if (HIWORD(wp) == CBN_DROPDOWN && face) EnsureFonts();
            if (HIWORD(wp) == CBN_SELENDOK) {
                HWND c = (HWND)lp;
                int i = (int)SendMessage(c, CB_GETCURSEL, 0, 0);
                if (i >= 0) {
                    std::vector<wchar_t> b(SendMessageW(c, CB_GETLBTEXTLEN, i, 0) + 1);
                    SendMessageW(c, CB_GETLBTEXT, i, (LPARAM)b.data());
                    int t;
                    if (face) SetFontFace(b.data());
                    else if (ParsePoints(b.data(), &t)) SetFontTwips(t);
                    PostMessage(gFrame, WM_APP, 0, 0);          // back to the text once the list has closed
                }
            }
            if (HIWORD(wp) == CBN_KILLFOCUS) ShowComboText();
        }
        return 0;
    case WM_MOUSEMOVE: {
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (sDown == ID_WIDTHSLIDER) { SliderTo(pt.x, false); return 0; }
        if (!sTracking) {
            TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, w, 0};
            TrackMouseEvent(&t);
            sTracking = true;
        }
        const Item* it = HitTest(pt);
        int hot = it ? it->id : 0;
        if (hot != sHot) { sHot = hot; ShowTip(it); InvalidateRect(w, nullptr, FALSE); }
        return 0;
    }
    case WM_MOUSELEAVE: sTracking = false; if (sHot) { sHot = 0; InvalidateRect(w, nullptr, FALSE); } return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        const Item* it = HitTest(pt);
        if (!it || !Enabled(it->id)) { if (RibbonHasFocus()) SetFocus(gEdit); return 0; }
        sHot = it->id;
        if (it->id == 1 || it->id == 2) { sTab = it->id; RibbonRefresh(true); return 0; }
        if (it->drop || it->id == ID_FILEMENU || it->id == ID_MORE) {   // menus open on press
            sDown = it->id;
            InvalidateRect(w, nullptr, FALSE);
            UpdateWindow(w);
            if (sTip) ShowTip(nullptr);                 // no tip on top of the menu
            if (it->id == ID_MORE) MoreMenu(); else Cmd(it->id);
            sDown = sHot = 0;
            InvalidateRect(w, nullptr, FALSE);
            return 0;
        }
        sDown = it->id;
        SetCapture(w);
        if (it->id == ID_WIDTHSLIDER) SliderTo(pt.x, false);
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONUP: {
        if (!sDown) return 0;
        int id = sDown;
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        const Item* it = HitTest(pt);
        sDown = 0;
        ReleaseCapture();
        if (id == ID_WIDTHSLIDER) { SliderTo(pt.x, true); SetFocus(gEdit); }
        else if (it && it->id == id) Cmd(id);
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (sDown == ID_WIDTHSLIDER) SetWritingWidth(gSet.width, true);
        if ((HWND)lp != w && sDown) { sDown = 0; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

void RibbonRegister() {
    WNDCLASSW c = {};
    c.style = CS_DBLCLKS;
    c.lpfnWndProc = RibbonProc;
    c.hInstance = gInst;
    c.hCursor = LoadCursor(nullptr, IDC_ARROW);
    c.lpszClassName = L"WidePadRibbon";
    RegisterClassW(&c);
}

// ---------------------------------------------------------------- colour picker
// COLORREF order: blue, green, red
static const COLORREF kColors[32] = {
    0x000000, 0x404040, 0x7F7F7F, 0xA6A6A6, 0xBFBFBF, 0xD9D9D9, 0xF2F2F2, 0xFFFFFF,
    0x0000C0, 0x0000FF, 0x0080FF, 0x00C0FF, 0x00E6FF, 0x50D092, 0x50B000, 0xA0B000,
    0xF0B000, 0xC07000, 0xCC3300, 0x602000, 0xA03070, 0xC800A0, 0x8A21E0, 0x13458B,
    0x000080, 0x0040A0, 0x006080, 0x28624F, 0x2B5500, 0x665A00, 0x64381F, 0x6F1F4B,
};
static const COLORREF kMarks[16] = {
    0x00FFFF, 0x00FF00, 0xFFFF00, 0xFF00FF, 0x99FFFF, 0xCCFFCC, 0xFFFFCC, 0xFFCCFF,
    0x66CCFF, 0x99CCFF, 0xCCCCFF, 0xFFCC99, 0xD9D9D9, 0xBFBFBF, 0x0000FF, 0xFF0000,
};
enum PickKind { PICK_TEXT, PICK_MARK, PICK_TABLE };
struct Picker { PickKind kind; int hot, result; bool done; };   // result: index, -1 cancel, -2 automatic, -3 more
static const int TCOLS = 10, TROWS = 8;                         // size of the grid for a new table
static Picker* sPick;
static int PickCount() { return sPick->kind == PICK_TABLE ? TCOLS * TROWS : sPick->kind == PICK_MARK ? 16 : 32; }
static RECT PickRect(int i) {
    int n = sPick->kind == PICK_TABLE ? TCOLS : 8, c = S(22), pad = S(6), row = S(26), rows = PickCount() / n;
    if (i == -2) return RECT{pad, pad, pad + n * c, pad + row};
    if (i == -3) return RECT{pad, pad + row + S(4) + rows * c + S(4), pad + n * c, pad + 2 * row + S(8) + rows * c};
    int x = pad + i % n * c, y = pad + row + S(4) + i / n * c;
    return RECT{x, y, x + c, y + c};
}
static int PickHit(POINT p) {
    for (int i = -3; i < PickCount(); i++) {
        if (i == -1 || (i < 0 && sPick->kind == PICK_TABLE)) continue;
        RECT r = PickRect(i);
        if (PtInRect(&r, p)) return i;
    }
    return -1;
}
static LRESULT CALLBACK PickProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    if (!sPick) return DefWindowProcW(w, m, wp, lp);
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        SelectObject(dc, gUiFont);
        RECT rc;
        GetClientRect(w, &rc);
        Frame(dc, rc, RGB(170, 176, 183), RGB(255, 255, 255));
        if (sPick->kind == PICK_TABLE) {
            int hr = sPick->hot < 0 ? -1 : sPick->hot / TCOLS, hc = sPick->hot < 0 ? -1 : sPick->hot % TCOLS;
            wchar_t b[64] = L"Insert table";
            if (hr >= 0) wsprintfW(b, L"%d %s, %d %s", hr + 1, hr ? L"rows" : L"row", hc + 1, hc ? L"columns" : L"column");
            Text(dc, b, PickRect(-2), C_TEXT, DT_CENTER | DT_VCENTER);
            for (int i = 0; i < PickCount(); i++) {
                RECT r = PickRect(i);
                InflateRect(&r, -S(2), -S(2));
                bool in = i / TCOLS <= hr && i % TCOLS <= hc;
                Frame(dc, r, in ? C_ONLINE : RGB(176, 182, 189), in ? C_ON : RGB(255, 255, 255));
            }
            EndPaint(w, &ps);
            return 0;
        }
        for (int i = -3; i < PickCount(); i++) {
            if (i == -1) continue;
            RECT r = PickRect(i);
            if (sPick->hot == i) Frame(dc, r, C_ONLINE, C_HOVER);
            if (i < 0) {
                r.left += S(6);
                Text(dc, i == -3 ? L"More colours..." : sPick->kind == PICK_MARK ? L"No highlight" : L"Automatic", r, C_TEXT, DT_LEFT | DT_VCENTER);
            } else {
                InflateRect(&r, -S(3), -S(3));
                Frame(dc, r, RGB(150, 156, 163), sPick->kind == PICK_MARK ? kMarks[i] : kColors[i]);
            }
        }
        EndPaint(w, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        int h = PickHit(pt);
        if (h != sPick->hot) { sPick->hot = h; InvalidateRect(w, nullptr, FALSE); }
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: {
        RECT rc;
        GetClientRect(w, &rc);
        if (!PtInRect(&rc, pt)) sPick->done = true;
        return 0;
    }
    case WM_LBUTTONUP: {
        int h = PickHit(pt);
        if (h != -1) { sPick->result = h; sPick->done = true; }
        return 0;
    }
    case WM_CAPTURECHANGED: sPick->done = true; return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    }
    return DefWindowProcW(w, m, wp, lp);
}
static int RunPicker(int id, PickKind kind) {
    static bool reg;
    if (!reg) {
        WNDCLASSW c = {};
        c.style = CS_DROPSHADOW;
        c.lpfnWndProc = PickProc;
        c.hInstance = gInst;
        c.hCursor = LoadCursor(nullptr, IDC_ARROW);
        c.lpszClassName = L"WidePadColors";
        reg = RegisterClassW(&c) != 0;
    }
    Picker pk = {kind, -1, -1, false};
    sPick = &pk;
    RECT at = {}, last = PickRect(kind == PICK_TABLE ? PickCount() - 1 : -3);
    if (!RibbonItemRect(id, &at)) { POINT p; GetCursorPos(&p); at = {p.x, p.y, p.x, p.y}; }
    HWND w = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"WidePadColors", nullptr, WS_POPUP,
                             at.left, at.bottom, last.right + S(6), last.bottom + S(6), gFrame, nullptr, gInst, nullptr);
    ShowWindow(w, SW_SHOWNOACTIVATE);
    SetCapture(w);
    MSG m;
    while (!pk.done && GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN || m.message == WM_SYSKEYDOWN) { pk.done = true; if (m.wParam == VK_ESCAPE) break; }
        DispatchMessageW(&m);
        if (GetForegroundWindow() != gFrame) pk.done = true;
    }
    if (m.message == WM_QUIT) PostQuitMessage((int)m.wParam);
    sPick = nullptr;
    if (GetCapture() == w) ReleaseCapture();
    DestroyWindow(w);
    return pk.result;
}
bool PickTable(int* rows, int* cols) {
    int i = RunPicker(ID_TABLE, PICK_TABLE);
    if (i < 0) return false;
    *rows = i / TCOLS + 1;
    *cols = i % TCOLS + 1;
    return true;
}
int PickColor(int id, bool highlight, DWORD* color) {
    int picked = RunPicker(id, highlight ? PICK_MARK : PICK_TEXT);
    if (picked == -1) return 0;
    if (picked == -2) return 2;
    if (picked >= 0) { *color = highlight ? kMarks[picked] : kColors[picked]; return 1; }
    typedef BOOL(WINAPI * Fn)(LPCHOOSECOLORW);
    Fn fn = (Fn)ComDlg("ChooseColorW");
    static COLORREF custom[16];
    CHOOSECOLORW c = {sizeof c};
    c.hwndOwner = gFrame;
    c.lpCustColors = custom;
    c.rgbResult = *color == CLR_AUTO ? 0 : *color;
    c.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (!fn || !fn(&c)) return 0;
    *color = c.rgbResult;
    return 1;
}
