/* GaiaVoyage — coque Windows du noyau portable (0.13) : une fenêtre, le banc d'essai, le journal à côté du .exe.
   Sans bibliothèque C (fonctions de Windows seulement : kernel32, user32, gdi32) : un petit .exe sans dépendance,
   construit sous Linux avec clang et lld (voir construire.sh). Les déclarations de Windows sont écrites ici, à la
   main (les en-têtes de Microsoft ne sont pas libres de diffusion) : seulement ce qui sert. */
#include "../noyau.h"
#include "../plateforme.h"

typedef void *HANDLE, *HWND, *HDC, *HINSTANCE, *HICON, *HCURSOR, *HBRUSH, *HMENU, *HMODULE;
typedef unsigned int UINT;
typedef unsigned long DWORD;                      /* 32 bits sous Windows */
typedef int BOOL;
typedef long LONG;
typedef unsigned short WORD;
typedef unsigned short WCHAR;
typedef long long LONG_PTR;
typedef unsigned long long ULONG_PTR, WPARAM, SIZE_T;
typedef long long LPARAM, LRESULT;
typedef LRESULT (*WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef struct { LONG left, top, right, bottom; } RECT;
typedef struct { LONG x, y; } POINT;
typedef struct { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; DWORD lPrivate; } MSG;
typedef struct {
    UINT style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HINSTANCE hInstance; HICON hIcon; HCURSOR hCursor;
    HBRUSH hbrBackground; const WCHAR *lpszMenuName, *lpszClassName;
} WNDCLASSW;
typedef struct {
    DWORD biSize; LONG biWidth, biHeight; WORD biPlanes, biBitCount; DWORD biCompression, biSizeImage;
    LONG biXPelsPerMeter, biYPelsPerMeter; DWORD biClrUsed, biClrImportant;
} BITMAPINFOHEADER;
typedef struct { BITMAPINFOHEADER bmiHeader; DWORD bmiColors[1]; } BITMAPINFO;
typedef struct { HDC hdc; BOOL fErase; RECT rcPaint; BOOL fRestore, fIncUpdate; unsigned char rgbReserved[32]; } PAINTSTRUCT;
typedef struct {
    DWORD dwLength, dwMemoryLoad; unsigned long long ullTotalPhys, ullAvailPhys, ullTotalPageFile, ullAvailPageFile,
    ullTotalVirtual, ullAvailVirtual, ullAvailExtendedVirtual;
} MEMORYSTATUSEX;
typedef struct {
    WORD wProcessorArchitecture, wReserved; DWORD dwPageSize; void *lpMinimumApplicationAddress,
    *lpMaximumApplicationAddress; ULONG_PTR dwActiveProcessorMask; DWORD dwNumberOfProcessors, dwProcessorType,
    dwAllocationGranularity; WORD wProcessorLevel, wProcessorRevision;
} SYSTEM_INFO;
typedef struct { DWORD cb; WCHAR DeviceName[32]; WCHAR DeviceString[128]; DWORD StateFlags; WCHAR DeviceID[128], DeviceKey[128]; } DISPLAY_DEVICEW;
typedef struct { DWORD dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber, dwPlatformId; WCHAR szCSDVersion[128]; } OSVERSIONINFOW;
typedef struct { long long QuadPart; } LARGE_INTEGER;

#define API __declspec(dllimport)
API DWORD GetModuleFileNameW(HMODULE, WCHAR *, DWORD);
API HANDLE CreateFileW(const WCHAR *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
API BOOL ReadFile(HANDLE, void *, DWORD, DWORD *, void *);
API BOOL WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
API BOOL CloseHandle(HANDLE);
API DWORD GetFileSize(HANDLE, DWORD *);
API HANDLE GetProcessHeap(void);
API void *HeapAlloc(HANDLE, DWORD, SIZE_T);
API BOOL HeapFree(HANDLE, DWORD, void *);
API BOOL QueryPerformanceCounter(LARGE_INTEGER *);
API BOOL QueryPerformanceFrequency(LARGE_INTEGER *);
API void ExitProcess(UINT);
API HMODULE GetModuleHandleW(const WCHAR *);
API int MultiByteToWideChar(UINT, DWORD, const char *, int, WCHAR *, int);
API BOOL GlobalMemoryStatusEx(MEMORYSTATUSEX *);
API void GetSystemInfo(SYSTEM_INFO *);
API void Sleep(DWORD);
API void *GetProcAddress(HMODULE, const char *);
API WORD RegisterClassW(const WNDCLASSW *);
API HWND CreateWindowExW(DWORD, const WCHAR *, const WCHAR *, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, void *);
API LRESULT DefWindowProcW(HWND, UINT, WPARAM, LPARAM);
API BOOL ShowWindow(HWND, int);
API BOOL PeekMessageW(MSG *, HWND, UINT, UINT, UINT);
API BOOL GetMessageW(MSG *, HWND, UINT, UINT);
API BOOL TranslateMessage(const MSG *);
API LRESULT DispatchMessageW(const MSG *);
API HDC GetDC(HWND);
API int ReleaseDC(HWND, HDC);
API BOOL SetWindowTextW(HWND, const WCHAR *);
API void PostQuitMessage(int);
API HCURSOR LoadCursorW(HINSTANCE, const WCHAR *);
API int GetSystemMetrics(int);
API BOOL EnumDisplayDevicesW(const WCHAR *, DWORD, DISPLAY_DEVICEW *, DWORD);
API BOOL AdjustWindowRect(RECT *, DWORD, BOOL);
API BOOL GetClientRect(HWND, RECT *);
API HDC BeginPaint(HWND, PAINTSTRUCT *);
API BOOL EndPaint(HWND, const PAINTSTRUCT *);
API BOOL SetProcessDPIAware(void);
API BOOL InvalidateRect(HWND, const RECT *, BOOL);
API int StretchDIBits(HDC, int, int, int, int, int, int, int, int, const void *, const BITMAPINFO *, UINT, DWORD);
API int SetStretchBltMode(HDC, int);
API BOOL TextOutW(HDC, int, int, const WCHAR *, int);
API unsigned long SetTextColor(HDC, unsigned long);
API unsigned long SetBkColor(HDC, unsigned long);
API BOOL PatBlt(HDC, int, int, int, int, DWORD);
API void *SelectObject(HDC, void *);
API void *GetStockObject(int);

int _fltused = 0x9875;                            /* flottants sans bibliothèque C (exigé par l'éditeur de liens) */

/* le compilateur peut appeler ces trois fonctions de lui-même (copies, remises à zéro) */
void *memset(void *d, int c, SIZE_T n) { unsigned char *p = (unsigned char *)d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, SIZE_T n) { unsigned char *p = (unsigned char *)d; const unsigned char *q = (const unsigned char *)s; while (n--) *p++ = *q++; return d; }
void *memmove(void *d, const void *s, SIZE_T n) {
    unsigned char *p = (unsigned char *)d; const unsigned char *q = (const unsigned char *)s;
    if (p < q) while (n--) *p++ = *q++; else { p += n; q += n; while (n--) *--p = *--q; }
    return d;
}

static HWND fenetre;
static int quitter = 0, fini = 0;
static const unsigned int *derniere = 0;
static int dw = 0, dh = 0;
static WCHAR etat[256];
static double frequence = 1.0;
#define BANDE 28                                  /* bande d'état en bas de la fenêtre (pixels) */
#define LARGEUR 1024
#define HAUTEUR 768

/* ------------------------------------------------------------------ chemins : à côté du .exe */
static void chemin(WCHAR *c, const char *nom) {
    DWORD n = GetModuleFileNameW(0, c, 1000), k = n;
    while (k > 0 && c[k - 1] != '\\') k--;
    MultiByteToWideChar(65001, 0, nom, -1, c + k, (int)(1023 - k));    /* 65001 : UTF-8 */
}

void *pf_alloc(unsigned long n) { return HeapAlloc(GetProcessHeap(), 0, n); }
void pf_free(void *p) { HeapFree(GetProcessHeap(), 0, p); }
double pf_secondes(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return (double)t.QuadPart / frequence; }

long pf_lire_integre(unsigned char **d) { (void)d; return -1; }   /* données à côté du programme */
long pf_lire(const char *nom, unsigned char **d) {
    WCHAR c[1024];
    HANDLE f;
    DWORD n, lu = 0, total = 0;
    chemin(c, nom);
    f = CreateFileW(c, 0x80000000u, 1, 0, 3, 0x80, 0);        /* lecture, partage en lecture, fichier existant */
    if (f == (HANDLE)(LONG_PTR)-1) return -1;
    n = GetFileSize(f, 0);
    *d = (unsigned char *)pf_alloc(n);
    if (!*d) { CloseHandle(f); return -1; }
    while (total < n && ReadFile(f, *d + total, n - total, &lu, 0) && lu > 0) total += lu;
    CloseHandle(f);
    return total == n ? (long)n : -1;
}

int pf_ecrire(const char *nom, const char *t, long n) {           /* UTF-8 avec BOM, fins de ligne CR LF */
    WCHAR c[1024];
    HANDLE f;
    DWORD ec;
    char *b = (char *)pf_alloc((unsigned long)(2 * n + 4));
    long i, k = 0;
    if (!b) return 1;
    b[k++] = (char)0xEF; b[k++] = (char)0xBB; b[k++] = (char)0xBF;
    for (i = 0; i < n; i++) { if (t[i] == '\n') b[k++] = '\r'; b[k++] = t[i]; }
    chemin(c, nom);
    f = CreateFileW(c, 0x40000000u, 1, 0, 2, 0x80, 0);        /* écriture, remplace le fichier */
    if (f == (HANDLE)(LONG_PTR)-1) { pf_free(b); return 1; }
    WriteFile(f, b, (DWORD)k, &ec, 0);
    CloseHandle(f);
    pf_free(b);
    return 0;
}

/* ------------------------------------------------------------------ fenêtre */
static void dessiner(HDC dc) {
    RECT r;
    int cw, ch, iw, ih, x0, y0, n = 0;
    GetClientRect(fenetre, &r);
    cw = r.right - r.left; ch = r.bottom - r.top - BANDE;
    PatBlt(dc, 0, 0, cw, ch + BANDE, 0x00000042);                 /* noir (BLACKNESS) */
    if (derniere && ch > 0) {
        BITMAPINFO bi;
        double e = (double)cw / dw < (double)ch / dh ? (double)cw / dw : (double)ch / dh;
        if (e > 1.0) e = 1.0;                                     /* jamais agrandie : pixels exacts */
        iw = (int)(dw * e); ih = (int)(dh * e); x0 = (cw - iw) / 2; y0 = (ch - ih) / 2;
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = dw; bi.bmiHeader.biHeight = -dh;
        bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = 0;
        bi.bmiHeader.biSizeImage = 0; bi.bmiHeader.biXPelsPerMeter = bi.bmiHeader.biYPelsPerMeter = 0;
        bi.bmiHeader.biClrUsed = bi.bmiHeader.biClrImportant = 0;
        SetStretchBltMode(dc, 4);                                 /* HALFTONE si réduite */
        StretchDIBits(dc, x0, y0, iw, ih, 0, 0, dw, dh, derniere, &bi, 0, 0x00CC0020);   /* SRCCOPY */
    }
    while (etat[n]) n++;
    SetTextColor(dc, 0x00DDDDDD); SetBkColor(dc, 0);
    TextOutW(dc, 8, ch + 6, etat, n);
}

static LRESULT proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == 0x0010) { quitter = 1; if (fini) PostQuitMessage(0); return 0; }      /* WM_CLOSE */
    if (m == 0x0100 && w == 0x1B) { quitter = 1; if (fini) PostQuitMessage(0); return 0; }   /* Échap */
    if (m == 0x000F) { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); dessiner(dc); EndPaint(h, &ps); return 0; }
    if (m == 0x0014) return 1;                                    /* WM_ERASEBKGND : rien (pas de clignotement) */
    return DefWindowProcW(h, m, w, l);
}

static unsigned int *copie = 0;                   /* notre copie de la dernière image (pour redessiner la fenêtre :
                                                     l'image du banc est libérée après chaque essai) */
void pf_afficher(const unsigned int *image, int w, int h) {
    HDC dc;
    long i, n = (long)w * h;
    if (!copie || w != dw || h != dh) {
        if (copie) pf_free(copie);
        copie = (unsigned int *)pf_alloc(sizeof(unsigned int) * (unsigned long)n);
        if (!copie) { derniere = 0; return; }
    }
    for (i = 0; i < n; i++) copie[i] = image[i];
    derniere = copie; dw = w; dh = h;
    dc = GetDC(fenetre);
    dessiner(dc);
    ReleaseDC(fenetre, dc);
}

void pf_message(const char *t) {
    HDC dc;
    MultiByteToWideChar(65001, 0, t, -1, etat, 255);
    etat[255] = 0;
    dc = GetDC(fenetre); dessiner(dc); ReleaseDC(fenetre, dc);
}

int pf_interrompu(void) {
    MSG m;
    while (PeekMessageW(&m, 0, 0, 0, 1)) { TranslateMessage(&m); DispatchMessageW(&m); }   /* PM_REMOVE */
    return quitter;
}

const char *pf_nom(void) { return "Windows (x86-64)"; }

/* ------------------------------------------------------------------ description de la machine */
static void cpuid(unsigned int f, unsigned int r[4]) {
    __asm__ volatile("cpuid" : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3]) : "a"(f), "c"(0));
}
static void ajout_w(Texte *t, const WCHAR *w) {       /* UTF-16 -> UTF-8 (sans les paires de substitution) */
    char b[4];
    for (; *w; w++) {
        unsigned int c = *w;
        if (c < 0x80) { b[0] = (char)c; b[1] = 0; }
        else if (c < 0x800) { b[0] = (char)(0xC0 | (c >> 6)); b[1] = (char)(0x80 | (c & 63)); b[2] = 0; }
        else { b[0] = (char)(0xE0 | (c >> 12)); b[1] = (char)(0x80 | ((c >> 6) & 63)); b[2] = (char)(0x80 | (c & 63)); b[3] = 0; }
        t_ajout(t, b);
    }
}
void pf_infos(void *tt) {
    Texte *t = (Texte *)tt;
    unsigned int r[4], marque[12];
    char nom[49];
    int i;
    MEMORYSTATUSEX m;
    SYSTEM_INFO s;
    DISPLAY_DEVICEW dd;
    OSVERSIONINFOW v;
    LONG (*rtl)(OSVERSIONINFOW *);
    cpuid(0x80000000u, r);
    if (r[0] >= 0x80000004u) {
        cpuid(0x80000002u, marque); cpuid(0x80000003u, marque + 4); cpuid(0x80000004u, marque + 8);
        for (i = 0; i < 48; i++) nom[i] = ((char *)marque)[i];
        nom[48] = 0;
        i = 0; while (nom[i] == ' ') i++;
        t_ajout(t, "Processeur : "); t_ligne(t, nom + i);
    }
    GetSystemInfo(&s);
    t_ajout(t, "Cœurs logiques : "); t_entier(t, (long)s.dwNumberOfProcessors); t_ajout(t, "\n");
    cpuid(1, r);
    t_ajout(t, "Jeux d'instructions : SSE2 "); t_ajout(t, (r[3] >> 26) & 1 ? "oui" : "non");
    t_ajout(t, ", SSE4.1 "); t_ajout(t, (r[2] >> 19) & 1 ? "oui" : "non");
    t_ajout(t, ", AVX "); t_ligne(t, (r[2] >> 28) & 1 ? "oui" : "non");
    m.dwLength = sizeof(m);
    if (GlobalMemoryStatusEx(&m)) { t_ajout(t, "Mémoire : "); t_reel(t, (double)m.ullTotalPhys / 1073741824.0, 1); t_ligne(t, " Gio"); }
    rtl = (LONG (*)(OSVERSIONINFOW *))GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    v.dwOSVersionInfoSize = sizeof(v);
    if (rtl && rtl(&v) == 0) {
        t_ajout(t, "Windows : "); t_entier(t, (long)v.dwMajorVersion); t_ajout(t, ".");
        t_entier(t, (long)v.dwMinorVersion); t_ajout(t, " (build "); t_entier(t, (long)v.dwBuildNumber);
        t_ligne(t, v.dwBuildNumber >= 22000 ? ", Windows 11)" : ")");
    }
    for (i = 0; i < 8; i++) {
        dd.cb = sizeof(dd);
        if (!EnumDisplayDevicesW(0, (DWORD)i, &dd, 0)) break;
        if (dd.StateFlags & 4u) { t_ajout(t, "Carte graphique : "); ajout_w(t, dd.DeviceString); t_ajout(t, "\n"); break; }
    }
    t_ajout(t, "Écran : "); t_entier(t, GetSystemMetrics(0)); t_ajout(t, " × "); t_entier(t, GetSystemMetrics(1));
    t_ligne(t, " pixels");
}

/* calcul vectoriel SSE (vecteurs de 4 flottants : 4 chaînes × 4 × 2 = 32 opérations par tour) */
typedef float v4 __attribute__((vector_size(16)));
double pf_vecteurs(long n) {
    v4 a = { 1, 1.1f, 0.9f, 1.05f }, b = a, c = a, d = a, k1 = { 0.999999f, 0.999999f, 0.999999f, 0.999999f },
       k2 = { 0.000001f, 0.000001f, 0.000001f, 0.000001f };
    long i, tours = 1000;
    double t = 0.0;
    volatile float puits;
    (void)n;
    for (;;) {
        double t0 = pf_secondes();
        for (i = 0; i < tours; i++) { a = a * k1 + k2; b = b * k1 + k2; c = c * k1 + k2; d = d * k1 + k2; }
        t = pf_secondes() - t0;
        if (t > 0.3 || tours > 400000000L) break;
        tours *= 4;
    }
    puits = a[0] + b[1] + c[2] + d[3];
    (void)puits;
    return t > 0 ? 32.0 * (double)tours / t / 1.0e6 : 0.0;
}

/* ------------------------------------------------------------------ point d'entrée */
void Demarrage(void) {
    WNDCLASSW wc;
    RECT r = { 0, 0, LARGEUR, HAUTEUR + BANDE };
    MSG m;
    LARGE_INTEGER f;
    HINSTANCE inst = GetModuleHandleW(0);
    QueryPerformanceFrequency(&f);
    frequence = (double)f.QuadPart;
    SetProcessDPIAware();                         /* pixels exacts, même avec un agrandissement de l'affichage */
    wc.style = 3; wc.lpfnWndProc = proc; wc.cbClsExtra = wc.cbWndExtra = 0; wc.hInstance = inst; wc.hIcon = 0;
    wc.hCursor = LoadCursorW(0, (const WCHAR *)(ULONG_PTR)32512); wc.hbrBackground = 0;
    wc.lpszMenuName = 0; wc.lpszClassName = L"GaiaVoyageBanc";
    RegisterClassW(&wc);
    AdjustWindowRect(&r, 0x00CF0000u, 0);         /* WS_OVERLAPPEDWINDOW */
    fenetre = CreateWindowExW(0, L"GaiaVoyageBanc", L"GaiaVoyage " GV_VERSION " — banc d'essai", 0x00CF0000u | 0x10000000u,
                              (int)0x80000000, (int)0x80000000, r.right - r.left, r.bottom - r.top, 0, 0, inst, 0);
    pf_message("Banc d'essai : Échap ou la croix pour arrêter.");
    pf_interrompu();
    banc_lancer();
    fini = 1;
    if (!quitter) while (GetMessageW(&m, 0, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    ExitProcess(0);
}
