// Tables: insert, edit rows and columns, and keep them as wide as the writing area.
//
// The text control keeps a table as rows of cells with fixed column widths, and reads and writes them as RTF.
// Every change here works the same way: take the table out as RTF, change it, put it back, then check
// that everything else in the document is still the same. If it isn't, the change is undone.
#include "app.h"
#include <richole.h>
#include <tom.h>

static LRESULT Ed(UINT m, WPARAM w = 0, LPARAM l = 0) { return SendMessageW(gEdit, m, w, l); }
static const int GAP = 100;             // space beside the text in a cell, twips
static const int FILE_WIDTH = 8640;     // text width of a standard RTF page, twips
static const size_t MAX_COLS = 60;
static int sArea;                       // writing area the tables were last fitted to, twips

// ---------------------------------------------------------------- where the tables are
struct RowSpan { LONG start, end; std::vector<LONG> cells; };   // cells: where each cell's text starts
struct TableSpan { std::vector<RowSpan> rows; LONG Start() const { return rows.front().start; } LONG End() const { return rows.back().end; } };

static std::wstring RawText() {
    typedef void(WINAPI * FreeFn)(BSTR);
    static FreeFn freeStr = (FreeFn)GetProcAddress(LoadLibraryExW(L"oleaut32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), "SysFreeString");
    static const GUID iidDoc = {0x8CC497C0, 0xA1DF, 0x11CE, {0x80, 0x98, 0x00, 0xAA, 0x00, 0x47, 0xBE, 0x5D}};
    std::wstring s;
    IRichEditOle* ole = nullptr;
    ITextDocument* doc = nullptr;
    ITextRange* r = nullptr;
    BSTR b = nullptr;
    Ed(EM_GETOLEINTERFACE, 0, (LPARAM)&ole);
    if (ole && SUCCEEDED(ole->QueryInterface(iidDoc, (void**)&doc)) && SUCCEEDED(doc->Range(0, 0x3FFFFFFF, &r)) && SUCCEEDED(r->GetText(&b)) && b) {
        s.assign(b, *((DWORD*)b - 1) / sizeof(wchar_t));
        freeStr(b);
    }
    if (r) r->Release();
    if (doc) doc->Release();
    if (ole) ole->Release();
    return s;
}

// A row is stored as U+FFF9 CR, each cell's text ended by U+0007, then U+FFFB CR.
// Wine's stand-in uses CR LF at both ends of a row and a tab after each cell; the positions are the same.
static std::vector<TableSpan> ScanTables(const std::wstring& t) {
    std::vector<TableSpan> out;
    bool real = t.find(L"\xFFF9\r") != std::wstring::npos;
    if (!real && t.find(L"\r\n") == std::wstring::npos) return out;
    int depth = 0;
    RowSpan row = {};
    LONG lastEnd = -1;
    for (size_t i = 0; i < t.size(); i++) {
        wchar_t c = t[i], n = i + 1 < t.size() ? t[i + 1] : 0;
        bool open = real ? c == 0xFFF9 && n == L'\r' : c == L'\r' && n == L'\n' && !depth;
        bool close = !open && depth && (real ? c == 0xFFFB && n == L'\r' : c == L'\r' && n == L'\n');
        if (open) {
            if (++depth == 1) { row = RowSpan(); row.start = (LONG)i; row.cells.push_back((LONG)i + 2); }
            i++;
        } else if (close) {
            i++;
            if (--depth) continue;
            row.end = (LONG)i + 1;
            row.cells.pop_back();           // after the last cell mark comes the end of the row
            if (row.cells.empty()) continue;
            if (row.start != lastEnd) out.push_back(TableSpan());
            out.back().rows.push_back(row);
            lastEnd = row.end;
        } else if (depth == 1 && c == (real ? 7 : L'\t')) row.cells.push_back((LONG)i + 1);
    }
    return out;
}
static const TableSpan* TableAt(const std::vector<TableSpan>& all, LONG cp, size_t* r, size_t* c) {
    for (auto& t : all) {
        if (cp < t.Start() || cp >= t.End()) continue;
        for (*r = 0; cp >= t.rows[*r].end;) ++*r;
        const RowSpan& row = t.rows[*r];
        *c = 0;
        while (*c + 1 < row.cells.size() && cp >= row.cells[*c + 1]) ++*c;
        return &t;
    }
    return nullptr;
}
static LONG CaretPos() {
    CHARRANGE s;
    Ed(EM_EXGETSEL, 0, (LPARAM)&s);
    return s.cpMin;
}
static void Select(LONG a, LONG b) { CHARRANGE s = {a, b}; Ed(EM_EXSETSEL, 0, (LPARAM)&s); }
bool InTable() {
    if (DocIsText()) return false;
    size_t r, c;
    auto all = ScanTables(RawText());
    return TableAt(all, CaretPos(), &r, &c) != nullptr;
}

// ---------------------------------------------------------------- reading RTF
struct Token { enum Kind { TEXT, WORD, OPEN, CLOSE, END } kind; size_t at, end; std::string word; bool hasNum; int num; };
static Token Next(const std::string& s, size_t p) {
    Token t = {Token::END, p, p, "", false, 0};
    if (p >= s.size()) return t;
    char c = s[p];
    if (c == '{' || c == '}') { t.kind = c == '{' ? Token::OPEN : Token::CLOSE; t.end = p + 1; return t; }
    if (c != '\\') {
        t.kind = Token::TEXT;
        size_t e = s.find_first_of("\\{}", p);
        t.end = e == std::string::npos ? s.size() : e;
        return t;
    }
    t.kind = Token::WORD;
    size_t i = p + 1;
    auto alpha = [&](size_t k) { return k < s.size() && ((s[k] | 32) >= 'a' && (s[k] | 32) <= 'z'); };
    auto digit = [&](size_t k) { return k < s.size() && s[k] >= '0' && s[k] <= '9'; };
    if (!alpha(i)) {                                    // \'e9, \~, \*
        t.word = i < s.size() ? s.substr(i, 1) : "";
        t.end = i + (t.word == "'" ? 3 : 1);
        if (t.end > s.size()) t.end = s.size();
        return t;
    }
    while (alpha(i)) t.word += s[i++];
    if (digit(i) || (i < s.size() && s[i] == '-' && digit(i + 1))) {
        size_t a = i++;
        while (digit(i)) i++;
        t.hasNum = true;
        t.num = atoi(s.substr(a, i - a).c_str());
    }
    if (i < s.size() && s[i] == ' ') i++;
    if (t.word == "bin" && t.num > 0) i += t.num;       // raw picture bytes
    t.end = i > s.size() ? s.size() : i;
    return t;
}
static size_t SkipGroup(const std::string& s, size_t p) {   // p is at the opening brace
    int depth = 0;
    for (Token t = Next(s, p);; t = Next(s, t.end)) {
        if (t.kind == Token::END) return s.size();
        if (t.kind == Token::OPEN) depth++;
        if (t.kind == Token::CLOSE && !--depth) return t.end;
    }
}

// def: borders and shading, body: everything up to \cell, look: the formatting in force at the end of the cell
struct CellRtf { std::string def, body; int right; std::string look; };
struct RowRtf { std::string def; int left; std::vector<CellRtf> cells; };
struct TableRtf { std::string head; std::vector<RowRtf> rows; };

static bool Starts(const std::string& s, const char* p) { return s.compare(0, strlen(p), p) == 0; }

static bool ParseTable(const std::string& s, TableRtf& t) {
    int depth = 0;
    bool inRow = false, inDef = false;
    RowRtf row;
    std::string def, body;
    size_t cell = 0;
    for (Token k = Next(s, 0); k.kind != Token::END; k = Next(s, k.end)) {
        std::string raw = s.substr(k.at, k.end - k.at);
        if (k.kind == Token::OPEN) depth++;
        if (k.kind == Token::CLOSE) depth--;
        bool top = depth == 1 && k.kind == Token::WORD;
        if (top && k.word == "trowd") {
            if (inRow && cell) { inDef = true; def.clear(); cell = MAX_COLS + 9; continue; }     // the same definition repeated at the end of a row
            row = RowRtf(); row.left = 0; row.def = raw;
            def.clear(); body.clear(); cell = 0;
            inRow = inDef = true;
            continue;
        }
        if (!inRow) { if (t.rows.empty()) t.head += raw; continue; }
        if (inDef) {
            bool belongs = depth == 1 && k.kind == Token::WORD && k.word != "cell" && k.word != "row" && k.word != "pard" &&
                           (Starts(k.word, "tr") || Starts(k.word, "cl") || Starts(k.word, "brdr") || k.word == "cellx" || Starts(k.word, "tbl") || k.word == "irow" ||
                            k.word == "irowband" || k.word == "lastrow" || k.word == "ltrrow" || k.word == "rtlrow" || k.word == "red" || Starts(k.word, "ts"));
            bool blank = k.kind == Token::TEXT && raw.find_first_not_of("\r\n") == std::string::npos;
            if (cell > MAX_COLS && (belongs || blank)) continue;
            if (belongs) {
                if (k.word == "cellx") { row.cells.push_back({def, "", k.num, ""}); def.clear(); }
                else if (Starts(k.word, "cl") || !def.empty()) def += raw;
                else if (row.cells.empty()) { row.def += raw; if (k.word == "trleft") row.left = k.num; }
                continue;
            }
            if (blank) continue;
            inDef = false;
        }
        if (top && k.word == "cell") {
            if (cell >= row.cells.size()) return false;
            row.cells[cell++].body = body;
            body.clear();
        } else if (top && k.word == "row") {
            if (row.cells.empty() || (cell != row.cells.size() && cell <= MAX_COLS)) return false;
            t.rows.push_back(row);
            inRow = false;
        } else body += raw;
    }
    return !t.rows.empty() && !inRow;
}
static std::string BuildTable(const TableRtf& t) {
    std::string s = t.head;
    for (auto& r : t.rows) {
        s += r.def;
        for (auto& c : r.cells) s += c.def + "\\cellx" + std::to_string(c.right);
        s += " ";
        for (auto& c : r.cells) s += c.body + "\\cell ";
        s += "\\row\r\n";
    }
    return s + "}";
}
// RTF only says what changes, so a cell's formatting depends on the cells before it. This makes every
// cell say all of its formatting itself, so that cells can be added and taken out freely.
static void MakeIndependent(TableRtf& t) {
    static const char* const text[] = {"par", "line", "tab", "u", "emdash", "endash", "bullet", "lquote", "rquote", "ldblquote", "rdblquote",
                                       "emspace", "enspace", "qmspace", "page", "column", "sect", "softline", "nestcell", "nestrow", "zwj", "zwnj",
                                       "ltrmark", "rtlmark", "intbl"};
    static const char* const para[] = {"sl", "slmult", "sa", "sb", "li", "ri", "fi", "lin", "rin", "cufi", "culi", "curi", "ql", "qr", "qc", "qj", "s", "itap", "tx", "tb",
                                       "tqr", "tqc", "tqdec", "tldot", "tlhyph", "tlul", "tlth", "tleq", "widctlpar", "nowidctlpar", "keep", "keepn",
                                       "pagebb", "rtlpar", "ltrpar", "hyphpar", "noline", "sbauto", "saauto", "cbpat", "cfpat", "shading"};
    auto in = [](const std::string& w, const char* const* list, size_t n) { for (size_t i = 0; i < n; i++) if (w == list[i]) return true; return false; };
    std::string paragraph;
    std::vector<std::pair<std::string, std::string>> letters;       // kind of setting, setting
    auto now = [&] {
        std::string o = "\\pard\\intbl" + paragraph + "\\plain";
        for (auto& l : letters) o += l.second;
        return o + " ";
    };
    for (auto& r : t.rows)
        for (auto& c : r.cells) {
            std::string start = now();
            for (Token k = Next(c.body, 0); k.kind != Token::END; k = Next(c.body, k.end)) {
                if (k.kind == Token::OPEN) { k.end = SkipGroup(c.body, k.at); continue; }
                if (k.kind != Token::WORD || k.word.empty() || !isalpha((unsigned char)k.word[0]) || in(k.word, text, sizeof text / sizeof *text)) continue;
                std::string w = "\\" + k.word + (k.hasNum ? std::to_string(k.num) : "");
                if (k.word == "pard") paragraph.clear();
                else if (k.word == "plain") letters.clear();
                else if (Starts(k.word, "pn") || Starts(k.word, "brdr") || in(k.word, para, sizeof para / sizeof *para)) paragraph += w;
                else {
                    std::string kind = Starts(k.word, "ul") && k.word != "ulc" ? "ul" : k.word == "super" || k.word == "nosupersub" ? "sub" :
                                       k.word == "dn" ? "up" : k.word == "striked" ? "strike" : k.word;
                    for (size_t i = 0; i < letters.size(); i++) if (letters[i].first == kind) { letters.erase(letters.begin() + i); break; }
                    letters.push_back({kind, w});
                }
            }
            c.look = now();
            c.body = start + c.body;
        }
}

// Text in a table should be marked with \intbl. Windows always writes it, Wine forgets it and then can't read its own tables.
static std::string MarkRows(const std::string& s) {
    std::string out;
    size_t copied = 0, edge = 0;
    bool marked = false;
    int depth = 0;
    if (s.find("\\cellx") == std::string::npos) return s;
    for (Token k = Next(s, 0); k.kind != Token::END; k = Next(s, k.end)) {
        if (k.kind == Token::OPEN) depth++;
        if (k.kind == Token::CLOSE) depth--;
        if (depth != 1 || k.kind != Token::WORD) continue;
        if (k.word == "trowd") { edge = 0; marked = false; }
        else if (k.word == "cellx" && !marked) edge = k.end;
        else if (k.word == "intbl") marked = true;
        else if (k.word == "row") {
            if (edge && !marked) { out.append(s, copied, edge - copied); out += "\\intbl "; copied = edge; }
            edge = 0;
        }
    }
    if (!copied) return s;
    return out.append(s, copied, std::string::npos);
}

// ---------------------------------------------------------------- widths
// Rows about as wide as `from`, and rows wider than `limit`, become exactly `to` wide. Nothing else changes.
std::string FitTables(const std::string& s, int from, int to, int limit) {
    if (s.find("\\cellx") == std::string::npos || to < 600) return s;
    struct Edge { size_t at, end; int v; };
    std::vector<Edge> edges;
    std::vector<std::pair<size_t, size_t>> preferred;   // width hints that would contradict the new edges
    std::string out;
    size_t copied = 0;
    int left = 0;
    auto flush = [&] {
        if (!edges.empty()) {
            int w = edges.back().v;
            bool same = from > 0 && abs(w - from) <= from * 3 / 100;
            if ((same || w > limit) && w != to && w > left) {
                size_t e = 0, p = 0;
                while (e < edges.size() || p < preferred.size()) {
                    bool edge = p >= preferred.size() || (e < edges.size() && edges[e].at < preferred[p].first);
                    size_t a = edge ? edges[e].at : preferred[p].first;
                    out.append(s, copied, a - copied);
                    if (edge) {
                        out += "\\cellx" + std::to_string(e + 1 == edges.size() ? to : left + MulDiv(edges[e].v - left, to - left, w - left)) + " ";
                        copied = edges[e++].end;
                    } else copied = preferred[p++].second;
                }
            }
        }
        edges.clear();
        preferred.clear();
        left = 0;
    };
    for (Token k = Next(s, 0); k.kind != Token::END; k = Next(s, k.end)) {
        if (k.kind == Token::OPEN && s.compare(k.end, 2, "\\*") == 0) { k.end = SkipGroup(s, k.at); continue; }    // tables inside cells, and more
        if (k.kind != Token::WORD) continue;
        if (k.word == "trowd" || k.word == "row") flush();
        else if (k.word == "trleft") left = k.num;
        else if (k.word == "cellx") edges.push_back({k.at, k.end, k.num});
        else if (k.word == "clwWidth" || k.word == "clftsWidth" || k.word == "trwWidth" || k.word == "trftsWidth") preferred.push_back({k.at, k.end});
    }
    flush();
    if (!copied) return s;
    out.append(s, copied, std::string::npos);
    return out;
}
int TableArea() {
    RECT rc;
    Ed(EM_GETRECT, 0, (LPARAM)&rc);
    return MulDiv(rc.right - rc.left, 144000, gDpi * GetZoom()) - 30;
}
std::string TablesFromFile(const std::string& s) {
    sArea = TableArea();
    return FitTables(s, FILE_WIDTH, sArea, sArea);
}
std::string TablesToFile(const std::string& s) { return MarkRows(FitTables(s, sArea, FILE_WIDTH, 0x7FFFFFFF)); }
std::string TablesToPaper(const std::string& s, int paper) {
    std::string fit = FitTables(s, sArea, paper, paper);
    return fit == s ? s : MarkRows(fit);
}

// Holds the screen, the selection and the scroll position still during a change.
struct Freeze {
    CHARRANGE sel;
    POINT scroll;
    LRESULT mask;
    bool restore = true;
    Freeze() {
        Ed(EM_EXGETSEL, 0, (LPARAM)&sel);
        Ed(EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
        mask = Ed(EM_SETEVENTMASK, 0, 0);
        Ed(WM_SETREDRAW, FALSE);
    }
    ~Freeze() {
        if (restore) Ed(EM_EXSETSEL, 0, (LPARAM)&sel);
        Ed(EM_SETSCROLLPOS, 0, (LPARAM)&scroll);
        Ed(WM_SETREDRAW, TRUE);
        Ed(EM_SETEVENTMASK, 0, mask);
        InvalidateRect(gEdit, nullptr, TRUE);
        if (!restore) Ed(EM_SCROLLCARET);
        FmtRead();
        SyncScroll();
    }
};
static bool TakeOut(LONG a, LONG b, std::string& rtf) {
    Select(a, b);
    CHARRANGE s;
    Ed(EM_EXGETSEL, 0, (LPARAM)&s);
    if (s.cpMin != a || s.cpMax != b || !DocStreamOut(gEdit, SF_RTF | SFF_SELECTION, rtf)) return false;
    size_t end = 0;                         // drop what follows the last row, it would add an empty line
    int depth = 0;
    for (Token k = Next(rtf, 0); k.kind != Token::END; k = Next(rtf, k.end)) {
        if (k.kind == Token::OPEN) depth++;
        if (k.kind == Token::CLOSE) depth--;
        if (depth == 1 && k.kind == Token::WORD && k.word == "row") end = k.end;
    }
    if (!end) return false;
    rtf = MarkRows(rtf.substr(0, end) + "\r\n}");
    return true;
}
// Some versions add an empty line after a table that is put in. Takes it out again.
static bool DropExtraLine(std::wstring& now, const std::wstring& tail) {
    if (now.size() <= tail.size()) return false;
    size_t at = now.size() - tail.size() - 1;
    if (now[at] != L'\r' || at < 1 || (now[at - 1] != L'\r' && now[at - 1] != L'\n')) return false;
    Select((LONG)at, (LONG)at + 1);
    Ed(EM_REPLACESEL, TRUE, (LPARAM)L"");
    now = RawText();
    return true;
}
static bool EndsWith(const std::wstring& s, const std::wstring& t) { return s.size() >= t.size() && !s.compare(s.size() - t.size(), t.size(), t); }

// The text without hidden link addresses. A link can gain or lose its hidden copy of the address on the way
// through RTF, which is no change to the document.
static std::wstring Visible(const std::wstring& t) {
    if (t.find(L"HYPERLINK \"") == std::wstring::npos) return t;
    std::wstring o;
    for (size_t i = 0; i < t.size();) {
        size_t p = t.find(L"HYPERLINK \"", i), e = p == std::wstring::npos ? p : t.find(L'"', p + 11);
        if (e == std::wstring::npos) { o.append(t, i, std::wstring::npos); break; }
        size_t from = p > i && t[p - 1] == 0xFDDF ? p - 1 : p;
        o.append(t, i, from - i);
        i = e + 1;
    }
    return o;
}
// Takes back a change that didn't come out right.
static void UndoTo(const std::wstring& text) {
    for (int i = 0; i < 3 && Visible(RawText()) != Visible(text); i++) Ed(EM_UNDO);
}

// Makes tables follow the writing area after its width, or the zoom, has changed.
void TablesRefit(bool always) {
    int area = TableArea(), from = sArea;
    if (area < 600 || (area == from && !always)) return;
    sArea = area;
    if (DocIsText() || !from) return;
    std::wstring text = RawText();
    auto all = ScanTables(text);
    if (all.empty()) return;
    bool dirty = Ed(EM_GETMODIFY) != 0;
    {
        Freeze f;
        for (size_t i = all.size(); i--;) {
            std::string rtf;
            if (!TakeOut(all[i].Start(), all[i].End(), rtf)) continue;
            std::string fit = FitTables(rtf, from, area, area);
            if (fit == rtf) continue;
            DocStreamIn(gEdit, SF_RTF | SFF_SELECTION, fit);
            std::wstring now = RawText();
            if (Visible(now).size() == Visible(text).size() + 1) DropExtraLine(now, text.substr(all[i].End()));
            if (Visible(now) != Visible(text)) { UndoTo(text); break; }
            text = now;
        }
    }
    Ed(EM_SETMODIFY, dirty);                // only the view changed
}

// ---------------------------------------------------------------- inserting
static std::string FontName(const wchar_t* s) {
    std::string o;
    for (; *s; s++) {
        if (*s < 128) { if (*s != '\\' && *s != '{' && *s != '}' && *s != ';') o += (char)*s; }
        else o += "\\u" + std::to_string((short)*s) + "?";
    }
    return o;
}
bool TableInsert(int rows, int cols) {
    if (DocIsText()) { Message(L"A .txt file can't hold tables. Save it as .rtf first."); return false; }
    FmtRead();
    std::wstring text = RawText();
    auto all = ScanTables(text);
    CHARRANGE s;
    Ed(EM_EXGETSEL, 0, (LPARAM)&s);
    LONG at = s.cpMax;
    size_t r, c;
    if (TableAt(all, at, &r, &c)) { Message(L"Click outside this table first, then insert the new one."); return false; }
    int area = TableArea();
    sArea = area;
    std::string cell;
    for (auto side : {"l", "t", "r", "b"}) cell += std::string("\\clbrdr") + side + "\\brdrw10\\brdrs";
    std::string row = "\\trowd\\trgaph" + std::to_string(GAP) + "\\trleft15";
    for (int i = 1; i <= cols; i++) row += cell + "\\cellx" + std::to_string(i == cols ? area : 15 + MulDiv(area - 15, i, cols));
    int spacing = gFmt.spacing ? gFmt.spacing : gSet.def.spacing;
    row += "\\pard\\intbl\\sl" + std::to_string(spacing * 12) + "\\slmult1\\plain\\f0\\fs" + std::to_string((gFmt.twips ? gFmt.twips : gSet.def.twips) / 10) + (gFmt.bold ? "\\b" : "\\b0") + (gFmt.italic ? "\\i " : "\\i0 ");
    for (int i = 0; i < cols; i++) row += "\\cell";
    row += "\\row\r\n";
    std::string rtf = "{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\fnil " + FontName(gFmt.face[0] ? gFmt.face : gSet.def.face) + ";}}\r\n";
    for (int i = 0; i < rows; i++) rtf += row;
    rtf += "}";
    Freeze f;
    Select(at, at);
    bool afterTable = false;
    for (auto& t : all) if (t.End() == at) afterTable = true;
    if (at > 0 && (afterTable || text[at - 1] != L'\r')) {      // a table starts on a line of its own
        Ed(EM_REPLACESEL, TRUE, (LPARAM)L"\r");
        at++;
        text = RawText();
    }
    std::wstring tail = text.substr(at);
    if (!DocStreamIn(gEdit, SF_RTF | SFF_SELECTION, rtf)) return false;
    std::wstring now = RawText();
    if (!tail.empty() && now.size() > tail.size()) {
        auto t = ScanTables(now);
        if (const TableSpan* n = TableAt(t, at, &r, &c)) if (now.size() - n->End() == tail.size() + 1) DropExtraLine(now, tail);
    }
    all = ScanTables(now);
    const TableSpan* t = TableAt(all, at, &r, &c);
    if (!t) return false;
    f.restore = false;
    Select(t->rows[0].cells[0], t->rows[0].cells[0]);
    return true;
}

// ---------------------------------------------------------------- changing a table
static bool Change(TableRtf& t, int op, size_t& r, size_t& c) {
    auto fresh = [](const CellRtf& like) {              // an empty cell with the same look
        CellRtf n = like;
        n.body = like.look;
        return n;
    };
    MakeIndependent(t);
    auto widths = [](const RowRtf& w) {
        std::vector<int> v;
        int at = w.left;
        for (auto& x : w.cells) { v.push_back(x.right - at); at = x.right; }
        return v;
    };
    auto setWidths = [](RowRtf& w, const std::vector<int>& v, int total) {
        long long sum = 0, run = 0;
        for (int x : v) sum += x > 0 ? x : 1;
        for (size_t i = 0; i < v.size(); i++) { run += v[i] > 0 ? v[i] : 1; w.cells[i].right = w.left + (int)(run * total / sum); }
    };
    switch (op) {
    case ID_TROWABOVE: case ID_TROWBELOW: {
        RowRtf n = t.rows[r];
        for (auto& x : n.cells) x = fresh(x);
        if (op == ID_TROWBELOW) r++;
        t.rows.insert(t.rows.begin() + r, n);
        c = 0;
        return true;
    }
    case ID_TCOLLEFT: case ID_TCOLRIGHT:
        for (auto& w : t.rows) if (w.cells.size() >= MAX_COLS) { Message(L"This table can't have more columns."); return false; }
        for (auto& w : t.rows) {
            size_t i = c < w.cells.size() ? c : w.cells.size() - 1;
            int total = w.cells.back().right - w.left;
            std::vector<int> v = widths(w);
            CellRtf n = fresh(w.cells[i]);
            size_t at = op == ID_TCOLLEFT ? i : i + 1;
            v.insert(v.begin() + at, total / (int)v.size());
            w.cells.insert(w.cells.begin() + at, n);
            setWidths(w, v, total);
        }
        if (op == ID_TCOLRIGHT) c++;
        return true;
    case ID_TDELROW:
        t.rows.erase(t.rows.begin() + r);
        if (r >= t.rows.size()) r = t.rows.size() - 1;
        return true;
    case ID_TDELCOL:
        for (auto& w : t.rows) {
            if (w.cells.size() < 2 || c >= w.cells.size()) continue;
            int total = w.cells.back().right - w.left;
            std::vector<int> v = widths(w);
            v.erase(v.begin() + c);
            w.cells.erase(w.cells.begin() + c);
            setWidths(w, v, total);
        }
        if (c) c--;
        return true;
    case ID_TEQUAL:
        for (auto& w : t.rows) setWidths(w, std::vector<int>(w.cells.size(), 1), w.cells.back().right - w.left);
        return true;
    case ID_TWIDER: case ID_TNARROWER: {
        bool any = false;
        for (auto& w : t.rows) {
            if (c >= w.cells.size() || w.cells.size() < 2) continue;
            int total = w.cells.back().right - w.left, step = total / 40, least = 2 * GAP + 200;
            std::vector<int> v = widths(w);
            size_t other = c + 1 < v.size() ? c + 1 : c - 1, give = op == ID_TWIDER ? other : c, take = op == ID_TWIDER ? c : other;
            if (v[give] - step < least) continue;
            v[give] -= step;
            v[take] += step;
            int at = w.left;
            for (size_t i = 0; i < v.size(); i++) w.cells[i].right = at += v[i];
            any = true;
        }
        return any;
    }
    }
    return false;
}

void TableCommand(int op) {
    if (DocIsText()) return;
    std::wstring text = RawText();
    auto all = ScanTables(text);
    size_t r = 0, c = 0;
    const TableSpan* t = TableAt(all, CaretPos(), &r, &c);
    if (!t) { if (op != ID_TWIDER && op != ID_TNARROWER) Message(L"Click inside a table first."); return; }
    LONG start = t->Start(), end = t->End();
    std::wstring head = text.substr(0, start), tail = text.substr(end);
    size_t most = 0;
    for (auto& w : t->rows) if (w.cells.size() > most) most = w.cells.size();
    if (op == ID_TDELTABLE || (op == ID_TDELROW && t->rows.size() == 1) || (op == ID_TDELCOL && most == 1)) {
        bool gone;
        {
            Freeze f;
            f.restore = false;
            Select(start, end);
            Ed(EM_REPLACESEL, TRUE, (LPARAM)L"");
            gone = RawText() == head + tail;
            if (!gone) {                    // emptied but still there: replace it with nothing instead
                UndoTo(text);
                Select(start, end);
                DocStreamIn(gEdit, SF_RTF | SFF_SELECTION, "{\\rtf1 }");
                gone = RawText() == head + tail;
                if (!gone) UndoTo(text);
            }
            Select(start, start);
        }
        if (!gone) ShowError(L"This table couldn't be deleted. Select it together with the line below it and press Delete.");
        return;
    }
    LONG inCell = CaretPos() - t->rows[r].cells[c];
    bool move = op != ID_TEQUAL && op != ID_TWIDER && op != ID_TNARROWER, ok = false, tried = false;
    {
        Freeze f;
        std::string rtf;
        TableRtf p;
        if (TakeOut(start, end, rtf) && ParseTable(rtf, p) && p.rows.size() == t->rows.size()) {
            if (!Change(p, op, r, c)) return;
            tried = true;
            DocStreamIn(gEdit, SF_RTF | SFF_SELECTION, BuildTable(p));
            std::wstring now = RawText();
            auto after = ScanTables(now);
            size_t r2, c2;
            const TableSpan* n = TableAt(after, start, &r2, &c2);
            if (n && now.size() - n->End() == tail.size() + 1 && DropExtraLine(now, tail)) {
                after = ScanTables(now);
                n = TableAt(after, start, &r2, &c2);
            }
            ok = n && n->Start() == start && n->rows.size() == p.rows.size() && !now.compare(0, head.size(), head) &&
                 EndsWith(now, tail) && n->End() + tail.size() == now.size();
            for (size_t i = 0; ok && i < p.rows.size(); i++) ok = n->rows[i].cells.size() == p.rows[i].cells.size();
            if (ok) {
                f.restore = false;
                const RowSpan& w = n->rows[r];
                LONG at = w.cells[c < w.cells.size() ? c : w.cells.size() - 1] + (move ? 0 : inCell);
                Select(at, at);
            } else UndoTo(text);
        }
    }
    if (!ok) ShowError(tried ? L"This table can't be changed that way, so it was left as it was." : L"This table is too complex to change here. You can still type in it.");
}

HMENU TableMenu() {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, 0, ID_TROWABOVE, L"Insert row &above");
    AppendMenuW(m, 0, ID_TROWBELOW, L"Insert row &below");
    AppendMenuW(m, 0, ID_TCOLLEFT, L"Insert column to the &left");
    AppendMenuW(m, 0, ID_TCOLRIGHT, L"Insert column to the &right");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, 0, ID_TWIDER, L"Make column &wider\tAlt+Right");
    AppendMenuW(m, 0, ID_TNARROWER, L"Make column &narrower\tAlt+Left");
    AppendMenuW(m, 0, ID_TEQUAL, L"Make columns &equal");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, 0, ID_TDELROW, L"&Delete row");
    AppendMenuW(m, 0, ID_TDELCOL, L"Delete &column");
    AppendMenuW(m, 0, ID_TDELTABLE, L"Delete &table");
    return m;
}

#ifdef SELFTEST
// Windows' own text control isn't here to test with, so these feed the code what it writes there.
int TableUnitChecks(std::string& log) {
    int bad = 0;
    auto check = [&](bool ok, const char* what) { log += std::string(ok ? "ok    " : "FAIL  ") + what + "\n"; bad += !ok; };
    std::wstring t = L"ab\r\xFFF9\rx\7y z\7\xFFFB\r\xFFF9\r\7\xFFF9\rin\7\xFFFB\r\r\7\xFFFB\rcd\r\xFFF9\rq\7\xFFFB\r\r";
    auto a = ScanTables(t);
    check(a.size() == 2 && a[0].rows.size() == 2 && a[0].rows[0].cells.size() == 2 && a[0].rows[1].cells.size() == 2 && a[1].rows[0].cells.size() == 1, "scan: two tables, one with a table inside a cell");
    size_t r, c;
    check(a.size() == 2 && a[0].Start() == 3 && TableAt(a, 8, &r, &c) && r == 0 && c == 1 && !TableAt(a, 1, &r, &c) && !TableAt(a, a[0].End(), &r, &c), "scan: caret position to row and column");
    check(ScanTables(L"plain \7 text\r\xFFF9 x\r").empty(), "scan: stray marks are not a table");
    check(Visible(L"a \xFDDFHYPERLINK \"http://x.y/z\"name b") == L"a name b" && Visible(L"HYPERLINK \"open") == L"HYPERLINK \"open" && Visible(L"plain") == L"plain", "links: hidden addresses don't count as text");
    std::string edge = "\\clvertalc\\clbrdrl\\brdrw10\\brdrs\\clbrdrt\\brdrw10\\brdrs\\clbrdrr\\brdrw10\\brdrs\\clbrdrb\\brdrw10\\brdrs ";
    std::string win = "{\\rtf1\\ansi\\ansicpg1252\\deff0\\nouicompat\\deflang1033{\\fonttbl{\\f0\\fnil\\fcharset0 Segoe UI;}{\\f1\\fnil Segoe UI;}}\r\n{\\*\\generator Riched20 10.0.22621}\\viewkind4\\uc1 \r\n"
        "\\trowd\\trgaph100\\trleft15\\trpaddl100\\trpaddr100\\trpaddfl3\\trpaddfr3\r\n" + edge + "\\cellx3000" + edge + "\\cellx6000 \r\n\\pard\\intbl\\widctlpar\\sl240\\slmult1\\b\\f0\\fs28 Name\\cell\\b0 caf\\'e9 {\\pict\\pngblip 0a\\cell0b}\\u8377?\\cell\\row"
        "\\trowd\\trgaph100\\trleft15\\trpaddl100\\trpaddr100\\trpaddfl3\\trpaddfr3\r\n" + edge + "\\cellx3000" + edge + "\\cellx6000 \r\n\\pard\\intbl\\widctlpar\\sl240\\slmult1 a\\par b\\cell\\i c\\i0\\cell\\row \r\n}\r\n";
    TableRtf p;
    check(ParseTable(win, p) && p.rows.size() == 2 && p.rows[0].cells.size() == 2 && p.rows[0].left == 15 && p.rows[1].cells[1].right == 6000 && p.head.find("fonttbl") != std::string::npos, "parse: a table as Windows writes it");
    check(p.rows.size() == 2 && p.rows[0].cells[0].def.find("clvertalc") != std::string::npos && p.rows[0].cells[0].def.find("\\b ") == std::string::npos && p.rows[0].cells[0].body.find("\\b\\f0\\fs28 Name") != std::string::npos, "parse: borders and text kept apart");
    TableRtf q;
    check(ParseTable(BuildTable(p), q) && q.rows.size() == 2 && q.rows[0].cells[1].body.find("\\cell0b") != std::string::npos && q.rows[1].cells[0].body.find("a\\par b") != std::string::npos, "build: comes back the same");
    int ops[] = {ID_TROWABOVE, ID_TROWBELOW, ID_TCOLLEFT, ID_TCOLRIGHT, ID_TDELROW, ID_TDELCOL};
    size_t rows[] = {3, 3, 2, 2, 1, 2}, cols[] = {2, 2, 3, 3, 2, 1};
    for (int i = 0; i < 6; i++) {
        TableRtf w = p, v;
        r = 0; c = 0;
        bool ok = Change(w, ops[i], r, c) && ParseTable(BuildTable(w), v) && v.rows.size() == rows[i] && v.rows[0].cells.size() == cols[i];
        ok = ok && w.rows.size() == rows[i];
        for (auto& x : w.rows) ok = ok && x.cells.size() == cols[i] && x.cells.back().right == 6000;
        check(ok, "change: rows, columns and total width");
    }
    TableRtf w = p; r = 0; c = 0;
    Change(w, ID_TDELCOL, r, c);
    check(w.rows[0].cells[0].body.find("Name") == std::string::npos && w.rows[0].cells[0].body.find("\\pard") != std::string::npos && w.rows[0].cells[0].body.find("caf\\'e9") != std::string::npos, "change: a deleted column takes only its own text along");
    w = p; r = 0; c = 0;
    Change(w, ID_TROWABOVE, r, c);
    check(w.rows[1].cells[1].body.find("\\b\\") != std::string::npos && w.rows[1].cells[0].body.find("\\b\\f0\\fs28 Name") != std::string::npos && w.rows[2].cells[0].body.find("\\b0") != std::string::npos && w.rows[0].cells[0].body.find("\\b") != std::string::npos && w.rows[0].cells[0].body.find("Name") == std::string::npos, "change: each cell keeps its own formatting");
    check(MarkRows(win) == win, "mark: rows Windows wrote are left as they are");
    std::string f = FitTables(win, 6000, 9000, 9000);
    check(f.find("\\cellx9000 ") != std::string::npos && f.find("\\cellx4496 ") != std::string::npos && f.find("\\cellx6000") == std::string::npos && f.find("0a\\cell0b") != std::string::npos, "fit: full-width table grows");
    check(FitTables(win, 12000, 9000, 9000) == win, "fit: a narrower table is left alone");
    check(FitTables(win, 12000, 4000, 4000).find("\\cellx4000 ") != std::string::npos, "fit: a table that is too wide shrinks");
    std::string word = "{\\rtf1\\trowd\\trleft-108\\trftsWidth3\\trwWidth9576\\clftsWidth3\\clwWidth4788\\cellx4680\\clftsWidth3\\clwWidth4788\\cellx9468\\pard\\intbl a\\cell b\\cell\\row}";
    f = FitTables(word, 0, 5000, 5000);
    check(f.find("cellx5000 ") != std::string::npos && f.find("clwWidth") == std::string::npos && f.find("\\trleft-108") != std::string::npos, "fit: a table from Word");
    return bad;
}
#endif
