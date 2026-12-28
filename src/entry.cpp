#include "Application.h"
#include "common/common.h"
#include "utils/logger.h"
#include <whb/log_cafe.h>
#include <whb/log_module.h>
#include <whb/log_udp.h>

int32_t main(int32_t argc, char **argv) {
    bool moduleInit;
    bool cafeInit = false;
    bool udpInit  = false;

    if (!(moduleInit = WHBLogModuleInit())) {
        cafeInit = WHBLogCafeInit();
        udpInit  = WHBLogUdpInit();
    }
    DEBUG_FUNCTION_LINE("Starting launchiine " LAUNCHIINE_VERSION "");

    DEBUG_FUNCTION_LINE("Start main application");
    int result;
    {
        Application application;
        result = application.exec();
    }
    DEBUG_FUNCTION_LINE("Main application stopped (%d)", result);

    if (cafeInit) {
        WHBLogCafeDeinit();
    }

    if (udpInit) {
        WHBLogUdpDeinit();
    }

    if (moduleInit) {
        WHBLogModuleDeinit();
    }
    return result;
}
