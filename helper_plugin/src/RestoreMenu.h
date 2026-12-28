#pragma once

#include <string>

namespace RestoreMenu {
    enum class State { Missing,
                       Regular,
                       Unknown };

    inline bool validEnvironment(const std::string &name) {
        if (name.empty() || name.front() == '.' || name.back() == '.' || name.back() == ' ') {
            return false;
        }
        for (unsigned char c : name) {
            if (c < 32 || c == '/' || c == '\\' || c == ':') {
                return false;
            }
        }
        return true;
    }

    // Return true only when the marker can be retired. An interrupted handoff
    // may have written the marker but never renamed the original menu.
    template<typename Inspect, typename Move>
    bool restore(const std::string &marker, Inspect inspect, Move moveFile) {
        const std::string root = "fs:/vol/external01/wiiu/environments/";
        auto end               = marker.find('/', root.size());
        if (marker.compare(0, root.size(), root) != 0 || end == std::string::npos ||
            !validEnvironment(marker.substr(root.size(), end - root.size()))) {
            return false;
        }
        const std::string original = marker.substr(0, end) + "/men.rpx";
        const std::string disabled = original + ".launchiine-off";
        if (marker != disabled + "\n" + original + "\n" && marker != disabled + "\r\n" + original + "\r\n") {
            return false;
        }

        const State from = inspect(disabled.c_str());
        const State to   = inspect(original.c_str());
        if (from == State::Missing && to == State::Regular) {
            return true;
        }
        return from == State::Regular && to == State::Missing && moveFile(disabled.c_str(), original.c_str()) == 0;
    }
} // namespace RestoreMenu
