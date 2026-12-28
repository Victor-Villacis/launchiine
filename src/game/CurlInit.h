#pragma once

#include <curl/curl.h>

// Both metadata and update checks start on background threads.
inline bool curlInitialized() {
    static const bool ready = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    return ready;
}
