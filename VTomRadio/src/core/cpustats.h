// (MB) Core load measurement: page /cpu (enabled by CPU_STATS in myoptions.h)
#pragma once
#include "options.h"
#ifdef CPU_STATS
#    include "../AsyncWebServer/ESPAsyncWebServer.h"
void cpustats_register(AsyncWebServer& server);
#endif
