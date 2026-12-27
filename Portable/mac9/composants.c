/* Gaia r36 — le bilan du Dossier Système, en haut de la fenêtre du lancement (demande d'Alex du 27 déc. 2026).
   MANQUANTS : les bibliothèques que les essais appellent, cherchées comme ils le font (GetSharedLibrary : leur nom ne dépend pas de la langue
   du système) ; pour OpenGL, ceux de ses cinq fichiers qui ne sont pas dans Extensions. Un essai qui ne peut pas s'en passer est décoché (main).
   INUTILES : les pilotes d'un matériel que la machine n'a pas, présents dans Extensions ou Tableaux de bord. Dit seulement là où l'on sait ce
   qu'elle a : sous SSS (ses huit composants d'Apple, par créateur et type : prefs_editor_imgui.cpp, branche emset-button, et son manuel) et
   dans Classic, où la carte graphique, l'USB et FireWire sont à Mac OS X. SSS et PP l'ont mesuré : ils ne coûtent rien qui se voie.
   Une information, pas une consigne : Gaia ne touche à rien. */
#include "commun_mac9.h"

static const char *const familles[] = {"ATI", "NVIDIA", "3dfx", "USB", "FireWire", "AirPort"};
static const struct { const char *debut; int famille; } debuts[] = {{"ATI ", 0}, {"OpenGLRendererATI", 0}, {"NVIDIA", 1}, {"3dfx", 2},
    {"USB", 3}, {"FireWire", 4}, {"QuickTime FireWire", 4}, {"AirPort", 5}};
static const struct { OSType createur, type; const char *nom; } seuls[] = {     /* seulement sous SSS */
    {'aaud', 'INIT', "Apple Audio Extension"}, {'psap', 'INIT', "Apple CD/DVD Driver"}, {'cfrg', 'ndrv', "Apple Enet"},
    {'pbc2', 'INIT', "Printer Share"}, {'tims', 'appe', "Time Synchronizer"}, {'wnkl', 'APPC', "Energy Saver"},
    {'dvfw', 'ndrv', "QuickTime FireWire DV Enabler"}, {'dvfw', 'INIT', "QuickTime FireWire DV Support"}};
static const char *const opengl[] = {"OpenGLLibrary", "OpenGLEngine", "OpenGLMemory", "OpenGLRenderer", "OpenGLUtility"};
enum { NFAM = 6, NDEBUTS = 8, NSEULS = 8, NGL = 5 };

static int bas(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int debute(const unsigned char *p, const char *mot) {  /* rend la longueur du mot si le nom commence par lui */
    int i;
    for (i = 0; mot[i]; i++) if (i >= p[0] || bas(p[i + 1]) != bas((unsigned char)mot[i])) return 0;
    return i;
}
static void ajouter(Texte *t, const char *s) { if (t->n) t_ajout(t, ", "); t_ajout(t, s); }

/* manque et inutile : pour la fenêtre ; noms : les fichiers inutiles un par un, pour le journal. Rend ce qui manque : 1 RAVE, 2 OpenGL, 4 DrawSprocket */
int mac9_composants(Texte *manque, Texte *inutile, Texte *noms) {
    static const OSType dossiers[2] = {'extn', 'ctrl'};
    char mots[208];
    int sss = mac9_sssi(mots, 201), classic = mac9_classic(mots, 24), k, i, j, rend = 0, absents = 0;
    int combien[NFAM] = {0, 0, 0, 0, 0, 0}, vus[NSEULS] = {0, 0, 0, 0, 0, 0, 0, 0}, la[NGL] = {0, 0, 0, 0, 0};
    long e_gl = 0;
    for (k = 0; k < 2; k++) {
        short vol;
        LONGINT dir;
        if (FindFolder((short)-32768 /* kOnSystemDisk */, dossiers[k], 0, &vol, &dir) != noErr) continue;
        for (i = 1; i < 2000; i++) {
            CInfoPBRec c;
            Str255 n;
            char nom[64];
            n[0] = 0;
            c.hFileInfo.ioCompletion = 0; c.hFileInfo.ioNamePtr = n; c.hFileInfo.ioVRefNum = vol;
            c.hFileInfo.ioDirID = dir; c.hFileInfo.ioFDirIndex = (short)i;
            if (PBGetCatInfoSync(&c) != noErr) break;
            if (c.hFileInfo.ioFlAttrib & 0x10) continue;      /* un dossier */
            for (j = 0; j < NGL; j++) if (debute(n, opengl[j]) == n[0]) la[j] = 1;
            if (!sss && !classic) continue;
            for (j = 0; j < NDEBUTS && !debute(n, debuts[j].debut); j++) ;
            if (j < NDEBUTS) combien[debuts[j].famille]++;
            else {
                for (j = 0; j < NSEULS && (c.hFileInfo.ioFlFndrInfo.fdCreator != seuls[j].createur || c.hFileInfo.ioFlFndrInfo.fdType != seuls[j].type); j++) ;
                if (!sss || j == NSEULS) continue;
                vus[j] = 1;
            }
            for (j = 0; j < n[0] && j < 63; j++) nom[j] = n[j + 1] >= 32 && n[j + 1] < 127 ? (char)n[j + 1] : '?';
            nom[j] = 0;
            ajouter(noms, nom);
        }
    }
    if (!mac9_rave("QADeviceGetFirstEngine")) { rend |= 1; ajouter(manque, "QuickDraw 3D RAVE (ni théière, ni RaveCheck, ni nébulosités)"); }
    if (!mac9_opengl(&e_gl)) {
        rend |= 2;
        for (i = 0; i < NGL; i++) if (!la[i]) { ajouter(manque, opengl[i]); absents++; }
        if (!absents) { ajouter(manque, "OpenGL (là, mais ne se charge pas : erreur "); t_entier(manque, e_gl); t_ajout(manque, ")"); }
        t_ajout(manque, classic ? " (le RAVE de Classic dessine par OpenGL : sans lui, pas de nébulosités)" : " (le banc graphique saute OpenGL)");
    }
    {
        Str255 p, err;
        Ptr principal = 0;
        ConnectionID c = 0;
        pascal_mac("DrawSprocketLib", p);
        if (GetSharedLibrary(p, 'pwpc', 1 /* kReferenceCFrag */, &c, &principal, err) != noErr) { rend |= 4; ajouter(manque, "DrawSprocketLib (le banc graphique saute DrawSprocket)"); }
    }
    for (i = 0; i < NFAM; i++) if (combien[i]) { ajouter(inutile, familles[i]); t_ajout(inutile, " ("); t_entier(inutile, combien[i]); t_ajout(inutile, combien[i] > 1 ? " fichiers)" : " fichier)"); }
    for (i = 0; i < NSEULS; i++) if (vus[i]) ajouter(inutile, seuls[i].nom);
    if (!inutile->n) t_ajout(inutile, sss || classic ? "aucun" : "pas jugé : Gaia ne connaît que le matériel de SSS et de Classic");
    if (!manque->n) t_ajout(manque, "aucun");
    return rend;
}
