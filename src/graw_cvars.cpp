// GRAW host settings shared by graw.exe and graw_campaign.exe.
#include <rex/cvar.h>

REXCVAR_DEFINE_STRING(graw_launch_data, "", "GRAW",
                      "Launch data file handed over by the other GRAW program (set by it, not by hand)");
REXCVAR_DEFINE_INT32(graw_launch_flags, 0, "GRAW", "XamLoaderLaunchTitle flags handed over by the other program");
REXCVAR_DEFINE_STRING(graw_launched_input_script, "", "GRAW",
                      "Tests: input script for the program this one launches (the own script is not passed on)");
REXCVAR_DEFINE_BOOL(graw_relaunch, true, "GRAW",
                    "Start the other GRAW program when the game switches to it (front end <-> campaign)");
