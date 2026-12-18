// graw_mp.exe: the multiplayer program (GR3Xenon_Release.exe), started by default.xex for multiplayer
// (launch data -instantaction / -acceptedinvite or none, sub_82170EE0).
#include "mp/generated/default/grawmp_init.h"

#define GRAW_IMAGE_PATH "game:\\GR3Xenon_Release.exe"
#define GRAW_APP_NAME "graw_mp"
#define GRAW_IMAGE_CONFIG grawmp_PPCImageConfig
#include "graw_app.h"

REX_DEFINE_APP(graw_mp, graw::GrawApp::Create)
