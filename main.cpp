#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <sstream>
#include <iomanip>
#include <atomic>

static const wchar_t* PW = L"pitbull2026";
static HHOOK g_kb = nullptr, g_ms = nullptr;
static HWND g_hw = nullptr;
static std::wstring g_in;
static DWORD g_start = 0;
static std::atomic<bool> g_unlocked{ false }, g_run{ true };

static uint32_t fnv(const std::wstring& s) {
    uint32_t h = 2166136261u;
    for (wchar_t c : s) { h ^= (uint32_t)(c & 0xFFFF); h *= 16777619u; }
    return h;
}

static LRESULT CALLBACK kbProc(int n, WPARAM w, LPARAM l) {
    if (n == HC_ACTION && !g_unlocked) {
        auto* k = (KBDLLHOOKSTRUCT*)l;
        bool down = (w == WM_KEYDOWN || w == WM_SYSKEYDOWN);
        bool ok = false;
        if (down) {
            if (k->vkCode >= 'A' && k->vkCode <= 'Z') ok = true;
            if (k->vkCode >= '0' && k->vkCode <= '9') ok = true;
            if (k->vkCode == VK_BACK || k->vkCode == VK_RETURN) ok = true;
        }
        if (!ok) return 1;
        if (GetAsyncKeyState(VK_MENU) & 0x8000) return 1;
        if (GetAsyncKeyState(VK_CONTROL) & 0x8000) return 1;
        if (GetAsyncKeyState(VK_LWIN) & 0x8000) return 1;
        if (GetAsyncKeyState(VK_RWIN) & 0x8000) return 1;
    }
    return CallNextHookEx(g_kb, n, w, l);
}

static LRESULT CALLBACK msProc(int n, WPARAM w, LPARAM l) {
    if (n == HC_ACTION && !g_unlocked) {
        if (w == WM_LBUTTONDOWN || w == WM_RBUTTONDOWN || w == WM_MBUTTONDOWN) return 1;
    }
    return CallNextHookEx(g_ms, n, w, l);
}

static void paint(HDC dc, int W, int H) {
    HBRUSH bg = CreateSolidBrush(RGB(6, 6, 9));
    FillRect(dc, &RECT{0, 0, W, H}, bg);
    DeleteObject(bg);

    HPEN pen = CreatePen(PS_SOLID, 4, RGB(255, 30, 30));
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, 24, 24, W - 24, H - 24);
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(pen);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 209, 102));
    HFONT ft = CreateFontW(72, 0, 0, 0, FW_BLACK, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Impact");
    HGDIOBJ of = SelectObject(dc, ft);
    DrawTextW(dc, L"PITBULL LOCK", -1, &RECT{0, H/4, W, H/4 + 90}, DT_CENTER | DT_SINGLELINE);
    SelectObject(dc, of); DeleteObject(ft);

    SetTextColor(dc, RGB(160, 160, 180));
    HFONT fs = CreateFontW(24, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Segoe UI");
    of = SelectObject(dc, fs);
    DrawTextW(dc, L"Система заблокирована. Введите пароль.", -1, &RECT{0, H/2 - 60, W, H/2 - 20}, DT_CENTER | DT_SINGLELINE);
    SelectObject(dc, of); DeleteObject(fs);

    int bw = 520, bh = 64, bx = (W - bw) / 2, by = H / 2;
    HBRUSH bb = CreateSolidBrush(RGB(18, 18, 26));
    HPEN bp = CreatePen(PS_SOLID, 2, RGB(255, 138, 0));
    SelectObject(dc, bp); SelectObject(dc, bb);
    Rectangle(dc, bx, by, bx + bw, by + bh);
    DeleteObject(bb); DeleteObject(bp);

    SetTextColor(dc, RGB(240, 240, 245));
    HFONT fi = CreateFontW(28, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Consolas");
    of = SelectObject(dc, fi);
    std::wstring stars(g_in.size(), L'*');
    RECT tr{bx + 18, by + 14, bx + bw - 18, by + bh - 10};
    DrawTextW(dc, stars.c_str(), -1, &tr, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    if ((GetTickCount() / 500) % 2 == 0) {
        SIZE sz{};
        GetTextExtentPoint32W(dc, stars.c_str(), (int)stars.size(), &sz);
        int cx = bx + 18 + sz.cx + 2;
        MoveToEx(dc, cx, by + 16, nullptr);
        LineTo(dc, cx, by + bh - 14);
    }
    SelectObject(dc, of); DeleteObject(fi);

    DWORD el = (GetTickCount() - g_start) / 1000;
    int rem = 300 - (int)el; if (rem < 0) rem = 0;
    std::wstringstream ts;
    ts << L"До разблокировки: " << std::setw(2) << std::setfill(L'0') << rem/60 << L":"
       << std::setw(2) << std::setfill(L'0') << rem%60;
    SetTextColor(dc, RGB(255, 138, 0));
    HFONT ftm = CreateFontW(26, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Consolas");
    of = SelectObject(dc, ftm);
    DrawTextW(dc, ts.str().c_str(), -1, &RECT{0, by + bh + 30, W, by + bh + 70}, DT_CENTER | DT_SINGLELINE);
    SelectObject(dc, of); DeleteObject(ftm);
}

static LRESULT CALLBACK wndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        int W = rc.right, H = rc.bottom;
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, W, H);
        HGDIOBJ ob = SelectObject(mem, bmp);
        paint(mem, W, H);
        BitBlt(dc, 0, 0, W, H, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob); DeleteObject(bmp); DeleteDC(mem);
        EndPaint(h, &ps); return 0;
    }
    if (m == WM_CHAR && !g_unlocked) {
        wchar_t c = (wchar_t)w;
        if (c == L'\b') { if (!g_in.empty()) g_in.pop_back(); }
        else if (c == L'\r') {
            if (fnv(g_in) == fnv(PW)) { g_unlocked = true; DestroyWindow(h); }
            else { g_in.clear(); MessageBeep(MB_ICONHAND); }
        } else if ((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9')) {
            if (g_in.size() < 64) g_in.push_back(c);
        }
        InvalidateRect(h, nullptr, FALSE); return 0;
    }
    if (m == WM_TIMER) {
        if (!g_unlocked && (int)((GetTickCount() - g_start) / 1000) >= 300) { g_unlocked = true; DestroyWindow(h); }
        InvalidateRect(h, nullptr, FALSE); return 0;
    }
    if (m == WM_DESTROY) { g_run = false; PostQuitMessage(0); return 0; }
    return DefWindowProcW(h, m, w, l);
}

static DWORD WINAPI wdProc(LPVOID) {
    while (g_run && !g_unlocked) {
        if (g_hw && IsWindow(g_hw)) {
            if (!IsWindowVisible(g_hw)) ShowWindow(g_hw, SW_SHOW);
            SetWindowPos(g_hw, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
            SetForegroundWindow(g_hw);
        }
        Sleep(250);
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE hI, HINSTANCE, PWSTR, int) {
    ShowWindow(GetConsoleWindow(), SW_HIDE);
    WNDCLASSW wc{}; wc.lpfnWndProc = wndProc; wc.hInstance = hI;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW); wc.lpszClassName = L"PB2";
    wc.hbrBackground = CreateSolidBrush(RGB(6, 6, 9));
    RegisterClassW(&wc);
    int W = GetSystemMetrics(SM_CXSCREEN), H = GetSystemMetrics(SM_CYSCREEN);
    g_hw = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, wc.lpszClassName, L"PITBULL LOCK",
        WS_POPUP | WS_VISIBLE, 0, 0, W, H, nullptr, nullptr, hI, nullptr);
    SetWindowPos(g_hw, HWND_TOPMOST, 0, 0, W, H, SWP_SHOWWINDOW);
    SetForegroundWindow(g_hw); ShowCursor(FALSE);
    g_kb = SetWindowsHookExW(WH_KEYBOARD_LL, kbProc, hI, 0);
    g_ms = SetWindowsHookExW(WH_MOUSE_LL, msProc, hI, 0);
    g_start = GetTickCount(); SetTimer(g_hw, 1, 250, nullptr);
    Beep(880, 120); Beep(660, 160);
    HANDLE wd = CreateThread(nullptr, 0, wdProc, nullptr, 0, nullptr);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    g_run = false;
    if (wd) WaitForSingleObject(wd, 1000);
    if (g_kb) UnhookWindowsHookEx(g_kb);
    if (g_ms) UnhookWindowsHookEx(g_ms);
    ShowCursor(TRUE);
    return 0;
}
