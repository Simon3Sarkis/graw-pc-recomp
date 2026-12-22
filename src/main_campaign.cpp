// graw_campaign.exe: the single-player campaign program (Yeti_Final_Xenon.exe).
#include "campaign/generated/default/grawsp_init.h"

#define GRAW_IMAGE_PATH "game:\\Yeti_Final_Xenon.exe"
#define GRAW_APP_NAME "graw_campaign"
#define GRAW_IMAGE_CONFIG grawsp_PPCImageConfig
#define GRAW_PAUSE_MENU 1  // the port's own pause menu (graw_pause_menu.h)
#include "graw_app.h"

REX_DEFINE_APP(graw_campaign, graw::GrawApp::Create)
