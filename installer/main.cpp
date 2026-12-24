// Puts the newest MetroHack in Geometry Dash's Geode folder. It writes that one file
// and never asks for administrator rights. It asks MetroHack's website which version is
// the newest, and downloads that if it is newer than the copy inside this program, so
// the program itself never needs updating. Opening it updates an installed MetroHack.
//
// Without a window, for scripts:  MetroHack-Installer.exe --install|--remove [game folder]
// The exit code is the Result below.

#include "Steam.hpp"
#include "core/Version.hpp"

#include <windows.h>
#include <objidl.h>

#include <algorithm>
using std::max;
using std::min;
#include <gdiplus.h>

#include <bcrypt.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <tlhelp32.h>
#include <winhttp.h>

#include <atomic>
#include <cwchar>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <thread>

namespace fs = std::filesystem;

namespace {

constexpr wchar_t ModFile[] = L"metrohack.menu.geode";
constexpr wchar_t GameExe[] = L"GeometryDash.exe";
constexpr wchar_t GeodeSite[] = L"https://geode-sdk.org/install";

enum Result { Done = 0, NoGame = 1, NoGeode = 2, GameOpen = 3, NotAllowed = 4, Failed = 5, BadDownload = 6 };

// ---- Finding the game ----

std::wstring wide(std::string const& text) {
    int const size = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    std::wstring out(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), out.data(), size);
    return out;
}

std::string readText(fs::path const& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

bool isGame(fs::path const& folder) {
    std::error_code error;
    return !folder.empty() && fs::is_regular_file(folder / GameExe, error);
}

bool hasGeode(fs::path const& game) {
    std::error_code error;
    return fs::is_regular_file(game / L"Geode.dll", error);
}

fs::path modPath(fs::path const& game) { return game / L"geode" / L"mods" / ModFile; }

bool isInstalled(fs::path const& game) {
    std::error_code error;
    return fs::is_regular_file(modPath(game), error);
}

fs::path registryPath(HKEY root, wchar_t const* key, wchar_t const* value) {
    wchar_t text[MAX_PATH * 4];
    DWORD size = sizeof text;
    return RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, text, &size) == ERROR_SUCCESS ? fs::path(text) : fs::path();
}

fs::path findGame() {
    auto steam = registryPath(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath");
    if (steam.empty()) steam = registryPath(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath");
    if (steam.empty()) return {};

    std::vector<fs::path> libraries{steam};
    for (auto const& path : metro::steam::libraries(readText(steam / L"steamapps" / L"libraryfolders.vdf")))
        libraries.emplace_back(wide(path));
    for (auto const& library : libraries) {
        auto const apps = library / L"steamapps";
        auto const name = metro::steam::installFolder(readText(apps / L"appmanifest_322170.acf"));
        if (name.empty()) continue;
        if (auto game = apps / L"common" / wide(name); isGame(game)) return game.make_preferred();
    }
    return {};
}

bool gameIsOpen() {
    HANDLE const list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (list == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W entry{.dwSize = sizeof entry};
    bool open = false;
    for (BOOL more = Process32FirstW(list, &entry); more && !open; more = Process32NextW(list, &entry))
        open = _wcsicmp(entry.szExeFile, GameExe) == 0;
    CloseHandle(list);
    return open;
}

// ---- Installing ----

Result reason(DWORD error) { return error == ERROR_ACCESS_DENIED || error == ERROR_WRITE_PROTECT ? NotAllowed : Failed; }

Result check(fs::path const& game) {
    if (!isGame(game)) return NoGame;
    if (!hasGeode(game)) return NoGeode;
    return gameIsOpen() ? GameOpen : Done;
}

// ---- The newest version ----

constexpr std::wstring_view Site = METROHACK_SITE; ///< empty: no website yet, so never go online

struct Release {
    std::string version, sha256;
    bool builtIn = true; ///< the copy inside this program
};

struct Newest {
    Release release;
    bool asked = false;    ///< there is a website to ask
    bool answered = false; ///< and it gave a proper answer
};

std::string sha256(std::string_view data) {
    unsigned char hash[32];
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, PUCHAR(data.data()), ULONG(data.size()), hash, sizeof hash) < 0) return {};
    std::string out;
    for (auto const byte : hash) {
        out += "0123456789abcdef"[byte >> 4];
        out += "0123456789abcdef"[byte & 15];
    }
    return out;
}

/// A file from the website, or nothing if it did not arrive whole or is over `limit` bytes.
std::optional<std::string> fetch(std::wstring_view path, size_t limit) {
    struct Close {
        using pointer = HINTERNET;
        void operator()(HINTERNET handle) const { WinHttpCloseHandle(handle); }
    };
    using Handle = std::unique_ptr<HINTERNET, Close>;

    std::wstring const address = std::wstring(Site) + std::wstring(path);
    wchar_t host[256], file[1024];
    URL_COMPONENTS parts{.dwStructSize = sizeof parts, .lpszHostName = host, .dwHostNameLength = DWORD(std::size(host)),
                         .lpszUrlPath = file, .dwUrlPathLength = DWORD(std::size(file))};
    if (!WinHttpCrackUrl(address.c_str(), 0, 0, &parts)) return {};
    Handle const session(WinHttpOpen(L"MetroHack-Installer", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0));
    if (!session) return {};
    WinHttpSetTimeouts(session.get(), 6000, 6000, 10000, 10000);
    Handle const server(WinHttpConnect(session.get(), host, parts.nPort, 0));
    if (!server) return {};
    Handle const request(WinHttpOpenRequest(server.get(), L"GET", file, nullptr, nullptr, nullptr,
                                            WINHTTP_FLAG_REFRESH | (parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)));
    if (!request || !WinHttpSendRequest(request.get(), nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(request.get(), nullptr)) return {};
    DWORD status = 0, size = sizeof status;
    WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr);
    if (status != 200) return {};
    std::string data;
    char part[16384];
    for (DWORD got = 0;;) {
        if (!WinHttpReadData(request.get(), part, sizeof part, &got)) return {};
        if (!got) return data;
        if (data.size() + got > limit) return {};
        data.append(part, got);
    }
}

std::string_view builtInMod() {
    HRSRC const found = FindResourceW(nullptr, L"MOD", RT_RCDATA);
    HGLOBAL const loaded = found ? LoadResource(nullptr, found) : nullptr;
    void const* const data = loaded ? LockResource(loaded) : nullptr;
    return data ? std::string_view(static_cast<char const*>(data), SizeofResource(nullptr, found)) : std::string_view();
}

Newest findNewest() {
    Newest out{{METRO_VERSION, sha256(builtInMod()), true}};
    if (Site.empty()) return out;
    out.asked = true;
    auto const text = fetch(L"/version.json", 4096);
    if (!text) return out;
    // It is JSON, but plain "name": "text" pairs read the same as in Steam's files.
    auto const version = metro::steam::values(*text, "version"), hash = metro::steam::values(*text, "sha256");
    if (version.empty() || hash.empty() || hash[0].size() != 64 || !metro::parseVersion(version[0])) return out;
    out.answered = true;
    if (metro::isNewer(version[0], out.release.version)) out.release = {version[0], hash[0], false};
    return out;
}

/// Whether the installed file is exactly this release.
bool isCurrent(fs::path const& game, Release const& release) { return sha256(readText(modPath(game))) == release.sha256; }

Result install(fs::path const& game, Release const& release, std::atomic<bool> const* cancelled = nullptr) {
    if (auto const problem = check(game)) return problem;
    std::string downloaded;
    std::string_view data = builtInMod();
    if (!release.builtIn) {
        if (auto file = fetch(L"/download/metrohack.menu.geode", 64 << 20)) downloaded = std::move(*file);
        data = downloaded;
        if (sha256(data) != release.sha256) return BadDownload;
        if (gameIsOpen()) return GameOpen; // it may have been started meanwhile
    }
    if (data.empty()) return Failed;
    if (cancelled && *cancelled) return Failed;

    auto const target = modPath(game);
    std::error_code error;
    fs::create_directories(target.parent_path(), error);
    if (error) return reason(DWORD(error.value()));

    // Written beside the old file and then swapped in, so a full disk or a power
    // cut never leaves half a mod behind.
    auto part = target;
    part += L".new";
    HANDLE const file = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    // Protected folders and antivirus programs report all sorts of errors here, even "not found".
    if (file == INVALID_HANDLE_VALUE) return NotAllowed;
    DWORD written = 0;
    bool good = WriteFile(file, data.data(), DWORD(data.size()), &written, nullptr) && written == data.size() && FlushFileBuffers(file);
    DWORD code = good ? 0 : GetLastError();
    CloseHandle(file);
    if (good && !MoveFileExW(part.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        code = GetLastError();
        good = false;
    }
    if (good) return Done;
    DeleteFileW(part.c_str());
    return reason(code);
}

Result removeMod(fs::path const& game) {
    if (!isGame(game)) return NoGame;
    if (gameIsOpen()) return GameOpen;
    if (DeleteFileW(modPath(game).c_str())) return Done;
    DWORD const code = GetLastError();
    return code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND ? Done : reason(code);
}

// ---- The window ----

constexpr COLORREF Ink = RGB(11, 14, 20), Panel = RGB(31, 34, 38), Row = RGB(58, 64, 71);
constexpr COLORREF Mint = RGB(77, 245, 225), Teal = RGB(0, 168, 160), Paper = RGB(238, 246, 245), Quiet = RGB(170, 182, 186);
constexpr int Width = 620, Height = 360, Side = 210, Left = Side + 28, Inner = Width - Left - 28;
enum Id { Main = IDOK, Change = 101, Remove = 102 };

HWND g_window, g_main, g_change, g_remove;
HFONT g_title, g_text, g_strong;
fs::path g_game;
std::wstring g_heading, g_message;
bool g_updating = false;
enum class Next { Choose, GetGeode, Install, LookAgain, Close, Wait } g_next;
int g_dpi = 96;

// One job at a time runs beside the window, and reports back with these messages.
constexpr UINT FoundNewest = WM_APP + 1, Installed = WM_APP + 2;
std::thread g_job;
std::atomic<bool> g_cancelled = false;
std::optional<Newest> g_newest; ///< empty until the website has answered or failed to

int px(int size) { return MulDiv(size, g_dpi, 96); }

void show(std::wstring heading, std::wstring message, Next next, wchar_t const* button, bool done = false) {
    g_heading = std::move(heading);
    g_message = std::move(message);
    g_next = next;
    SetWindowTextW(g_main, button);
    bool const here = isGame(g_game);
    ShowWindow(g_main, next == Next::Wait ? SW_HIDE : SW_SHOW);
    ShowWindow(g_change, here && next != Next::Wait && next != Next::Choose && !done ? SW_SHOW : SW_HIDE);
    ShowWindow(g_remove, here && next != Next::Wait && next != Next::GetGeode && !done && isInstalled(g_game) ? SW_SHOW : SW_HIDE);
    if (next != Next::Wait && !IsWindowVisible(GetFocus())) SetFocus(g_main);
    InvalidateRect(g_window, nullptr, FALSE);
    InvalidateRect(g_main, nullptr, FALSE);
}

std::wstring version() { return wide(g_newest->release.version); }

template <class Work>
void startJob(Work work) {
    if (g_job.joinable()) g_job.join();
    g_job = std::thread(std::move(work));
}

void look() {
    g_newest.reset();
    startJob([] { PostMessageW(g_window, FoundNewest, 0, LPARAM(new Newest(findNewest()))); });
}

void startInstall() {
    g_updating = isInstalled(g_game);
    show(g_updating ? L"Updating MetroHack" : L"Installing MetroHack", L"This only takes a moment.", Next::Wait, L"");
    startJob([game = g_game, release = g_newest->release] { PostMessageW(g_window, Installed, WPARAM(install(game, release, &g_cancelled)), 0); });
}

void refresh() {
    if (!isGame(g_game))
        show(L"Where is Geometry Dash?", L"It wasn’t found by itself. In Steam, right-click the game, then choose Manage and Browse local files to see where it is.",
             Next::Choose, L"Choose folder");
    else if (!hasGeode(g_game))
        show(L"Geode comes first", L"MetroHack runs on the free Geode mod loader, which isn’t in this folder yet. Install it, open the game once, close it, then come back here.",
             Next::GetGeode, L"Get Geode");
    else if (!g_newest)
        show(L"One moment", L"Looking for the newest version…", Next::Wait, L"");
    else if (!isInstalled(g_game))
        show(L"Ready to install", L"MetroHack " + version() + L" will be added to your Geode mods.", Next::Install, L"Install");
    else if (isCurrent(g_game, g_newest->release))
        show(L"MetroHack is up to date", L"You have version " + version() + L".", Next::Close, L"Close");
    else if (g_newest->asked && !g_newest->answered) // the installed one may well be newer than ours
        show(L"Couldn’t check for updates", L"MetroHack’s website didn’t answer. Check your internet connection, then try again.", Next::LookAgain, L"Try again");
    else if (g_newest->answered && !gameIsOpen())
        startInstall();
    else
        show(L"Ready to update", (gameIsOpen() ? L"Close Geometry Dash first. " : L"") + (L"MetroHack " + version()) + L" replaces the one you have, and your settings stay.", Next::Install, L"Update");
}

void report(Result result, wchar_t const* heading, wchar_t const* message) {
    switch (result) {
        case Done: return show(heading, message, Next::Close, L"Close", true);
        case GameOpen: return show(L"Geometry Dash is open", L"Close the game, then try again.", Next::Install, L"Try again");
        case NotAllowed:
            return show(L"Windows said no", L"This app isn’t allowed to change that folder. Close it, right-click it and choose Run as administrator, or put the mod file in by hand.",
                        Next::Install, L"Try again");
        case Failed:
            return show(L"That didn’t work", L"The file couldn’t be written. Check that the disk isn’t full, then try again.", Next::Install, L"Try again");
        case BadDownload:
            return show(L"The download didn’t arrive", L"Nothing was changed. Check your internet connection, then try again.", Next::LookAgain, L"Try again");
        default: return refresh();
    }
}

void chooseFolder() {
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return;
    dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    dialog->SetTitle(L"Choose the Geometry Dash folder");
    IShellItem* item = nullptr;
    PWSTR path = nullptr;
    if (SUCCEEDED(dialog->Show(g_window)) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        fs::path const chosen = path;
        if (isGame(chosen)) {
            g_game = chosen;
            refresh();
        } else {
            show(L"That isn’t the game’s folder", L"Choose the folder that has GeometryDash.exe in it.", Next::Choose, L"Choose folder");
        }
    }
    CoTaskMemFree(path);
    if (item) item->Release();
    dialog->Release();
}

void press(int id) {
    if (id == Change) return chooseFolder();
    if (id == Remove) return report(removeMod(g_game), L"Removed", L"MetroHack is gone from your Geode mods.");
    switch (g_next) {
        case Next::Choose: return chooseFolder();
        case Next::GetGeode: ShellExecuteW(g_window, L"open", GeodeSite, nullptr, nullptr, SW_SHOWNORMAL); return;
        case Next::Install: return startInstall();
        case Next::LookAgain:
            look();
            return refresh();
        case Next::Wait: return;
        case Next::Close: DestroyWindow(g_window); return;
    }
}

void text(HDC dc, HFONT font, COLORREF color, std::wstring const& words, RECT box, UINT format) {
    SelectObject(dc, font);
    SetTextColor(dc, color);
    DrawTextW(dc, words.c_str(), -1, &box, format | DT_NOPREFIX);
}

RECT area(int x, int y, int width, int height) { return {px(x), px(y), px(x + width), px(y + height)}; }

void paint(HDC dc) {
    RECT const all = area(0, 0, Width, Height);
    SetDCBrushColor(dc, Panel);
    FillRect(dc, &all, HBRUSH(GetStockObject(DC_BRUSH)));
    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::LinearGradientBrush const teal(Gdiplus::Point(0, -1), Gdiplus::Point(0, px(Height)), Gdiplus::Color(77, 245, 225), Gdiplus::Color(0, 168, 160));
        g.FillRectangle(&teal, 0, 0, px(Side), px(Height));
        // The logo's M, one unit high.
        constexpr float mark[][2] = {{.42f, .5248f}, {.84f, 0}, {.84f, .8815f}, {.6427f, 1}, {.6427f, .5624f}, {.42f, .8406f}, {.1973f, .5624f}, {.1973f, 1}, {0, .8815f}, {0, 0}};
        Gdiplus::PointF points[std::size(mark)];
        for (size_t i = 0; i < std::size(mark); ++i)
            points[i] = {(24 + mark[i][0] * 193) * g_dpi / 96, (Height - 28 - 193 + mark[i][1] * 193) * g_dpi / 96};
        Gdiplus::SolidBrush const ink(Gdiplus::Color(11, 14, 20));
        g.FillPolygon(&ink, points, int(std::size(points)));
    }
    SetBkMode(dc, TRANSPARENT);
    text(dc, g_strong, Ink, L"MetroHack", area(24, 24, Side - 30, 26), DT_SINGLELINE);
    text(dc, g_text, Ink, g_newest ? L"Version " + version() : L"", area(24, 48, Side - 30, 24), DT_SINGLELINE);
    text(dc, g_title, Paper, g_heading, area(Left, 26, Inner, 40), DT_SINGLELINE | DT_END_ELLIPSIS);
    text(dc, g_text, Paper, g_message, area(Left, 74, Inner, 100), DT_WORDBREAK);
    if (isGame(g_game)) {
        text(dc, g_text, Quiet, L"Game folder", area(Left, 182, Inner, 22), DT_SINGLELINE);
        text(dc, g_text, Paper, g_game.wstring(), area(Left, 204, Inner, 24), DT_SINGLELINE | DT_PATH_ELLIPSIS);
    }
}

void drawButton(DRAWITEMSTRUCT const& item) {
    bool const primary = item.CtlID == Main, down = item.itemState & ODS_SELECTED;
    SetDCBrushColor(item.hDC, primary ? (down ? Teal : Mint) : (down ? Ink : Row));
    FillRect(item.hDC, &item.rcItem, HBRUSH(GetStockObject(DC_BRUSH)));
    wchar_t label[64];
    GetWindowTextW(item.hwndItem, label, int(std::size(label)));
    SetBkMode(item.hDC, TRANSPARENT);
    text(item.hDC, primary ? g_strong : g_text, primary ? Ink : Paper, label, item.rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if ((item.itemState & ODS_FOCUS) && !(item.itemState & ODS_NOFOCUSRECT)) {
        RECT ring = item.rcItem;
        InflateRect(&ring, -px(3), -px(3));
        SetTextColor(item.hDC, RGB(0, 0, 0));
        DrawFocusRect(item.hDC, &ring);
    }
}

LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
        case WM_COMMAND:
            if (w == IDCANCEL) DestroyWindow(window);
            else if (HIWORD(w) == BN_CLICKED) press(LOWORD(w));
            return 0;
        case WM_ACTIVATE: // back from installing Geode, perhaps
            if (LOWORD(w) != WA_INACTIVE && g_next == Next::GetGeode && hasGeode(g_game)) refresh();
            break;
        case FoundNewest:
            g_newest = *std::unique_ptr<Newest>(reinterpret_cast<Newest*>(l));
            // Leave a message about a wrong folder where it is.
            if (g_next == Next::Wait) refresh();
            return 0;
        case Installed:
            if (g_updating) report(Result(w), L"MetroHack is updated", (L"You now have version " + version() + L". Your settings are as you left them.").c_str());
            else report(Result(w), L"MetroHack is installed", L"Start Geometry Dash and press Tab to open the menu.");
            return 0;
        case WM_DRAWITEM: drawButton(*reinterpret_cast<DRAWITEMSTRUCT const*>(l)); return TRUE;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC const dc = BeginPaint(window, &ps);
            HDC const memory = CreateCompatibleDC(dc);
            HBITMAP const bitmap = CreateCompatibleBitmap(dc, px(Width), px(Height));
            auto const before = SelectObject(memory, bitmap);
            paint(memory);
            BitBlt(dc, 0, 0, px(Width), px(Height), memory, 0, 0, SRCCOPY);
            SelectObject(memory, before);
            DeleteObject(bitmap);
            DeleteDC(memory);
            EndPaint(window, &ps);
            return 0;
        }
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

HWND button(HINSTANCE instance, int id, wchar_t const* label, int x, int y, int width, int height) {
    return CreateWindowExW(0, L"BUTTON", label, WS_CHILD | WS_TABSTOP | BS_OWNERDRAW, px(x), px(y), px(width), px(height), g_window,
                           HMENU(INT_PTR(id)), instance, nullptr);
}

HFONT font(int size, int weight) {
    return CreateFontW(-px(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH, L"Segoe UI");
}

int runWindow(HINSTANCE instance, int showCommand) {
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &input, nullptr);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    g_dpi = int(GetDpiForSystem());
    g_title = font(25, FW_SEMIBOLD);
    g_text = font(15, FW_NORMAL);
    g_strong = font(16, FW_SEMIBOLD);

    WNDCLASSEXW type{.cbSize = sizeof type, .lpfnWndProc = procedure, .hInstance = instance, .hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1)),
                     .hCursor = LoadCursorW(nullptr, IDC_ARROW), .lpszClassName = L"MetroHackInstaller"};
    RegisterClassExW(&type);
    DWORD const style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT box = area(0, 0, Width, Height);
    AdjustWindowRectExForDpi(&box, style, FALSE, 0, UINT(g_dpi));
    int const width = box.right - box.left, height = box.bottom - box.top;
    g_window = CreateWindowExW(0, type.lpszClassName, L"MetroHack installer", style, (GetSystemMetrics(SM_CXSCREEN) - width) / 2,
                               (GetSystemMetrics(SM_CYSCREEN) - height) / 2, width, height, nullptr, nullptr, instance, nullptr);
    if (!g_window) return Failed;
    BOOL const dark = TRUE;
    DwmSetWindowAttribute(g_window, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
    g_main = button(instance, Main, L"", Left, Height - 72, 150, 44);
    g_change = button(instance, Change, L"Change folder", Left + 160, Height - 72, 116, 44);
    g_remove = button(instance, Remove, L"Remove", Left + 286, Height - 72, 68, 44);
    look();
    refresh();
    ShowWindow(g_window, showCommand);
    SetFocus(g_main);

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (IsDialogMessageW(g_window, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    g_cancelled = true;
    if (g_job.joinable()) g_job.join();
    CoUninitialize();
    Gdiplus::GdiplusShutdown(token);
    return Done;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    int count = 0;
    PWSTR* const words = CommandLineToArgvW(GetCommandLineW(), &count);
    std::wstring const task = count > 1 ? words[1] : L"";
    if (task.starts_with(L"--")) {
        g_game = count > 2 ? fs::path(words[2]) : findGame();
        if (task == L"--remove") return removeMod(g_game);
        if (task != L"--install") return Failed;
        auto const newest = findNewest();
        // Without an answer, the installed one may well be newer than the one in here.
        if (newest.asked && !newest.answered && isInstalled(g_game)) return BadDownload;
        return install(g_game, newest.release);
    }
    g_game = count > 1 ? fs::path(words[1]) : findGame();
    return runWindow(instance, showCommand);
}
