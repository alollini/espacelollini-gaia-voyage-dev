/* GaiaVoyage — enveloppe Linux : X11 et OpenGL 4.3 (GLX, libGL ouverte au lancement), sokol_gfx.
   Modes :
     GaiaVoyage                       app d'essai en plein écran (touches, aide H ou ?, Échap pour quitter)
     GaiaVoyage -root                 économiseur (xscreensaver : fenêtre donnée par XSCREENSAVER_WINDOW)
     GaiaVoyage -window-id <id>       économiseur dans la fenêtre donnée (TDE, MATE, Xfce) ; petite fenêtre
                                      (aperçu des réglages) : image fixe, sans calcul
     GaiaVoyage -setup                ouvre reglages.txt (bouton « Réglages » des centres de configuration)
     --duree <s> (ou GAIAVOYAGE_DUREE=<s>) : s'arrête seul au bout de s secondes, code 0 si tout va bien
     --processeur                     rendu par le processeur (Mesa llvmpipe), sans carte graphique
   Rendu par le processeur en secours : si OpenGL 4.3 manque (r28 : ou 4.2 avec les extensions de calcul : Intel HD 4000)
   ou si les shaders ne passent pas, le programme se relance avec LIBGL_ALWAYS_SOFTWARE=1 (noté au journal, dit à l'écran).
   Journal : journal.txt à côté du programme (et sortie d'erreur) : pilote du noyau, GL_RENDERER, GL_VERSION,
   mesures, code de sortie. Codes de sortie : voir rendu.h.
   r39 : le rythme de l'écran est mesuré au départ (cadence exacte, filet de sécurité : gv.h, Cadence) ; rien n'est
   calculé quand l'écran est éteint (DPMS) ou la fenêtre rangée ; l'application garde l'écran allumé, comme un film. */
#define _GNU_SOURCE
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <dirent.h>
#include <pthread.h>
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "GL/glcorearb.h"
#include "gl_fonctions.h"
#define X(nom, type) type nom;
GV_GL_FONCTIONS
#undef X
#include "gv.h"
#include "images.h"
#include "rendu.h"
#define SOKOL_IMPL
#define SOKOL_GLCORE
#define SOKOL_EXTERNAL_GL_LOADER
#include "sokol_gfx.h"

/* ---------------------------------------------------------------- GLX (déclarations à la main : pas d'en-têtes) */
typedef struct __GLXcontextRec *GLXContext;
typedef struct __GLXFBConfigRec *GLXFBConfig;
typedef XID GLXDrawable;
#define GLX_DOUBLEBUFFER 5
#define GLX_RED_SIZE 8
#define GLX_GREEN_SIZE 9
#define GLX_BLUE_SIZE 10
#define GLX_X_VISUAL_TYPE 0x22
#define GLX_TRUE_COLOR 0x8002
#define GLX_DRAWABLE_TYPE 0x8010
#define GLX_RENDER_TYPE 0x8011
#define GLX_X_RENDERABLE 0x8012
#define GLX_WINDOW_BIT 0x1
#define GLX_RGBA_BIT 0x1
#define GLX_CONTEXT_MAJOR_VERSION_ARB 0x2091
#define GLX_CONTEXT_MINOR_VERSION_ARB 0x2092
#define GLX_CONTEXT_PROFILE_MASK_ARB 0x9126
#define GLX_CONTEXT_CORE_PROFILE_BIT_ARB 0x1
static struct {
    void *lib;
    void *(*getProcAddress)(const GLubyte *);
    GLXFBConfig *(*chooseFBConfig)(Display *, int, const int *, int *);
    XVisualInfo *(*getVisualFromFBConfig)(Display *, GLXFBConfig);
    int (*makeCurrent)(Display *, GLXDrawable, GLXContext);
    void (*swapBuffers)(Display *, GLXDrawable);
    void (*destroyContext)(Display *, GLXContext);
    const char *(*queryExtensionsString)(Display *, int);
    GLXContext (*createContextAttribs)(Display *, GLXFBConfig, GLXContext, Bool, const int *);
    void (*swapIntervalEXT)(Display *, GLXDrawable, int);
    int (*swapIntervalMESA)(unsigned);
} glx;

/* ---------------------------------------------------------------- plateforme (gv.h) */
static char dossier[PATH_MAX];
static FILE *fjournal;

const char *pf_dossier(void) { return dossier; }

double pf_secondes(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + t.tv_nsec * 1e-9;
}

long pf_date_fichier(const char *chemin) {
    struct stat s;
    return stat(chemin, &s) == 0 ? (long)s.st_mtime : -1;
}

void pf_journal(const char *ligne) {
    fprintf(stderr, "GaiaVoyage : %s\n", ligne);
    if (fjournal) { fprintf(fjournal, "%s\n", ligne); fflush(fjournal); }
}

const char *pf_langue_systeme(void) {
    static char l[3];
    const char *v = getenv("LC_ALL");
    if (!v || !*v) v = getenv("LC_MESSAGES");
    if (!v || !*v) v = getenv("LANG");
    if (!v || strlen(v) < 2) return "en";
    l[0] = v[0]; l[1] = v[1]; l[2] = 0;
    return l;
}

/* ---------------------------------------------------------------- journal */
static void ouvrir_journal(void) {
    char c[PATH_MAX + 32], v[PATH_MAX + 40];
    snprintf(c, sizeof c, "%s/journal.txt", dossier);
    struct stat s;
    if (stat(c, &s) == 0 && s.st_size > (1 << 20)) {         /* plus de 1 Mo : l'ancien est gardé à part */
        snprintf(v, sizeof v, "%s/journal.ancien.txt", dossier);
        rename(c, v);
    }
    fjournal = fopen(c, "a");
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

/* pilote du noyau de chaque carte (/sys/class/drm/cardN/device/driver -> radeon, amdgpu, i915, nvidia…) */
static void journal_pilotes(void) {
    DIR *d = opendir("/sys/class/drm");
    if (!d) { journal("pilote du noyau : /sys/class/drm absent"); return; }
    struct dirent *e;
    int n = 0;
    while ((e = readdir(d)) != 0) {
        if (strncmp(e->d_name, "card", 4) != 0 || strchr(e->d_name, '-')) continue;
        char c[600], cible[PATH_MAX];
        snprintf(c, sizeof c, "/sys/class/drm/%s/device/driver", e->d_name);
        ssize_t l = readlink(c, cible, sizeof cible - 1);
        if (l <= 0) continue;
        cible[l] = 0;
        const char *nom = strrchr(cible, '/');
        journal("pilote du noyau : %s = %s", e->d_name, nom ? nom + 1 : cible);
        n++;
    }
    closedir(d);
    if (!n) journal("pilote du noyau : aucune carte dans /sys/class/drm");
}

/* ---------------------------------------------------------------- r29 : la fréquence du processeur
   Le profil d'énergie « dynamique » de Trinity tient le processeur vers la moitié de sa fréquence, et tout est deux fois
   plus lent (constaté par le fil Coordination, 25 déc. 2026). Le journal dit donc, au départ, le modèle, la fréquence
   maximale et le régulateur du noyau ; puis la fréquence relevée toutes les 2 s pendant l'animation (le cœur le plus
   rapide). Moins de 65 % du maximum en moyenne sur 10 s : le journal et l'écran préviennent. */
#ifndef SYS_CPU
#define SYS_CPU "/sys/devices/system/cpu"
#endif
static int lire_ligne(const char *c, char *d, int n) {
    FILE *f = fopen(c, "r");
    if (!f) return 0;
    int ok = fgets(d, n, f) != 0;
    fclose(f);
    if (ok) d[strcspn(d, "\n")] = 0;
    return ok;
}
static long cpu_max(const char *quoi) {                  /* la plus grande valeur (kHz) parmi les cœurs ; 0 : inconnue */
    long m = 0;
    for (int i = 0; i < 256; i++) {
        char c[160], v[64];
        snprintf(c, sizeof c, SYS_CPU "/cpu%d/cpufreq/%s", i, quoi);
        if (!lire_ligne(c, v, sizeof v)) { if (i > 0) break; continue; }
        if (atol(v) > m) m = atol(v);
    }
    return m;
}
/* Relevé dans un fil à part : certains noyaux attendent 10 ms par cœur pour répondre, l'image n'a pas à le payer. */
static struct { long maxi, somme; int n, dit; } cpuF;     /* somme (MHz) et n : écrits par le fil, lus par la boucle */
static void *cpu_fil(void *x) {
    (void)x;
    for (;;) {
        sleep(2);
        __atomic_add_fetch(&cpuF.somme, cpu_max("scaling_cur_freq") / 1000, __ATOMIC_RELAXED);
        __atomic_add_fetch(&cpuF.n, 1, __ATOMIC_RELEASE);
    }
    return 0;
}
static void cpu_depart(void) {
    char l[256], modele[200] = "?", reg[64] = "?", pref[64] = "";
    FILE *f = fopen("/proc/cpuinfo", "r");
    while (f && fgets(l, sizeof l, f))
        if (!strncmp(l, "model name", 10) && strchr(l, ':')) { snprintf(modele, sizeof modele, "%s", strchr(l, ':') + 2); modele[strcspn(modele, "\n")] = 0; break; }
    if (f) fclose(f);
    cpuF.maxi = cpu_max("cpuinfo_max_freq");
    if (!cpuF.maxi) { journal("processeur : %s ; frequence non indiquee par le noyau", modele); return; }
    lire_ligne(SYS_CPU "/cpu0/cpufreq/scaling_governor", reg, sizeof reg);
    lire_ligne(SYS_CPU "/cpu0/cpufreq/energy_performance_preference", pref, sizeof pref);
    journal("processeur : %s ; %ld MHz au plus, permis %ld ; regulateur %s%s%s", modele, cpuF.maxi / 1000, cpu_max("scaling_max_freq") / 1000,
            reg, pref[0] ? ", preference " : "", pref);
}
static void cpu_suivre(int app) {                         /* à chaque image ; parle une fois, après 10 s */
    int n = __atomic_load_n(&cpuF.n, __ATOMIC_ACQUIRE);
    if (n < 5 || cpuF.dit) return;
    long mhz = __atomic_load_n(&cpuF.somme, __ATOMIC_RELAXED) / n, part = 100 * mhz / (cpuF.maxi / 1000);
    cpuF.dit = 1;
    journal("processeur pendant l'animation : %ld MHz en moyenne sur 10 s, %ld %% du maximum", mhz, part);
    if (part >= 65) return;
    journal("ATTENTION : le profil d'energie ralentit le processeur, donc l'animation. Sous Trinity : choisir le profil "
            "Performance (icone de la prise ou de la batterie, barre des taches)");
    if (app) rendu_annoncer("Processeur ralenti par le profil d'\xc3\xa9nergie : moins d'images par seconde (voir journal.txt)");
}

/* ---------------------------------------------------------------- arrêt propre (SIGTERM, SIGINT, SIGHUP) */
static volatile sig_atomic_t arreter;
static void signal_arret(int s) { (void)s; arreter = 1; }

static int erreur_x(Display *d, XErrorEvent *e) {
    char t[256];
    XGetErrorText(d, e->error_code, t, sizeof t);
    journal("erreur X : %s (requete %d)", t, e->request_code);
    return 0;
}
static int erreur_x_io(Display *d) {
    (void)d;
    journal("connexion a l'affichage perdue : arret");
    _exit(SORTIE_OK);
}

/* ---------------------------------------------------------------- image fixe (aperçu des centres de réglages) */
static void apercu(Display *dpy, Window parent) {
    char c[PATH_MAX + 32];
    snprintf(c, sizeof c, "%s/Donnees/apercu.jpg", dossier);
    int iw = 0, ih = 0;
    uint8_t *px = image_lire(c, &iw, &ih);
    XWindowAttributes wa;
    XGetWindowAttributes(dpy, parent, &wa);
    Window w = XCreateSimpleWindow(dpy, parent, 0, 0, (unsigned)wa.width, (unsigned)wa.height, 0, 0, 0);
    XSelectInput(dpy, w, ExposureMask | StructureNotifyMask);
    XSelectInput(dpy, parent, StructureNotifyMask);
    XMapWindow(dpy, w);
    GC gc = XCreateGC(dpy, w, 0, 0);
    int W = wa.width, H = wa.height, redessiner = 1;
    while (!arreter) {
        while (XPending(dpy)) {
            XEvent e;
            XNextEvent(dpy, &e);
            if (e.type == Expose) redessiner = 1;
            if (e.type == ConfigureNotify && e.xconfigure.window == parent) {
                W = e.xconfigure.width; H = e.xconfigure.height;
                XResizeWindow(dpy, w, (unsigned)W, (unsigned)H);
                redessiner = 1;
            }
            if (e.type == DestroyNotify) arreter = 1;
        }
        if (redessiner && px && W > 0 && H > 0 && wa.depth >= 24) {
            redessiner = 0;
            uint32_t *b = malloc((size_t)W * (size_t)H * 4);
            if (b) {
                double k = fmax((double)W / iw, (double)H / ih);          /* remplit la fenêtre (comme le Mac) */
                double ox = (iw * k - W) / 2, oy = (ih * k - H) / 2;
                for (int y = 0; y < H; y++)
                    for (int x = 0; x < W; x++) {
                        int sx = (int)borne((x + ox) / k, 0, iw - 1), sy = (int)borne((y + oy) / k, 0, ih - 1);
                        const uint8_t *p = px + 4 * ((size_t)sy * (size_t)iw + (size_t)sx);
                        b[(size_t)y * (size_t)W + (size_t)x] = (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
                    }
                XImage *im = XCreateImage(dpy, wa.visual, (unsigned)wa.depth, ZPixmap, 0, (char *)b, (unsigned)W, (unsigned)H, 32, 0);
                if (im) { XPutImage(dpy, w, gc, im, 0, 0, 0, 0, (unsigned)W, (unsigned)H); XDestroyImage(im); }
                else free(b);
                XFlush(dpy);
            }
        }
        usleep(50000);
    }
    free(px);
}

/* ---------------------------------------------------------------- OpenGL */
static int charger_glx(void) {
    glx.lib = dlopen("libGL.so.1", RTLD_NOW | RTLD_GLOBAL);
    if (!glx.lib) glx.lib = dlopen("libGL.so", RTLD_NOW | RTLD_GLOBAL);
    if (!glx.lib) { journal("libGL.so.1 introuvable : %s", dlerror()); return 0; }
#define F(membre, nom) *(void **)&glx.membre = dlsym(glx.lib, nom)
    F(getProcAddress, "glXGetProcAddressARB"); F(chooseFBConfig, "glXChooseFBConfig");
    F(getVisualFromFBConfig, "glXGetVisualFromFBConfig"); F(makeCurrent, "glXMakeCurrent");
    F(swapBuffers, "glXSwapBuffers"); F(destroyContext, "glXDestroyContext");
    F(queryExtensionsString, "glXQueryExtensionsString");
#undef F
    if (!glx.getProcAddress || !glx.chooseFBConfig || !glx.getVisualFromFBConfig || !glx.makeCurrent || !glx.swapBuffers) {
        journal("libGL.so.1 incomplete (GLX 1.3 requis)");
        return 0;
    }
    *(void **)&glx.createContextAttribs = glx.getProcAddress((const GLubyte *)"glXCreateContextAttribsARB");
    *(void **)&glx.swapIntervalEXT = glx.getProcAddress((const GLubyte *)"glXSwapIntervalEXT");
    *(void **)&glx.swapIntervalMESA = glx.getProcAddress((const GLubyte *)"glXSwapIntervalMESA");
    return glx.createContextAttribs != 0;
}

static int version_gl(const char *v) {                    /* « 4.5 (Core Profile) Mesa… » -> 45 */
    int a = 0, b = 0;
    return v && sscanf(v, "%d.%d", &a, &b) == 2 ? a * 10 + b : 0;
}

/* r28 : pilotes Mesa limités à OpenGL 4.2 mais munis du calcul par extensions (Intel HD 4000 et HD 2500, Ivy Bridge :
   Mac mini 2012, MacBook Air 2012). Jusqu'à r27 ils tombaient dans le rendu par le processeur (5 à 7 images/s). */
static int extensions_calcul(void) {
    static const char *const VOULUES[3] = { "GL_ARB_compute_shader", "GL_ARB_shader_storage_buffer_object", "GL_ARB_texture_view" };
    int vues = 0;
    GLint n = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &n);
    for (GLint i = 0; i < n; i++) {
        const char *e = (const char *)glGetStringi(GL_EXTENSIONS, (GLuint)i);
        for (int k = 0; e && k < 3; k++) if (strcmp(e, VOULUES[k]) == 0) vues |= 1 << k;
    }
    return vues == 7;
}
/* sokol_gfx (repris tel quel) ne regarde que le numéro de version : on lui annonce 4.3, vrai pour ce qu'il utilise */
static PFNGLGETINTEGERVPROC vraiGetIntegerv;
static void APIENTRY entier_43(GLenum quoi, GLint *v) {
    vraiGetIntegerv(quoi, v);
    if (quoi == GL_MINOR_VERSION && *v == 2) *v = 3;
}

/* r39 : le rythme de l'écran, mesuré : seize échanges d'une image noire, synchronisés ; l'intervalle médian est celui de
   l'écran, quel que soit l'écran où le bureau a mis la fenêtre. Intervalles inégaux, ou de moins de 4 ms : l'échange
   n'attend pas l'écran (rendu par le processeur, synchronisation coupée) : 0, et la cadence se règle par le sommeil. */
static int ordre_double(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
static double mesurer_ecran(Display *dpy, Window win) {
    static const GLfloat noir[4] = { 0, 0, 0, 1 };
    double t[16], d[12];
    XEvent e;
    for (int i = 0; i < 50 && !XCheckTypedWindowEvent(dpy, win, MapNotify, &e); i++) usleep(10000);   /* fenêtre à l'écran */
    for (int i = 0; i < 16; i++) { glClearBufferfv(GL_COLOR, 0, noir); glx.swapBuffers(dpy, win); t[i] = pf_secondes(); }
    for (int i = 0; i < 12; i++) d[i] = t[i + 4] - t[i + 3];             /* les premières : mise en place */
    qsort(d, 12, sizeof d[0], ordre_double);
    double m = 0.5 * (d[5] + d[6]);
    return m < 0.004 || m > 0.05 || d[9] - d[2] > 0.2 * m ? 0 : 1 / m;
}

/* r39 : écran éteint par l'économie d'énergie (DPMS) ? libXext, ouverte si elle est là ; sinon : jamais */
static struct { void *lib; int (*presente)(Display *, int *, int *); int (*etat)(Display *, unsigned short *, unsigned char *); } dpms;
static void charger_dpms(Display *dpy) {
    int a, b;
    dpms.lib = dlopen("libXext.so.6", RTLD_NOW);
    if (!dpms.lib) return;
    *(void **)&dpms.presente = dlsym(dpms.lib, "DPMSQueryExtension");
    *(void **)&dpms.etat = dlsym(dpms.lib, "DPMSInfo");
    if (!dpms.presente || !dpms.etat || !dpms.presente(dpy, &a, &b)) dpms.etat = 0;
}
static int ecran_eteint(Display *dpy) {
    unsigned short niveau = 0;
    unsigned char actif = 0;
    return dpms.etat && dpms.etat(dpy, &niveau, &actif) && actif && niveau != 0;
}

/* relance en rendu par le processeur (une seule fois) */
static void relancer_logiciel(char **argv, const char *raison) {
    if (getenv("GAIAVOYAGE_LOGICIEL")) return;
    journal("%s : relance avec le rendu par le processeur (LIBGL_ALWAYS_SOFTWARE=1)", raison);
    setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
    setenv("GAIAVOYAGE_LOGICIEL", "1", 1);
    if (fjournal) fclose(fjournal);
    execv("/proc/self/exe", argv);
    ouvrir_journal();
    journal("relance impossible : %s", strerror(errno));
}

/* ---------------------------------------------------------------- touches de l'app d'essai */
static int touche(XKeyEvent *e) {
    char t[8] = { 0 };
    KeySym k = 0;
    XLookupString(e, t, sizeof t - 1, &k, 0);
    switch (k) {
    case XK_Right: return T_DROITE;
    case XK_Up: return T_HAUT;
    case XK_Down: return T_BAS;
    case XK_Escape: return T_ECHAP;
    case XK_space: return T_ESPACE;
    default: break;
    }
    unsigned char c = (unsigned char)t[0];
    if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
    return c >= 32 && c < 127 ? c : 0;
}

/* ---------------------------------------------------------------- programme */
/* ---------------------------------------------------------------- r23 : choix du jeu de données (app)
   Petite fenêtre, texte dans la police Inter (comme les annonces) : une ligne par jeu présent. Touche du chiffre
   (1 TEST, 2 MINIMAL, 3 MEDIUM, 4 ENORME : toujours les mêmes), clic sur la ligne, Entrée (le dernier choisi), Échap.
   Sert aussi de message quand aucun jeu n'est lisible. Rend 0 à 3 ; -2 : quitter ; -1 : fenêtre impossible. */
#include "texte.h"
#include <X11/Xutil.h>
#include <X11/keysym.h>
static int decalage(unsigned long masque) { int n = 0; while (masque && !(masque & 1)) { masque >>= 1; n++; } return n; }
static int fenetre_jeux(Display *dpy, const JeuVu vus[JEUX_N], int defaut) {
    char lignes[16][160];
    int ligneJeu[16], nv = 0;
    int n = jeux_lignes(vus, defaut, lignes, ligneJeu, &nv);
    int ecran = DefaultScreen(dpy), prof = DefaultDepth(dpy, ecran);
    Visual *vis = DefaultVisual(dpy, ecran);
    for (int i = 0; i < n; i++) pf_journal(lignes[i]);
    if (texte_polices(dossier) != 0 || prof < 24 || vis->class != TrueColor) return nv ? -1 : -2;
    double corps = fmax(15.0, DisplayHeight(dpy, ecran) / 1080.0 * 17.0);
    Calque c = { 0, 0, 0 };
    texte_annonces(&c, lignes, n, corps);
    if (!c.px) return nv ? -1 : -2;
    int marge = (int)(corps * 1.5), W = c.w + 2 * marge, H = c.h + 2 * marge, il = (int)ceil(corps * 1.45);
    uint32_t *px = malloc((size_t)W * (size_t)H * 4);
    if (!px) { calque_liberer(&c); return nv ? -1 : -2; }
    int dr = decalage(vis->red_mask), dv = decalage(vis->green_mask), db = decalage(vis->blue_mask);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        int cx = x - marge, cy = y - marge;
        int a = cx >= 0 && cy >= 0 && cx < c.w && cy < c.h ? c.px[2 * (cy * c.w + cx) + 1] : 0;
        uint32_t r = (uint32_t)(16 + (230 - 16) * a / 255), v = (uint32_t)(18 + (230 - 18) * a / 255), b = (uint32_t)(24 + (230 - 24) * a / 255);
        px[y * W + x] = (r << dr) | (v << dv) | (b << db);
    }
    calque_liberer(&c);
    XImage *im = XCreateImage(dpy, vis, (unsigned)prof, ZPixmap, 0, (char *)px, (unsigned)W, (unsigned)H, 32, 0);
    if (!im) { free(px); return nv ? -1 : -2; }
    Window racine = RootWindow(dpy, ecran);
    Window w = XCreateSimpleWindow(dpy, racine, (DisplayWidth(dpy, ecran) - W) / 2, (DisplayHeight(dpy, ecran) - H) / 2,
                                   (unsigned)W, (unsigned)H, 0, 0, BlackPixel(dpy, ecran));
    XStoreName(dpy, w, "GaiaVoyage");
    XSizeHints sh;
    memset(&sh, 0, sizeof sh);
    sh.flags = PMinSize | PMaxSize | PPosition;
    sh.min_width = sh.max_width = W; sh.min_height = sh.max_height = H;
    sh.x = (DisplayWidth(dpy, ecran) - W) / 2; sh.y = (DisplayHeight(dpy, ecran) - H) / 2;
    XSetWMNormalHints(dpy, w, &sh);
    Atom fermer = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(dpy, w, &fermer, 1);
    XSelectInput(dpy, w, ExposureMask | KeyPressMask | ButtonPressMask);
    XMapRaised(dpy, w);
    GC gc = XCreateGC(dpy, w, 0, 0);
    int choix = -3;
    while (choix == -3 && !arreter) {
        XEvent ev;
        XNextEvent(dpy, &ev);
        if (ev.type == Expose) XPutImage(dpy, w, gc, im, 0, 0, 0, 0, (unsigned)W, (unsigned)H);
        else if (ev.type == ClientMessage && (Atom)ev.xclient.data.l[0] == fermer) choix = -2;
        else if (ev.type == ButtonPress) {
            int k = (ev.xbutton.y - marge - 6) / il;
            if (nv == 0) choix = -2;
            else if (ev.xbutton.y >= marge + 6 && k >= 0 && k < n && ligneJeu[k] >= 0) choix = ligneJeu[k];
        } else if (ev.type == KeyPress) {
            for (int niveau = 0; niveau < 2 && choix == -3; niveau++) {      /* AZERTY : les chiffres sont avec Maj */
                KeySym s = XLookupKeysym(&ev.xkey, niveau);
                int i = s >= XK_1 && s <= XK_4 ? (int)(s - XK_1) : (s >= XK_KP_1 && s <= XK_KP_4 ? (int)(s - XK_KP_1) : -1);
                if (i >= 0 && vus[i].etat == 0) choix = i;
                else if (s == XK_Escape || s == XK_q || s == XK_Q) choix = -2;
                else if ((s == XK_Return || s == XK_KP_Enter) && nv == 0) choix = -2;
                else if ((s == XK_Return || s == XK_KP_Enter) && defaut >= 0 && vus[defaut].etat == 0) choix = defaut;
            }
        }
    }
    XFreeGC(dpy, gc);
    XDestroyImage(im);                                /* libère aussi px */
    XDestroyWindow(dpy, w);
    XSync(dpy, False);
    return choix == -3 ? -2 : choix;
}

int main(int argc, char **argv) {
    /* dossier du programme : réglages, données, journal */
    ssize_t l = readlink("/proc/self/exe", dossier, sizeof dossier - 1);
    if (l > 0) { dossier[l] = 0; char *b = strrchr(dossier, '/'); if (b) *b = 0; }
    else snprintf(dossier, sizeof dossier, ".");
    ouvrir_journal();

    int app = 1, racine = 0, reglages = 0, processeur = 0, jeu = -1;
    Window cible = 0;
    double duree = 0;
    const char *ed = getenv("GAIAVOYAGE_DUREE");
    if (ed && *ed) duree = atof(ed);
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "-root") || !strcmp(a, "--root")) { racine = 1; app = 0; }
        else if ((!strcmp(a, "-window-id") || !strcmp(a, "--window-id")) && i + 1 < argc) {
            char *fin;
            cible = (Window)strtoul(argv[++i], &fin, 0);
            if (*fin || !cible) { journal("-window-id : identifiant de fenetre illisible (%s)", argv[i]); return SORTIE_ARGUMENTS; }
            app = 0;
        } else if (!strcmp(a, "-setup") || !strcmp(a, "--setup") || !strcmp(a, "-config")) reglages = 1;
        else if ((!strcmp(a, "--duree") || !strcmp(a, "-duree")) && i + 1 < argc) {
            char *fin;
            duree = strtod(argv[++i], &fin);
            if (*fin || duree < 0) { journal("--duree : nombre de secondes illisible (%s)", argv[i]); return SORTIE_ARGUMENTS; }
        } else if (!strcmp(a, "--processeur")) processeur = 1;
        else if (!strcmp(a, "--jeu") && i + 1 < argc) {            /* r23 : sans question (essais) : --jeu MEDIUM */
            i++;
            for (int k = 0; k < JEUX_N; k++) if (!strcmp(argv[i], JEUX_NOMS[k])) jeu = k;
            if (jeu < 0) { journal("--jeu : TEST, MINIMAL, MEDIUM ou ENORME (%s)", argv[i]); return SORTIE_ARGUMENTS; }
        }
        else if (!strcmp(a, "--version")) { printf("GaiaVoyage %s\n", GV_VERSION_PC); return SORTIE_OK; }
        else journal("option inconnue, ignoree : %s", a);
    }
    if (racine) {                                    /* xscreensaver : sa fenêtre est dans XSCREENSAVER_WINDOW */
        const char *x = getenv("XSCREENSAVER_WINDOW");
        if (x && *x) cible = (Window)strtoul(x, 0, 0);
    }
    if (reglages) {                                   /* bouton « Réglages » : reglages.txt dans l'éditeur */
        char c[PATH_MAX + 32];
        snprintf(c, sizeof c, "%s/reglages.txt", dossier);
        execlp("xdg-open", "xdg-open", c, (char *)0);
        journal("xdg-open introuvable : ouvrir %s a la main", c);
        return SORTIE_OK;
    }
    if (processeur) { setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1); setenv("GAIAVOYAGE_LOGICIEL", "1", 1); }

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = signal_arret;
    sigaction(SIGTERM, &sa, 0); sigaction(SIGINT, &sa, 0); sigaction(SIGHUP, &sa, 0);

    time_t t0 = time(0);
    char h[32];
    strftime(h, sizeof h, "%Y-%m-%d %H:%M:%S", localtime(&t0));
    journal("---- %s GaiaVoyage %s (Linux) : %s%s%s", h, GV_VERSION_PC, app ? "app d'essai" : "economiseur",
            duree > 0 ? ", duree limitee" : "", getenv("GAIAVOYAGE_LOGICIEL") ? ", rendu par le processeur" : "");

    Display *dpy = XOpenDisplay(0);
    if (!dpy) { journal("affichage X introuvable (DISPLAY=%s)", getenv("DISPLAY") ? getenv("DISPLAY") : ""); return SORTIE_GRAPHIQUE; }
    XSetErrorHandler(erreur_x);
    XSetIOErrorHandler(erreur_x_io);
    int ecran = DefaultScreen(dpy);
    Window racineX = RootWindow(dpy, ecran);
    if (racine && !cible) cible = racineX;

    /* aperçu des réglages (petite fenêtre) : une image fixe, rien d'autre */
    if (cible) {
        XWindowAttributes wa;
        if (!XGetWindowAttributes(dpy, cible, &wa)) { journal("fenetre 0x%lx introuvable", (unsigned long)cible); return SORTIE_ARGUMENTS; }
        if (wa.width < 400 && cible != racineX) {
            journal("apercu (%dx%d) : image fixe", wa.width, wa.height);
            apercu(dpy, cible);
            XCloseDisplay(dpy);
            return SORTIE_OK;
        }
    }
    /* r23 : jeu de données. App : un seul jeu, on part ; plusieurs, ou un fichier abîmé, ou aucun : la fenêtre de
       choix. Économiseur : choix automatique (rendu_creer), les refus au journal. */
    if (app && !cible && jeu < 0) {
        JeuVu vus[JEUX_N];
        char c[PATH_MAX + 32];
        Reglages rg;
        int defaut;
        jeux_chercher(dossier, vus);
        jeu = jeux_question(vus, dossier, &defaut);
        if (jeu < 0) {
            snprintf(c, sizeof c, "%s/reglages.txt", dossier); reglages_defaut(&rg); reglages_lire(&rg, c);
            snprintf(c, sizeof c, "%s/langues.txt", dossier); langue_charger(c); langue_choisir(rg.langue);
            jeu = fenetre_jeux(dpy, vus, defaut);
            if (jeu == -2) { journal("fin : pas de jeu de donnees choisi"); XCloseDisplay(dpy); return defaut < 0 ? SORTIE_DONNEES : SORTIE_OK; }
            if (jeu >= 0) jeu_retenir(dossier, jeu);
        }
    }
    journal_pilotes();
    cpu_depart();
    if (!charger_glx()) { relancer_logiciel(argv, "GLX indisponible"); return SORTIE_GRAPHIQUE; }
    int attr[] = { GLX_X_RENDERABLE, True, GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT, GLX_RENDER_TYPE, GLX_RGBA_BIT,
                   GLX_X_VISUAL_TYPE, GLX_TRUE_COLOR, GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, GLX_BLUE_SIZE, 8,
                   GLX_DOUBLEBUFFER, True, None };
    int n = 0;
    GLXFBConfig *configs = glx.chooseFBConfig(dpy, ecran, attr, &n);
    if (!configs || n == 0) { journal("aucune configuration GLX en couleurs 24 bits"); relancer_logiciel(argv, "GLX"); return SORTIE_GRAPHIQUE; }
    GLXFBConfig fb = configs[0];
    XVisualInfo *vi = glx.getVisualFromFBConfig(dpy, fb);
    if (!vi) { journal("visuel GLX introuvable"); return SORTIE_GRAPHIQUE; }

    /* fenêtre : la nôtre en plein écran (app), ou une fenêtre fille de celle de l'économiseur */
    Window parent = cible ? cible : racineX;
    XWindowAttributes pa;
    XGetWindowAttributes(dpy, parent, &pa);
    int W = cible ? pa.width : DisplayWidth(dpy, ecran), H = cible ? pa.height : DisplayHeight(dpy, ecran);
    XSetWindowAttributes swa;
    memset(&swa, 0, sizeof swa);
    swa.colormap = XCreateColormap(dpy, racineX, vi->visual, AllocNone);
    swa.background_pixel = BlackPixel(dpy, ecran);
    swa.border_pixel = 0;
    swa.event_mask = StructureNotifyMask | KeyPressMask | ExposureMask;
    swa.override_redirect = cible == racineX;
    Window win = XCreateWindow(dpy, parent, 0, 0, (unsigned)W, (unsigned)H, 0, vi->depth, InputOutput, vi->visual,
                               CWColormap | CWBackPixel | CWBorderPixel | CWEventMask | CWOverrideRedirect, &swa);
    Atom fermer = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    if (!cible) {
        XStoreName(dpy, win, "GaiaVoyage");
        XSetWMProtocols(dpy, win, &fermer, 1);
        Atom etat = XInternAtom(dpy, "_NET_WM_STATE", False), plein = XInternAtom(dpy, "_NET_WM_STATE_FULLSCREEN", False);
        XChangeProperty(dpy, win, etat, XA_ATOM, 32, PropModeReplace, (unsigned char *)&plein, 1);
        long un = 1;                                 /* r39 : plein écran : le compositeur du bureau peut se retirer */
        XChangeProperty(dpy, win, XInternAtom(dpy, "_NET_WM_BYPASS_COMPOSITOR", False), XA_CARDINAL, 32, PropModeReplace,
                        (unsigned char *)&un, 1);
        static char vide[1] = { 0 };                 /* curseur invisible */
        XColor noir;
        memset(&noir, 0, sizeof noir);
        Pixmap p = XCreateBitmapFromData(dpy, win, vide, 1, 1);
        Cursor cu = XCreatePixmapCursor(dpy, p, p, &noir, &noir, 0, 0);
        XDefineCursor(dpy, win, cu);
    } else {
        XSelectInput(dpy, parent, StructureNotifyMask);
    }
    XMapRaised(dpy, win);
    XFlush(dpy);

    int ctxAttr[] = { GLX_CONTEXT_MAJOR_VERSION_ARB, 4, GLX_CONTEXT_MINOR_VERSION_ARB, 3,
                      GLX_CONTEXT_PROFILE_MASK_ARB, GLX_CONTEXT_CORE_PROFILE_BIT_ARB, None };
    GLXContext ctx = glx.createContextAttribs(dpy, fb, 0, True, ctxAttr);
    XSync(dpy, False);
    if (!ctx) {
        journal("contexte OpenGL 4.3 (profil coeur) refuse par le pilote : essai en 4.2");
        ctxAttr[3] = 2;
        ctx = glx.createContextAttribs(dpy, fb, 0, True, ctxAttr);
        XSync(dpy, False);
    }
    if (!ctx || !glx.makeCurrent(dpy, win, ctx)) {
        journal("contexte OpenGL 4.2 refuse aussi");
        XDestroyWindow(dpy, win); XCloseDisplay(dpy);
        relancer_logiciel(argv, "OpenGL 4.3 indisponible");
        return SORTIE_GRAPHIQUE;
    }
#define X(nom, type) nom = (type)glx.getProcAddress((const GLubyte *)#nom);
    GV_GL_FONCTIONS
#undef X
    const char *rend = (const char *)glGetString(GL_RENDERER), *ver = (const char *)glGetString(GL_VERSION);
    const char *ven = (const char *)glGetString(GL_VENDOR);
    journal("GL_RENDERER = %s", rend ? rend : "?");
    journal("GL_VERSION = %s", ver ? ver : "?");
    journal("GL_VENDOR = %s", ven ? ven : "?");
    int parExtensions = version_gl(ver) == 42 && extensions_calcul();
    if (parExtensions) {
        journal("OpenGL 4.2 avec le calcul par extensions : rendu par la carte");
        rendu_glsl = "#version 420\n#extension GL_ARB_compute_shader : require\n"
                     "#extension GL_ARB_shader_storage_buffer_object : require\n";
        vraiGetIntegerv = glGetIntegerv;
        glGetIntegerv = entier_43;
    }
    if (version_gl(ver) < 43 && !parExtensions) {
        glx.makeCurrent(dpy, None, 0); glx.destroyContext(dpy, ctx);
        XDestroyWindow(dpy, win); XCloseDisplay(dpy);
        relancer_logiciel(argv, "OpenGL inferieur a 4.3 sans extensions de calcul");
        return SORTIE_GRAPHIQUE;
    }
    if (glx.swapIntervalEXT) glx.swapIntervalEXT(dpy, win, 1);
    else if (glx.swapIntervalMESA) glx.swapIntervalMESA(1);
    double hz = getenv("GAIAVOYAGE_LOGICIEL") ? 0 : mesurer_ecran(dpy, win);
    if (hz > 0) journal("ecran : %.1f images/s (mesure)", hz);
    else journal("rythme de l'ecran inconnu (l'echange des images n'attend pas l'ecran) : cadence par sommeil");
    charger_dpms(dpy);

    sg_environment env;
    memset(&env, 0, sizeof env);
    env.defaults.color_format = SG_PIXELFORMAT_RGBA8;
    env.defaults.depth_format = SG_PIXELFORMAT_NONE;
    env.defaults.sample_count = 1;
    double tCreer = pf_secondes();
    int r = rendu_creer(&env, rend ? rend : "?", app, app || duree > 0, jeu);
    if (r != SORTIE_OK) {
        rendu_detruire();
        glx.makeCurrent(dpy, None, 0); glx.destroyContext(dpy, ctx);
        XDestroyWindow(dpy, win); XCloseDisplay(dpy);
        if (r == SORTIE_GRAPHIQUE || r == SORTIE_SHADERS || r == SORTIE_GPU) relancer_logiciel(argv, "demarrage du rendu impossible");
        journal("fin : code %d", r);
        return r;
    }
    journal("rendu pret en %.1f s ; fenetre %dx%d", pf_secondes() - tCreer, W, H);
    rendu_ecran(hz);

    /* ---------- boucle */
    pthread_t fil;
    if (cpuF.maxi > 0 && pthread_create(&fil, 0, cpu_fil, 0) == 0) pthread_detach(fil);       /* r29 : fréquence du processeur */
    double debut = pf_secondes(), tErreurs = debut, tEveil = debut;
    long images = 0;
    int code = SORTIE_OK, erreursGL = 0, pasActuel = 1, rangee = 0, eteint = 0, pause = 0, libreDit = 0;
    Cadence cad = { .hz = hz, .prochaine = debut };
    while (!arreter) {
        while (XPending(dpy)) {
            XEvent e;
            XNextEvent(dpy, &e);
            if (e.type == ConfigureNotify && e.xconfigure.window == parent && cible) {
                W = e.xconfigure.width; H = e.xconfigure.height;
                XResizeWindow(dpy, win, (unsigned)W, (unsigned)H);
            } else if (e.type == ConfigureNotify && e.xconfigure.window == win) {
                W = e.xconfigure.width; H = e.xconfigure.height;
            } else if (e.type == DestroyNotify && e.xdestroywindow.window == parent && cible) {
                arreter = 1;
            } else if ((e.type == UnmapNotify && e.xunmap.window == win) || (e.type == MapNotify && e.xmap.window == win)) {
                rangee = e.type == UnmapNotify;      /* r39 : fenêtre rangée (réduite, autre bureau) : rien à calculer */
            } else if (e.type == ClientMessage && (Atom)e.xclient.data.l[0] == fermer) {
                arreter = 1;
            } else if (e.type == KeyPress && app) {
                int t = touche(&e.xkey);
                if (t && rendu_touche(t)) arreter = 1;
            }
        }
        if (arreter) break;
        if (rangee || eteint) {                        /* r39 : personne ne voit l'image : on attend, sans rien calculer */
            if (!pause) { pause = 1; journal("%s : pause", rangee ? "fenetre rangee" : "ecran eteint"); }
            usleep(250000);
            eteint = ecran_eteint(dpy);
            XWindowAttributes a;                     /* (l'état vrai : un avis de retour manqué ne fige pas l'image) */
            if (rangee && XGetWindowAttributes(dpy, win, &a) && a.map_state == IsViewable) rangee = 0;
            if (duree > 0 && pf_secondes() - debut >= duree) break;
            continue;
        }
        if (pause) { pause = 0; journal("reprise"); }
        int pas = cadence_pas(&cad, rendu_intervalle());
        if (pas != pasActuel) {                         /* r39 : 30 images/s sur un écran à 60 : un échange sur deux, exactement */
            pasActuel = pas;
            if (glx.swapIntervalEXT) glx.swapIntervalEXT(dpy, win, pas);
            else if (glx.swapIntervalMESA) glx.swapIntervalMESA((unsigned)pas);
        }
        sg_swapchain sw;
        memset(&sw, 0, sizeof sw);
        sw.width = W; sw.height = H; sw.sample_count = 1;
        sw.color_format = SG_PIXELFORMAT_RGBA8; sw.depth_format = SG_PIXELFORMAT_NONE;
        sw.gl.framebuffer = 0;
        r = rendu_image(W, H, &sw);
        if (r != SORTIE_OK) { code = r; break; }
        double tEchange = pf_secondes();
        glx.swapBuffers(dpy, win);
        images++;
        double t = pf_secondes();
        if (app && t - tEveil >= 30) { tEveil = t; XResetScreenSaver(dpy); }   /* r39 : l'application garde l'écran allumé */
        if (t - tErreurs >= 1) {                     /* erreurs d'OpenGL : notées ; mémoire ou contexte perdus : arrêt */
            tErreurs = t;
            eteint = ecran_eteint(dpy);              /* r39 : une fois par seconde */
            GLenum e;
            while ((e = glGetError()) != GL_NO_ERROR) {
                if (erreursGL++ < 20) journal("erreur OpenGL 0x%04x", e);
                if (e == GL_OUT_OF_MEMORY || e == GL_CONTEXT_LOST) { code = SORTIE_GPU; arreter = 1; break; }
            }
        }
        cpu_suivre(app);
        if (duree > 0 && t - debut >= duree) break;
        double attente = cadence_attente(&cad, rendu_intervalle(), t, t - tEchange);   /* plafond d'images par seconde (du jeu, ou le réglage) */
        if (attente > 0) { struct timespec s = { (time_t)attente, (long)((attente - (time_t)attente) * 1e9) }; nanosleep(&s, 0); }
        if (cad.libre && !libreDit) {
            libreDit = 1;
            journal("l'echange des images %s : cadence par sommeil", cad.libre == 1 ? "n'attend pas l'ecran" : "attend plus que prevu");
        }
    }
    double tt = pf_secondes() - debut;
    if (cpuF.n) journal("processeur : %ld MHz en moyenne pendant toute l'animation (au plus %ld)", cpuF.somme / cpuF.n, cpuF.maxi / 1000);
    journal("fin : %ld images en %.0f s (%.1f i/s), code %d", images, tt, tt > 0 ? images / tt : 0.0, code);
    rendu_detruire();
    glx.makeCurrent(dpy, None, 0);
    glx.destroyContext(dpy, ctx);
    XDestroyWindow(dpy, win);
    XCloseDisplay(dpy);
    if (fjournal) fclose(fjournal);
    return code;
}
