#include "EmulatorLibrary.h"
#include "PackageCheck.h"
#include "SearchTags.h"
#include "TitleId.h"
#include "gui/GamePicker.h"
#include "menu/SearchInput.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <map>
#include <set>
#include <string_view>
#include <sys/stat.h>
#include <utility>
#include <zlib.h>

namespace EmulatorLibrary {
    namespace {
        using View = std::string_view;

        // Exact names from the live Aroma list. RetroArch entries reflect
        // platforms with Wii U cores, not every system RetroArch can run.
        struct Platform {
            View id, label;
            std::array<View, 3> extensions;
            std::array<View, 6> apps;
        };

        constexpr Platform platforms[] = {
                {"nes", "NES", {"nes", "fds"}, {"RetroArch", "FCE Ultra GX", "FCEUGX"}},
                {"snes", "Super NES", {"sfc", "smc"}, {"RetroArch", "Snes9x GX", "Snes9xGX"}},
                {"gb", "Game Boy", {"gb"}, {"RetroArch", "VBA GX", "Visual Boy Advance GX", "mGBA", "Gambatte", "VBAGX"}},
                {"gbc", "Game Boy Color", {"gbc"}, {"RetroArch", "VBA GX", "Visual Boy Advance GX", "mGBA", "Gambatte", "VBAGX"}},
                {"gba", "Game Boy Advance", {"gba"}, {"RetroArch", "VBA GX", "Visual Boy Advance GX", "mGBA", "NooDS", "VBAGX"}},
                {"genesis", "Genesis / Mega Drive", {"md", "gen", "smd"}, {"RetroArch", "Genesis Plus GX"}},
                {"n64", "Nintendo 64", {"z64", "n64", "v64"}, {"Our64"}},
                {"nds", "Nintendo DS", {"nds"}, {"NooDS"}},
                {"pce", "PC Engine / TurboGrafx-16", {"pce"}, {"RetroArch"}},
                {"psx", "PlayStation", {"cue", "chd", "pbp"}, {"RetroArch", "WiiUStation", "PCSX-ReARMed"}},
                {"arcade", "Arcade", {"zip", "7z"}, {"RetroArch", "FinalBurn Neo", "FBNeo"}},
        };

        const Platform *lookup(View id) {
            for (const auto &p : platforms) {
                if (p.id == id) return &p;
            }
            return nullptr;
        }

        char lower(char c) {
            return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
        }

        bool same(View a, View b) {
            return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return lower(x) == lower(y); });
        }

        bool validText(View text) {
            while (!text.empty()) {
                const auto cp = SearchInput::nextCodePoint(text);
                if (cp < 0x20 || (cp >= 0x7f && cp < 0xa0) || cp == 0xfffd || cp == 0x2028 || cp == 0x2029) return false;
            }
            return true;
        }

        bool validPath(const Platform &platform, View path) {
            if (path.size() > 512 || !validText(path)) return false;
            for (;;) {
                const auto end  = path.find('/');
                const auto part = path.substr(0, end);
                if (!PackageCheck::validFolder(part) || part.front() == ' ') return false;
                if (end == path.npos) break;
                path.remove_prefix(end + 1);
            }
            const auto dot = path.rfind('.');
            if (!dot || dot == path.npos) return false;
            const auto ext = path.substr(dot + 1);
            for (auto allowed : platform.extensions) {
                if (!allowed.empty() && same(ext, allowed)) return true;
            }
            return false;
        }

        template<size_t N>
        bool split(View line, std::array<View, N> &out) {
            for (size_t i = 0; i + 1 < N; ++i) {
                const auto tab = line.find('\t');
                if (tab == line.npos) return false;
                out[i] = line.substr(0, tab);
                line.remove_prefix(tab + 1);
            }
            out.back() = line;
            return line.find('\t') == line.npos;
        }

        bool number(View value, uint32_t &out, int base = 10) {
            if (value.empty() || (base == 10 && value.front() == '0')) return false;
            const auto end    = value.data() + value.size();
            const auto result = std::from_chars(value.data(), end, out, base);
            return result.ec == std::errc{} && result.ptr == end;
        }

        bool hex(View value, size_t length) {
            return value.size() == length && value.find_first_not_of("0123456789ABCDEF") == value.npos;
        }

        bool readHeader(View &data, uint32_t &count) {
            const auto end = data.find('\n');
            std::array<View, 3> fields;
            uint32_t expected;
            if (end > 20 || !split(data.substr(0, end), fields) || fields[0] != "LUE1" ||
                !number(fields[1], count) || count > Index::MAX_ENTRIES ||
                !hex(fields[2], 8) || !number(fields[2], expected, 16)) return false;
            data.remove_prefix(end + 1);
            return expected == crc32(0, reinterpret_cast<const Bytef *>(data.data()), data.size());
        }

        bool readEntry(View line, Entry &entry) {
            std::array<View, 11> f;
            if (line.size() >= 2048 || !split(line, f)) return false;
            const auto *platform = lookup(f[1]);
            uint32_t bytes, value;
            if (!hex(f[0], 16) || f[0] == "0000000000000000" || !platform || !validPath(*platform, f[2]) || !number(f[10], bytes)) return false;
            auto field = [&](size_t i, size_t max) {
                auto text = f[i];
                return text.empty() || (text.size() <= max && text.front() != ' ' && text.back() != ' ' && validText(text));
            };
            if (f[3].empty() || !field(3, 255) || !field(4, 128) || !field(5, 128) || !field(8, 96) || !field(9, 96) ||
                (!f[6].empty() && (f[6].size() != 4 || !number(f[6], value))) ||
                (!f[7].empty() && (f[7].size() > 2 || !number(f[7], value))) ||
                (!f[9].empty() && !PackageCheck::validFolder(f[9]))) return false;
            entry = {std::string(f[0]), std::string(f[1]), std::string(f[2]), std::string(f[3]), std::string(f[4]),
                     std::string(f[5]), std::string(f[6]), std::string(f[7]), std::string(f[8]), std::string(f[9]), bytes};
            return true;
        }
    } // namespace

    Index::Terms Index::termsFor(const Entry &e) {
        const auto metadata = e.platform + " " + label(e.platform) + " " + e.genre + " " + e.publisher + " " + e.year + " " + e.collection + " " + e.path;
        return {GamePicker::normalizeForSearch(e.title), GamePicker::normalizeForSearch(metadata)};
    }

    bool Index::parse(std::string bytes) {
        View data(bytes);
        uint32_t count;
        if (bytes.size() > MAX_BYTES || !readHeader(data, count)) return false;
        Index next;
        // Keep contiguous validation tables. Two tree nodes per file and a
        // second copy of every folded path heavily fragmented the console heap.
        // Leave headroom for the first live binding without moving all rows.
        next.rows.reserve(count + 128);
        next.terms.reserve(count + 128);
        std::vector<const Entry *> order;
        order.reserve(count);
        while (!data.empty()) {
            const auto end = data.find('\n');
            if (end == data.npos || next.rows.size() == count) return false;
            auto &e = next.rows.emplace_back();
            if (!readEntry(data.substr(0, end), e)) return false;
            order.push_back(&e);
            next.terms.push_back(termsFor(e));
            data.remove_prefix(end + 1);
        }
        if (next.rows.size() != count) return false;
        std::sort(order.begin(), order.end(), [](auto a, auto b) { return a->key < b->key; });
        for (size_t i = 1; i < order.size(); ++i) {
            if (order[i - 1]->key == order[i]->key) return false;
        }
        std::sort(order.begin(), order.end(), [](auto a, auto b) {
            if (a->platform != b->platform) return a->platform < b->platform;
            return std::lexicographical_compare(a->path.begin(), a->path.end(), b->path.begin(), b->path.end(),
                                                [](char x, char y) { return lower(x) < lower(y); });
        });
        for (size_t i = 1; i < order.size(); ++i) {
            if (order[i - 1]->platform == order[i]->platform && same(order[i - 1]->path, order[i]->path)) return false;
        }
        *this = std::move(next);
        return true;
    }

    void Index::bindInstalled(std::vector<Entry> installed) {
        // Keep all disk rows, including a ROM whose key happens to match a
        // title ID. Never turn a file or a preferred app into a live title.
        size_t disk = rows.size();
        while (disk && rows[disk - 1].liveId) --disk;
        std::set<uint64_t> seen;
        std::vector<Terms> incoming;
        for (auto &e : installed) {
            if (!isCatalogTitleId(e.liveId) || !lookup(e.platform) || e.title.find_first_not_of(" \r\n\t") == std::string::npos ||
                !seen.insert(e.liveId).second) continue;
            for (auto &c : e.title) {
                if (c == '\r' || c == '\n' || c == '\t') c = ' ';
            }
            e.key = titleIdText(e.liveId);
            e.path.clear();
            e.preferred.clear();
            e.bytes               = 0;
            const size_t position = incoming.size();
            incoming.push_back(termsFor(e));
            if (&installed[position] != &e) installed[position] = std::move(e);
        }
        // Allocate before detaching the previous bindings.
        rows.reserve(disk + incoming.size());
        terms.reserve(disk + incoming.size());
        rows.resize(disk);
        terms.resize(disk);
        for (size_t i = 0; i < incoming.size(); ++i) {
            rows.push_back(std::move(installed[i]));
            terms.push_back(std::move(incoming[i]));
        }
    }

    std::vector<size_t> Index::search(const std::string &text, const std::string &platform, const std::string &collection) const {
        if (text.size() > 256 || (!platform.empty() && !lookup(platform))) return {};
        using Rank = GamePicker::Rank;
        GamePicker::Query query(text);
        std::array<std::vector<size_t>, static_cast<size_t>(Rank::None)> groups;
        std::vector<size_t> result;
        result.reserve(rows.size());
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto &e = rows[i];
            if ((!platform.empty() && platform != e.platform) || (!collection.empty() && collection != e.collection)) continue;
            if (query.text.empty()) {
                result.push_back(i);
                continue;
            }
            const auto &cache = terms[i];
            const auto tag    = View(cache.metadata).substr(0, e.platform.size() + 2);
            auto rank         = query.rank(cache.title, e.liveId, {}, tag);
            if (rank == Rank::None && query.tag.empty()) {
                if (same(text, e.key)) rank = Rank::Identity;
                else if (std::all_of(query.words.begin(), query.words.end(), [&](const auto &word) {
                             return cache.title.find(word) != std::string::npos || cache.metadata.find(word) != std::string::npos;
                         }))
                    rank = Rank::Metadata;
            }
            if (rank != Rank::None) groups[static_cast<size_t>(rank)].push_back(i);
        }
        for (const auto &group : groups) result.insert(result.end(), group.begin(), group.end());
        return result;
    }

    std::string label(const std::string &platform) {
        const auto *p = lookup(platform);
        return p ? std::string(p->label) : std::string{};
    }

    std::string virtualPlatform(const std::string &product) {
        constexpr View prefix = "vc virtual console ";
        auto hint             = SearchTags::platform(0x0005000000000000ULL, 0, product);
        if (hint.substr(0, prefix.size()) != prefix) return {};
        hint.remove_prefix(prefix.size());
        const auto code = hint.substr(0, hint.find(' '));
        if (code == "tg16") return "pce";
        return lookup(code) ? std::string(code) : std::string{};
    }

    std::string contentPath(const Entry &entry) {
        if (entry.liveId) return {};
        const auto *p = lookup(entry.platform);
        if (!p || !validPath(*p, entry.path)) return {};
        return "sd:/roms/" + entry.platform + "/" + entry.path;
    }

    bool available(const Entry &entry) {
        const auto path = contentPath(entry);
        if (path.empty() || !entry.bytes || entry.bytes > UINT32_MAX) return false;
        const auto native = "fs:/vol/external01/" + path.substr(4);
        struct stat st {};
#ifdef __WIIU__
        // FAT32 does not support symbolic links.
        if (stat(native.c_str(), &st)) return false;
#else
        // A disposable host fixture can have symlinks even in its ancestors.
        for (size_t slash = native.find('/'); slash != std::string::npos; slash = native.find('/', slash + 1)) {
            if (lstat(native.substr(0, slash).c_str(), &st) || !S_ISDIR(st.st_mode)) return false;
        }
        if (lstat(native.c_str(), &st)) return false;
#endif
        return S_ISREG(st.st_mode) && st.st_size > 0 && static_cast<uint64_t>(st.st_size) == entry.bytes;
    }

    std::vector<App> compatible(const std::string &platform, const std::vector<App> &live) {
        std::vector<App> result;
        const auto *p = lookup(platform);
        if (!p) return result;
        // Reject conflicting identities. Preserve input order and de-duplicate
        // duplicate records from overlapping scans.
        std::map<uint64_t, View> names;
        for (const auto &app : live) {
            if (!isHomebrewTitle(app.id)) continue;
            auto inserted = names.emplace(app.id, app.name);
            if (!inserted.second && !same(inserted.first->second, app.name)) inserted.first->second = {};
        }
        for (const auto &app : live) {
            auto it = names.find(app.id);
            if (it == names.end() || it->second.empty()) continue;
            for (auto candidate : p->apps) {
                if (same(app.name, candidate)) {
                    result.push_back(app);
                    break;
                }
            }
            names.erase(it);
        }
        return result;
    }
} // namespace EmulatorLibrary
