#pragma once
#include "system/Controllers.h"
#include <map>
#include <string>

namespace GameProfiles {
    // Device identity is deliberately independent of channel and battery.
    // A change to the logical mapping is relevant even on the same model.
    std::string describe(const Controllers::Device &device);
    std::string model(const std::string &profile);

    class Store {
    public:
        bool select();
        std::string get(const std::string &key) const;
        bool set(const std::string &key, const std::string &value);

    private:
        std::string path, original;
        bool writable = false;
        std::map<std::string, std::string> settings;
    };
} // namespace GameProfiles
