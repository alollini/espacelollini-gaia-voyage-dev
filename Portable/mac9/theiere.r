/* La Théière (ORCHESTRE 004) : mémoire demandée (les moteurs RAVE prennent leurs tampons ailleurs) et version */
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
	4 * 1024 * 1024,
	2 * 1024 * 1024
};

resource 'vers' (1) {
	0x04, 0x00, release, 0x00, 1,
	"4",
	"Theiere 4 - Espace Lollini, 2026"
};
