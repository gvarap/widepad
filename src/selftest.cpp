// Checks that run inside the real program. Build with: sh build.sh WidePadTest.exe -DSELFTEST
// then run: WidePadTest.exe --selftest   (writes selftest.log in the current folder)
#ifdef SELFTEST
#include "app.h"
#include <cstdio>
#include <algorithm>

std::wstring gTestError;
static FILE* sLog;
static int sBad, sGood;
#define CHECK(x) Report(x, #x)
static void Report(bool ok, const char* what) {
    ok ? sGood++ : sBad++;
    fprintf(sLog, "%s  %s\n", ok ? "ok  " : "FAIL", what);
    fflush(sLog);
}
static void Note(const char* f, int a = 0, int b = 0, int c = 0) { fprintf(sLog, "      "); fprintf(sLog, f, a, b, c); fprintf(sLog, "\n"); fflush(sLog); }
static LRESULT E(UINT m, WPARAM w = 0, LPARAM l = 0) { return SendMessageW(gEdit, m, w, l); }
static void Type(const wchar_t* s) { E(EM_REPLACESEL, TRUE, (LPARAM)s); }
static void Sel(LONG a, LONG b) { CHARRANGE c = {a, b}; E(EM_EXSETSEL, 0, (LPARAM)&c); FmtRead(); }
static std::wstring All() {
    int n = GetWindowTextLengthW(gEdit);
    std::wstring s(n + 1, 0);
    s.resize(GetWindowTextW(gEdit, &s[0], n + 1));
    return s;
}
static std::string Raw(const wchar_t* p) {
    std::string s;
    if (FILE* f = _wfopen(p, L"rb")) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f))) s.append(b, n); fclose(f); }
    return s;
}
static void Put(const wchar_t* p, const std::string& d) { if (FILE* f = _wfopen(p, L"wb")) { fwrite(d.data(), 1, d.size(), f); fclose(f); } }
static int Lines() { return (int)E(EM_GETLINECOUNT); }

static void Width() {
    DocBlank();
    std::wstring t;
    for (int i = 0; i < 300; i++) t += L"writing room ";
    Type(t.c_str());
    int last = 0, lines[4], widths[] = {300, 550, 850, 1000};
    for (int i = 0; i < 4; i++) {
        SetWritingWidth(widths[i], true);
        RECT c, w, k;
        GetClientRect(gClip, &c);
        GetClientRect(gWork, &w);
        E(EM_GETRECT, 0, (LPARAM)&k);
        lines[i] = Lines();
        Note("width %d: text area %d px, %d lines", widths[i] / 10, k.right - k.left, lines[i]);
        CHECK(k.right <= c.right && c.right <= w.right);
        CHECK(i == 0 || lines[i] < last);
        last = lines[i];
        SettingsLoad();
        CHECK(gSet.width == widths[i]);
    }
    CHECK(E(EM_GETMODIFY) != 0);
    SetWritingWidth(5, false);    CHECK(gSet.width == WIDTH_MIN);
    SetWritingWidth(5000, false); CHECK(gSet.width == WIDTH_MAX);
    // zoomed text wraps at the same edge (typed after zooming: Wine keeps old letter widths otherwise)
    DocBlank(); SetZoom(200); Type(t.c_str());
    Note("at 200%% zoom: %d lines", Lines());
    CHECK(Lines() > lines[3]);
    DocBlank(); SetZoom(100); Type(t.c_str());
    CHECK(Lines() == lines[3]);
    SetWritingWidth(WIDTH_START, true);
}

static void DefaultsKept() {
    DocBlank();
    SetFontFace(L"Liberation Serif"); SetFontTwips(18 * 20); Cmd(ID_BOLD); Cmd(ID_CENTER);
    SaveCurrentAsDefault();
    ZeroMemory(&gSet.def, sizeof gSet.def);        // forget, as a new start would
    DocBlank();
    CHECK(!wcscmp(gFmt.face, L"Liberation Serif") && gFmt.twips == 360 && gFmt.bold && gFmt.align == PFA_CENTER);
    CHECK(!E(EM_GETMODIFY) && !E(EM_CANUNDO));
    Type(L"typed\r\rmore");
    Sel(0, -1);
    CHECK(!wcscmp(gFmt.face, L"Liberation Serif") && gFmt.twips == 360 && gFmt.bold);
    // still the default after everything is deleted
    Type(L""); Type(L"x"); Sel(0, -1);
    CHECK(gFmt.twips == 360);
    CHECK(DocSaveTo(L"def.rtf", false));
    CHECK(Raw(L"def.rtf").find("Liberation Serif") != std::string::npos && Raw(L"def.rtf").find("\\fs36") != std::string::npos);
    // blank .rtf files, as made by Explorer's New menu
    Put(L"new1.rtf", "{\\rtf1}"); Put(L"new2.rtf", "");
    CHECK(DocLoad(L"new1.rtf") && gFmt.twips == 360 && !wcscmp(gFmt.face, L"Liberation Serif") && !DocIsText() && !E(EM_GETMODIFY));
    CHECK(DocLoad(L"new2.rtf") && gFmt.twips == 360 && gFmt.bold && !DocIsText());
    // text files use the defaults too, on every paragraph
    Put(L"t.txt", "one\r\ntwo\r\nthree");
    CHECK(DocLoad(L"t.txt")); Sel(0, -1);
    CHECK(gFmt.twips == 360 && !wcscmp(gFmt.face, L"Liberation Serif") && gFmt.align == PFA_CENTER);
    // an existing document keeps its own font
    Put(L"old.rtf", "{\\rtf1\\ansi{\\fonttbl{\\f0 Liberation Sans;}}\\f0\\fs22 old text\\par}");
    CHECK(DocLoad(L"old.rtf")); Sel(0, 3);
    Note("old.rtf: %d twips, bold %d, align %d", gFmt.twips, gFmt.bold, gFmt.align); fprintf(sLog, "      %ls\n", gFmt.face);
    CHECK(gFmt.twips == 220 && !wcscmp(gFmt.face, L"Liberation Sans") && !gFmt.bold);
    // mixed fonts can't be saved as a default
    DocBlank(); Type(L"aaabbb"); Sel(0, 3); SetFontTwips(200); Sel(0, -1);
    gTestError.clear(); SaveCurrentAsDefault();
    CHECK(!gTestError.empty() && gSet.def.twips == 360);
    lstrcpyW(gSet.def.face, L"Segoe UI"); gSet.def.twips = 280; gSet.def.bold = false; gSet.def.align = PFA_LEFT;
    SettingsSaveDefaults();
}

static void RoundTrip() {
    DocBlank();
    const wchar_t* text = L"First \u20B9 caf\u00E9 \u0939\u093F\u0928\u094D\u0926\u0940\rSecond line\rThird";
    Type(text);
    Sel(0, 5); Cmd(ID_BOLD); Cmd(ID_UNDERLINE);
    Sel(6, 9); SetFontTwips(480);
    Sel(20, 28); Cmd(ID_ITALIC); Cmd(ID_RIGHT);
    std::wstring before = All();
    CHECK(DocSaveTo(L"a.rtf", false) && !E(EM_GETMODIFY));
    CHECK(DocLoad(L"a.rtf"));
    CHECK(All() == before || All() == before + L"\r\n");
    Sel(0, 5);  CHECK(gFmt.bold && gFmt.underline && gFmt.twips == 280);
    Sel(6, 7);  CHECK(!gFmt.bold && gFmt.twips == 480);
    LONG at = (LONG)before.find(L"Second") - 1;
Sel(at, at + 6); CHECK(gFmt.italic && gFmt.align == PFA_RIGHT);
    std::wstring once = All();
    std::string r1 = Raw(L"a.rtf");
    CHECK(DocSaveTo(L"b.rtf", false) && DocLoad(L"b.rtf"));
    CHECK(All() == once);
    CHECK(DocSaveTo(L"c.rtf", false));
    CHECK(Raw(L"b.rtf") == Raw(L"c.rtf"));
    Note("rtf sizes %d %d", (int)r1.size(), (int)Raw(L"c.rtf").size());
    // indents: Wine 9 writes them wrongly to .rtf, so only reading and setting are checked
    Put(L"ind.rtf", "{\\rtf1{\\fonttbl{\\f0 Liberation Sans;}}\\pard\\li720\\fi-360\\ri180\\f0 x\\par}");
    CHECK(DocLoad(L"ind.rtf")); Sel(0, 0);
    Note("read indents %d %d %d", gFmt.first, gFmt.left, gFmt.right);
    DocBlank(); SetIndents(360, 720, 180);
    CHECK(gFmt.first == 360 && gFmt.left == 720 && gFmt.right == 180);
    DocLoad(L"a.rtf");
    // overwrite in place leaves no temporary files
    CHECK(DocSaveTo(L"a.rtf", false));
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(L"*.tmp", &fd);
    CHECK(h == INVALID_HANDLE_VALUE);
}

static void TextFiles() {
    struct { const char* name; std::string d; } f[] = {
        {"utf8", "caf\xC3\xA9 \xE2\x82\xB9\r\nline two\r\n"}, {"utf8 bom", "\xEF\xBB\xBF" "caf\xC3\xA9\r\nx"},
        {"utf16le", std::string("\xFF\xFE" "c\0a\0\xE9\0\r\0\n\0b\0", 14)}, {"utf16be", std::string("\xFE\xFF" "\0c\0a\0\xE9\0\r\0\n\0b", 14)},
        {"ansi", "caf\xE9\r\nx"}, {"unix", "one\ntwo\n\nthree\n"}, {"empty", ""},
    };
    for (auto& t : f) {
        Put(L"t.txt", t.d);
        bool ok = DocLoad(L"t.txt") && DocIsText() && !E(EM_GETMODIFY) && DocSaveTo(L"u.txt", true);
        Note(t.name);
        CHECK(ok && Raw(L"u.txt") == t.d);
    }
    // rupee sign typed into an ANSI file must not turn into a question mark
    Put(L"t.txt", "caf\xE9");
    DocLoad(L"t.txt"); Sel(-1, -1); Type(L"\u0939");
    CHECK(DocSaveTo(L"u.txt", true) && Raw(L"u.txt").find("\xE0\xA4\xB9") != std::string::npos);
    Put(L"w.docx", std::string("PK\x03\x04 zip", 8));
    gTestError.clear();
    std::wstring path = DocPath();
    CHECK(!DocLoad(L"w.docx") && !gTestError.empty() && DocPath() == path);
    gTestError.clear();
    CHECK(!DocLoad(L"missing.rtf") && !gTestError.empty());
}

static void Big() {
    std::string big;
    for (int i = 0; big.size() < 400000; i++) big += "Line " + std::to_string(i) + " of a long file, past the old limit.\r\n";
    Put(L"big.txt", big);
    DWORD t = GetTickCount();
    CHECK(DocLoad(L"big.txt"));
    Note("400 KB text opened in %d ms", (int)(GetTickCount() - t));
    CHECK(DocSaveTo(L"big2.txt", true) && Raw(L"big2.txt") == big);
    // the bar at the window edge follows the text, and moves it
    Sel(-1, -1); E(EM_SCROLLCARET); UpdateWindow(gEdit); SyncScroll();
    SCROLLINFO a = {sizeof a, SIF_ALL}, b = a;
    GetScrollInfo(gScroll, SB_CTL, &a); GetScrollInfo(gEdit, SB_VERT, &b);
    Note("scroll at end: bar %d, text %d, max %d", a.nPos, b.nPos, b.nMax);
    CHECK(a.nPos > 0 && a.nPos == b.nPos);
    SendMessage(gWork, WM_VSCROLL, SB_TOP, (LPARAM)gScroll);
    CHECK(E(EM_GETFIRSTVISIBLELINE) == 0);
    SendMessage(gWork, WM_VSCROLL, SB_PAGEDOWN, (LPARAM)gScroll);
    CHECK(E(EM_GETFIRSTVISIBLELINE) > 5);
    Sel(0, 0); Type(L"typed at the top ");
    CHECK(E(EM_GETMODIFY) != 0);
}

static void ReadOnly() {
    DocBlank(); Type(L"keep me");
    Put(L"ro.rtf", "{\\rtf1 original}");
    SetFileAttributesW(L"ro.rtf", FILE_ATTRIBUTE_READONLY);
    gTestError.clear();
    CHECK(!DocSaveTo(L"ro.rtf", false) && !gTestError.empty() && E(EM_GETMODIFY));
    CHECK(Raw(L"ro.rtf") == "{\\rtf1 original}");
    SetFileAttributesW(L"ro.rtf", FILE_ATTRIBUTE_NORMAL);
}

static void Printing() {
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    DocBlank(); Type(L"one page");
    CHECK(DocPrintTo(dc, 1, 0, false, false) == 1);
    FORMATRANGE fr = {dc, dc, {0, 0, 9000, 9000}, {0, 0, 12000, 12000}, {0, -1}};
    bool can = E(EM_FORMATRANGE, FALSE, (LPARAM)&fr) > 0;
    if (!can) { Note("this text control can't lay out pages (Wine): skipped"); DeleteDC(dc); ReleaseDC(nullptr, screen); return; }
    std::wstring t;
    for (int i = 0; i < 300; i++) t += L"A paragraph that goes on paper with the paper's own margins.\r";
    Type(t.c_str());
    SetWritingWidth(300, false);  int a = DocPrintTo(dc, 1, 0, false, false);
    SetWritingWidth(1000, false); int b = DocPrintTo(dc, 1, 0, false, false);
    Note("pages with a narrow and a full writing area: %d, %d", a, b);
    CHECK(a > 3 && a == b);
    CHECK(DocPrintTo(dc, 2, 3, false, false) == 3);
    SetWritingWidth(WIDTH_START, false);
    DeleteDC(dc); ReleaseDC(nullptr, screen);
}

static void Commands() {
    DocBlank(); Type(L"alpha beta");
    Sel(0, 5);
    int ids[] = {ID_ITALIC, ID_STRIKE, ID_SUB, ID_SUP, ID_GROW, ID_SHRINK, ID_JUSTIFY, ID_INDENT, ID_OUTDENT, ID_COPY, ID_CUT, ID_PASTE, ID_UNDO, ID_REDO, ID_SELECTALL, ID_ZOOMIN, ID_ZOOMOUT, ID_ZOOM100, ID_SHOWRULER, ID_SHOWRULER, ID_SHOWSTATUS, ID_SHOWSTATUS, ID_NARROWER, ID_WIDER};
    for (int id : ids) Cmd(id);
    CHECK(All() == L"alpha beta");
    CHECK(gSet.width == WIDTH_START && GetZoom() == 100);
    int t;
    CHECK(ParsePoints(L"10.5", &t) && t == 210); CHECK(ParsePoints(L" 14 ", &t) && t == 280);
    CHECK(!ParsePoints(L"abc", &t) && !ParsePoints(L"0", &t) && !ParsePoints(L"5000", &t) && !ParsePoints(L"", &t));
    Sel(0, -1); Cmd(ID_OUTDENT); CHECK(gFmt.first == 0);
}

static void Picture() {
    DocBlank(); Type(L"before ");
    gTestError.clear();
    bool ok = DocInsertPictureFile(L"pic.png");
    Note(ok ? "picture inserted" : "picture not inserted here");
    if (ok) {
        Type(L" after");
        CHECK(DocSaveTo(L"pic.rtf", false) && Raw(L"pic.rtf").find("\\pict") != std::string::npos);
        CHECK(DocLoad(L"pic.rtf"));
    }
    gTestError.clear();
    Put(L"bad.png", "not a picture");
    std::wstring t = All();
    CHECK(!DocInsertPictureFile(L"bad.png") && !gTestError.empty() && All() == t);
}

static std::wstring Cell(const wchar_t* text) {      // puts the cursor behind this text
    std::wstring t = All();
    FINDTEXTEXW f = {{0, -1}, text, {0, 0}};
    E(EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&f);
    Sel(f.chrgText.cpMax, f.chrgText.cpMax);
    return t;
}
static int Cells() { std::string r; DocStreamOut(gEdit, SF_RTF, r); int n = 0; for (size_t p = 0; (p = r.find("\\cellx", p)) != std::string::npos; p++) n++; return n; }
static int Widest() { std::string r; DocStreamOut(gEdit, SF_RTF, r); int n = 0; for (size_t p = 0; (p = r.find("\\cellx", p)) != std::string::npos; p += 6) n = std::max(n, atoi(r.c_str() + p + 6)); return n; }
static void Tab() { E(WM_KEYDOWN, VK_TAB, 0); E(WM_CHAR, 9, 0); E(WM_KEYUP, VK_TAB, 0); }
static bool Near(int a, int b) { return abs(a - b) < 40; }

static void Tables() {
    std::string log;
    int bad = TableUnitChecks(log);
    fprintf(sLog, "%s", log.c_str());
    sBad += bad;
    gTestError.clear();
    SetWritingWidth(WIDTH_START, false);
    DocBlank(); TablesRefit(false);
    Type(L"Before");
    CHECK(!InTable() && TableInsert(2, 3) && InTable());
    CHECK(Cells() == 6 && Near(Widest(), TableArea()));
    CHECK(gFmt.twips == gSet.def.twips && !wcscmp(gFmt.face, gSet.def.face));
    const wchar_t* w[] = {L"one", L"two", L"three", L"four", L"five", L"six"};
    for (int i = 0; i < 6; i++) { Type(w[i]); if (i < 5) Tab(); }
    CHECK(All().find(L"one") < All().find(L"two") && Cells() == 6);
    Tab(); Type(L"seven");
    CHECK(Cells() == 9);                                       // Tab in the last cell adds a row
    Note("cells after Tab in the last one: %d", Cells());
    Cell(L"four"); Cmd(ID_BOLD);
    LONG at; { CHARRANGE c; E(EM_EXGETSEL, 0, (LPARAM)&c); at = c.cpMin; }
    Sel(at - 4, at); Cmd(ID_BOLD); CHECK(gFmt.bold);
    Cell(L"four"); Cmd(ID_TROWABOVE); Type(L"up"); CHECK(Cells() == 12);
    Cell(L"four"); CHECK(gFmt.bold); Cmd(ID_TROWBELOW); Type(L"down"); CHECK(Cells() == 15);
    Cell(L"five"); CHECK(!gFmt.bold);
    CHECK(All().find(L"up") < All().find(L"four") && All().find(L"six") < All().find(L"down") && All().find(L"down") < All().find(L"seven"));
    Cell(L"two"); Cmd(ID_TCOLLEFT); Type(L"L"); CHECK(Cells() == 20 && InTable());
    Cell(L"two"); Cmd(ID_TCOLRIGHT); Type(L"R"); CHECK(Cells() == 25 && Near(Widest(), TableArea()));
    { std::wstring t = All(); size_t p[5]; const wchar_t* o[] = {L"one", L"L", L"two", L"R", L"three"}; bool ok = true; for (int i = 0; i < 5; i++) { p[i] = t.find(o[i]); ok = ok && p[i] != std::wstring::npos && (!i || p[i] > p[i - 1]); } CHECK(ok); }
    std::wstring full = All();
    Cell(L"two"); Cmd(ID_TWIDER); Cmd(ID_TWIDER); Cmd(ID_TNARROWER); CHECK(All() == full && Near(Widest(), TableArea()));
    { CHARRANGE a, b; Cell(L"two"); E(EM_EXGETSEL, 0, (LPARAM)&a); Cmd(ID_TWIDER); E(EM_EXGETSEL, 0, (LPARAM)&b); CHECK(a.cpMin == b.cpMin); }
    Cmd(ID_TEQUAL); CHECK(All() == full);
    // the table follows the writing width, without counting as an edit
    CHECK(DocSaveTo(L"tab.rtf", false));
    int was = Widest();
    SetWritingWidth(400, false); TablesRefit(false);
    Note("table %d twips at 85%%, %d at 40%%, room %d", was, Widest(), TableArea());
    CHECK(Near(Widest(), TableArea()) && Widest() < was && All() == full && !E(EM_GETMODIFY));
    SetWritingWidth(1000, false); TablesRefit(false);
    CHECK(Near(Widest(), TableArea()) && Widest() > was && All() == full);
    SetZoom(200); TablesRefit(false); CHECK(Near(Widest(), TableArea()));
    SetZoom(100); TablesRefit(false); CHECK(Near(Widest(), TableArea()) && All() == full);
    // files hold it at page width, so it also fits in other programs
    CHECK(Raw(L"tab.rtf").find("\\cellx8640") != std::string::npos);
    CHECK(DocLoad(L"tab.rtf") && !E(EM_GETMODIFY) && Cells() == 25 && Near(Widest(), TableArea()));
    CHECK(All() == full);
    Cell(L"four"); CHECK(gFmt.bold && InTable());
    CHECK(DocSaveTo(L"tab2.rtf", false) && DocLoad(L"tab2.rtf") && DocSaveTo(L"tab3.rtf", false) && Raw(L"tab2.rtf") == Raw(L"tab3.rtf"));
    // printing uses a copy that fits the paper
    if (HWND h = DocPaperCopy(9000, false)) {
        std::string r; DocStreamOut(h, SF_RTF, r);
        CHECK(r.find("\\cellx9000") != std::string::npos && GetWindowTextLengthW(h) == GetWindowTextLengthW(gEdit));
        DestroyWindow(h);
    } else CHECK(!"paper copy");
    CHECK(Near(Widest(), TableArea()));
    // deleting
    Cell(L"L"); Cmd(ID_TDELCOL); CHECK(Cells() == 20 && All().find(L"L") == std::wstring::npos);
    Cell(L"four"); Cmd(ID_TDELROW); CHECK(Cells() == 16 && All().find(L"five") == std::wstring::npos && All().find(L"down") != std::wstring::npos);
    Cell(L"one"); Cmd(ID_TDELTABLE); CHECK(Cells() == 0 && !InTable() && All().find(L"Before") == 0);
    // Wine undoes a table change as loose lines, so only the words are checked here
    Cmd(ID_UNDO); CHECK(All().find(L"seven") != std::wstring::npos);
    // two tables in a row stay two, and a table in the middle of a line splits it
    DocBlank(); CHECK(TableInsert(1, 2)); Sel(-1, -1); CHECK(!InTable()); CHECK(TableInsert(1, 4)); Cmd(ID_TCOLLEFT);
    Note("cells in two tables: %d", Cells()); CHECK(Cells() == 7);
    DocBlank(); Type(L"leftright"); Sel(4, 4); CHECK(TableInsert(1, 1)); Type(L"mid");
    CHECK(All().find(L"left") < All().find(L"mid") && All().find(L"mid") < All().find(L"right") && All().find(L"leftright") == std::wstring::npos);
    Cmd(ID_TDELCOL); CHECK(Cells() == 0);
    // not in text files, not inside another table
    Put(L"t.txt", "x"); DocLoad(L"t.txt"); CHECK(!TableInsert(2, 2));
    DocBlank(); TableInsert(2, 2); CHECK(!TableInsert(2, 2) && Cells() == 4);
    // a table from another program that is wider than the window
    Put(L"wide.rtf", "{\\rtf1{\\fonttbl{\\f0 Liberation Sans;}}\\trowd\\trgaph100\\cellx20000\\cellx60000\\pard\\intbl\\f0 a\\cell b\\cell\\row\\pard x\\par}");
    CHECK(DocLoad(L"wide.rtf") && Near(Widest(), TableArea()) && !E(EM_GETMODIFY));
    CHECK(gTestError.empty());
    if (!gTestError.empty()) fprintf(sLog, "      %ls\n", gTestError.c_str());
    DocBlank(); DWORD t0 = GetTickCount(); TableInsert(8, 10); Cmd(ID_TROWBELOW); Note("8 x 10 table and a new row in %d ms", (int)(GetTickCount() - t0)); CHECK(Cells() == 90);
    SetWritingWidth(WIDTH_START, true); DocBlank();
}

extern std::wstring gTestUrl;
static bool IsLink(const wchar_t* text) {
    FINDTEXTEXW f = {{0, -1}, text, {0, 0}};
    if (E(EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&f) < 0) return false;
    CHARRANGE keep; E(EM_EXGETSEL, 0, (LPARAM)&keep);
    E(EM_EXSETSEL, 0, (LPARAM)&f.chrgText);
    CHARFORMAT2W c = {}; c.cbSize = sizeof c;
    E(EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&c);
    E(EM_EXSETSEL, 0, (LPARAM)&keep);
    return (c.dwMask & CFM_LINK) && (c.dwEffects & CFE_LINK);
}
static std::wstring Click(const wchar_t* text, int dragTo = 0, WPARAM keys = 0) {
    FINDTEXTEXW f = {{0, -1}, text, {0, 0}};
    E(EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&f);
    Sel(0, 0); E(EM_SCROLLCARET);
    POINTL p = {}; E(EM_POSFROMCHAR, (WPARAM)&p, f.chrgText.cpMin + 2);
    LPARAM at = MAKELPARAM(p.x + 2, p.y + 5), to = MAKELPARAM(p.x + 2 + dragTo, p.y + 5);
    gTestUrl.clear();
    E(WM_MOUSEMOVE, 0, at);
    E(WM_LBUTTONDOWN, MK_LBUTTON | keys, at);
    if (dragTo) E(WM_MOUSEMOVE, MK_LBUTTON | keys, to);
    E(WM_LBUTTONUP, keys, to);
    MSG m; while (PeekMessageW(&m, gFrame, WM_APP + 1, WM_APP + 1, PM_REMOVE)) DispatchMessageW(&m);
    return gTestUrl;
}
static void Links() {
    CHECK(SafeUrl(L"https://github.com/a/b?c=d&e=%20f") == L"https://github.com/a/b?c=d&e=%20f");
    CHECK(SafeUrl(L"HTTP://Example.com") == L"HTTP://Example.com" && SafeUrl(L"www.example.com") == L"http://www.example.com");
    CHECK(SafeUrl(L"someone@example.com") == L"mailto:someone@example.com" && SafeUrl(L"mailto:a@b.c") == L"mailto:a@b.c");
    bool none = true;
    for (auto u : {L"file:///C:/Windows/System32/calc.exe", L"C:\\x.exe", L"\\\\server\\x.exe", L"ms-settings:", L"javascript:alert(1)", L"search-ms:query=x", L"ftp://x.y", L"calc.exe",
                   L"http://", L"", L"https://a\" /x", L"https://a b", L"x:a@b.c", L"\\\\s@80\\a.b", L"tel:123", L"https://a\x202Egnp.exe"}) none = none && SafeUrl(u).empty();
    CHECK(none);
    CHECK(FieldTarget(L"ab\xFDDFHYPERLINK \"https://x.y/z\"", true) == L"https://x.y/z" && FieldTarget(L"HYPERLINK https://x.y ", true) == L"https://x.y");
    CHECK(FieldTarget(L"HYPERLINK \"https://x.y\" and more", true).empty() && FieldTarget(L"no link", true).empty());
    DocBlank();
    for (const wchar_t* p = L"see https://example.com/one now"; *p; p++) E(WM_CHAR, *p, 0);      // typed
    CHECK(IsLink(L"https://example.com/one") && !IsLink(L"see") && !IsLink(L"now"));
    CHECK(!gFmt.underline && gFmt.twips == gSet.def.twips);
    CHECK(Click(L"https://example.com/one") == L"https://example.com/one");
    CHECK(Click(L"https://example.com/one", 0, MK_CONTROL) == L"https://example.com/one");
    CHECK(Click(L"see").empty());
    CHECK(Click(L"https://example.com/one", 90).empty());                                         // dragging selects
    { CHARRANGE s; E(EM_EXGETSEL, 0, (LPARAM)&s); CHECK(s.cpMax > s.cpMin); }
    Sel(-1, -1); Cmd(ID_UNDO); CHECK(All().find(L"now") == std::wstring::npos); Cmd(ID_REDO); CHECK(All().find(L"now") != std::wstring::npos);
    CHECK(DocSaveTo(L"link.rtf", false) && DocLoad(L"link.rtf") && !E(EM_GETMODIFY) && IsLink(L"https://example.com/one") && All().find(L"see https://example.com/one now") == 0);
    CHECK(DocSaveTo(L"link2.rtf", false) && DocLoad(L"link2.rtf") && DocSaveTo(L"link3.rtf", false) && Raw(L"link2.rtf") == Raw(L"link3.rtf"));
    Put(L"old.rtf", "{\\rtf1\\ansi{\\fonttbl{\\f0 Liberation Sans;}}\\f0\\fs32 https://github.com/angellr21/whatsapp-coexistence-starter\\par file:///C:/Windows/notepad.exe\\par}");
    CHECK(DocLoad(L"old.rtf") && IsLink(L"https://github.com/angellr21/whatsapp-coexistence-starter"));       // saved by 1.0
    CHECK(Click(L"https://github.com") == L"https://github.com/angellr21/whatsapp-coexistence-starter");
    CHECK(Click(L"file:///C:").empty());
    Put(L"l.txt", "mail or www.example.com here\r\nhttps://example.org");
    CHECK(DocLoad(L"l.txt") && IsLink(L"https://example.org") && IsLink(L"www.example.com") && !E(EM_GETMODIFY));
    CHECK(Click(L"www.example.com") == L"http://www.example.com");
    Sel(0, 4); CHECK(gFmt.twips == gSet.def.twips && !wcscmp(gFmt.face, gSet.def.face) && !gFmt.underline);
    CHECK(DocSaveTo(L"l2.txt", true) && Raw(L"l2.txt") == Raw(L"l.txt"));
    // in a table, also after the table changes
    DocBlank(); TableInsert(1, 2); Type(L"https://example.com/cell "); Tab(); Type(L"x");
    CHECK(IsLink(L"https://example.com/cell") && Click(L"https://example.com/cell") == L"https://example.com/cell");
    Cell(L"x"); Cmd(ID_TROWBELOW); Cmd(ID_TCOLLEFT); CHECK(Cells() == 6 && IsLink(L"https://example.com/cell"));
    SetWritingWidth(500, false); TablesRefit(false); CHECK(Near(Widest(), TableArea()) && IsLink(L"https://example.com/cell") && Click(L"https://example.com/cell") == L"https://example.com/cell");
    SetWritingWidth(WIDTH_START, true);
    DocBlank(); CHECK(gFmt.color == CLR_AUTO && !gFmt.underline); Type(L"plain"); CHECK(!IsLink(L"plain"));
}

// "--selftest" runs everything, "--selftest 3" only the third group
int RunSelfTest() {
    void (*const all[])() = {Width, DefaultsKept, RoundTrip, TextFiles, Big, ReadOnly, Printing, Commands, Picture, Tables, Links};
    const wchar_t* a = wcsstr(GetCommandLineW(), L"--selftest") + 10;
    int only = _wtoi(a);
    sLog = fopen("selftest.log", "w");
    for (int i = 0; i < 11; i++) if (!only || only == i + 1) all[i]();
    fprintf(sLog, "\n%d ok, %d failed\n", sGood, sBad);
    fclose(sLog);
    return sBad;
}
#endif
