// Opening, saving, printing, pictures.
#include "app.h"
#include <wincodec.h>
#include <new>

enum Encoding { ENC_UTF8, ENC_UTF8BOM, ENC_UTF16LE, ENC_UTF16BE, ENC_ANSI };

static std::wstring sPath;
static bool sText;                  // plain text document
static bool sFormatted;             // plain text document that got formatting since opening
static Encoding sEnc = ENC_UTF8;
static bool sUnixLines;
static HGLOBAL sDevMode, sDevNames; // printer choice, kept while the window is open

const std::wstring& DocPath() { return sPath; }
bool DocIsText() { return sText; }
void DocMarkFormatted() { sFormatted = true; }

static const wchar_t* FileName(const std::wstring& p) {
    size_t i = p.find_last_of(L"\\/");
    return p.c_str() + (i == std::wstring::npos ? 0 : i + 1);
}
static const wchar_t* Ext(const std::wstring& p) {
    const wchar_t* n = FileName(p);
    const wchar_t* d = wcsrchr(n, L'.');
    return d ? d : L"";
}
static void SetTitle() {
    std::wstring t = sPath.empty() ? L"Document" : FileName(sPath);
    SetWindowTextW(gFrame, (t + L" - " APP_NAME).c_str());
}
static void Clean() {
    SendMessage(gEdit, EM_EMPTYUNDOBUFFER, 0, 0);
    SendMessage(gEdit, EM_SETMODIFY, FALSE, 0);
}

// ---------------------------------------------------------------- OLE host, needed for pasted pictures
struct OleHost : IRichEditOleCallback {
    STDMETHODIMP QueryInterface(REFIID r, void** p) override {
        if (r == IID_IUnknown || r == IID_IRichEditOleCallback) { *p = this; return S_OK; }
        *p = nullptr; return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return 2; }     // lives as long as the app
    STDMETHODIMP_(ULONG) Release() override { return 1; }
    STDMETHODIMP GetNewStorage(LPSTORAGE* s) override {
        ILockBytes* lb = nullptr;
        HRESULT hr = CreateILockBytesOnHGlobal(nullptr, TRUE, &lb);
        if (FAILED(hr)) return hr;
        hr = StgCreateDocfileOnILockBytes(lb, STGM_SHARE_EXCLUSIVE | STGM_CREATE | STGM_READWRITE, 0, s);
        lb->Release();
        return hr;
    }
    STDMETHODIMP GetInPlaceContext(LPOLEINPLACEFRAME*, LPOLEINPLACEUIWINDOW*, LPOLEINPLACEFRAMEINFO) override { return E_NOTIMPL; }
    STDMETHODIMP ShowContainerUI(BOOL) override { return E_NOTIMPL; }
    STDMETHODIMP QueryInsertObject(LPCLSID, LPSTORAGE, LONG) override { return S_OK; }
    STDMETHODIMP DeleteObject(LPOLEOBJECT) override { return S_OK; }
    STDMETHODIMP QueryAcceptData(LPDATAOBJECT, CLIPFORMAT*, DWORD, BOOL, HGLOBAL) override { return S_OK; }
    STDMETHODIMP ContextSensitiveHelp(BOOL) override { return E_NOTIMPL; }
    STDMETHODIMP GetClipboardData(CHARRANGE*, DWORD, LPDATAOBJECT*) override { return E_NOTIMPL; }
    STDMETHODIMP GetDragDropEffect(BOOL, DWORD, LPDWORD) override { return S_OK; }
    STDMETHODIMP GetContextMenu(WORD, LPOLEOBJECT, CHARRANGE*, HMENU*) override { return E_NOTIMPL; }
};
static OleHost sOle;

void DocInit() {
    SendMessage(gEdit, EM_EXLIMITTEXT, 0, 0x7FFFFFFE);      // the built-in limit is only 64 KB
    SendMessage(gEdit, EM_SETUNDOLIMIT, 1000, 0);
    SendMessage(gEdit, EM_SETOLECALLBACK, 0, (LPARAM)static_cast<IRichEditOleCallback*>(&sOle));
    SendMessage(gEdit, EM_SETEVENTMASK, 0, EDIT_EVENTS);
    LinksInit();
}

// ---------------------------------------------------------------- defaults
static void DefaultFormats(CHARFORMAT2W& c, PARAFORMAT2& p) {
    const Defaults& d = gSet.def;
    ZeroMemory(&c, sizeof c);
    c.cbSize = sizeof c;
    c.dwMask = CFM_FACE | CFM_CHARSET | CFM_SIZE | CFM_BOLD | CFM_ITALIC | CFM_UNDERLINE | CFM_STRIKEOUT |
               CFM_COLOR | CFM_BACKCOLOR | CFM_OFFSET | CFM_SUBSCRIPT;
    lstrcpynW(c.szFaceName, d.face, LF_FACESIZE);
    c.bCharSet = DEFAULT_CHARSET;
    c.yHeight = d.twips;
    c.dwEffects = CFE_AUTOBACKCOLOR | (d.bold ? CFE_BOLD : 0) | (d.italic ? CFE_ITALIC : 0);
    if (d.color == CLR_AUTO) c.dwEffects |= CFE_AUTOCOLOR;
    else c.crTextColor = d.color;
    ZeroMemory(&p, sizeof p);
    p.cbSize = sizeof p;
    p.dwMask = PFM_ALIGNMENT | PFM_LINESPACING | PFM_SPACEAFTER | PFM_SPACEBEFORE | PFM_STARTINDENT |
               PFM_OFFSET | PFM_RIGHTINDENT | PFM_NUMBERING;
    p.wAlignment = (WORD)d.align;
    p.bLineSpacingRule = 5;
    p.dyLineSpacing = d.spacing;
}
void DocApplyDefaults() {
    CHARFORMAT2W c; PARAFORMAT2 p;
    DefaultFormats(c, p);
    SendMessage(gEdit, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&c);
    SendMessage(gEdit, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&c);
    CHARRANGE all = {0, -1}, top = {0, 0};
    SendMessage(gEdit, EM_EXSETSEL, 0, (LPARAM)&all);
    SendMessage(gEdit, EM_SETPARAFORMAT, 0, (LPARAM)&p);
    SendMessage(gEdit, EM_EXSETSEL, 0, (LPARAM)&top);
    SendMessage(gEdit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&c);
}

// Empties the window. The saved defaults must not leak into a file that brings its own
// formatting, so plain formatting is put in place first.
static void Reset(const std::wstring& path, bool text) {
    SetWindowTextW(gEdit, L"");
    CHARFORMAT2W c = {};
    c.cbSize = sizeof c;
    c.dwMask = CFM_FACE | CFM_CHARSET | CFM_SIZE | CFM_EFFECTS2 | CFM_BACKCOLOR | CFM_COLOR | CFM_OFFSET;
    c.dwEffects = CFE_AUTOCOLOR | CFE_AUTOBACKCOLOR;
    c.yHeight = 240;
    c.bCharSet = DEFAULT_CHARSET;
    lstrcpyW(c.szFaceName, L"Times New Roman");
    PARAFORMAT2 p = {};
    p.cbSize = sizeof p;
    p.dwMask = PFM_ALL2 & ~(PFM_TABSTOPS | PFM_BORDER | PFM_SHADING | PFM_TABLE | PFM_TABLEROWDELIMITER);
    p.wAlignment = PFA_LEFT;
    SendMessage(gEdit, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&c);
    SendMessage(gEdit, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&c);
    SendMessage(gEdit, EM_SETPARAFORMAT, 0, (LPARAM)&p);
    sPath = path;
    sText = text;
    sFormatted = false;
    sEnc = ENC_UTF8;
    sUnixLines = false;
}
static void Finish() {
    Clean();
    SetTitle();
    FmtRead();
    SyncScroll();
}
void DocBlank() {
    SettingsLoadDefaults();
    Reset(L"", false);
    DocApplyDefaults();
    Finish();
}

// ---------------------------------------------------------------- streams
struct MemIn { const BYTE* p; size_t left; bool text; };
static DWORD CALLBACK StreamIn(DWORD_PTR ck, LPBYTE b, LONG cb, LONG* done) {
    MemIn* m = (MemIn*)ck;
    size_t n = m->left < (size_t)cb ? m->left : (size_t)cb;
    // keep a CR and its LF in one piece, or some versions count two line ends
    if (m->text && n > 2 && n < m->left && *(const wchar_t*)(m->p + (n &= ~(size_t)1) - 2) == L'\r') n -= 2;
    memcpy(b, m->p, n);
    m->p += n; m->left -= n;
    *done = (LONG)n;
    return 0;
}
static DWORD CALLBACK StreamOut(DWORD_PTR ck, LPBYTE b, LONG cb, LONG* done) {
    std::string* s = (std::string*)ck;
    *done = 0;
    try { s->append((char*)b, cb); } catch (const std::bad_alloc&) { return 1; }
    *done = cb;
    return 0;
}
static bool PutStream(const void* data, size_t cb, UINT format) {
    MemIn m = {(const BYTE*)data, cb, (format & SF_UNICODE) != 0};
    EDITSTREAM es = {(DWORD_PTR)&m, 0, StreamIn};
    SendMessage(gEdit, EM_STREAMIN, format, (LPARAM)&es);
    return es.dwError == 0;
}

bool DocStreamIn(HWND edit, UINT format, const std::string& data) {
    MemIn m = {(const BYTE*)data.data(), data.size(), false};
    EDITSTREAM es = {(DWORD_PTR)&m, 0, StreamIn};
    SendMessage(edit, EM_STREAMIN, format, (LPARAM)&es);
    return es.dwError == 0;
}
bool DocStreamOut(HWND edit, UINT format, std::string& data) {
    data.clear();
    EDITSTREAM es = {(DWORD_PTR)&data, 0, StreamOut};
    SendMessage(edit, EM_STREAMOUT, format, (LPARAM)&es);
    return es.dwError == 0;
}

// ---------------------------------------------------------------- open
static bool ReadAll(const std::wstring& path, std::string& out, DWORD& err) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = GetLastError(); return false; }
    LARGE_INTEGER sz = {};
    bool ok = GetFileSizeEx(h, &sz);
    if (!ok) err = GetLastError();
    else if (sz.QuadPart > 0x3FFFFFFF) { err = ERROR_FILE_TOO_LARGE; ok = false; }
    else {
        out.resize((size_t)sz.QuadPart);
        size_t at = 0;
        while (at < out.size()) {
            DWORD got = 0;
            if (!ReadFile(h, &out[at], (DWORD)(out.size() - at), &got, nullptr)) { err = GetLastError(); ok = false; break; }
            if (!got) { out.resize(at); break; }
            at += got;
        }
    }
    CloseHandle(h);
    return ok;
}

static std::wstring DecodeText(const std::string& d) {
    const BYTE* b = (const BYTE*)d.data();
    size_t n = d.size(), skip = 0;
    sEnc = ENC_UTF8;
    if (n >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) { sEnc = ENC_UTF8BOM; skip = 3; }
    else if (n >= 2 && b[0] == 0xFF && b[1] == 0xFE) sEnc = ENC_UTF16LE;
    else if (n >= 2 && b[0] == 0xFE && b[1] == 0xFF) sEnc = ENC_UTF16BE;
    std::wstring w;
    if (sEnc == ENC_UTF16LE || sEnc == ENC_UTF16BE) {
        w.resize((n - 2) / 2);
        for (size_t i = 0; i < w.size(); i++) {
            BYTE lo = b[2 + i * 2], hi = b[3 + i * 2];
            w[i] = sEnc == ENC_UTF16LE ? (wchar_t)(lo | hi << 8) : (wchar_t)(hi | lo << 8);
        }
        return w;
    }
    if (n == skip) return w;
    int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, d.data() + skip, (int)(n - skip), nullptr, 0);
    UINT cp = CP_UTF8;
    if (!len) {                             // not valid UTF-8, so an old ANSI file
        cp = CP_ACP;
        sEnc = ENC_ANSI;
        len = MultiByteToWideChar(cp, 0, d.data() + skip, (int)(n - skip), nullptr, 0);
    }
    w.resize(len);
    MultiByteToWideChar(cp, 0, d.data() + skip, (int)(n - skip), &w[0], len);
    return w;
}

static bool LoadData(const std::wstring& path, const std::string& d) {
    size_t at = d.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    bool rtf = d.compare(at, 5, "{\\rtf") == 0;
    if (!rtf && (d.compare(0, 4, "PK\x03\x04") == 0 || d.compare(0, 4, "\xD0\xCF\x11\xE0") == 0)) {
        ShowError(std::wstring(FileName(path)) + L" is a Word or other Office file. " APP_NAME L" opens .rtf and .txt files.");
        return false;
    }
    SettingsLoadDefaults();
    SendMessage(gEdit, WM_SETREDRAW, FALSE, 0);
    bool ok = true;
    if (rtf) {
        Reset(path, false);
        ok = DocStreamIn(gEdit, SF_RTF, TablesFromFile(at ? d.substr(at) : d));
        // Explorer's "New > Rich Text Document" makes a file with no text and no font.
        // Treat it as a new document, so it starts with the saved defaults too.
        if (ok && GetWindowTextLengthW(gEdit) == 0 && d.find("\\fonttbl") == std::string::npos) DocApplyDefaults();
    } else if (d.empty() && !lstrcmpiW(Ext(path), L".rtf")) {
        Reset(path, false);
        DocApplyDefaults();
    } else {
        Reset(path, true);
        std::wstring w = DecodeText(d);
        size_t lf = w.find(L'\n');
        sUnixLines = lf != std::wstring::npos && w.find(L'\r') == std::wstring::npos;
        DocApplyDefaults();                 // formats the text as it streams in
        ok = PutStream(w.data(), w.size() * sizeof(wchar_t), SF_TEXT | SF_UNICODE);
        DocApplyDefaults();
    }
    CHARRANGE top = {0, 0};
    SendMessage(gEdit, EM_EXSETSEL, 0, (LPARAM)&top);
    SendMessage(gEdit, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(gEdit, nullptr, TRUE);
    if (!ok) {
        ShowError(std::wstring(FileName(path)) + L" couldn't be read. It may be damaged.");
        DocBlank();
        return false;
    }
    Finish();
    return true;
}

bool DocLoad(const std::wstring& given) {
    wchar_t full[32768];
    DWORD n = GetFullPathNameW(given.c_str(), 32768, full, nullptr);
    std::wstring path = n && n < 32768 ? full : given;
    std::string d;
    DWORD err = 0;
    HCURSOR old = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    bool ok = false;
    try { ok = ReadAll(path, d, err); } catch (const std::bad_alloc&) { err = ERROR_NOT_ENOUGH_MEMORY; }
    if (!ok) {
        SetCursor(old);
        ShowError(std::wstring(L"Can't open ") + path, err);
        if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) RecentRemove(path);
        return false;
    }
    ok = LoadData(path, d);
    SetCursor(old);
    if (ok) RecentAdd(path);
    return ok;
}

// ---------------------------------------------------------------- save
static bool WriteAll(HANDLE h, const std::string& d) {
    size_t at = 0;
    while (at < d.size()) {
        DWORD n = 0, want = (DWORD)(d.size() - at > 0x1000000 ? 0x1000000 : d.size() - at);
        if (!WriteFile(h, d.data() + at, want, &n, nullptr) || !n) return false;
        at += n;
    }
    return FlushFileBuffers(h) != 0;
}

// Writes a temporary file next to the target and swaps it in,
// so a full disk or a crash never leaves a half-written document.
static bool SafeWrite(const std::wstring& path, const std::string& d, DWORD& err) {
    wchar_t suffix[32];
    wsprintfW(suffix, L".~%x.tmp", GetCurrentProcessId());
    std::wstring tmp = path + suffix;
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        bool ok = WriteAll(h, d);
        err = GetLastError();
        CloseHandle(h);
        if (!ok) { DeleteFileW(tmp.c_str()); return false; }
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
            ok = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
        else
            ok = ReplaceFileW(path.c_str(), tmp.c_str(), nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr) != 0;
        if (ok) return true;
        err = GetLastError();
        DeleteFileW(tmp.c_str());
        // Some folders and network drives refuse the swap: fall through to a plain write.
        if (err == ERROR_ACCESS_DENIED && (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_READONLY)) return false;
    }
    h = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { err = GetLastError(); return false; }
    bool ok = WriteAll(h, d) && SetEndOfFile(h);
    err = GetLastError();
    CloseHandle(h);
    return ok;
}

static bool EncodeText(const std::string& utf16, std::string& out, Encoding& enc) {
    std::wstring w((const wchar_t*)utf16.data(), utf16.size() / 2);
    if (sUnixLines) {
        std::wstring u;
        u.reserve(w.size());
        for (wchar_t c : w) if (c != L'\r') u += c;
        w.swap(u);
    }
    if (enc == ENC_UTF16LE || enc == ENC_UTF16BE) {
        out = enc == ENC_UTF16LE ? "\xFF\xFE" : "\xFE\xFF";
        for (wchar_t c : w) {
            char lo = (char)(c & 0xFF), hi = (char)(c >> 8);
            out += enc == ENC_UTF16LE ? lo : hi;
            out += enc == ENC_UTF16LE ? hi : lo;
        }
        return true;
    }
    out.clear();
    if (w.empty()) { if (enc == ENC_UTF8BOM) out = "\xEF\xBB\xBF"; return true; }
    if (enc == ENC_ANSI) {
        BOOL lost = FALSE;
        int n = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w.data(), (int)w.size(), nullptr, 0, nullptr, &lost);
        if (n && !lost) {
            out.resize(n);
            WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w.data(), (int)w.size(), &out[0], n, nullptr, nullptr);
            return true;
        }
        enc = ENC_UTF8;                     // new characters don't fit the old encoding
    }
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (!n) return false;
    std::string body(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &body[0], n, nullptr, nullptr);
    out = enc == ENC_UTF8BOM ? "\xEF\xBB\xBF" + body : body;
    return true;
}

bool DocSaveTo(const std::wstring& path, bool txt) {
    HCURSOR old = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    if (!txt) TablesRefit(false);
    std::string raw, bytes;
    Encoding enc = sText ? sEnc : ENC_UTF8;
    EDITSTREAM es = {(DWORD_PTR)&raw, 0, StreamOut};
    SendMessage(gEdit, EM_STREAMOUT, txt ? (SF_TEXT | SF_UNICODE) : SF_RTF, (LPARAM)&es);
    bool ok = es.dwError == 0;
    DWORD err = ok ? 0 : ERROR_NOT_ENOUGH_MEMORY;
    try {
        if (ok && txt) ok = EncodeText(raw, bytes, enc);
        else if (ok) raw = TablesToFile(raw);
    }
    catch (const std::bad_alloc&) { ok = false; err = ERROR_NOT_ENOUGH_MEMORY; }
    if (ok) ok = SafeWrite(path, txt ? bytes : raw, err);
    SetCursor(old);
    if (!ok) {
        ShowError(std::wstring(L"Couldn't save ") + path + L". Your text is still open here.", err);
        return false;
    }
    sPath = path;
    if (sText != txt) sUnixLines = false;
    sText = txt;
    sEnc = enc;
    sFormatted = false;
    SendMessage(gEdit, EM_SETMODIFY, FALSE, 0);
    SetTitle();
    RecentAdd(path);
    Message((std::wstring(L"Saved ") + FileName(path)).c_str());
    return true;
}

static bool OkToDropFormatting() {
    return MessageBoxW(gFrame, L"A .txt file keeps only the words. Fonts, colours and pictures will be lost.\n\nSave as text anyway?",
                       APP_NAME, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
}

bool DocSaveAs() {
    typedef BOOL(WINAPI * Fn)(LPOPENFILENAMEW);
    Fn fn = (Fn)ComDlg("GetSaveFileNameW");
    if (!fn) return false;
    static wchar_t file[32768];
    lstrcpynW(file, sPath.empty() ? L"Document.rtf" : FileName(sPath), 32768);
    OPENFILENAMEW o = {sizeof o};
    o.hwndOwner = gFrame;
    o.lpstrFilter = L"Rich Text (*.rtf)\0*.rtf\0Plain text (*.txt)\0*.txt\0";
    o.nFilterIndex = sText ? 2 : 1;
    o.lpstrFile = file;
    o.nMaxFile = 32768;
    o.lpstrDefExt = sText ? L"txt" : L"rtf";
    std::wstring dir = sPath.empty() ? L"" : sPath.substr(0, FileName(sPath) - sPath.c_str());
    if (!dir.empty()) o.lpstrInitialDir = dir.c_str();
    o.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_ENABLESIZING | OFN_NOREADONLYRETURN;
    if (!fn(&o)) return false;
    std::wstring path = file;
    bool txt = !lstrcmpiW(Ext(path), L".txt") || (lstrcmpiW(Ext(path), L".rtf") && o.nFilterIndex == 2);
    if (txt && (!sText || sFormatted) && !OkToDropFormatting()) return false;
    return DocSaveTo(path, txt);
}

bool DocSave() {
    if (sPath.empty()) return DocSaveAs();
    if (sText && sFormatted) {
        int r = MessageBoxW(gFrame, L"This is a .txt file, so it keeps only the words, not the formatting you added.\n\n"
                                    L"Save it as rich text (.rtf) instead, to keep the formatting?",
                            APP_NAME, MB_YESNOCANCEL | MB_ICONQUESTION);
        if (r == IDCANCEL) return false;
        if (r == IDYES) {
            std::wstring keep = sPath;
            size_t cut = sPath.size() - wcslen(Ext(sPath));
            sPath = sPath.substr(0, cut) + L".rtf";
            sText = false;
            if (DocSaveAs()) return true;
            sPath = keep;
            sText = true;
            return false;
        }
    }
    return DocSaveTo(sPath, sText);
}

bool DocMayClose() {
    if (!SendMessage(gEdit, EM_GETMODIFY, 0, 0)) return true;
    std::wstring q = std::wstring(L"Save changes to ") + (sPath.empty() ? L"Document" : FileName(sPath)) + L"?";
    int r = MessageBoxW(gFrame, q.c_str(), APP_NAME, MB_YESNOCANCEL | MB_ICONQUESTION);
    return r == IDNO || (r == IDYES && DocSave());
}
bool DocNew() {
    if (!DocMayClose()) return false;
    DocBlank();
    return true;
}
bool DocOpen() {
    if (!DocMayClose()) return false;
    typedef BOOL(WINAPI * Fn)(LPOPENFILENAMEW);
    Fn fn = (Fn)ComDlg("GetOpenFileNameW");
    if (!fn) return false;
    static wchar_t file[32768];
    file[0] = 0;
    OPENFILENAMEW o = {sizeof o};
    o.hwndOwner = gFrame;
    o.lpstrFilter = L"Documents (*.rtf;*.txt)\0*.rtf;*.txt\0Rich Text (*.rtf)\0*.rtf\0Plain text (*.txt)\0*.txt\0All files\0*.*\0";
    o.lpstrFile = file;
    o.nMaxFile = 32768;
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_ENABLESIZING;
    return fn(&o) && DocLoad(file);
}

// ---------------------------------------------------------------- pictures
struct ImageParams { LONG cx, cy, ascent, type; LPCWSTR alt; IStream* stream; };   // RICHEDIT_IMAGE_PARAMETERS

static int TextLength() {
    GETTEXTLENGTHEX g = {GTL_NUMCHARS | GTL_PRECISE, 1200};
    return (int)SendMessage(gEdit, EM_GETTEXTLENGTHEX, (WPARAM)&g, 0);
}
static HRESULT InsertAsRtf(IStream* st, bool jpeg, UINT w, UINT h, LONG cx, LONG cy) {
    STATSTG ss = {};
    HGLOBAL mem = nullptr;
    HRESULT hr = st->Stat(&ss, STATFLAG_NONAME);
    if (SUCCEEDED(hr)) hr = GetHGlobalFromStream(st, &mem);
    if (FAILED(hr)) return hr;
    const BYTE* b = (const BYTE*)GlobalLock(mem);
    size_t n = (size_t)ss.cbSize.QuadPart;
    std::string r = std::string("{\\rtf1{\\pict") + (jpeg ? "\\jpegblip" : "\\pngblip") + "\\picw" + std::to_string(w) + "\\pich" + std::to_string(h) +
                    "\\picwgoal" + std::to_string(MulDiv(cx, 1440, 2540)) + "\\pichgoal" + std::to_string(MulDiv(cy, 1440, 2540)) + "\n";
    r.reserve(r.size() + n * 2 + 4);
    for (size_t i = 0; i < n; i++) { r += "0123456789abcdef"[b[i] >> 4]; r += "0123456789abcdef"[b[i] & 15]; }
    r += "}}";
    GlobalUnlock(mem);
    return PutStream(r.data(), r.size(), SF_RTF | SFF_SELECTION) ? S_OK : E_FAIL;
}

bool DocInsertPictureFile(const std::wstring& path) {
    IWICImagingFactory* f = nullptr;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* fr = nullptr;
    IStream* st = nullptr;
    UINT w = 0, h = 0;
    double dx = 96, dy = 96;
    bool jpeg = false;
    // Read the whole file into memory, so the picture file isn't kept locked.
    std::string d;
    DWORD err = 0;
    HGLOBAL mem = nullptr;
    HRESULT hr = ReadAll(path, d, err) ? S_OK : HRESULT_FROM_WIN32(err);
    if (SUCCEEDED(hr)) hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f));
    if (SUCCEEDED(hr)) {
        mem = GlobalAlloc(GMEM_MOVEABLE, d.size() ? d.size() : 1);
        if (mem) { memcpy(GlobalLock(mem), d.data(), d.size()); GlobalUnlock(mem); }
        hr = mem ? CreateStreamOnHGlobal(mem, TRUE, &st) : E_OUTOFMEMORY;
    }
    if (SUCCEEDED(hr)) hr = f->CreateDecoderFromStream(st, nullptr, WICDecodeMetadataCacheOnDemand, &dec);
    if (SUCCEEDED(hr)) hr = dec->GetFrame(0, &fr);
    if (SUCCEEDED(hr)) hr = fr->GetSize(&w, &h);
    if (SUCCEEDED(hr)) {
        if (FAILED(fr->GetResolution(&dx, &dy)) || dx < 30 || dy < 30 || dx > 1200 || dy > 1200) dx = dy = 96;
        GUID kind = {};
        dec->GetContainerFormat(&kind);
        jpeg = kind == GUID_ContainerFormatJpeg;
        if (!jpeg && kind != GUID_ContainerFormatPng) {      // rich text stores PNG and JPEG
            IStream* png = nullptr;
            IWICBitmapEncoder* enc = nullptr;
            IWICBitmapFrameEncode* fe = nullptr;
            hr = CreateStreamOnHGlobal(nullptr, TRUE, &png);
            if (SUCCEEDED(hr)) hr = f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc);
            if (SUCCEEDED(hr)) hr = enc->Initialize(png, WICBitmapEncoderNoCache);
            if (SUCCEEDED(hr)) hr = enc->CreateNewFrame(&fe, nullptr);
            if (SUCCEEDED(hr)) hr = fe->Initialize(nullptr);
            if (SUCCEEDED(hr)) hr = fe->WriteSource(fr, nullptr);
            if (SUCCEEDED(hr)) hr = fe->Commit();
            if (SUCCEEDED(hr)) hr = enc->Commit();
            if (fe) fe->Release();
            if (enc) enc->Release();
            if (SUCCEEDED(hr)) { fr->Release(); fr = nullptr; dec->Release(); dec = nullptr; st->Release(); st = png; }
            else if (png) png->Release();
        }
    }
    if (SUCCEEDED(hr)) {
        double cx = w * 2540.0 / dx, cy = h * 2540.0 / dy;  // 1/100 mm
        RECT rc;
        GetClientRect(gClip, &rc);
        double room = rc.right * 2540.0 / gDpi * 100 / GetZoom() * 0.97;
        if (cx > room) { cy *= room / cx; cx = room; }      // never wider than the writing area
        LARGE_INTEGER zero = {};
        st->Seek(zero, STREAM_SEEK_SET, nullptr);
        ImageParams ip = {(LONG)(cx + .5), (LONG)(cy + .5), 0, TA_BASELINE, L"", st};
        CHARRANGE sel;
        SendMessage(gEdit, EM_EXGETSEL, 0, (LPARAM)&sel);
        int before = TextLength();
        hr = (HRESULT)SendMessage(gEdit, EM_INSERTIMAGE, 0, (LPARAM)&ip);
        if (FAILED(hr) || TextLength() != before - (sel.cpMax - sel.cpMin) + 1) {
            // The control didn't take it that way, so hand the picture over as rich text.
            SendMessage(gEdit, EM_EXSETSEL, 0, (LPARAM)&sel);
            hr = InsertAsRtf(st, jpeg, w, h, ip.cx, ip.cy);
            if (SUCCEEDED(hr) && TextLength() == before - (sel.cpMax - sel.cpMin)) hr = E_FAIL;
        }
    }
    if (fr) fr->Release();
    if (dec) dec->Release();
    if (st) st->Release();
    else if (mem) GlobalFree(mem);
    if (f) f->Release();
    if (FAILED(hr)) { ShowError(std::wstring(L"Couldn't insert ") + FileName(path) + L". It may not be a picture " APP_NAME L" can read."); return false; }
    return true;
}

void DocInsertPicture() {
    if (sText) { Message(L"A .txt file can't hold pictures. Save it as .rtf first."); return; }
    typedef BOOL(WINAPI * Fn)(LPOPENFILENAMEW);
    Fn fn = (Fn)ComDlg("GetOpenFileNameW");
    if (!fn) return;
    static wchar_t file[32768];
    file[0] = 0;
    OPENFILENAMEW o = {sizeof o};
    o.hwndOwner = gFrame;
    o.lpstrFilter = L"Pictures\0*.png;*.jpg;*.jpeg;*.jfif;*.bmp;*.gif;*.tif;*.tiff;*.webp;*.ico\0All files\0*.*\0";
    o.lpstrFile = file;
    o.nMaxFile = 32768;
    o.lpstrTitle = L"Insert picture";
    o.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_ENABLESIZING;
    if (fn(&o)) DocInsertPictureFile(file);
}

// ---------------------------------------------------------------- printing
// Tables on screen can be wider than paper. When one is, a hidden copy with narrower tables is printed instead.
HWND DocPaperCopy(int paper, bool selection) {
    if (sText) return nullptr;
    std::string raw;
    if (!DocStreamOut(gEdit, SF_RTF | (selection ? SFF_SELECTION : 0), raw)) return nullptr;
    std::string fit = TablesToPaper(raw, paper);
    if (fit == raw) return nullptr;
    HWND h = CreateWindowW(MSFTEDIT_CLASS, nullptr, WS_CHILD | ES_MULTILINE, 0, 0, 800, 600, gFrame, nullptr, gInst, nullptr);
    if (!h) return nullptr;
    SendMessage(h, EM_EXLIMITTEXT, 0, 0x7FFFFFFE);
    SendMessage(h, EM_SETOLECALLBACK, 0, (LPARAM)static_cast<IRichEditOleCallback*>(&sOle));
    if (DocStreamIn(h, SF_RTF, fit)) return h;
    DestroyWindow(h);
    return nullptr;
}

// The paper's own size and margins are used, whatever the writing width on screen is.
// Returns the number of pages, or -1 when printing failed.
int DocPrintTo(HDC dc, int from, int to, bool selection, bool startDoc) {
    int lx = GetDeviceCaps(dc, LOGPIXELSX), ly = GetDeviceCaps(dc, LOGPIXELSY);
    int pw = GetDeviceCaps(dc, PHYSICALWIDTH), ph = GetDeviceCaps(dc, PHYSICALHEIGHT);
    if (!pw || !ph) { pw = GetDeviceCaps(dc, HORZRES); ph = GetDeviceCaps(dc, VERTRES); }
    int ox = GetDeviceCaps(dc, PHYSICALOFFSETX), oy = GetDeviceCaps(dc, PHYSICALOFFSETY);
    auto tx = [&](int px) { return MulDiv(px, 1440, lx); };
    auto ty = [&](int px) { return MulDiv(px, 1440, ly); };
    const RECT& m = gSet.margins;
    FORMATRANGE fr = {};
    fr.hdc = fr.hdcTarget = dc;
    fr.rcPage = {0, 0, tx(pw), ty(ph)};
    RECT rc = {MulDiv(m.left, 1440, 1000) - tx(ox), MulDiv(m.top, 1440, 1000) - ty(oy),
               tx(pw) - MulDiv(m.right, 1440, 1000) - tx(ox), ty(ph) - MulDiv(m.bottom, 1440, 1000) - ty(oy)};
    if (rc.left < 0) rc.left = 0;
    if (rc.top < 0) rc.top = 0;
    if (rc.right - rc.left < 720 || rc.bottom - rc.top < 720) {
        ShowError(L"The print margins leave no room for text on this paper. Check File > Page setup.");
        return -1;
    }
    HWND copy = DocPaperCopy(rc.right - rc.left - 30, selection), ed = copy ? copy : gEdit;
    GETTEXTLENGTHEX gl = {GTL_NUMCHARS | GTL_PRECISE, 1200};
    LONG end = (LONG)SendMessage(ed, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
    LONG at = 0;
    if (selection && !copy) {
        CHARRANGE s;
        SendMessage(gEdit, EM_EXGETSEL, 0, (LPARAM)&s);
        at = s.cpMin; end = s.cpMax < end ? s.cpMax : end;
    }
    std::wstring name = sPath.empty() ? L"Document" : FileName(sPath);
    DOCINFOW di = {sizeof di, name.c_str()};
    bool ok = !startDoc || StartDocW(dc, &di) > 0;
    int page = 0;
    SendMessage(ed, EM_FORMATRANGE, FALSE, 0);
    while (ok) {
        page++;
        if (to && page > to) { page--; break; }
        bool draw = page >= from;
        if (draw && startDoc && StartPage(dc) <= 0) { ok = false; break; }
        fr.rc = rc;
        fr.chrg = {at, end};
        LONG next = (LONG)SendMessage(ed, EM_FORMATRANGE, draw, (LPARAM)&fr);
        if (draw && startDoc && EndPage(dc) <= 0) { ok = false; break; }
        if (next <= at || next >= end) break;
        at = next;
    }
    SendMessage(ed, EM_FORMATRANGE, FALSE, 0);
    if (copy) DestroyWindow(copy);
    if (startDoc) { if (ok) EndDoc(dc); else AbortDoc(dc); }
    return ok ? page : -1;
}

void DocPrint() {
    typedef BOOL(WINAPI * Fn)(LPPRINTDLGW);
    Fn fn = (Fn)ComDlg("PrintDlgW");
    if (!fn) return;
    CHARRANGE s;
    SendMessage(gEdit, EM_EXGETSEL, 0, (LPARAM)&s);
    PRINTDLGW p = {sizeof p};
    p.hwndOwner = gFrame;
    p.hDevMode = sDevMode;
    p.hDevNames = sDevNames;
    p.Flags = PD_RETURNDC | PD_ALLPAGES | PD_USEDEVMODECOPIESANDCOLLATE | (s.cpMin == s.cpMax ? PD_NOSELECTION : 0);
    p.nFromPage = p.nToPage = 1;
    p.nMinPage = 1;
    p.nMaxPage = 0xFFFF;
    p.nCopies = 1;
    BOOL ok = fn(&p);
    sDevMode = p.hDevMode;
    sDevNames = p.hDevNames;
    if (!ok || !p.hDC) return;
    bool range = p.Flags & PD_PAGENUMS;
    int n = DocPrintTo(p.hDC, range ? p.nFromPage : 1, range ? p.nToPage : 0, p.Flags & PD_SELECTION, true);
    DeleteDC(p.hDC);
    if (n < 0) ShowError(L"The document didn't print. Check the printer and try again.");
}

void DocPageSetup() {
    typedef BOOL(WINAPI * Fn)(LPPAGESETUPDLGW);
    Fn fn = (Fn)ComDlg("PageSetupDlgW");
    if (!fn) return;
    PAGESETUPDLGW p = {sizeof p};
    p.hwndOwner = gFrame;
    p.hDevMode = sDevMode;
    p.hDevNames = sDevNames;
    p.Flags = PSD_INTHOUSANDTHSOFINCHES | PSD_MARGINS;
    p.rtMargin = gSet.margins;
    BOOL ok = fn(&p);
    sDevMode = p.hDevMode;
    sDevNames = p.hDevNames;
    if (!ok) return;
    gSet.margins = p.rtMargin;
    SettingsSaveMargins();
}
