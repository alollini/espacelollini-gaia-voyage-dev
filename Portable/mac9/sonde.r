/* Gaia r23 (GaiaVoyage — sonde 0.19, 0.22), Mac OS 9 : mémoire demandée (r32 : monde calculé 19 Mo, gardé jusqu'à la fin, et 7 de plus
   pendant sa création ; animation : images 960 × 540 et tampons, ~19 Mo ; banc complet : images de 1 000 × 1 000 façon Photoshop, ~40 Mo) ;
   les mesures du monde (Monde.dat) et le code 68k (crc68k.bin, inc68k.bin), faits dans le dossier de
   construction par CMake */
#include "Processes.r"

resource 'SIZE' (-1) {
	reserved,
	acceptSuspendResumeEvents,
	reserved,
	canBackground,
	doesActivateOnFGSwitch,
	backgroundAndForeground,
	dontGetFrontClicks,
	ignoreChildDiedEvents,
	is32BitCompatible,
	notHighLevelEventAware,
	onlyLocalHLEvents,
	notStationeryAware,
	dontUseTextEditServices,
	reserved,
	reserved,
	reserved,
	96 * 1024 * 1024,
	40 * 1024 * 1024
};

resource 'vers' (1) {
	0x33, 0x00, release, 0x00, 1,
	"r33",
	"Gaia r33 - Espace Lollini, 2026"
};

/* r32 : plus de catalogue : les mesures dont monde.c tire le monde (Portable/Monde.bin) */
data 'GVdt' (128, "Monde") { $$read("Monde.dat") };
data 'GV68' (128, "crc68k") { $$read("crc68k.bin") };
data 'GV68' (129, "inc68k") { $$read("inc68k.bin") };
data 'GV68' (130, "mm68k") { $$read("mm68k.bin") };      /* 0.15 : Mixed Mode imbriqué */
data 'GV68' (131, "trap68k") { $$read("trap68k.bin") };  /* 0.15 : traps en boucle */
data 'GV68' (132, "auto68k") { $$read("auto68k.bin") };  /* 0.15 : code 68k modifié */
