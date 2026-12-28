#include "menu/SearchInput.h"
#include <cassert>
#include <iostream>

int main() {
    using namespace SearchInput;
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
