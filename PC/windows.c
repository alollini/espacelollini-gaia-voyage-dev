/* GaiaVoyage — enveloppe Windows : Win32 et Direct3D 11 (sokol_gfx). Un seul programme, deux noms :
     GaiaVoyage.exe                   app d'essai en plein écran (touches, aide H ou ?, Échap pour quitter)
     GaiaVoyage.scr /s                économiseur (écran principal ; les autres écrans en noir)
     GaiaVoyage.scr /p <fenêtre>      aperçu des paramètres de Windows : image fixe (apercu.jpg), sans calcul
     GaiaVoyage.scr /c, ou sans rien  « Paramètres » : ouvre reglages.txt
     --duree <s> (ou GAIAVOYAGE_DUREE=<s>) : s'arrête seul au bout de s secondes, code 0 si tout va bien
     --processeur                     rendu par le processeur (WARP de Direct3D), sans carte graphique
   Rendu par le processeur en secours : si la carte graphique refuse (Direct3D 11 absent, shaders refusés), le
   programme recommence avec WARP (noté au journal). Journal : journal.txt à côté du programme.
   Codes de sortie : voir rendu.h.
   r39 : cadence exacte quand le plafond tombe juste sur le rythme de l'écran (Present attend 1 à 4 rafraîchissements :
   gv.h, Cadence) ; rien n'est calculé quand Windows a éteint l'écran ou que la fenêtre est cachée (session verrouillée) ;
   l'app d'essai garde l'écran allumé, comme un film (l'économiseur, lui, laisse Windows éteindre l'écran). */
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <mmsystem.h>
#include <d3d11.h>
#include <dxgi.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <time.h>

#include "gv.h"
#include "images.h"
#include "rendu.h"
#undef fopen
#define SOKOL_IMPL
#define SOKOL_D3D11
#include "sokol_gfx.h"

/* ---------------------------------------------------------------- plateforme (gv.h) */
static char dossier[MAX_PATH * 3];
static FILE *fjournal;
static LARGE_INTEGER frequence;

static void vers_large(const char *s, wchar_t *w, int n) { if (!MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n)) w[0] = 0; }
static void vers_utf8(const wchar_t *w, char *s, int n) { if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, 0, 0)) s[0] = 0; }

FILE *pf_fopen(const char *chemin, const char *mode) {
    wchar_t c[MAX_PATH * 2], m[16];
    vers_large(chemin, c, MAX_PATH * 2);
    vers_large(mode, m, 16);
    return _wfopen(c, m);
}

const char *pf_dossier(void) { return dossier; }

double pf_secondes(void) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart / (double)frequence.QuadPart;
}

long pf_date_fichier(const char *chemin) {
    wchar_t c[MAX_PATH * 2];
    vers_large(chemin, c, MAX_PATH * 2);
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(c, GetFileExInfoStandard, &a)) return -1;
    ULARGE_INTEGER u;
    u.LowPart = a.ftLastWriteTime.dwLowDateTime; u.HighPart = a.ftLastWriteTime.dwHighDateTime;
    return (long)(u.QuadPart / 10000000ULL - 11644473600ULL);
}

void pf_journal(const char *ligne) {
    if (fjournal) { fprintf(fjournal, "%s\n", ligne); fflush(fjournal); }
}

const char *pf_langue_systeme(void) {
    static char l[3] = "en";
    wchar_t n[LOCALE_NAME_MAX_LENGTH];
    if (GetUserDefaultLocaleName(n, LOCALE_NAME_MAX_LENGTH) > 2) { l[0] = (char)n[0]; l[1] = (char)n[1]; l[2] = 0; }
    return l;
}

static void journal(const char *format, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static void journal(const char *format, ...) {
    char l[2048];
    va_list a;
    va_start(a, format);
    vsnprintf(l, sizeof l, format, a);
    va_end(a);
    pf_journal(l);
}

static void ouvrir_journal(void) {
    char c[sizeof dossier + 32], v[sizeof dossier + 40];
    snprintf(c, sizeof c, "%s/journal.txt", dossier);
    wchar_t wc[MAX_PATH * 2], wv[MAX_PATH * 2];
    vers_large(c, wc, MAX_PATH * 2);
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (GetFileAttributesExW(wc, GetFileExInfoStandard, &a) && (a.nFileSizeHigh || a.nFileSizeLow > (1u << 20))) {
        snprintf(v, sizeof v, "%s/journal.ancien.txt", dossier);      /* plus de 1 Mo : l'ancien est gardé à part */
        vers_large(v, wv, MAX_PATH * 2);
        MoveFileExW(wc, wv, MOVEFILE_REPLACE_EXISTING);
    }
    fjournal = pf_fopen(c, "a");
}

/* ---------------------------------------------------------------- fenêtres */
enum { M_APP, M_ECONOMISEUR, M_APERCU };
static int mode = M_APP, arreter, redimensionner, codeSortie = SORTIE_OK;
static POINT souris0; static int sourisConnue;
static HWND fenetre;
static int largeur, hauteur;
static uint8_t *apercuPx; static int apercuL, apercuH;

static int touche_vk(WPARAM vk) {
    switch (vk) {
    case VK_RIGHT: return T_DROITE;
    case VK_UP: return T_HAUT;
    case VK_DOWN: return T_BAS;
    default: return 0;
    }
}

static void quitter_economiseur(void) { if (mode == M_ECONOMISEUR) arreter = 1; }

/* r39 : Windows prévient quand il éteint ou rallume l'écran (GUID_CONSOLE_DISPLAY_STATE : 0 éteint, 1 allumé, 2 atténué) */
static const GUID ETAT_ECRAN = { 0x6fe69556, 0x704a, 0x47a0, { 0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47 } };
static int ecranEteint;

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CLOSE: arreter = 1; return 0;
    case WM_DESTROY: if (h == fenetre) { arreter = 1; PostQuitMessage(0); } return 0;
    case WM_SIZE:
        if (h == fenetre && LOWORD(l) > 0 && HIWORD(l) > 0) { largeur = LOWORD(l); hauteur = HIWORD(l); redimensionner = 1; }
        if (mode == M_APERCU) InvalidateRect(h, 0, FALSE);
        return 0;
    case WM_SETCURSOR:
        if (mode != M_APERCU && LOWORD(l) == HTCLIENT) { SetCursor(0); return TRUE; }
        break;
    case WM_ERASEBKGND:
        if (h != fenetre || mode == M_APERCU) { RECT r; GetClientRect(h, &r); FillRect((HDC)w, &r, (HBRUSH)GetStockObject(BLACK_BRUSH)); }
        return 1;
    case WM_PAINT:
        if (mode == M_APERCU && apercuPx) {                 /* aperçu : apercu.jpg, remplit la vignette */
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            RECT r;
            GetClientRect(h, &r);
            BITMAPINFO bi;
            memset(&bi, 0, sizeof bi);
            bi.bmiHeader.biSize = sizeof bi.bmiHeader;
            bi.bmiHeader.biWidth = apercuL; bi.bmiHeader.biHeight = -apercuH;
            bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
            double k = fmax((double)r.right / apercuL, (double)r.bottom / apercuH);
            int sw = (int)(r.right / k), sh = (int)(r.bottom / k);
            SetStretchBltMode(dc, HALFTONE);
            StretchDIBits(dc, 0, 0, r.right, r.bottom, (apercuL - sw) / 2, (apercuH - sh) / 2, sw, sh, apercuPx, &bi,
                          DIB_RGB_COLORS, SRCCOPY);
            EndPaint(h, &ps);
            return 0;
        }
        ValidateRect(h, 0);
        return 0;
    case WM_POWERBROADCAST:
        if (w == PBT_POWERSETTINGCHANGE && l) {
            const POWERBROADCAST_SETTING *s = (const POWERBROADCAST_SETTING *)l;
            if (!memcmp(&s->PowerSetting, &ETAT_ECRAN, sizeof(GUID)) && s->DataLength >= sizeof(DWORD)) {
                DWORD etat;
                memcpy(&etat, s->Data, sizeof etat);
                ecranEteint = etat == 0;
            }
        }
        return TRUE;
    case WM_SYSCOMMAND:
        if (mode == M_ECONOMISEUR && ((w & 0xFFF0) == SC_SCREENSAVE || (w & 0xFFF0) == SC_CLOSE)) return 0;
        break;
    case WM_ACTIVATEAPP:
        if (!w) quitter_economiseur();
        break;
    case WM_MOUSEMOVE:
        if (mode == M_ECONOMISEUR) {                       /* quelques pixels de jeu (souris effleurée) */
            POINT p;
            GetCursorPos(&p);
            if (!sourisConnue) { souris0 = p; sourisConnue = 1; }
            else if (abs(p.x - souris0.x) > 8 || abs(p.y - souris0.y) > 8) arreter = 1;
        }
        return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_MOUSEWHEEL:
        quitter_economiseur();
        return 0;
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        if (mode == M_ECONOMISEUR) { arreter = 1; return 0; }
        if (mode == M_APP) { int t = touche_vk(w); if (t && rendu_touche(t)) arreter = 1; }
        break;
    case WM_CHAR:
        if (mode == M_APP) {
            int c = (int)w;
            if (c == 27) c = T_ECHAP;
            else if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
            if ((c == T_ECHAP || (c >= 32 && c < 127)) && rendu_touche(c)) arreter = 1;
        }
        return 0;
    default: break;
    }
    return DefWindowProcW(h, m, w, l);
}

static HWND creer_fenetre(HINSTANCE inst, HWND parent, RECT r, int popup) {
    DWORD style = parent ? (WS_CHILD | WS_VISIBLE) : (WS_POPUP | WS_VISIBLE);
    DWORD ex = parent ? 0 : (mode == M_ECONOMISEUR || popup ? WS_EX_TOPMOST : 0);
    return CreateWindowExW(ex, L"GaiaVoyage", L"GaiaVoyage", style, r.left, r.top, r.right - r.left, r.bottom - r.top,
                           parent, 0, inst, 0);
}

/* autres écrans (économiseur) : une fenêtre noire chacun */
static BOOL CALLBACK autre_ecran(HMONITOR m, HDC dc, LPRECT r, LPARAM p) {
    (void)dc;
    MONITORINFO mi;
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(m, &mi);
    if (!(mi.dwFlags & MONITORINFOF_PRIMARY)) creer_fenetre((HINSTANCE)p, 0, *r, 1);
    return TRUE;
}

/* ---------------------------------------------------------------- Direct3D 11 */
static ID3D11Device *appareil;
static ID3D11DeviceContext *contexte;
static IDXGISwapChain *chaine;
static ID3D11RenderTargetView *rtv;
static char nomGPU[256];

static void liberer_d3d(void) {
    if (rtv) { rtv->lpVtbl->Release(rtv); rtv = 0; }
    if (chaine) { chaine->lpVtbl->Release(chaine); chaine = 0; }
    if (contexte) { contexte->lpVtbl->Release(contexte); contexte = 0; }
    if (appareil) { appareil->lpVtbl->Release(appareil); appareil = 0; }
}

static int creer_rtv(void) {
    ID3D11Texture2D *tampon = 0;
    if (FAILED(chaine->lpVtbl->GetBuffer(chaine, 0, &IID_ID3D11Texture2D, (void **)&tampon)) || !tampon) return 0;
    HRESULT r = appareil->lpVtbl->CreateRenderTargetView(appareil, (ID3D11Resource *)tampon, 0, &rtv);
    tampon->lpVtbl->Release(tampon);
    return SUCCEEDED(r);
}

static int creer_d3d(int warp) {
    static const D3D_FEATURE_LEVEL niveaux[2] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    D3D_FEATURE_LEVEL obtenu;
    UINT drap = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_DRIVER_TYPE type = warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE;
    HRESULT r = D3D11CreateDevice(0, type, 0, drap, niveaux, 2, D3D11_SDK_VERSION, &appareil, &obtenu, &contexte);
    if (FAILED(r)) r = D3D11CreateDevice(0, type, 0, drap, niveaux + 1, 1, D3D11_SDK_VERSION, &appareil, &obtenu, &contexte);
    if (FAILED(r)) { journal("Direct3D 11 %s refuse (0x%08lx)", warp ? "WARP" : "materiel", (unsigned long)r); return 0; }
    IDXGIDevice *dd = 0; IDXGIAdapter *ad = 0; IDXGIFactory *fa = 0;
    appareil->lpVtbl->QueryInterface(appareil, &IID_IDXGIDevice, (void **)&dd);
    if (dd) dd->lpVtbl->GetAdapter(dd, &ad);
    if (ad) {
        DXGI_ADAPTER_DESC d;
        if (SUCCEEDED(ad->lpVtbl->GetDesc(ad, &d))) {
            vers_utf8(d.Description, nomGPU, sizeof nomGPU);
            journal("adaptateur = %s (memoire video %lu Mo), niveau Direct3D %x.%x", nomGPU,
                    (unsigned long)(d.DedicatedVideoMemory >> 20), (unsigned)(obtenu >> 12), (unsigned)((obtenu >> 8) & 15));
        }
        ad->lpVtbl->GetParent(ad, &IID_IDXGIFactory, (void **)&fa);
    }
    if (!fa) { journal("fabrique DXGI introuvable"); return 0; }
    DXGI_SWAP_CHAIN_DESC sc;
    memset(&sc, 0, sizeof sc);
    sc.BufferDesc.Width = (UINT)largeur; sc.BufferDesc.Height = (UINT)hauteur;
    sc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sc.SampleDesc.Count = 1;
    sc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sc.BufferCount = 2;
    sc.OutputWindow = fenetre;
    sc.Windowed = TRUE;
    sc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;                /* Windows 10 et 11 */
    r = fa->lpVtbl->CreateSwapChain(fa, (IUnknown *)appareil, &sc, &chaine);
    if (FAILED(r)) {                                                /* Windows plus anciens */
        sc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD; sc.BufferCount = 1;
        r = fa->lpVtbl->CreateSwapChain(fa, (IUnknown *)appareil, &sc, &chaine);
    }
    fa->lpVtbl->MakeWindowAssociation(fa, fenetre, DXGI_MWA_NO_ALT_ENTER);
    fa->lpVtbl->Release(fa);
    if (ad) ad->lpVtbl->Release(ad);
    if (dd) dd->lpVtbl->Release(dd);
    if (FAILED(r)) { journal("chaine d'echange refusee (0x%08lx)", (unsigned long)r); return 0; }
    return creer_rtv();
}

/* ---------------------------------------------------------------- shaders HLSL (d3dcompiler_47.dll de Windows) */
typedef HRESULT (WINAPI *PFN_D3DCOMPILE)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR,
                                        LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);
static void *compiler_hlsl(const char *source, const char *cible, size_t *n) {
    static PFN_D3DCOMPILE compiler;
    if (!compiler) {
        HMODULE m = LoadLibraryA("d3dcompiler_47.dll");
        if (m) compiler = (PFN_D3DCOMPILE)(void *)GetProcAddress(m, "D3DCompile");
        if (!compiler) { journal("d3dcompiler_47.dll introuvable"); return 0; }
    }
    ID3DBlob *code = 0, *erreurs = 0;
    HRESULT r = compiler(source, strlen(source), 0, 0, 0, "main", cible,
                         D3DCOMPILE_PACK_MATRIX_COLUMN_MAJOR | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &erreurs);
    if (erreurs) {
        const char *t = (const char *)erreurs->lpVtbl->GetBufferPointer(erreurs);
        size_t l = erreurs->lpVtbl->GetBufferSize(erreurs);
        char m[4096];
        snprintf(m, sizeof m, "%.*s", (int)(l < sizeof m - 1 ? l : sizeof m - 1), t);
        if (FAILED(r)) journal("shader %s refuse : %s", cible, m);
        erreurs->lpVtbl->Release(erreurs);
    }
    if (FAILED(r) || !code) return 0;
    *n = code->lpVtbl->GetBufferSize(code);
    void *b = malloc(*n);
    if (b) memcpy(b, code->lpVtbl->GetBufferPointer(code), *n);
    code->lpVtbl->Release(code);
    return b;
}

/* ---------------------------------------------------------------- programme */
static int termine_par(const wchar_t *s, const wchar_t *fin) {
    size_t a = wcslen(s), b = wcslen(fin);
    return a >= b && _wcsicmp(s + a - b, fin) == 0;
}

/* ---------------------------------------------------------------- r23 : choix du jeu de données (app)
   Un seul jeu et rien d'abîmé : on part avec lui. Sinon la boîte standard de Windows : Oui = le jeu proposé (le
   dernier choisi), Non = un autre, Annuler = quitter ; les fichiers refusés y sont expliqués. Aucun jeu lisible :
   le message, puis fin. Rend 0 à 3, ou -2 pour quitter. */
static int question_jeux(void) {
    JeuVu vus[JEUX_N];
    int defaut;
    jeux_chercher(dossier, vus);
    int jeu = jeux_question(vus, dossier, &defaut);
    if (jeu >= 0) return jeu;
    char c[sizeof dossier + 40], t[4096], mo[32], a[200];
    Reglages rg;
    snprintf(c, sizeof c, "%s/reglages.txt", dossier); reglages_defaut(&rg); reglages_lire(&rg, c);
    snprintf(c, sizeof c, "%s/langues.txt", dossier); langue_charger(c); langue_choisir(rg.langue);
    wchar_t w[4096];
    size_t k = 0;
    t[0] = 0;
    for (int i = 0; i < JEUX_N; i++)
        if (vus[i].etat > 1 && k < sizeof t - 300)
            k += (size_t)snprintf(t + k, sizeof t - k, "%s.dataset : %s\n", JEUX_NOMS[i], jeu_raison(vus[i].etat));
    if (k) k += (size_t)snprintf(t + k, sizeof t - k, "\n");
    int ordre[JEUX_N], m = 0;
    if (defaut >= 0) ordre[m++] = defaut;
    for (int i = JEUX_N - 1; i >= 0; i--) if (vus[i].etat == 0 && i != defaut) ordre[m++] = i;
    if (m == 0) {
        char lignes[16][160];
        int ligneJeu[16], nv, n = jeux_lignes(vus, defaut, lignes, ligneJeu, &nv);
        for (int i = 2; i < n - 2 && k < sizeof t - 200; i++)
            if (ligneJeu[i] < 0 && lignes[i][0] != ' ') k += (size_t)snprintf(t + k, sizeof t - k, "%s\n", lignes[i]);
        journal("%s", t);
        vers_large(t, w, 4096);
        MessageBoxW(0, w, L"GaiaVoyage", MB_OK | MB_ICONWARNING);
        return -2;
    }
    for (int q = 0; q < m; q++) {
        int i = ordre[q];
        size_t e = k;
        if (m == 1) {
            e += (size_t)snprintf(t + e, sizeof t - e, "%s  -  %s %s", JEUX_NOMS[i], nombre(mo, sizeof mo, floor(vus[i].mo + 0.5)), L("Mo"));
            vers_large(t, w, 4096);
            return MessageBoxW(0, w, L"GaiaVoyage", MB_OKCANCEL | MB_ICONINFORMATION) == IDOK ? i : -2;
        }
        if (q == m - 1) return i;                      /* Non à tous les autres : il ne reste que lui */
        e += (size_t)snprintf(t + e, sizeof t - e, "%s\n\n", L("Choisir le jeu de donn\xc3\xa9""es \xc3\xa0 utiliser."));
        e += (size_t)snprintf(t + e, sizeof t - e, "%s\n", Lf(a, sizeof a, "Oui : %1 (%2 Mo)", JEUX_NOMS[i],
                                                             nombre(mo, sizeof mo, floor(vus[i].mo + 0.5)), 0));
        if (q == m - 2) {
            int d = ordre[m - 1];
            e += (size_t)snprintf(t + e, sizeof t - e, "%s\n", Lf(a, sizeof a, "Non : %1 (%2 Mo)", JEUX_NOMS[d],
                                                                 nombre(mo, sizeof mo, floor(vus[d].mo + 0.5)), 0));
        } else e += (size_t)snprintf(t + e, sizeof t - e, "%s\n", L("Non : un autre jeu"));
        snprintf(t + e, sizeof t - e, "%s", L("Annuler : quitter"));
        vers_large(t, w, 4096);
        int r = MessageBoxW(0, w, L"GaiaVoyage", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (r == IDYES) return i;
        if (r != IDNO) return -2;
    }
    return -2;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prec, PWSTR ligne, int montrer) {
    (void)prec; (void)ligne; (void)montrer;
    QueryPerformanceFrequency(&frequence);
    SetProcessDPIAware();                              /* fenêtre en vrais pixels (écrans à 150 %, 200 %) */
    wchar_t exe[MAX_PATH * 2];
    GetModuleFileNameW(0, exe, MAX_PATH * 2);
    int scr = termine_par(exe, L".scr");
    wchar_t dw[MAX_PATH * 2];
    wcscpy(dw, exe);
    wchar_t *b = wcsrchr(dw, L'\\');
    if (b) *b = 0;
    vers_utf8(dw, dossier, sizeof dossier);
    for (char *p = dossier; *p; p++) if (*p == '\\') *p = '/';
    ouvrir_journal();

    int argc = 0;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    HWND parent = 0;
    int reglages = scr && argc < 2, processeur = 0, jeu = -1;
    double duree = 0;
    char ed[32];
    if (GetEnvironmentVariableA("GAIAVOYAGE_DUREE", ed, sizeof ed) > 0) duree = atof(ed);
    for (int i = 1; i < argc; i++) {
        wchar_t *a = argv[i];
        if ((a[0] == L'/' || a[0] == L'-') && a[1] && a[2] == 0) {
            wchar_t o = (wchar_t)towlower(a[1]);
            if (o == L's') { mode = M_ECONOMISEUR; reglages = 0; }
            else if (o == L'p' && i + 1 < argc) { mode = M_APERCU; parent = (HWND)(uintptr_t)_wcstoui64(argv[++i], 0, 10); reglages = 0; }
            else if (o == L'c') reglages = 1;
        } else if ((a[0] == L'/' || a[0] == L'-') && towlower(a[1]) == L'c' && a[2] == L':') reglages = 1;
        else if ((a[0] == L'/' || a[0] == L'-') && towlower(a[1]) == L'p' && a[2] == L':') {
            mode = M_APERCU; parent = (HWND)(uintptr_t)_wcstoui64(a + 3, 0, 10); reglages = 0;
        } else if (!wcscmp(a, L"--duree") && i + 1 < argc) {
            wchar_t *fin;
            duree = wcstod(argv[++i], &fin);
            if (*fin || duree < 0) { journal("--duree : nombre de secondes illisible"); return SORTIE_ARGUMENTS; }
        } else if (!wcscmp(a, L"--processeur")) processeur = 1;
        else if (!wcscmp(a, L"--jeu") && i + 1 < argc) {            /* r23 : sans question (essais) : --jeu MEDIUM */
            char nom[40];
            vers_utf8(argv[++i], nom, sizeof nom);
            for (int k = 0; k < JEUX_N; k++) if (!strcmp(nom, JEUX_NOMS[k])) jeu = k;
            if (jeu < 0) { journal("--jeu : TEST, MINIMAL, MEDIUM ou ENORME"); return SORTIE_ARGUMENTS; }
        }
        else if (!wcscmp(a, L"--version")) { journal("GaiaVoyage %s", GV_VERSION_PC); return SORTIE_OK; }
        else journal("option inconnue, ignoree");
    }
    if (reglages) {                                    /* « Paramètres » : reglages.txt dans l'éditeur de texte */
        wchar_t c[MAX_PATH * 2];
        _snwprintf(c, MAX_PATH * 2, L"%ls\\reglages.txt", dw);
        ShellExecuteW(0, L"open", c, 0, 0, SW_SHOWNORMAL);
        return SORTIE_OK;
    }
    if (mode == M_APERCU && !parent) return SORTIE_ARGUMENTS;

    time_t t0 = time(0);
    char h[32];
    strftime(h, sizeof h, "%Y-%m-%d %H:%M:%S", localtime(&t0));
    journal("---- %s GaiaVoyage %s (Windows) : %s%s", h, GV_VERSION_PC,
            mode == M_APP ? "app d'essai" : mode == M_ECONOMISEUR ? "economiseur" : "apercu", duree > 0 ? ", duree limitee" : "");

    WNDCLASSW wc;
    memset(&wc, 0, sizeof wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(0, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));       /* r40 : l'icône (PC/windows/GaiaVoyage.rc) */
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"GaiaVoyage";
    RegisterClassW(&wc);

    if (mode == M_APERCU) {                            /* vignette : une image fixe, ni Direct3D ni données */
        char c[sizeof dossier + 40];
        snprintf(c, sizeof c, "%s/Donnees/apercu.jpg", dossier);
        uint8_t *px = image_lire(c, &apercuL, &apercuH);
        if (px) {
            for (int i = 0; i < apercuL * apercuH; i++) { uint8_t t = px[4 * i]; px[4 * i] = px[4 * i + 2]; px[4 * i + 2] = t; }
            apercuPx = px;
        }
        RECT r;
        GetClientRect(parent, &r);
        fenetre = creer_fenetre(inst, parent, r, 0);
        MSG msg;
        while (GetMessageW(&msg, 0, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        return SORTIE_OK;
    }

    if (mode == M_APP && jeu < 0) {                    /* r23 : quel jeu de données ? (l'économiseur choisit seul) */
        jeu = question_jeux();
        if (jeu == -2) { journal("fin : pas de jeu de donnees choisi"); return SORTIE_DONNEES; }
        jeu_retenir(dossier, jeu);
    }

    /* écran principal (économiseur et app) */
    RECT r = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    largeur = r.right; hauteur = r.bottom;
    fenetre = creer_fenetre(inst, 0, r, 0);
    if (!fenetre) { journal("fenetre refusee"); return SORTIE_GRAPHIQUE; }
    if (mode == M_ECONOMISEUR) EnumDisplayMonitors(0, 0, autre_ecran, (LPARAM)inst);
    SetForegroundWindow(fenetre);
    SetFocus(fenetre);
    ShowCursor(FALSE);
    timeBeginPeriod(1);
    RegisterPowerSettingNotification(fenetre, &ETAT_ECRAN, DEVICE_NOTIFY_WINDOW_HANDLE);
    if (mode == M_APP) SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);

    rendu_hlsl = compiler_hlsl;
    int warp = processeur, code = SORTIE_GRAPHIQUE;
    for (int essai = 0; essai < 2 && code != SORTIE_OK; essai++, warp = 1) {
        if (essai == 1) {
            if (processeur || code == SORTIE_DONNEES) break;
            journal("relance avec le rendu par le processeur (WARP)");
        }
        liberer_d3d();
        if (!creer_d3d(warp)) { code = SORTIE_GRAPHIQUE; continue; }
        sg_environment env;
        memset(&env, 0, sizeof env);
        env.defaults.color_format = SG_PIXELFORMAT_BGRA8;
        env.defaults.depth_format = SG_PIXELFORMAT_NONE;
        env.defaults.sample_count = 1;
        env.d3d11.device = appareil;
        env.d3d11.device_context = contexte;
        double tc = pf_secondes();
        code = rendu_creer(&env, nomGPU, mode == M_APP, mode == M_APP || duree > 0, jeu);
        if (code != SORTIE_OK) rendu_detruire();
        else journal("rendu pret en %.1f s ; fenetre %dx%d", pf_secondes() - tc, largeur, hauteur);
    }
    if (code != SORTIE_OK) {
        journal("fin : code %d", code);
        liberer_d3d();
        timeEndPeriod(1);
        return code;
    }

    /* ---------- boucle */
    DEVMODEW dm;                                       /* r39 : le rythme de l'écran principal (0 ou 1 : celui du matériel, inconnu) */
    memset(&dm, 0, sizeof dm);
    dm.dmSize = sizeof dm;
    double hz = EnumDisplaySettingsW(0, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1 ? (double)dm.dmDisplayFrequency : 0;
    if (hz > 0) journal("ecran : %.0f images/s", hz);
    else journal("rythme de l'ecran inconnu : cadence par sommeil");
    rendu_ecran(hz);
    double debut = pf_secondes();
    long images = 0;
    int cachee = 0, pause = 0, libreDit = 0;
    Cadence cad = { .hz = hz, .prochaine = debut };
    while (!arreter) {
        MSG msg;
        while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) arreter = 1;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (arreter) break;
        if (ecranEteint || cachee) {                   /* r39 : personne ne voit l'image : on attend, sans rien calculer */
            if (!pause) { pause = 1; journal("%s : pause", ecranEteint ? "ecran eteint" : "fenetre cachee"); }
            MsgWaitForMultipleObjects(0, 0, FALSE, 250, QS_ALLINPUT);
            if (cachee && chaine->lpVtbl->Present(chaine, 0, DXGI_PRESENT_TEST) != DXGI_STATUS_OCCLUDED) cachee = 0;
            if (duree > 0 && pf_secondes() - debut >= duree) break;
            continue;
        }
        if (pause) { pause = 0; journal("reprise"); }
        if (redimensionner) {
            redimensionner = 0;
            if (rtv) { rtv->lpVtbl->Release(rtv); rtv = 0; }
            chaine->lpVtbl->ResizeBuffers(chaine, 0, (UINT)largeur, (UINT)hauteur, DXGI_FORMAT_UNKNOWN, 0);
            if (!creer_rtv()) { journal("tampon d'ecran refuse apres changement de taille"); codeSortie = SORTIE_GPU; break; }
        }
        sg_swapchain sw;
        memset(&sw, 0, sizeof sw);
        sw.width = largeur; sw.height = hauteur; sw.sample_count = 1;
        sw.color_format = SG_PIXELFORMAT_BGRA8; sw.depth_format = SG_PIXELFORMAT_NONE;
        sw.d3d11.render_view = rtv;
        int rr = rendu_image(largeur, hauteur, &sw);
        if (rr != SORTIE_OK) { codeSortie = rr; break; }
        /* r39 : 30 images/s sur un écran à 60 : Present attend deux rafraîchissements, le rythme est exact */
        double tEchange = pf_secondes();
        HRESULT p = chaine->lpVtbl->Present(chaine, (UINT)cadence_pas(&cad, rendu_intervalle()), 0);
        if (p == DXGI_STATUS_OCCLUDED) cachee = 1;
        if (p == DXGI_ERROR_DEVICE_REMOVED || p == DXGI_ERROR_DEVICE_RESET) {
            journal("carte graphique perdue (0x%08lx, raison 0x%08lx)", (unsigned long)p,
                    (unsigned long)appareil->lpVtbl->GetDeviceRemovedReason(appareil));
            codeSortie = SORTIE_GPU;
            break;
        }
        images++;
        double t = pf_secondes();
        if (duree > 0 && t - debut >= duree) break;
        double attente = cadence_attente(&cad, rendu_intervalle(), t, t - tEchange);
        if (attente > 0.001) Sleep((DWORD)(attente * 1000));
        if (cad.libre && !libreDit) {
            libreDit = 1;
            journal("Present %s : cadence par sommeil", cad.libre == 1 ? "n'attend pas l'ecran" : "attend plus que prevu");
        }
    }
    if (mode == M_APP) SetThreadExecutionState(ES_CONTINUOUS);
    double tt = pf_secondes() - debut;
    journal("fin : %ld images en %.0f s (%.1f i/s), code %d", images, tt, tt > 0 ? images / tt : 0.0, codeSortie);
    rendu_detruire();
    liberer_d3d();
    timeEndPeriod(1);
    if (fjournal) fclose(fjournal);
    return codeSortie;
}
