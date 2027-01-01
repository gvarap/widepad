// WidePad: a small, fast rich text editor for Windows.
// Shared declarations. Plain Win32, no frameworks, one executable.
#pragma once
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <ole2.h>
#include <richedit.h>
#include <richole.h>
#include <string>
#include <vector>
#include "resource.h"

#define APP_NAME L"WidePad"
#define APP_VERSION L"1.2"
#define APP_REGKEY L"Software\\WidePad"

// ---------------------------------------------------------------- globals
extern HINSTANCE gInst;
extern HWND gFrame, gRibbon, gRuler, gWork, gClip, gEdit, gScroll, gStatus;
extern int gDpi;
extern HFONT gUiFont;

inline int S(int dp) { return MulDiv(dp, gDpi, 96); }

// ---------------------------------------------------------------- settings
// Formatting that every new file starts with.
struct Defaults {
    wchar_t face[LF_FACESIZE];
    int twips;          // font size, 20 = 1 pt
    bool bold, italic;
    DWORD color;        // COLORREF, or CLR_AUTO
    int align;          // PFA_*
    int spacing;        // line spacing in twentieths of a line, 20 = single
};
const DWORD CLR_AUTO = 0xFF000000;

struct Settings {
    Defaults def;
    int width;          // writing width in 1/1000 of the window, 300..1000
    bool ruler, status;
    RECT margins;       // print margins, 1/1000 inch
    std::vector<std::wstring> recent;
};
extern Settings gSet;
const int WIDTH_MIN = 300, WIDTH_MAX = 1000, WIDTH_START = 850;

void SettingsLoad();
void SettingsLoadDefaults();            // re-read, another window may have saved
void SettingsSaveDefaults();
void SettingsSaveView();
void SettingsSaveMargins();
void SettingsSaveWindow(HWND);
int SettingsWindowShow(HWND, int nCmdShow);
void RecentAdd(const std::wstring&);
void RecentRemove(const std::wstring&);
std::wstring DefaultsText();            // "Segoe UI, 14"
std::wstring PointText(int twips);      // 14, 10.5

// ---------------------------------------------------------------- document
void DocInit();
bool DocNew();                          // asks to save first
bool DocOpen();                         // file dialog
bool DocLoad(const std::wstring& path);
bool DocSave();
bool DocSaveAs();
bool DocSaveTo(const std::wstring& path, bool txt);
bool DocMayClose();
void DocBlank();                        // empty document with saved defaults
void DocApplyDefaults();
bool DocIsText();
const std::wstring& DocPath();
void DocMarkFormatted();
void DocPrint();
void DocPageSetup();
int DocPrintTo(HDC dc, int from, int to, bool selection, bool startDoc);
void DocInsertPicture();
bool DocInsertPictureFile(const std::wstring& path);

bool DocStreamIn(HWND edit, UINT format, const std::string& data);
bool DocStreamOut(HWND edit, UINT format, std::string& data);
HWND DocPaperCopy(int paper, bool selection);   // hidden copy whose tables fit the paper, or null

// ---------------------------------------------------------------- tables
bool InTable();                         // is the cursor in a table?
bool TableInsert(int rows, int cols);
void TableCommand(int id);              // ID_TROWABOVE ... ID_TDELTABLE
HMENU TableMenu();
void TablesRefit(bool always);          // call after the writing area changed
int TableArea();                        // widest table that fits on screen, twips
std::string FitTables(const std::string& rtf, int from, int to, int limit);
std::string TablesFromFile(const std::string& rtf);
std::string TablesToFile(const std::string& rtf);
std::string TablesToPaper(const std::string& rtf, int paper);

// ---------------------------------------------------------------- links
const LPARAM EDIT_EVENTS = ENM_CHANGE | ENM_SELCHANGE | ENM_LINK;
void LinksInit();
void LinkNotify(const ENLINK*);
void LinkOpen();
std::wstring SafeUrl(std::wstring text);        // "" when it isn't a web or mail address
std::wstring FieldTarget(const std::wstring& s, bool whole);
bool HasMessage();                              // is the status bar showing something?

// ---------------------------------------------------------------- editing
struct FmtState {
    wchar_t face[LF_FACESIZE];
    int twips;
    bool bold, italic, underline, strike, sub, sup;
    DWORD color, back;
    int align, bullet, spacing;
    int first, left, right;             // paragraph indents, twips
    bool canCut, canUndo, canRedo;
};
extern FmtState gFmt;
void FmtRead();                         // refresh gFmt and repaint what shows it
void Cmd(int id);
void SetFontFace(const wchar_t*);
void SetFontTwips(int);
void SetWritingWidth(int permille, bool final);
int GetZoom();
void SetZoom(int percent);
void SetIndents(int first, int left, int right);
void SaveCurrentAsDefault();
void SyncScroll();
void LayoutAll();
void Message(const wchar_t* text);      // status bar text
void FillSizeCombo(HWND);
bool FillFontCombo(HWND);
bool ParsePoints(const wchar_t*, int* twips);

// ---------------------------------------------------------------- windows
void RibbonRegister();
int RibbonHeight();
void RibbonRefresh(bool layout);
bool RibbonItemRect(int id, RECT* screen);
bool RibbonKey(MSG*);                   // Enter / Esc / Tab in the font boxes
bool RibbonHasFocus();
LRESULT CALLBACK RulerProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK StatusProc(HWND, UINT, WPARAM, LPARAM);
void DrawSlider(HDC, const RECT&, double pos, bool hot);
void DrawIcon(HDC, int icon, int x, int y, bool large, bool enabled);
void DefaultsDialog();
int PickColor(int id, bool highlight, DWORD* color);   // 0 cancel, 1 colour, 2 automatic
bool PickTable(int* rows, int* cols);
void ShowError(const std::wstring& text, DWORD err = 0);

// comdlg32 is loaded on first use so that it doesn't slow the start
FARPROC ComDlg(const char* name);

#ifdef SELFTEST
int RunSelfTest();
int TableUnitChecks(std::string& log);
#endif
