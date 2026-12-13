/* GaiaVoyage — banc d'essai, Mac OS 9 : mémoire demandée (données 6 Mo, images jusqu'à 1 024 × 768 : 24 Mo) ;
   0.13 : le catalogue réduit dans l'application (GaiaPetit.dat, copié dans le dossier de construction par CMake) */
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
	48 * 1024 * 1024,
	32 * 1024 * 1024
};

data 'GVdt' (128, "GaiaPetit") { $$read("GaiaPetit.dat") };
