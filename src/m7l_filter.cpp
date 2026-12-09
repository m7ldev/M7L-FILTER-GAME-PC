// M7L FILTER - colour / look filter for games on Windows.  (c) M7L TEAM
// Open the app, start a game, press ALT + 8: the M7L menu shows over the game.
// Colours: Windows Magnification colour matrix (whole screen, nothing is injected into games)
// Gamma / shadows / highlights: the display gamma ramp
// Vignette / grain: a click-through layered window on top of the screen
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "Arabic.h"
#include "../res/icon_rgba.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static const char *kVersion = "v1.2";

// =================================================================== files
static std::wstring cfgDir()
{
    wchar_t ad[MAX_PATH];
    SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, ad);
    std::wstring d = std::wstring(ad) + L"\\M7L_FILTER";
    CreateDirectoryW(d.c_str(), nullptr);
    return d;
}
static std::string readFile(const std::wstring &p)
{
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "";
    std::string s(GetFileSize(h, nullptr), 0);
    DWORD r = 0;
    if (!s.empty()) ReadFile(h, &s[0], (DWORD)s.size(), &r, nullptr);
    CloseHandle(h);
    s.resize(r);
    return s;
}
static void writeFile(const std::wstring &p, const std::string &d)
{
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD w;
    WriteFile(h, d.data(), (DWORD)d.size(), &w, nullptr);
    CloseHandle(h);
}

// =================================================================== settings
struct Look
{
    float bright = 0, contrast = 0, sat = 0, vib = 0, temp = 0, tint = 0; // -100..100
    float gamma = 1.0f;                                                   // 0.5..2.0
    float shadows = 0, highlights = 0;                                    // -100..100
    float vignette = 0, vigSize = 50, grain = 0;                          // 0..100
};
static const char *kKeys[] = {"bright", "contrast", "sat", "vib", "temp", "tint", "gamma", "shadows", "highlights", "vignette", "vigSize", "grain"};
static float *field(Look &l, int i)
{
    float *f[] = {&l.bright, &l.contrast, &l.sat, &l.vib, &l.temp, &l.tint, &l.gamma, &l.shadows, &l.highlights, &l.vignette, &l.vigSize, &l.grain};
    return f[i];
}
static std::string lookStr(Look l)
{
    std::string s;
    char b[64];
    for (int i = 0; i < 12; i++) snprintf(b, sizeof b, "%s=%.3f\n", kKeys[i], *field(l, i)), s += b;
    return s;
}
static Look lookParse(const std::string &s)
{
    Look l;
    for (int i = 0; i < 12; i++)
    {
        size_t p = s.find(std::string(kKeys[i]) + "=");
        if (p != std::string::npos) *field(l, i) = (float)atof(s.c_str() + p + strlen(kKeys[i]) + 1);
    }
    return l;
}
static Look L;            // current look
static bool g_on = true;  // filter on / off (ALT+9)
static int g_lang = 0;    // 0 en, 1 ar
static int g_preset = 0;  // last chosen preset (for the label)
static bool g_dirty = true;
static void saveAll()
{
    writeFile(cfgDir() + L"\\look.txt", lookStr(L));
    char b[64];
    snprintf(b, sizeof b, "lang=%d\non=%d\npreset=%d\n", g_lang, g_on ? 1 : 0, g_preset);
    writeFile(cfgDir() + L"\\app.txt", b);
}
static void loadAll()
{
    L = lookParse(readFile(cfgDir() + L"\\look.txt"));
    std::string a = readFile(cfgDir() + L"\\app.txt");
    auto get = [&](const char *k, int d) { size_t p = a.find(std::string(k) + "="); return p == std::string::npos ? d : atoi(a.c_str() + p + strlen(k) + 1); };
    g_lang = get("lang", 0), g_on = get("on", 1) != 0, g_preset = get("preset", 0);
}
static const char *TR(const char *en, const char *ar)
{
    if (g_lang != 1 || !ar) return en;
    static std::unordered_map<const void *, std::string> cache;
    auto it = cache.find(ar);
    if (it == cache.end()) it = cache.emplace(ar, Arabic::shape(ar)).first;
    return it->second.c_str();
}

// presets
struct Preset
{
    const char *en, *ar;
    Look l;
    ImU32 c1, c2;
};
static std::vector<Preset> kPresets;
static void makePresets()
{
    auto P = [](const char *en, const char *ar, std::initializer_list<float> v, ImU32 c1, ImU32 c2) {
        Look l;
        int i = 0;
        for (float f : v) *field(l, i++) = f;
        kPresets.push_back({en, ar, l, c1, c2});
    };
    //            bright contrast sat vib temp tint gamma shad high vig vsize grain
    P("NATURAL", "طبيعي", {0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 50, 0}, IM_COL32(90, 110, 140, 255), IM_COL32(50, 60, 90, 255));
    P("CINEMATIC", "سينمائي", {-4, 18, -8, 10, 6, -4, 1.05f, -10, -12, 45, 55, 8}, IM_COL32(255, 160, 70, 255), IM_COL32(30, 90, 140, 255));
    P("VIVID", "ألوان قوية", {4, 14, 30, 25, 0, 0, 1, 6, -6, 10, 50, 0}, IM_COL32(255, 70, 140, 255), IM_COL32(60, 200, 255, 255));
    P("COLD", "بارد", {0, 10, -5, 10, -45, 6, 1, 4, -4, 15, 50, 0}, IM_COL32(80, 220, 255, 255), IM_COL32(60, 90, 220, 255));
    P("WARM", "دافي", {2, 8, 6, 8, 40, 4, 1, 4, 0, 15, 50, 0}, IM_COL32(255, 180, 80, 255), IM_COL32(220, 80, 60, 255));
    P("NIGHT COMFORT", "ليلي مريح", {-12, -6, -10, 0, 35, 0, 1.08f, 6, -20, 20, 60, 0}, IM_COL32(255, 150, 90, 255), IM_COL32(70, 40, 90, 255));
    P("HDR LOOK", "شكل HDR", {2, 24, 12, 18, 0, 0, 0.95f, 25, -18, 12, 50, 0}, IM_COL32(120, 255, 200, 255), IM_COL32(40, 120, 255, 255));
    P("RETRO FILM", "فيلم قديم", {2, -8, -30, 0, 25, 8, 1.0f, 15, -10, 55, 45, 35}, IM_COL32(230, 200, 140, 255), IM_COL32(120, 90, 60, 255));
    P("NOIR", "أبيض وأسود", {0, 30, -100, 0, 0, 0, 1.0f, -6, 0, 50, 50, 15}, IM_COL32(230, 230, 230, 255), IM_COL32(40, 40, 40, 255));
}

// =================================================================== colour engine
typedef struct
{
    float transform[5][5];
} MAGCOLOREFFECT_;
typedef BOOL(WINAPI *MagInitFn)();
typedef BOOL(WINAPI *MagSetFn)(MAGCOLOREFFECT_ *);
static MagSetFn g_magSet = nullptr;
static bool g_magOk = false;
static WORD g_origRamp[3][256];
static bool g_rampSaved = false;
static int g_rampState = 0; // 0 ok, 1 limited by Windows, 2 not supported
static void magInit()
{
    HMODULE m = LoadLibraryW(L"magnification.dll");
    if (!m) return;
    auto init = (MagInitFn)GetProcAddress(m, "MagInitialize");
    g_magSet = (MagSetFn)GetProcAddress(m, "MagSetFullscreenColorEffect");
    g_magOk = init && g_magSet && init();
}
static void applyMatrix(const Look &l, bool on)
{
    if (!g_magOk) return;
    // out = A*in + b   (column vectors), then written row-vector style for Windows
    double A[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, b[3] = {0, 0, 0};
    auto mul = [&](double M[3][3], double off[3]) {
        double nA[3][3], nb[3];
        for (int i = 0; i < 3; i++)
        {
            for (int j = 0; j < 3; j++) nA[i][j] = M[i][0] * A[0][j] + M[i][1] * A[1][j] + M[i][2] * A[2][j];
            nb[i] = M[i][0] * b[0] + M[i][1] * b[1] + M[i][2] * b[2] + off[i];
        }
        memcpy(A, nA, sizeof A), memcpy(b, nb, sizeof b);
    };
    if (on)
    {
        // temperature + tint
        double t = l.temp / 100.0, m = l.tint / 100.0;
        double D[3][3] = {{1 + 0.14 * t + 0.05 * m, 0, 0}, {0, 1 + 0.02 * t - 0.10 * m, 0}, {0, 0, 1 - 0.16 * t + 0.05 * m}}, z[3] = {0, 0, 0};
        mul(D, z);
        // saturation + vibrance
        double k = std::max(0.0, 1 + l.sat / 100.0 + 0.5 * l.vib / 100.0);
        const double lr = 0.2126, lg = 0.7152, lb = 0.0722;
        double Sm[3][3] = {{(1 - k) * lr + k, (1 - k) * lg, (1 - k) * lb}, {(1 - k) * lr, (1 - k) * lg + k, (1 - k) * lb}, {(1 - k) * lr, (1 - k) * lg, (1 - k) * lb + k}};
        mul(Sm, z);
        // contrast around mid grey
        double c = l.contrast >= 0 ? 1 + l.contrast / 100.0 : 1 + l.contrast / 100.0 * 0.7;
        double C[3][3] = {{c, 0, 0}, {0, c, 0}, {0, 0, c}}, co[3] = {0.5 * (1 - c), 0.5 * (1 - c), 0.5 * (1 - c)};
        mul(C, co);
        // brightness: mostly a gain, a little lift
        double g = 1 + l.bright / 100.0 * 0.55, o = l.bright / 100.0 * 0.04;
        double B[3][3] = {{g, 0, 0}, {0, g, 0}, {0, 0, g}}, bo[3] = {o, o, o};
        mul(B, bo);
    }
    MAGCOLOREFFECT_ e{};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) e.transform[i][j] = (float)A[j][i];
    for (int j = 0; j < 3; j++) e.transform[4][j] = (float)b[j];
    e.transform[3][3] = 1, e.transform[4][4] = 1;
    g_magSet(&e);
}
static void applyRamp(const Look &l, bool on)
{
    HDC dc = GetDC(nullptr);
    if (!g_rampSaved) g_rampSaved = GetDeviceGammaRamp(dc, g_origRamp) != 0;
    WORD r[3][256];
    bool identity = !on || (fabsf(l.gamma - 1) < 0.001f && fabsf(l.shadows) < 0.5f && fabsf(l.highlights) < 0.5f);
    for (float strength : {1.0f, 0.75f, 0.5f, 0.3f})
    {
        for (int i = 0; i < 256; i++)
        {
            double x = i / 255.0, y = x;
            if (!identity)
            {
                y = pow(x, 1.0 / l.gamma);
                y += l.shadows / 100.0 * 0.30 * pow(1 - y, 3) * y * 4;   // lift / crush the dark part
                y += l.highlights / 100.0 * 0.30 * pow(y, 3) * (1 - y) * 4; // the bright part
                y = x + (y - x) * strength;
            }
            int v = (int)(std::min(1.0, std::max(0.0, y)) * 65535 + 0.5);
            r[0][i] = r[1][i] = r[2][i] = (WORD)v;
        }
        if (SetDeviceGammaRamp(dc, r))
        {
            g_rampState = strength < 1 ? 1 : 0;
            ReleaseDC(nullptr, dc);
            return;
        }
        if (identity) break;
    }
    g_rampState = 2;
    ReleaseDC(nullptr, dc);
}
static void restoreScreen()
{
    if (g_magOk)
    {
        Look id;
        applyMatrix(id, false);
    }
    HDC dc = GetDC(nullptr);
    if (g_rampSaved) SetDeviceGammaRamp(dc, g_origRamp);
    ReleaseDC(nullptr, dc);
}

// =================================================================== vignette + grain window
static HWND g_fx = nullptr;
static int g_fw = 0, g_fh = 0;
static HDC g_fxDC = nullptr;
static HBITMAP g_fxBmp = nullptr;
static uint32_t *g_fxPix = nullptr;
static std::vector<uint8_t> g_vigA; // vignette alpha per pixel
static float g_vigK = -1, g_vigS = -1;
static LRESULT CALLBACK fxProc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcW(h, m, w, l); }
static void fxCreate()
{
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = fxProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"M7L_FILTER_FX";
    RegisterClassExW(&wc);
    g_fw = GetSystemMetrics(SM_CXSCREEN), g_fh = GetSystemMetrics(SM_CYSCREEN);
    g_fx = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, g_fw, g_fh,
                           nullptr, nullptr, wc.hInstance, nullptr);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = g_fw, bi.bmiHeader.biHeight = -g_fh, bi.bmiHeader.biPlanes = 1, bi.bmiHeader.biBitCount = 32;
    HDC sdc = GetDC(nullptr);
    g_fxDC = CreateCompatibleDC(sdc);
    g_fxBmp = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, (void **)&g_fxPix, nullptr, 0);
    SelectObject(g_fxDC, g_fxBmp);
    ReleaseDC(nullptr, sdc);
}
static bool fxUpdate(const Look &l, bool on)
{
    bool need = on && (l.vignette > 0.5f || l.grain > 0.5f);
    if (!need)
    {
        if (IsWindowVisible(g_fx)) ShowWindow(g_fx, SW_HIDE);
        return false;
    }
    if (g_vigK != l.vignette || g_vigS != l.vigSize)
    {
        g_vigK = l.vignette, g_vigS = l.vigSize;
        g_vigA.assign((size_t)g_fw * g_fh, 0);
        float inner = 0.25f + (100 - l.vigSize) / 100.f * 0.45f; // where the darkening starts
        float k = l.vignette / 100.f * 0.85f;
        for (int y = 0; y < g_fh; y++)
        {
            float dy = (y - g_fh * .5f) / (g_fh * .5f);
            for (int x = 0; x < g_fw; x++)
            {
                float dx = (x - g_fw * .5f) / (g_fw * .5f);
                float d = sqrtf(dx * dx * 0.85f + dy * dy) / 1.25f;
                float t = std::min(1.f, std::max(0.f, (d - inner) / (1.f - inner)));
                t = t * t * (3 - 2 * t);
                g_vigA[(size_t)y * g_fw + x] = (uint8_t)(255 * k * t);
            }
        }
    }
    static uint32_t seed = 12345;
    float ga = l.grain / 100.f * 0.16f;
    for (int y = 0; y < g_fh; y++)
    {
        uint32_t *row = g_fxPix + (size_t)y * g_fw;
        const uint8_t *va = &g_vigA[(size_t)y * g_fw];
        for (int x = 0; x < g_fw; x++)
        {
            uint32_t a = va[x], c = 0;
            if (ga > 0)
            {
                seed = seed * 1664525u + 1013904223u;
                int n = (int)((seed >> 24) & 0xFF) - 128; // -128..127
                int ag = (int)(fabsf((float)n) * 2 * ga);
                if (n > 0) c = ag; // white grain (premultiplied)
                a = a + ag * (255 - a) / 255;
            }
            if (c > a) c = a;
            row[x] = (a << 24) | (c << 16) | (c << 8) | c;
        }
    }
    POINT dst{0, 0}, src{0, 0};
    SIZE sz{g_fw, g_fh};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_fx, nullptr, &dst, &sz, g_fxDC, &src, 0, &bf, ULW_ALPHA);
    if (!IsWindowVisible(g_fx)) ShowWindow(g_fx, SW_SHOWNOACTIVATE);
    SetWindowPos(g_fx, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    return l.grain > 0.5f; // grain moves: keep redrawing
}

// =================================================================== window / d3d
static HWND g_hwnd = nullptr;
static ID3D11Device *g_dev = nullptr;
static ID3D11DeviceContext *g_ctx = nullptr;
static IDXGISwapChain *g_sc = nullptr;
static ID3D11RenderTargetView *g_rtv = nullptr;
static ID3D11ShaderResourceView *g_icon = nullptr;
static ImFont *g_big = nullptr, *g_mid = nullptr;
static float S = 1.0f; // dpi scale
static const int W0 = 920, H0 = 640;
static HWND g_prevFg = nullptr; // the game, when ALT+8 opened us over it
static bool g_overGame = false;
static NOTIFYICONDATAW g_nid{};
static void makeRtv()
{
    ID3D11Texture2D *bb = nullptr;
    g_sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&bb);
    if (bb) g_dev->CreateRenderTargetView(bb, nullptr, &g_rtv), bb->Release();
}
static void showMenu(bool overGame)
{
    if (overGame)
    {
        HWND fg = GetForegroundWindow();
        if (fg && fg != g_hwnd) g_prevFg = fg;
        g_overGame = true;
        SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    }
    else
        SetWindowPos(g_hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    ShowWindow(g_hwnd, SW_SHOW);
    SetForegroundWindow(g_hwnd);
}
static void hideMenu()
{
    ShowWindow(g_hwnd, SW_HIDE);
    if (g_overGame && g_prevFg && IsWindow(g_prevFg)) SetForegroundWindow(g_prevFg);
    g_overGame = false;
}
static void trayBalloon(const wchar_t *t, const wchar_t *m)
{
    g_nid.uFlags = NIF_INFO;
    wcsncpy(g_nid.szInfoTitle, t, 63);
    wcsncpy(g_nid.szInfo, m, 255);
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}
static bool g_quit = false;
static LRESULT CALLBACK wndProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (ImGui_ImplWin32_WndProcHandler(h, m, w, l)) return 1;
    switch (m)
    {
    case WM_SIZE:
        if (g_sc && w != SIZE_MINIMIZED)
        {
            if (g_rtv) g_rtv->Release(), g_rtv = nullptr;
            g_sc->ResizeBuffers(0, LOWORD(l), HIWORD(l), DXGI_FORMAT_UNKNOWN, 0);
            makeRtv();
        }
        return 0;
    case WM_HOTKEY:
        if (w == 1) IsWindowVisible(h) && GetForegroundWindow() == h ? hideMenu() : showMenu(true);
        if (w == 2) g_on = !g_on, g_dirty = true, saveAll();
        if (w == 3) L = Look(), g_preset = 0, g_dirty = true, saveAll();
        return 0;
    case WM_APP + 1: // tray
        if (LOWORD(l) == WM_LBUTTONUP) IsWindowVisible(h) ? hideMenu() : showMenu(false);
        if (LOWORD(l) == WM_RBUTTONUP)
        {
            HMENU pm = CreatePopupMenu();
            AppendMenuW(pm, MF_STRING, 10, L"Open M7L FILTER");
            AppendMenuW(pm, MF_STRING, 11, g_on ? L"Filter OFF  (ALT+9)" : L"Filter ON  (ALT+9)");
            AppendMenuW(pm, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(pm, MF_STRING, 12, L"Exit");
            POINT p;
            GetCursorPos(&p);
            SetForegroundWindow(h);
            int c = TrackPopupMenu(pm, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, h, nullptr);
            DestroyMenu(pm);
            if (c == 10) showMenu(false);
            if (c == 11) g_on = !g_on, g_dirty = true, saveAll();
            if (c == 12) g_quit = true;
        }
        return 0;
    case WM_CLOSE:
        hideMenu();
        return 0;
    case WM_DESTROY:
        g_quit = true;
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// =================================================================== UI pieces
static const ImU32 BG = IM_COL32(9, 13, 27, 255), SIDE = IM_COL32(12, 18, 36, 255), CARD = IM_COL32(16, 24, 46, 255), CARD2 = IM_COL32(22, 33, 62, 255);
static const ImU32 ICE = IM_COL32(72, 214, 255, 255), VIOLET = IM_COL32(136, 118, 255, 255), TXT = IM_COL32(232, 241, 255, 255), DIM = IM_COL32(128, 146, 180, 255);
static const ImU32 LINE = IM_COL32(60, 90, 150, 70), DARKTXT = IM_COL32(6, 12, 28, 255);
static bool AR() { return g_lang == 1; }
static void theme()
{
    ImGuiStyle &s = ImGui::GetStyle();
    s.WindowRounding = 0, s.FrameRounding = 10 * S, s.GrabRounding = 10 * S, s.ChildRounding = 16 * S, s.PopupRounding = 10 * S;
    s.FramePadding = ImVec2(12 * S, 8 * S), s.ItemSpacing = ImVec2(10 * S, 10 * S), s.WindowPadding = ImVec2(0, 0), s.ChildBorderSize = 0;
    ImVec4 *c = s.Colors;
    c[ImGuiCol_WindowBg] = ImGui::ColorConvertU32ToFloat4(BG);
    c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_Text] = ImGui::ColorConvertU32ToFloat4(TXT);
    c[ImGuiCol_TextDisabled] = ImGui::ColorConvertU32ToFloat4(DIM);
    c[ImGuiCol_Button] = ImVec4(.13f, .20f, .37f, 1), c[ImGuiCol_ButtonHovered] = ImVec4(.18f, .30f, .52f, 1), c[ImGuiCol_ButtonActive] = ImVec4(.22f, .40f, .66f, 1);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0), c[ImGuiCol_ScrollbarGrab] = ImVec4(.2f, .35f, .6f, .6f);
    c[ImGuiCol_PopupBg] = ImVec4(.06f, .09f, .18f, .98f);
}
static ImU32 mixc(ImU32 a, ImU32 b, float t)
{
    ImVec4 x = ImGui::ColorConvertU32ToFloat4(a), y = ImGui::ColorConvertU32ToFloat4(b);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t, x.w + (y.w - x.w) * t));
}
static void gradRect(ImDrawList *d, ImVec2 a, ImVec2 b, ImU32 c1, ImU32 c2, float r)
{
    int n = 28;
    for (int i = 0; i < n; i++)
    {
        float t0 = (float)i / n, t1 = (float)(i + 1) / n;
        float xa = a.x + (b.x - a.x) * t0, xb = a.x + (b.x - a.x) * t1;
        ImDrawFlags fl = i == 0 ? ImDrawFlags_RoundLeft : i == n - 1 ? ImDrawFlags_RoundRight : ImDrawFlags_RoundNone;
        d->AddRectFilled(ImVec2(xa, a.y), ImVec2(i == n - 1 ? xb : xb + 0.6f, b.y), mixc(c1, c2, (t0 + t1) * .5f), r, fl);
    }
}
// text helpers (Arabic is drawn right-aligned)
static void textAt(ImDrawList *d, float x0, float x1, float y, ImU32 col, const char *t, ImFont *f = nullptr, float fs = 0)
{
    if (!f) f = ImGui::GetFont(), fs = ImGui::GetFontSize();
    ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, t);
    d->AddText(f, fs, ImVec2(AR() ? x1 - ts.x : x0, y), col, t);
}
// ---------------------------------------------------------------- icons
static void icX(ImDrawList *d, ImVec2 c, float r, ImU32 col)
{
    float k = r * 0.55f;
    d->AddLine(ImVec2(c.x - k, c.y - k), ImVec2(c.x + k, c.y + k), col, r * 0.2f);
    d->AddLine(ImVec2(c.x + k, c.y - k), ImVec2(c.x - k, c.y + k), col, r * 0.09f);
    d->AddLine(ImVec2(c.x - k - r * .05f, c.y - k), ImVec2(c.x - k * .45f, c.y - k), col, r * 0.09f);
    d->AddLine(ImVec2(c.x + k * .45f, c.y + k), ImVec2(c.x + k + r * .05f, c.y + k), col, r * 0.09f);
}
static void icTelegram(ImDrawList *d, ImVec2 c, float r, ImU32 col)
{
    ImVec2 a(c.x - r * .72f, c.y - r * .02f), b(c.x + r * .7f, c.y - r * .62f), e(c.x + r * .38f, c.y + r * .62f), m(c.x - r * .12f, c.y + r * .18f);
    d->AddTriangleFilled(a, b, m, col);
    d->AddTriangleFilled(m, b, e, col);
    d->AddTriangleFilled(m, ImVec2(c.x - r * .18f, c.y + r * .6f), ImVec2(c.x + r * .05f, c.y + r * .32f), col);
}
static void icYouTube(ImDrawList *d, ImVec2 c, float r, ImU32 col, ImU32 bg)
{
    d->AddRectFilled(ImVec2(c.x - r * .78f, c.y - r * .54f), ImVec2(c.x + r * .78f, c.y + r * .54f), col, r * .3f);
    d->AddTriangleFilled(ImVec2(c.x - r * .22f, c.y - r * .28f), ImVec2(c.x - r * .22f, c.y + r * .28f), ImVec2(c.x + r * .32f, c.y), bg);
}
static void icInstagram(ImDrawList *d, ImVec2 c, float r, ImU32 col)
{
    d->AddRect(ImVec2(c.x - r * .68f, c.y - r * .68f), ImVec2(c.x + r * .68f, c.y + r * .68f), col, r * .36f, r * .14f);
    d->AddCircle(c, r * .3f, col, 24, r * .14f);
    d->AddCircleFilled(ImVec2(c.x + r * .38f, c.y - r * .38f), r * .09f, col);
}
static void icPayPal(ImDrawList *d, ImVec2 c, float r, ImU32 col)
{
    ImFont *f = g_big;
    float fs = r * 1.9f;
    ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, "P");
    d->AddText(f, fs, ImVec2(c.x - ts.x * .5f - r * .16f, c.y - ts.y * .5f - r * .1f), (col & 0x00FFFFFF) | 0x80000000, "P");
    d->AddText(f, fs, ImVec2(c.x - ts.x * .5f + r * .1f, c.y - ts.y * .5f + r * .05f), col, "P");
}
static void icBinance(ImDrawList *d, ImVec2 c, float r, ImU32 col)
{
    auto dia = [&](float x, float y, float k) { d->AddQuadFilled(ImVec2(x, y - k), ImVec2(x + k, y), ImVec2(x, y + k), ImVec2(x - k, y), col); };
    dia(c.x, c.y, r * .28f);
    float o = r * .62f, k = r * .2f;
    dia(c.x, c.y - o, k), dia(c.x, c.y + o, k), dia(c.x - o, c.y, k), dia(c.x + o, c.y, k);
}
static void icColors(ImDrawList *d, ImVec2 c, float r, ImU32 col)
{
    float k = r * .36f;
    d->AddCircle(ImVec2(c.x, c.y - k * .7f), k, col, 24, r * .12f);
    d->AddCircle(ImVec2(c.x - k * .75f, c.y + k * .55f), k, col, 24, r * .12f);
    d->AddCircle(ImVec2(c.x + k * .75f, c.y + k * .55f), k, col, 24, r * .12f);
}
static void icSun(ImDrawList *d, ImVec2 c, float r, ImU32 col)
{
    d->AddCircleFilled(c, r * .32f, col, 24);
    for (int i = 0; i < 8; i++)
    {
        float a = i * 3.14159f / 4;
        d->AddLine(ImVec2(c.x + cosf(a) * r * .52f, c.y + sinf(a) * r * .52f), ImVec2(c.x + cosf(a) * r * .78f, c.y + sinf(a) * r * .78f), col, r * .12f);
    }
}
static void icSpark(ImDrawList *d, ImVec2 c, float r, ImU32 col)
{
    auto st = [&](float x, float y, float s) {
        ImVec2 p[8] = {{x, y - s}, {x + s * .22f, y - s * .22f}, {x + s, y}, {x + s * .22f, y + s * .22f}, {x, y + s}, {x - s * .22f, y + s * .22f}, {x - s, y}, {x - s * .22f, y - s * .22f}};
        d->AddConcavePolyFilled(p, 8, col);
    };
    st(c.x - r * .1f, c.y + r * .1f, r * .62f);
    st(c.x + r * .52f, c.y - r * .5f, r * .26f);
}
static void icGrid(ImDrawList *d, ImVec2 c, float r, ImU32 col)
{
    float k = r * .34f, g = r * .08f;
    for (int i = 0; i < 4; i++)
    {
        float x = c.x + (i % 2 ? g : -g - 2 * k), y = c.y + (i / 2 ? g : -g - 2 * k);
        d->AddRectFilled(ImVec2(x, y), ImVec2(x + 2 * k, y + 2 * k), col, r * .12f);
    }
}
static void icGear(ImDrawList *d, ImVec2 c, float r, ImU32 col, ImU32 hole)
{
    for (int i = 0; i < 8; i++)
    {
        float a = i * 3.14159f / 4;
        d->AddLine(ImVec2(c.x + cosf(a) * r * .35f, c.y + sinf(a) * r * .35f), ImVec2(c.x + cosf(a) * r * .78f, c.y + sinf(a) * r * .78f), col, r * .24f);
    }
    d->AddCircleFilled(c, r * .55f, col, 24);
    d->AddCircleFilled(c, r * .24f, hole, 20);
}
static void icInfo(ImDrawList *d, ImVec2 c, float r, ImU32 col)
{
    d->AddCircle(c, r * .72f, col, 32, r * .12f);
    d->AddCircleFilled(ImVec2(c.x, c.y - r * .34f), r * .1f, col);
    d->AddLine(ImVec2(c.x, c.y - r * .1f), ImVec2(c.x, c.y + r * .38f), col, r * .14f);
}
static void icReset(ImDrawList *d, ImVec2 c, float r, ImU32 col)
{
    d->PathArcTo(c, r * .55f, 0.9f, 5.8f, 24);
    d->PathStroke(col, r * .16f);
    ImVec2 t(c.x + cosf(0.9f) * r * .55f, c.y + sinf(0.9f) * r * .55f);
    d->AddTriangleFilled(ImVec2(t.x + r * .32f, t.y - r * .02f), ImVec2(t.x - r * .2f, t.y - r * .14f), ImVec2(t.x + r * .1f, t.y + r * .36f), col);
}
static void openUrl(const wchar_t *u) { ShellExecuteW(nullptr, L"open", u, nullptr, nullptr, SW_SHOWNORMAL); }

// ---------------------------------------------------------------- widgets
static float g_ox = 0, g_cw = 0; // content x / width of the current card
static void cardBegin(const char *id, const char *title, float h)
{
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    ImDrawList *d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, ImVec2(p.x + w, p.y + h), CARD, 16 * S);
    d->AddRect(p, ImVec2(p.x + w, p.y + h), LINE, 16 * S, 1);
    ImGui::BeginChild(id, ImVec2(w, h), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
    g_ox = ImGui::GetCursorScreenPos().x + 20 * S, g_cw = w - 40 * S;
    ImGui::SetCursorPos(ImVec2(20 * S, 16 * S));
    if (title)
    {
        ImDrawList *cd = ImGui::GetWindowDrawList();
        ImVec2 q = ImGui::GetCursorScreenPos();
        ImGui::PushFont(g_mid, 18.f * S);
        textAt(cd, q.x, q.x + g_cw, q.y, ICE, title, g_mid, 18.f * S);
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(g_cw, 30 * S));
    }
}
static void cardEnd()
{
    ImGui::Dummy(ImVec2(0, 0)); // an item after any SetCursorPos (ImGui rule)
    ImGui::EndChild();
    ImGui::Dummy(ImVec2(0, 4 * S));
}
// slider row: label + value pill + reset, then a slim gradient track
static bool slider(const char *label, float *v, float mn, float mx, float def, const char *fmt = "%.0f")
{
    ImGui::PushID(label);
    ImDrawList *d = ImGui::GetWindowDrawList();
    ImGui::SetCursorPosX(20 * S);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = g_cw;
    bool ch = false;
    // top line
    char b[32];
    snprintf(b, sizeof b, fmt, *v);
    bool changed = fabsf(*v - def) > 0.001f;
    ImVec2 vs = ImGui::CalcTextSize(b);
    float pillW = std::max(52 * S, vs.x + 22 * S), rs = 26 * S;
    float lx0 = p.x, lx1 = p.x + w; // label area
    float pillX = AR() ? p.x + rs + 8 * S : p.x + w - rs - 8 * S - pillW;
    float resetX = AR() ? p.x : p.x + w - rs;
    if (AR()) lx0 = pillX + pillW + 10 * S;
    else lx1 = pillX - 10 * S;
    textAt(d, lx0, lx1, p.y + 3 * S, TXT, label);
    d->AddRectFilled(ImVec2(pillX, p.y), ImVec2(pillX + pillW, p.y + rs), changed ? IM_COL32(40, 120, 190, 120) : CARD2, rs * .5f);
    d->AddText(ImVec2(pillX + (pillW - vs.x) * .5f, p.y + (rs - vs.y) * .5f), changed ? ICE : DIM, b);
    ImGui::SetCursorScreenPos(ImVec2(resetX, p.y));
    if (ImGui::InvisibleButton("##r", ImVec2(rs, rs))) *v = def, ch = true;
    bool rh = ImGui::IsItemHovered();
    d->AddCircleFilled(ImVec2(resetX + rs * .5f, p.y + rs * .5f), rs * .5f, rh ? CARD2 : IM_COL32(20, 30, 56, 255), 24);
    icReset(d, ImVec2(resetX + rs * .5f, p.y + rs * .5f), rs * .42f, changed ? ICE : DIM);
    if (rh) ImGui::SetTooltip("%s", TR("reset", "إرجاع"));
    // track
    float ty = p.y + rs + 12 * S, th = 22 * S;
    ImGui::SetCursorScreenPos(ImVec2(p.x, ty));
    ImGui::InvisibleButton("##t", ImVec2(w, th));
    bool act = ImGui::IsItemActive(), hov = ImGui::IsItemHovered();
    float t = (*v - mn) / (mx - mn);
    if (AR()) t = 1 - t;
    if (act)
    {
        float mt = std::min(1.f, std::max(0.f, (ImGui::GetIO().MousePos.x - p.x) / w));
        float nv = mn + (AR() ? 1 - mt : mt) * (mx - mn);
        if (fmt[2] == '0') nv = roundf(nv);
        if (nv != *v) *v = nv, ch = true;
        t = AR() ? 1 - (*v - mn) / (mx - mn) : (*v - mn) / (mx - mn);
    }
    if (hov && ImGui::IsMouseDoubleClicked(0)) *v = def, ch = true;
    float cy = ty + th * .5f, h2 = 3 * S;
    d->AddRectFilled(ImVec2(p.x, cy - h2), ImVec2(p.x + w, cy + h2), IM_COL32(30, 44, 80, 255), h2);
    float zt = (def - mn) / (mx - mn);
    if (AR()) zt = 1 - zt;
    float x0 = p.x + w * std::min(zt, t), x1 = p.x + w * std::max(zt, t);
    if (x1 - x0 > 1) gradRect(d, ImVec2(x0, cy - h2), ImVec2(x1, cy + h2), ICE, VIOLET, h2);
    float kx = p.x + w * t;
    if (act || hov) d->AddCircleFilled(ImVec2(kx, cy), 13 * S, IM_COL32(72, 214, 255, 40), 32);
    d->AddCircleFilled(ImVec2(kx, cy), 9 * S, IM_COL32(240, 248, 255, 255), 32);
    d->AddCircleFilled(ImVec2(kx, cy), 4 * S, act ? VIOLET : ICE, 24);
    ImGui::SetCursorScreenPos(ImVec2(p.x, ty + th + 12 * S));
    ImGui::Dummy(ImVec2(0, 0));
    ImGui::PopID();
    return ch;
}
static const float kRowH = 82.f; // one slider row (unscaled) incl. spacing
static bool navItem(const char *id, const char *label, bool sel, void (*ic)(ImDrawList *, ImVec2, float, ImU32), float w)
{
    ImVec2 p = ImGui::GetCursorScreenPos(), sz(w, 46 * S);
    bool r = ImGui::InvisibleButton(id, sz);
    bool hov = ImGui::IsItemHovered();
    ImDrawList *d = ImGui::GetWindowDrawList();
    if (sel) gradRect(d, p, ImVec2(p.x + sz.x, p.y + sz.y), ICE, VIOLET, 14 * S);
    else if (hov) d->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), CARD2, 14 * S);
    ImU32 col = sel ? DARKTXT : hov ? TXT : DIM;
    float icx = AR() ? p.x + sz.x - 26 * S : p.x + 26 * S;
    ic(d, ImVec2(icx, p.y + sz.y * .5f), 10 * S, col);
    ImVec2 ts = ImGui::CalcTextSize(label);
    float tx = AR() ? p.x + sz.x - 48 * S - ts.x : p.x + 48 * S;
    d->AddText(ImVec2(tx, p.y + (sz.y - ts.y) * .5f), col, label);
    return r;
}
static void gearNav(ImDrawList *d, ImVec2 c, float r, ImU32 col) { icGear(d, c, r, col, col == DARKTXT ? mixc(ICE, VIOLET, .5f) : SIDE); }
static bool seg(const char *id, const char *label, bool sel, ImVec2 sz)
{
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool r = ImGui::InvisibleButton(id, sz);
    bool hov = ImGui::IsItemHovered();
    ImDrawList *d = ImGui::GetWindowDrawList();
    if (sel) gradRect(d, p, ImVec2(p.x + sz.x, p.y + sz.y), ICE, VIOLET, sz.y * .5f);
    else d->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), hov ? CARD2 : IM_COL32(20, 30, 56, 255), sz.y * .5f);
    ImVec2 ts = ImGui::CalcTextSize(label);
    d->AddText(ImVec2(p.x + (sz.x - ts.x) * .5f, p.y + (sz.y - ts.y) * .5f), sel ? DARKTXT : TXT, label);
    return r;
}
static void keyCap(ImDrawList *d, ImVec2 p, const char *k)
{
    ImVec2 ts = ImGui::CalcTextSize(k);
    d->AddRectFilled(p, ImVec2(p.x + ts.x + 16 * S, p.y + 26 * S), IM_COL32(26, 38, 70, 255), 7 * S);
    d->AddRect(p, ImVec2(p.x + ts.x + 16 * S, p.y + 26 * S), IM_COL32(72, 214, 255, 90), 7 * S, 1);
    d->AddText(ImVec2(p.x + 8 * S, p.y + (26 * S - ts.y) * .5f), ICE, k);
}

// =================================================================== the menu
static int g_tab = 0;
static void drawUI()
{
    ImGuiIO &io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##root", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar);
    ImDrawList *d = ImGui::GetWindowDrawList();
    ImVec2 ws = io.DisplaySize;
    float sw = 232 * S; // sidebar width
    bool ar = AR();
    float sx = ar ? ws.x - sw : 0;   // sidebar x
    float cx = ar ? 0 : sw;          // content x
    float cwid = ws.x - sw;

    // backgrounds
    d->AddRectFilledMultiColor(ImVec2(cx, 0), ImVec2(cx + cwid, ws.y), IM_COL32(9, 14, 30, 255), IM_COL32(11, 20, 42, 255), IM_COL32(10, 14, 32, 255), IM_COL32(8, 11, 24, 255));
    d->AddRectFilled(ImVec2(sx, 0), ImVec2(sx + sw, ws.y), SIDE);
    d->AddLine(ImVec2(ar ? sx : sx + sw, 0), ImVec2(ar ? sx : sx + sw, ws.y), LINE);

    // window drag: anywhere on the sidebar top / content header
    auto dragZone = [&](const char *id, ImVec2 pos, ImVec2 sz) {
        ImGui::SetCursorScreenPos(pos);
        ImGui::InvisibleButton(id, sz);
        static POINT ds;
        static RECT wr;
        if (ImGui::IsItemActivated()) GetCursorPos(&ds), GetWindowRect(g_hwnd, &wr);
        if (ImGui::IsItemActive())
        {
            POINT p;
            GetCursorPos(&p);
            SetWindowPos(g_hwnd, nullptr, wr.left + p.x - ds.x, wr.top + p.y - ds.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    };
    dragZone("##dg1", ImVec2(sx, 0), ImVec2(sw, 86 * S));
    dragZone("##dg2", ImVec2(cx, 0), ImVec2(cwid - 110 * S, 84 * S));

    // ---------------- sidebar: brand
    {
        float ix = ar ? sx + sw - 20 * S - 48 * S : sx + 20 * S;
        if (g_icon) d->AddImageRounded((ImTextureID)(intptr_t)g_icon, ImVec2(ix, 22 * S), ImVec2(ix + 48 * S, 70 * S), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 12 * S);
        float tx0 = ar ? sx + 16 * S : ix + 60 * S, tx1 = ar ? ix - 12 * S : sx + sw - 10 * S;
        textAt(d, tx0, tx1, 24 * S, TXT, "M7L FILTER", g_big, 22.f * S);
        textAt(d, tx0, tx1, 52 * S, DIM, kVersion);
    }
    // nav
    struct Nav
    {
        const char *en, *ar;
        void (*ic)(ImDrawList *, ImVec2, float, ImU32);
    } nav[] = {{"Colors", "الألوان", icColors}, {"Light", "الإضاءة", icSun}, {"Effects", "التأثيرات", icSpark},
               {"Looks", "الطوابع", icGrid},    {"Settings", "الإعدادات", gearNav}, {"About", "حول", icInfo}};
    ImGui::SetCursorScreenPos(ImVec2(sx + 14 * S, 104 * S));
    ImGui::BeginGroup();
    for (int i = 0; i < 6; i++)
    {
        char id[8];
        snprintf(id, sizeof id, "##n%d", i);
        ImGui::SetCursorScreenPos(ImVec2(sx + 14 * S, 104 * S + i * 52 * S));
        if (navItem(id, TR(nav[i].en, nav[i].ar), g_tab == i, nav[i].ic, sw - 28 * S)) g_tab = i;
    }
    ImGui::EndGroup();
    // master switch (bottom of the sidebar)
    {
        float by = ws.y - 150 * S;
        d->AddLine(ImVec2(sx + 18 * S, by - 14 * S), ImVec2(sx + sw - 18 * S, by - 14 * S), LINE);
        ImVec2 p(sx + 18 * S, by), sz(sw - 36 * S, 46 * S);
        ImGui::SetCursorScreenPos(p);
        if (ImGui::InvisibleButton("##on", sz)) g_on = !g_on, g_dirty = true, saveAll();
        if (g_on) gradRect(d, p, ImVec2(p.x + sz.x, p.y + sz.y), ICE, VIOLET, 23 * S);
        else d->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), CARD2, 23 * S);
        bool knobRight = g_on != ar;
        float kx = knobRight ? p.x + sz.x - 23 * S : p.x + 23 * S;
        d->AddCircleFilled(ImVec2(kx, p.y + 23 * S), 17 * S, g_on ? DARKTXT : DIM, 32);
        const char *t = g_on ? TR("FILTER ON", "الفلتر شغال") : TR("FILTER OFF", "الفلتر مطفي");
        ImGui::PushFont(g_mid, 17.f * S);
        ImVec2 ts = ImGui::CalcTextSize(t);
        d->AddText(ImVec2(p.x + (sz.x - ts.x) * .5f + (knobRight ? -14 * S : 14 * S), p.y + (sz.y - ts.y) * .5f), g_on ? DARKTXT : TXT, t);
        ImGui::PopFont();
        // hotkeys
        float ky = by + 62 * S;
        const char *keys[3] = {"ALT+8", "ALT+9", "ALT+0"};
        const char *what[3] = {TR("menu", "المنيو"), TR("compare", "قارن"), TR("natural", "طبيعي")};
        float colw = (sw - 36 * S) / 3;
        for (int i = 0; i < 3; i++)
        {
            float x = sx + 18 * S + (ar ? 2 - i : i) * colw;
            ImVec2 ks = ImGui::CalcTextSize(keys[i]);
            keyCap(d, ImVec2(x + (colw - ks.x - 16 * S) * .5f, ky), keys[i]);
            ImVec2 wsz = ImGui::CalcTextSize(what[i]);
            d->AddText(ImVec2(x + (colw - wsz.x) * .5f, ky + 32 * S), DIM, what[i]);
        }
    }

    // ---------------- content header
    const char *titles[6][2] = {{"Colors", "الألوان"}, {"Light", "الإضاءة"}, {"Effects", "التأثيرات"}, {"Looks", "الطوابع"}, {"Settings", "الإعدادات"}, {"About", "حول"}};
    const char *subs[6][2] = {{"saturation, vibrance, temperature and tint", "التشبع وصفاء اللون ودرجة الحرارة والصبغة"},
                              {"brightness, contrast, gamma, shadows and highlights", "السطوع والتباين والجاما والظلال والإضاءات"},
                              {"screen shade (vignette) and film grain", "تظليل الحواف والتحبيب"},
                              {"one click looks and your own saved looks", "طوابع جاهزة بضغطة وطوابعك المحفوظة"},
                              {"language and how to use", "اللغة وطريقة الاستخدام"},
                              {"M7L TEAM, accounts and support", "M7L TEAM والحسابات والدعم"}};
    float hx0 = cx + 30 * S, hx1 = cx + cwid - 30 * S;
    textAt(d, ar ? hx0 + 100 * S : hx0, ar ? hx1 : hx1 - 100 * S, 22 * S, TXT, TR(titles[g_tab][0], titles[g_tab][1]), g_big, 26.f * S);
    textAt(d, ar ? hx0 + 100 * S : hx0, ar ? hx1 : hx1 - 100 * S, 56 * S, DIM, TR(subs[g_tab][0], subs[g_tab][1]));
    // window buttons
    {
        float bx = ar ? cx + 22 * S : cx + cwid - 22 * S - 76 * S;
        for (int i = 0; i < 2; i++)
        {
            ImVec2 c(bx + 17 * S + i * 42 * S, 40 * S);
            ImGui::SetCursorScreenPos(ImVec2(c.x - 17 * S, c.y - 17 * S));
            ImGui::PushID(i);
            bool clk = ImGui::InvisibleButton("##wb", ImVec2(34 * S, 34 * S));
            bool hv = ImGui::IsItemHovered();
            ImGui::PopID();
            bool isClose = (i == 1) != ar;
            d->AddCircleFilled(c, 17 * S, hv ? (isClose ? IM_COL32(230, 60, 90, 255) : CARD2) : IM_COL32(20, 30, 56, 255), 32);
            if (isClose)
            {
                float k = 5.5f * S;
                d->AddLine(ImVec2(c.x - k, c.y - k), ImVec2(c.x + k, c.y + k), TXT, 2 * S), d->AddLine(ImVec2(c.x + k, c.y - k), ImVec2(c.x - k, c.y + k), TXT, 2 * S);
            }
            else
                d->AddLine(ImVec2(c.x - 6 * S, c.y + 1 * S), ImVec2(c.x + 6 * S, c.y + 1 * S), TXT, 2 * S);
            if (clk) hideMenu();
            if (hv) ImGui::SetTooltip("%s", isClose ? TR("hide (keeps running, ALT+8 opens)", "إخفاء (يظل شغال، ALT+8 يفتح)") : TR("minimize", "تصغير"));
        }
    }
    // current look chip under the header
    {
        const char *cur = g_preset >= 0 && g_preset < (int)kPresets.size() ? TR(kPresets[g_preset].en, kPresets[g_preset].ar) : TR("CUSTOM", "مخصص");
        char b[96];
        snprintf(b, sizeof b, "%s  %s", ar ? cur : TR("LOOK:", "الطابع:"), ar ? TR("LOOK:", "الطابع:") : cur);
        ImVec2 ts = ImGui::CalcTextSize(b);
        float x = ar ? hx0 : hx1 - ts.x - 24 * S;
        if (g_tab < 4) d->AddRectFilled(ImVec2(x, 92 * S), ImVec2(x + ts.x + 24 * S, 120 * S), IM_COL32(24, 40, 76, 255), 14 * S),
                       d->AddText(ImVec2(x + 12 * S, 92 * S + (28 * S - ts.y) * .5f), ICE, b);
    }

    // ---------------- page
    ImGui::SetCursorScreenPos(ImVec2(cx + 26 * S, 132 * S));
    ImGui::BeginChild("##page", ImVec2(cwid - 52 * S, ws.y - 150 * S), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    bool ch = false;
    float rowH = kRowH * S;
    if (g_tab == 0)
    {
        cardBegin("##c0", nullptr, 4 * rowH + 24 * S);
        ch |= slider(TR("Saturation", "التشبع"), &L.sat, -100, 100, 0);
        ch |= slider(TR("Vibrance (colour clarity)", "صفاء اللون"), &L.vib, -100, 100, 0);
        ch |= slider(TR("Temperature  -  cold / warm", "درجة حرارة اللون  -  بارد / دافي"), &L.temp, -100, 100, 0);
        ch |= slider(TR("Tint  -  green / pink", "الصبغة  -  أخضر / وردي"), &L.tint, -100, 100, 0);
        cardEnd();
    }
    else if (g_tab == 1)
    {
        cardBegin("##c1", nullptr, 5 * rowH + 24 * S + (g_rampState ? 30 * S : 0));
        ch |= slider(TR("Brightness", "السطوع"), &L.bright, -100, 100, 0);
        ch |= slider(TR("Contrast", "التباين"), &L.contrast, -100, 100, 0);
        ch |= slider(TR("Gamma", "جاما"), &L.gamma, 0.5f, 2.0f, 1.0f, "%.2f");
        ch |= slider(TR("Shadows  -  dark areas", "الظلال  -  الأماكن الغامقة"), &L.shadows, -100, 100, 0);
        ch |= slider(TR("Highlights  -  bright areas", "الإضاءات  -  الأماكن الفاتحة"), &L.highlights, -100, 100, 0);
        if (g_rampState)
        {
            ImVec2 q = ImGui::GetCursorScreenPos();
            textAt(ImGui::GetWindowDrawList(), q.x + 20 * S, q.x + 20 * S + g_cw, q.y, IM_COL32(255, 200, 110, 255),
                   g_rampState == 1 ? TR("Windows limits gamma / shadows: a softer version is used.", "الويندوز يحدّ من الجاما والظلال: نستخدم نسخة أخف")
                                    : TR("Your display driver does not allow gamma / shadows.", "كرت الشاشة ما يسمح بالجاما والظلال"));
        }
        cardEnd();
    }
    else if (g_tab == 2)
    {
        cardBegin("##c2a", TR("SHADE  -  VIGNETTE", "التظليل  -  حواف الشاشة"), 2 * rowH + 60 * S);
        ch |= slider(TR("Strength", "القوة"), &L.vignette, 0, 100, 0);
        ch |= slider(TR("Size", "الحجم"), &L.vigSize, 0, 100, 50);
        cardEnd();
        cardBegin("##c2b", TR("FILM GRAIN", "التحبيب  -  شكل فيلم"), rowH + 60 * S);
        ch |= slider(TR("Grain", "التحبيب"), &L.grain, 0, 100, 0);
        cardEnd();
        cardBegin("##c2c", TR("SHARPEN / SMOOTH", "الحدة / التنعيم"), 96 * S);
        {
            ImVec2 q = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos(ImVec2(g_ox, q.y));
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + g_cw);
            ImGui::TextDisabled("%s", TR("Coming in the next version (they work inside the game picture).", "بتجي في النسخة الجاية (تشتغل داخل صورة اللعبة)"));
            ImGui::PopTextWrapPos();
        }
        cardEnd();
    }
    else if (g_tab == 3)
    {
        float w = ImGui::GetContentRegionAvail().x;
        float cw = (w - 2 * 12 * S) / 3;
        for (int i = 0; i < (int)kPresets.size(); i++)
        {
            int col = i % 3;
            if (ar) col = 2 - col;
            ImGui::SetCursorPos(ImVec2(col * (cw + 12 * S), (i / 3) * (96 * S)));
            ImGui::PushID(i);
            ImVec2 p = ImGui::GetCursorScreenPos(), sz(cw, 84 * S);
            bool clicked = ImGui::InvisibleButton("##p", sz);
            bool hov = ImGui::IsItemHovered();
            ImDrawList *cd = ImGui::GetWindowDrawList();
            cd->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), hov ? CARD2 : CARD, 14 * S);
            gradRect(cd, ImVec2(p.x + 10 * S, p.y + 10 * S), ImVec2(p.x + sz.x - 10 * S, p.y + 44 * S), kPresets[i].c1, kPresets[i].c2, 9 * S);
            cd->AddRect(p, ImVec2(p.x + sz.x, p.y + sz.y), g_preset == i ? ICE : LINE, 14 * S, g_preset == i ? 2.2f * S : 1.f);
            const char *n = TR(kPresets[i].en, kPresets[i].ar);
            ImVec2 ts = ImGui::CalcTextSize(n);
            cd->AddText(ImVec2(p.x + (sz.x - ts.x) * .5f, p.y + 54 * S), g_preset == i ? ICE : TXT, n);
            if (clicked) L = kPresets[i].l, g_preset = i, ch = true;
            ImGui::PopID();
        }
        ImGui::SetCursorPos(ImVec2(0, ((int)kPresets.size() + 2) / 3 * 96 * S + 6 * S));
        cardBegin("##slots", TR("MY LOOKS", "طوابعي"), 3 * 46 * S + 56 * S);
        for (int i = 0; i < 3; i++)
        {
            ImGui::PushID(100 + i);
            std::wstring f = cfgDir() + L"\\slot" + std::to_wstring(i + 1) + L".txt";
            bool has = GetFileAttributesW(f.c_str()) != INVALID_FILE_ATTRIBUTES;
            ImVec2 q = ImGui::GetCursorScreenPos();
            q.x = g_ox;
            char b[48];
            snprintf(b, sizeof b, ar ? "%d %s" : "%s %d", ar ? i + 1 : 0, "");
            snprintf(b, sizeof b, "%s %d", TR("SLOT", "خانة"), i + 1);
            textAt(ImGui::GetWindowDrawList(), q.x, q.x + g_cw, q.y + 8 * S, has ? TXT : DIM, b);
            float bw = 110 * S;
            ImGui::SetCursorScreenPos(ImVec2(ar ? q.x : q.x + g_cw - 2 * bw - 10 * S, q.y));
            if (seg("##sv", TR("SAVE", "حفظ"), false, ImVec2(bw, 34 * S))) writeFile(f, lookStr(L));
            ImGui::SameLine(0, 10 * S);
            ImGui::BeginDisabled(!has);
            if (seg("##ld", TR("LOAD", "تحميل"), false, ImVec2(bw, 34 * S))) L = lookParse(readFile(f)), g_preset = -1, ch = true;
            ImGui::EndDisabled();
            ImGui::SetCursorScreenPos(ImVec2(q.x, q.y + 46 * S));
            ImGui::PopID();
        }
        cardEnd();
    }
    else if (g_tab == 4)
    {
        cardBegin("##lang", TR("LANGUAGE", "اللغة"), 104 * S);
        {
            ImVec2 q = ImGui::GetCursorScreenPos();
            float bw = 150 * S;
            ImGui::SetCursorScreenPos(ImVec2(ar ? g_ox + g_cw - 2 * bw - 10 * S : g_ox, q.y));
            if (seg("##en", "English", g_lang == 0, ImVec2(bw, 38 * S))) g_lang = 0, saveAll();
            ImGui::SameLine(0, 10 * S);
            if (seg("##ar", Arabic::shape("العربية").c_str(), g_lang == 1, ImVec2(bw, 38 * S))) g_lang = 1, saveAll();
        }
        cardEnd();
        const char *steps[][2] = {{"Keep M7L FILTER running (icon next to the clock).", "خل M7L FILTER شغال (أيقونته جنب الساعة)"},
                                  {"Start your game and press ALT + 8: the menu opens over it.", "شغّل اللعبة واضغط ALT + 8: المنيو يطلع فوقها"},
                                  {"Move the sliders: the game changes live.", "حرّك الأشرطة: اللعبة تتغير مباشرة"},
                                  {"ALT + 8 again goes back to the game. ALT + 9 compares.", "ALT + 8 مرة ثانية يرجعك للعبة. ALT + 9 للمقارنة"},
                                  {"Best in Borderless / Windowed mode. Nothing is put inside the game.", "الأفضل Borderless أو Windowed. ما يدخل شي داخل اللعبة"}};
        cardBegin("##how", TR("HOW TO USE", "طريقة الاستخدام"), 5 * 38 * S + 60 * S);
        for (int i = 0; i < 5; i++)
        {
            ImVec2 q = ImGui::GetCursorScreenPos();
            ImDrawList *cd = ImGui::GetWindowDrawList();
            float nx = ar ? g_ox + g_cw - 13 * S : g_ox + 13 * S;
            cd->AddCircleFilled(ImVec2(nx, q.y + 12 * S), 13 * S, IM_COL32(30, 60, 110, 255), 24);
            char n[4];
            snprintf(n, sizeof n, "%d", i + 1);
            ImVec2 ns = ImGui::CalcTextSize(n);
            cd->AddText(ImVec2(nx - ns.x * .5f, q.y + 12 * S - ns.y * .5f), ICE, n);
            textAt(cd, g_ox + 38 * S, g_ox + g_cw - 38 * S, q.y + 2 * S, TXT, TR(steps[i][0], steps[i][1]));
            ImGui::Dummy(ImVec2(g_cw, 28 * S));
        }
        cardEnd();
        ImVec2 q = ImGui::GetCursorScreenPos();
        ImVec2 sz(ImGui::GetContentRegionAvail().x, 44 * S);
        if (ImGui::InvisibleButton("##exit", sz)) g_quit = true;
        bool hv = ImGui::IsItemHovered();
        ImDrawList *cd = ImGui::GetWindowDrawList();
        cd->AddRectFilled(q, ImVec2(q.x + sz.x, q.y + sz.y), hv ? IM_COL32(200, 50, 80, 255) : IM_COL32(60, 24, 44, 255), 14 * S);
        const char *et = TR("EXIT M7L FILTER  -  colours back to normal", "إغلاق M7L FILTER  -  الألوان ترجع طبيعية");
        ImVec2 ets = ImGui::CalcTextSize(et);
        cd->AddText(ImVec2(q.x + (sz.x - ets.x) * .5f, q.y + (sz.y - ets.y) * .5f), TXT, et);
    }
    else
    {
        // brand card
        cardBegin("##brand", nullptr, 112 * S);
        {
            ImGui::Dummy(ImVec2(0, 0));
            ImGui::SetCursorPos(ImVec2(20 * S, 12 * S));
            ImDrawList *cd = ImGui::GetWindowDrawList();
            ImVec2 q = ImGui::GetCursorScreenPos();
            float ix = ar ? g_ox + g_cw - 88 * S : g_ox;
            if (g_icon) cd->AddImageRounded((ImTextureID)(intptr_t)g_icon, ImVec2(ix, q.y), ImVec2(ix + 88 * S, q.y + 88 * S), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 18 * S);
            float t0 = ar ? g_ox : g_ox + 106 * S, t1 = ar ? ix - 18 * S : g_ox + g_cw;
            textAt(cd, t0, t1, q.y + 6 * S, TXT, "M7L FILTER", g_big, 28.f * S);
            char vb[64];
            snprintf(vb, sizeof vb, "%s  -  %s", kVersion, TR("game colour studio", "استوديو ألوان الألعاب"));
            textAt(cd, t0, t1, q.y + 44 * S, DIM, vb);
            textAt(cd, t0, t1, q.y + 66 * S, ICE, TR("Made by M7L TEAM", "صنع بواسطة M7L TEAM"));
        }
        cardEnd();
        // accounts: platform icons
        cardBegin("##acc", TR("ACCOUNTS", "الحسابات"), 168 * S);
        {
            struct Soc
            {
                const char *n;
                const wchar_t *u;
                ImU32 c1, c2;
                int ic;
            } soc[] = {{"@m7lmisoz", L"https://x.com/m7lmisoz", IM_COL32(40, 46, 60, 255), IM_COL32(10, 12, 18, 255), 0},
                       {"@m7lmisoz", L"https://t.me/m7lmisoz", IM_COL32(54, 180, 240, 255), IM_COL32(24, 130, 200, 255), 1},
                       {"@androidplus4494", L"https://youtube.com/@androidplus4494", IM_COL32(255, 60, 60, 255), IM_COL32(200, 20, 30, 255), 2},
                       {"m7l.misoz", L"https://instagram.com/m7l.misoz", IM_COL32(250, 170, 60, 255), IM_COL32(200, 40, 150, 255), 3}};
            const char *names[4] = {"X", "Telegram", "YouTube", "Instagram"};
            ImDrawList *cd = ImGui::GetWindowDrawList();
            ImVec2 q = ImGui::GetCursorScreenPos();
            float colw = g_cw / 4;
            for (int i = 0; i < 4; i++)
            {
                int k = ar ? 3 - i : i;
                ImVec2 c(g_ox + colw * k + colw * .5f, q.y + 30 * S);
                ImGui::SetCursorScreenPos(ImVec2(c.x - colw * .5f, q.y - 4 * S));
                ImGui::PushID(i);
                if (ImGui::InvisibleButton("##s", ImVec2(colw, 96 * S))) openUrl(soc[i].u);
                bool hv = ImGui::IsItemHovered();
                ImGui::PopID();
                float R = (hv ? 30 : 28) * S;
                if (hv) cd->AddCircleFilled(c, R + 8 * S, (soc[i].c1 & 0x00FFFFFF) | 0x40000000, 40);
                // gradient-ish disc
                cd->AddCircleFilled(c, R, soc[i].c2, 48);
                cd->AddCircleFilled(ImVec2(c.x - R * .18f, c.y - R * .2f), R * .78f, (soc[i].c1 & 0x00FFFFFF) | 0xB0000000, 48);
                ImU32 w = IM_COL32(255, 255, 255, 255);
                if (soc[i].ic == 0) icX(cd, c, R * .6f, w);
                else if (soc[i].ic == 1) icTelegram(cd, ImVec2(c.x - R * .04f, c.y), R * .62f, w);
                else if (soc[i].ic == 2) icYouTube(cd, c, R * .62f, w, soc[i].c2);
                else icInstagram(cd, c, R * .58f, w);
                ImVec2 ns = ImGui::CalcTextSize(names[i]);
                cd->AddText(ImVec2(c.x - ns.x * .5f, c.y + 38 * S), TXT, names[i]);
                ImVec2 hs = ImGui::CalcTextSize(soc[i].n);
                cd->AddText(ImVec2(c.x - hs.x * .5f, c.y + 58 * S), DIM, soc[i].n);
            }
        }
        cardEnd();
        // support
        cardBegin("##sup", TR("SUPPORT M7L TEAM", "ادعم M7L TEAM"), 112 * S);
        {
            ImDrawList *cd = ImGui::GetWindowDrawList();
            ImVec2 q = ImGui::GetCursorScreenPos();
            float bw = (g_cw - 12 * S) / 2;
            struct B
            {
                const char *n;
                const wchar_t *u;
                ImU32 c1, c2, tc;
                bool pp;
            } bs[2] = {{"PayPal", L"https://www.paypal.com/paypalme/hakrm7l", IM_COL32(0, 140, 255, 255), IM_COL32(0, 70, 180, 255), IM_COL32(255, 255, 255, 255), true},
                       {"Binance Pay", L"https://app.binance.com/uni-qr/PfoV6pcz", IM_COL32(252, 213, 53, 255), IM_COL32(240, 160, 10, 255), IM_COL32(24, 20, 6, 255), false}};
            for (int i = 0; i < 2; i++)
            {
                int k = ar ? 1 - i : i;
                ImVec2 p(g_ox + k * (bw + 12 * S), q.y), sz(bw, 50 * S);
                ImGui::SetCursorScreenPos(p);
                ImGui::PushID(200 + i);
                if (ImGui::InvisibleButton("##b", sz)) openUrl(bs[i].u);
                bool hv = ImGui::IsItemHovered();
                ImGui::PopID();
                gradRect(cd, p, ImVec2(p.x + sz.x, p.y + sz.y), hv ? mixc(bs[i].c1, IM_COL32_WHITE, .15f) : bs[i].c1, bs[i].c2, 14 * S);
                ImGui::PushFont(g_mid, 18.f * S);
                ImVec2 ts = ImGui::CalcTextSize(bs[i].n);
                float tot = 30 * S + ts.x;
                ImVec2 ic(p.x + (sz.x - tot) * .5f + 10 * S, p.y + sz.y * .5f);
                if (bs[i].pp) icPayPal(cd, ic, 11 * S, bs[i].tc);
                else icBinance(cd, ic, 12 * S, bs[i].tc);
                cd->AddText(ImVec2(ic.x + 20 * S, p.y + (sz.y - ts.y) * .5f), bs[i].tc, bs[i].n);
                ImGui::PopFont();
            }
        }
        cardEnd();
        {
            ImVec2 q = ImGui::GetCursorScreenPos();
            const char *c = TR("(c) 2026 M7L TEAM  -  all rights reserved. Do not re-upload or sell this app.", "جميع الحقوق محفوظة لـ M7L TEAM 2026 - ممنوع إعادة رفع التطبيق أو بيعه");
            ImVec2 ts = ImGui::CalcTextSize(c);
            ImGui::GetWindowDrawList()->AddText(ImVec2(q.x + (ImGui::GetContentRegionAvail().x - ts.x) * .5f, q.y + 4 * S), DIM, c);
            ImGui::Dummy(ImVec2(0, 30 * S));
        }
    }
    ImGui::Dummy(ImVec2(0, 0));
    ImGui::EndChild();
    if (ch)
    {
        if (g_tab != 3) g_preset = -1;
        g_dirty = true;
        saveAll();
    }
    ImGui::Dummy(ImVec2(0, 0));
    ImGui::End();
}

// =================================================================== main
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int)
{
    HANDLE mx = CreateMutexW(nullptr, TRUE, L"M7L_FILTER_ONE");
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        HWND w = FindWindowW(L"M7L_FILTER_MAIN", nullptr);
        if (w) ShowWindow(w, SW_SHOW), SetForegroundWindow(w);
        return 0;
    }
    SetProcessDPIAware();
    HDC sdc = GetDC(nullptr);
    S = std::max(1.0f, GetDeviceCaps(sdc, LOGPIXELSX) / 96.f);
    ReleaseDC(nullptr, sdc);
    loadAll();
    makePresets();
    magInit();
    fxCreate();

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"M7L_FILTER_MAIN";
    RegisterClassExW(&wc);
    int W = (int)(W0 * S), H = (int)(H0 * S);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    g_hwnd = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"M7L FILTER", WS_POPUP | WS_MINIMIZEBOX, (wa.right - W) / 2, (wa.bottom - H) / 2, W, H, nullptr, nullptr, inst, nullptr);
    DWORD corner = 2; // round corners on Windows 11
    DwmSetWindowAttribute(g_hwnd, 33, &corner, sizeof corner);
    BOOL dark = TRUE;
    DwmSetWindowAttribute(g_hwnd, 20, &dark, sizeof dark);

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = g_hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    D3D_FEATURE_LEVEL fl;
    const D3D_FEATURE_LEVEL lv[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, lv, 2, D3D11_SDK_VERSION, &sd, &g_sc, &g_dev, &fl, &g_ctx)) &&
        FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, lv, 2, D3D11_SDK_VERSION, &sd, &g_sc, &g_dev, &fl, &g_ctx)))
        return 1;
    makeRtv();
    {
        D3D11_TEXTURE2D_DESC td{};
        td.Width = td.Height = 128, td.MipLevels = td.ArraySize = 1, td.Format = DXGI_FORMAT_R8G8B8A8_UNORM, td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT, td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA srd{kIconRGBA, 128 * 4, 0};
        ID3D11Texture2D *t = nullptr;
        if (SUCCEEDED(g_dev->CreateTexture2D(&td, &srd, &t)) && t) g_dev->CreateShaderResourceView(t, nullptr, &g_icon), t->Release();
    }
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigErrorRecoveryEnableTooltip = false;
    io.ConfigErrorRecoveryEnableAssert = false;
    const char *f1 = "C:\\Windows\\Fonts\\segoeui.ttf", *f2 = "C:\\Windows\\Fonts\\segoeuib.ttf", *f3 = "C:\\Windows\\Fonts\\seguisb.ttf";
    auto has = [](const char *f) { return GetFileAttributesA(f) != INVALID_FILE_ATTRIBUTES; };
    if (has(f1)) io.Fonts->AddFontFromFileTTF(f1, 17.f * S);
    else io.Fonts->AddFontDefault();
    Arabic::addFont(17.f * S);
    g_big = has(f2) ? io.Fonts->AddFontFromFileTTF(f2, 28.f * S) : io.Fonts->Fonts[0];
    g_mid = has(f3) ? io.Fonts->AddFontFromFileTTF(f3, 19.f * S) : io.Fonts->Fonts[0];
    theme();
    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_dev, g_ctx);

    // hotkeys
    bool hk = RegisterHotKey(g_hwnd, 1, MOD_ALT | MOD_NOREPEAT, '8');
    RegisterHotKey(g_hwnd, 2, MOD_ALT | MOD_NOREPEAT, '9');
    RegisterHotKey(g_hwnd, 3, MOD_ALT | MOD_NOREPEAT, '0');
    // tray icon
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    g_nid.uCallbackMessage = WM_APP + 1;
    g_nid.hIcon = wc.hIcon;
    wcscpy(g_nid.szTip, L"M7L FILTER  -  ALT + 8");
    Shell_NotifyIconW(NIM_ADD, &g_nid);
    if (!hk) trayBalloon(L"M7L FILTER", L"ALT + 8 is used by another app. Open M7L FILTER from the tray icon.");

    ShowWindow(g_hwnd, SW_SHOW);
    SetForegroundWindow(g_hwnd);
    DWORD lastFx = 0;
    bool grainAnim = false;
    while (!g_quit)
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) g_quit = true;
        }
        if (g_dirty)
        {
            applyMatrix(L, g_on);
            applyRamp(L, g_on);
            grainAnim = fxUpdate(L, g_on);
            lastFx = GetTickCount();
            g_dirty = false;
        }
        else if (grainAnim && GetTickCount() - lastFx > 45)
            fxUpdate(L, g_on), lastFx = GetTickCount();
        else if (IsWindowVisible(g_fx) && GetTickCount() - lastFx > 1000)
        {
            SetWindowPos(g_fx, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            lastFx = GetTickCount();
        }
        if (!IsWindowVisible(g_hwnd) || IsIconic(g_hwnd))
        {
            Sleep(grainAnim ? 10 : 30);
            continue;
        }
        // over a game: if the game takes the focus back, hide the menu
        if (g_overGame && GetForegroundWindow() == g_prevFg) hideMenu();
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        drawUI();
        ImGui::Render();
        const float clear[4] = {0.03f, 0.05f, 0.10f, 1};
        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_ctx->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_sc->Present(1, 0);
    }
    restoreScreen();
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    if (mx) CloseHandle(mx);
    return 0;
}
