#include "game/GameDbMatch.h"

#include <cassert>
#include <iostream>

namespace {
    using namespace GameDbMatch;
    using Results = std::map<std::string, GameDb::Info>;

    void parseDatabase(const std::string &xml, const std::set<std::string> &ids, const std::string &lang,
                       const std::map<std::string, std::string> &titles, Results &out) {
        Matcher matcher(ids, lang, titles, out);
        RecordStream stream;
        for (size_t offset = 0; offset < xml.size(); offset += 13) {
            assert(stream.feed(xml.data() + offset, std::min<size_t>(13, xml.size() - offset),
                               [&](const auto &game, const auto &id) { matcher.add(game, id); }, [] { return false; }));
        }
        assert(stream.complete());
    }

    std::string record(const std::string &id, const std::string &title) {
        return "<game name=\"fallback\"><id>" + id + "</id><locale lang=\"EN\"><title>" + title +
               "</title><synopsis>English</synopsis></locale><locale lang=\"FR\"><title>Traduction</title></locale>"
               "<date year=\"2014\"/><input players=\"4\"/></game>";
    }

    void entitiesAndBounds() {
        assert(decodeEntities("A &amp; B &quot;&lt;C&gt;&quot; &apos;") == "A & B \"<C>\" '");
        assert(decodeEntities("&#233; &#x2014; &#127918; &#x1F3AE;") == "é — 🎮 🎮");
        std::string bad = "&#; &#x; &#0; &#xD800; &#x110000; &#65535; &#1x; &bogus;";
        assert(decodeEntities(bad) == bad);
        assert(decodeEntities("A & B &amp; C") == "A & B & C");
        assert(tagAttribute("<game name=\"A &amp; B\">", "game", "name") == "A & B");
        assert(tagAttribute("<input otherplayers=\"2\"/>", "input", "players").empty());
        assert(tagAttribute("<input players=\"4/><next name=\"B\"/>", "input", "players").empty());
        auto broken = readGame("<game name=\"A\"><locale lang=\"EN\"><locale lang=\"FR\"><title>B</title></locale></game>", "<locale lang=\"EN\">");
        assert(broken.title.empty());
    }

    void namesAndSequels() {
        assert(namesFit("The Desert Race II", "Desert Race 2"));
        assert(namesFit("Desert Race 2", "Desert Race 2: Power of Two"));
        assert(namesFit("Sky Atlas powered by Example Labs", "Sky Atlas"));
        assert(namesFit("New World Other World", "New World: 20th Anniversary Edition"));
        assert(!namesFit("Desert Race 3", "Desert Race 2: Power of Two"));
        assert(!namesFit("Desert Race 2", "Desert Race 3: 20th Anniversary Edition"));
        assert(!namesFit("Desert Race 2", "Desert Race 3"));
        assert(!namesFit("Desert Race", "Desert Race 3"));
        assert(nameScore(matchWords("Desert Race IV"), matchWords("Desert Race 4")) == 1.0f);
        assert(nameScore(matchWords("Desert Race V"), matchWords("Desert Race IV")) == 0.0f);
        assert(nameScore(matchWords("Race Race 3"), matchWords("Desert Race 3")) < 0.75f);
        assert(nameScore(matchWords("Desert Race 3"), matchWords("World Series Desert Race 3")) >= 0.75f);
        assert(normalizeName("Theatre") != normalizeName("Atre"));
    }

    void codeAndNamePriority() {
        // Both installed games share a name. One has a real ID, the other
        // has a synthetic key from an inject with a duplicated product code.
        auto eu = record("ABCP01", "Fox &amp; Crow");
        auto us = record("ABCE01", "Fox &amp; Crow");
        auto jp = record("ABCJ01", "Fox &amp; Crow");
        for (const auto &xml : {eu + us + jp, jp + us + eu}) {
            Results out;
            parseDatabase(xml, {"ABCJ01", "T0005000000000000"}, "EN",
                          {{"ABCJ01", "Fox & Crow"}, {"T0005000000000000", "Fox & Crow"}}, out);
            assert(out.size() == 2);
            assert(out.at("ABCJ01").tdbId == "ABCJ01");
            assert(out.at("T0005000000000000").tdbId == "ABCE01");
            assert(out.at("ABCJ01").title == "Fox & Crow");
        }

        // A 4-character eShop ID can be the prefix of multiple installed codes.
        auto shortId = record("STAE", "Moon 2");
        auto exactId = record("STAE01", "Moon II");
        for (const auto &xml : {shortId + exactId, exactId + shortId}) {
            Results out;
            parseDatabase(xml, {"STAE01", "STAE02", "STAE03"}, "EN",
                          {{"STAE01", "Moon 2"}, {"STAE02", "Moon 2"}, {"STAE03", "Moon 3"}}, out);
            assert(out.size() == 2);
            assert(out.at("STAE01").tdbId == "STAE01");
            assert(out.at("STAE02").tdbId == "STAE");
            assert(out.at("STAE02").year == "2014");
            assert(out.at("STAE02").players == "4");
        }
    }

    void translationCannotReplaceRematchedGame() {
        auto xml = record("BASE01", "Space Race 3") + record("REAL01", "Space Race 2");
        Results english, french;
        parseDatabase(xml, {"BASE01"}, "EN", {{"BASE01", "Space Race 2"}}, english);
        parseDatabase(xml, {"BASE01"}, "FR", {{"BASE01", "Space Race 2"}}, french);
        auto &target = english.at("BASE01");
        assert(target.tdbId == "REAL01");
        applyTranslation(target, french.at("BASE01"));
        assert(target.title == "Space Race 2" && target.tdbId == "REAL01");
        target.tdbId = "wii/GAME01";
        applyTranslation(target, french.at("BASE01"));
        assert(target.title == "Space Race 2" && target.tdbId == "wii/GAME01");
        target.tdbId = "BASE01";
        applyTranslation(target, french.at("BASE01"));
        assert(target.title == "Traduction" && target.synopsis == "English");
    }

    void invalidRecords() {
        Results out;
        auto xml = record("../x", "Old Star") + record("", "Old Star") + record("T000", "Other Game") + record("LAST01", "Last Star");
        parseDatabase(xml, {"T0005000000000000", "LAST01"}, "EN", {{"T0005000000000000", "Old Star"}}, out);
        assert(out.size() == 1 && out.at("LAST01").title == "Last Star");
        out.clear();
        auto broken = "<game name=\"Broken\"><id>BADX01</id>" + record("GOOD01", "Good Star");
        parseDatabase(broken, {"BADX01", "GOOD01"}, "EN", {}, out);
        assert(out.size() == 1 && out.at("GOOD01").title == "Good Star");
    }
} // namespace

int main() {
    entitiesAndBounds();
    namesAndSequels();
    codeAndNamePriority();
    translationCannotReplaceRematchedGame();
    invalidRecords();
    std::cout << "GameTDB matching PASS\n";
}
