/* Sonde 68k : mémoire (cas 311 Ko, deux blocs 256 Ko, journal), version, cas d'essai (cas68k.dat, fait par CMake) */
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
	3 * 1024 * 1024,
	1500 * 1024
};

resource 'vers' (1) {
	0x03, 0x00, release, 0x00, 1,
	"3",
	"Sonde 68k 3 - Espace Lollini, 2026"
};

data 'GV68' (128, "cas68k") { $$read("cas68k.dat") };
