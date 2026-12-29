#pragma once
#include "SearchInput.h"
#include <string>
#include <string_view>
#include <vector>

namespace PathLines {
    // A location can exceed both dotted lines in a dialog. Allow room
    // for wide glyphs, preserving every byte of a valid UTF-8 path.
    inline std::vector<std::string> split(std::string_view path) {
        std::vector<std::string> lines;
        while (!path.empty()) {
            auto start = path;
            for (unsigned i = 0; i < 22 && !path.empty(); ++i) SearchInput::nextCodePoint(path);
            lines.emplace_back(start.substr(0, start.size() - path.size()));
        }
        return lines;
    }
} // namespace PathLines
