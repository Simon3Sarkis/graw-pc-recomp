// graw_campaign.exe: the single-player campaign program (Yeti_Final_Xenon.exe).
#include "campaign/generated/default/grawsp_init.h"

#define GRAW_IMAGE_PATH "game:\\Yeti_Final_Xenon.exe"
#define GRAW_APP_NAME "graw_campaign"
#define GRAW_IMAGE_CONFIG grawsp_PPCImageConfig
#include "graw_app.h"

REX_DEFINE_APP(graw_campaign, graw::GrawApp::Create)
