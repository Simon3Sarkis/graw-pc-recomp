// graw.exe: the front end, multiplayer and co-op program (default.xex).
#include "generated/default/graw_init.h"

#define GRAW_IMAGE_PATH "game:\\default.xex"
#define GRAW_APP_NAME "graw"
#define GRAW_IMAGE_CONFIG graw_PPCImageConfig
#include "graw_app.h"

REX_DEFINE_APP(graw, graw::GrawApp::Create)
