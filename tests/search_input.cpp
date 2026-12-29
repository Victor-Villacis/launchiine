#include "menu/SearchInput.h"
#include "menu/PathLines.h"
#include <cassert>
#include <iostream>

int main() {
    using namespace SearchInput;
    assert(PathLines::split("").empty());
    for (int n = 0; n < 90; ++n) {
        std::string path = "sd:/install/" + std::string(n, 'W') + u8"東京🎮 [0005000012345678]";
        auto lines = PathLines::split(path);
        std::string result;
        for (const auto &line : lines) {
            result += line;
            std::string_view part(line);
            int count = 0;
            while (!part.empty()) {
                assert(nextCodePoint(part) != 0xfffd);
                ++count;
            }
            assert(count && count <= 22);
        }
        assert(path == result);
    }
    Buffer buffer{};
    auto check = [&](std::string_view value, int32_t limit, std::u16string_view expected) {
        buffer.fill(0xFFFF);
        const auto n = prefill(buffer, value, limit);
        assert(n == expected.size() && buffer[n] == 0);
        assert(std::u16string_view(buffer.data(), n) == expected);
    };
    check("", -1, u"");
    check("abc", 0, u"");
    check("@snes world", 5, u"@snes");
    check(std::string_view("a\0b", 3), -1, u"a");
    check(u8"Pokémon 東京 🎮", -1, u"Pokémon 東京 🎮");
    assert(utf16ToUtf8(buffer.data(), MAX_UNITS) == u8"Pokémon 東京 🎮");
    check(u8"A🎮B", 2, u"A");
    check(u8"A🎮B", 3, u"A🎮");
    check(std::string(255, 'a') + u8"🎮", -1, std::u16string(255, u'a'));
    check(std::string(257, 'a'), 1000, std::u16string(256, u'a'));
    check("\xE0\x80\x80!", -1, u"\uFFFD!");
    check("\xED\xA0\x80", -1, u"\uFFFD");
    check("\xF4\x90\x80\x80", -1, u"\uFFFD");
    check("\xF0\x9F", -1, u"\uFFFD");
    check("\xF0\x9F!ok", -1, u"\uFFFD!ok");
    assert(utf16ToUtf8(u"🎮", 1) == u8"\uFFFD");
    assert(utf16ToUtf8(nullptr, MAX_UNITS).empty());
    std::cout << "PASS keyboard prefill, Unicode round trips, truncated pairs and malformed input\n";
}
