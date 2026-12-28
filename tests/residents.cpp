#include "gui/ResidentPack.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace Plaza;
using Bytes = std::vector<uint8_t>;
static Bytes file;
static std::atomic<unsigned> reads{0};
static std::atomic<bool> blocked{false};

struct FSUtils {
    static int32_t LoadFileToMem(const char *path, uint8_t **output, uint32_t *size, uint32_t limit) {
        assert(std::strcmp(path, "fs:/vol/external01/wiiu/launchiine/residents.lpr") == 0);
        assert(limit == 196768);
        ++reads;
        while (blocked) std::this_thread::yield();
        if (file.empty() || file.size() > limit) return -1;
        *size   = file.size();
        *output = static_cast<uint8_t *>(std::malloc(file.size()));
        assert(*output);
        std::memcpy(*output, file.data(), file.size());
        return *size;
    }
};

#include "gui/ResidentLoader.h"

static void put(uint8_t *p, uint32_t n) {
    for (int i = 3; i >= 0; --i) {
        p[i] = n & 255;
        n >>= 8;
    }
}

static void finish(Bytes &v) {
    put(v.data() + 8, crc32(0, v.data() + 12, v.size() - 12));
}

static Bytes example(unsigned count) {
    Bytes v(12 + count * ResidentPack::IMAGE_BYTES);
    std::memcpy(v.data(), "LPR1", 4);
    put(v.data() + 4, count);
    for (unsigned i = 0; i < count; ++i) {
        auto *p = v.data() + 12 + i * ResidentPack::IMAGE_BYTES;
        p[2]    = 2;
        p[12]   = 64;
        p[14]   = 96;
        p[16]   = 32;
        p[17]   = 40;
        p[18]   = 42 + i;
        p[21]   = 255;
    }
    finish(v);
    return v;
}

static Bytes sceneExample(unsigned count, uint8_t world, uint8_t still) {
    auto v = example(count);
    v[3]   = '2';
    v.insert(v.begin() + 12, {world, still, 0, 0});
    finish(v);
    return v;
}

// Build LPR3 independently from a raw LPR2 fixture. Only sprite bytes are compressed.
static Bytes compact(const Bytes &raw, int level = Z_DEFAULT_COMPRESSION) {
    assert(raw.size() >= 16 && raw[3] == '2');
    auto length = compressBound(raw.size() - 16);
    Bytes encoded(16 + length);
    std::memcpy(encoded.data(), raw.data(), 16);
    encoded[3]       = '3';
    const int result = compress2(encoded.data() + 16, &length, raw.data() + 16, raw.size() - 16, level);
    assert(result == Z_OK);
    encoded.resize(16 + length);
    return encoded;
}

static ResidentPack takeCopy(const Bytes &v) {
    auto *p = static_cast<uint8_t *>(std::malloc(v.size()));
    assert(p);
    std::memcpy(p, v.data(), v.size());
    return ResidentPack::take(p, v.size());
}

static void sceneValidation() {
    for (unsigned n = 0; n <= 9; ++n) {
        const auto legacy = example(n);
        auto classic      = takeCopy(legacy);
        assert(!classic.world && !classic.still);
        for (uint8_t world = 0; world < 4; ++world) {
            for (uint8_t still = 0; still < 2; ++still) {
                const auto raw   = sceneExample(n, world, still);
                auto pack        = takeCopy(raw);
                const auto small = takeCopy(compact(raw));
                if (!n || n > 8) {
                    assert(!pack.count && !pack.world && !pack.still && !pack.bytes);
                    assert(!small.count && !small.world && !small.still && !small.bytes);
                    continue;
                }
                assert(pack.count == n && pack.world == world && pack.still == bool(still));
                assert(small.count == n && small.world == world && small.still == bool(still));
                assert(!std::memcmp(small.bytes.get(), raw.data(), raw.size()) && !small.image(n));
                for (unsigned i = 0; i < n; ++i) {
                    assert(!std::memcmp(pack.image(i), classic.image(i), ResidentPack::IMAGE_BYTES));
                }
                assert(!pack.image(n));
            }
        }
    }
    const auto full = sceneExample(8, 3, 1);
    assert(full.size() == ResidentPack::LIMIT);
    for (size_t i = 0; i < full.size(); ++i) assert(!ResidentPack::validate(full.data(), i));

    auto bytes = sceneExample(1, 1, 1);
    // Valid world/flag changes must still invalidate the CRC.
    for (auto i : {8u, 12u, 13u, 34u}) {
        bytes[i] ^= 1;
        assert(!ResidentPack::validate(bytes.data(), bytes.size()));
        bytes[i] ^= 1;
    }
    const auto reject = [](Bytes v) {
        finish(v);
        const auto pack = takeCopy(v);
        assert(!pack.count && !pack.bytes && !pack.world && !pack.still);
    };
    for (auto i : {0u, 3u, 4u, 7u, 12u, 13u, 14u, 15u, 16u, 28u}) {
        const auto saved = bytes[i];
        bytes[i]         = 0xff;
        reject(bytes);
        bytes[i] = saved;
    }
    auto changed = bytes;
    changed[12]  = 4;
    reject(changed);
    changed     = bytes;
    changed[13] = 2;
    reject(changed);
    changed     = bytes;
    changed[37] = 0; // Sole visible pixel.
    reject(changed);
    changed    = bytes;
    changed[3] = '1';
    reject(changed);
    changed    = example(1);
    changed[3] = '2';
    reject(changed);
    bytes.push_back(0);
    reject(bytes);
}

static void compactValidation() {
    const auto raw  = sceneExample(1, 2, 1);
    const auto good = compact(raw);
    assert(ResidentPack::validate(good.data(), good.size()) == 1);
    for (size_t i = 0; i < good.size(); ++i) assert(!ResidentPack::validate(good.data(), i));
    const auto reject = [](const Bytes &v) {
        const auto pack = takeCopy(v);
        assert(!pack.bytes && !pack.count && !pack.image(0) && !pack.world && !pack.still);
    };
    // Scene flags, image layout and visible pixels stay mandatory with a matching CRC.
    for (auto index : {12u, 13u, 14u, 15u, 18u, 28u, 37u}) {
        auto invalid   = raw;
        invalid[index] = index == 37 ? 0 : 0xff;
        finish(invalid);
        reject(compact(invalid));
    }
    const size_t corrupt[] = {3, 4, 7, 8, 12, 13, 16, good.size() - 1};
    for (auto i : corrupt) {
        auto bad = good;
        bad[i] ^= 1;
        reject(bad);
    }
    reject(compact(raw, Z_NO_COMPRESSION)); // Expansion relative to this count, below the global file limit.
    auto trailing = good;
    trailing.push_back(0);
    reject(trailing);
    auto joined = good;
    joined.insert(joined.end(), good.begin() + 16, good.end());
    reject(joined);

    // The CRC covers the exact original bytes. Reject valid streams with an
    // additional byte or a missing transparent byte, even at maximum capacity.
    for (auto count : {1u, 8u}) {
        auto invalid = sceneExample(count, 3, 0);
        invalid.push_back(0);
        reject(compact(invalid));
        invalid.resize(invalid.size() - 2);
        reject(compact(invalid));
    }
    auto tooMany = sceneExample(8, 2, 1);
    put(tooMany.data() + 4, 1);
    reject(compact(tooMany));
}

static void validation() {
    assert(!ResidentPack::validate(nullptr, 12));
    for (unsigned n = 0; n <= 9; ++n) {
        const auto bytes = example(n);
        assert(ResidentPack::validate(bytes.data(), bytes.size()) == (n <= 8 ? n : 0));
    }
    auto bytes = example(8);
    for (size_t i = 0; i < bytes.size(); i++) assert(!ResidentPack::validate(bytes.data(), i));
    for (auto i : {0u, 4u, 7u, 8u, 11u, 12u, 30u, 196763u}) {
        bytes[i] ^= 0xff;
        assert(!ResidentPack::validate(bytes.data(), bytes.size()));
        bytes[i] ^= 0xff;
    }
    const auto last = bytes.size() - ResidentPack::IMAGE_BYTES;
    for (unsigned i = 0; i < 18; ++i) {
        bytes[last + i] ^= 1;
        finish(bytes);
        assert(!ResidentPack::validate(bytes.data(), bytes.size()));
        bytes[last + i] ^= 1;
    }
    bytes[last + 21] = 0;
    finish(bytes);
    assert(!ResidentPack::validate(bytes.data(), bytes.size()));
}

static Bytes readPack(const std::string &path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) std::cerr << "Cannot open " << path << '\n';
    assert(f);
    return Bytes(std::istreambuf_iterator<char>(f), {});
}

static void studioPacks() {
    std::set<Bytes> images;
    for (const auto *theme : {"town", "animals", "kingdom", "festival", "woodland", "arcade"}) {
        auto bytes      = readPack(std::string("../extras/plaza/packs/") + theme + "/residents.lpr");
        const auto pack = takeCopy(bytes);
        assert(pack.count == 8);
        for (unsigned i = 0; i < pack.count; ++i) {
            const auto *it = pack.image(i);
            assert(images.emplace(it, it + ResidentPack::IMAGE_BYTES).second);
        }
        auto raw = sceneExample(8, 1, 0);
        for (unsigned i = 0; i < 8; ++i) {
            std::memcpy(raw.data() + 16 + i * ResidentPack::IMAGE_BYTES, pack.image(i), ResidentPack::IMAGE_BYTES);
        }
        finish(raw);
        const auto encoded = compact(raw);
        const auto decoded = takeCopy(encoded);
        assert(encoded.size() < raw.size() && decoded.count == 8);
        assert(!std::memcmp(decoded.bytes.get(), raw.data(), raw.size()));
        bytes.back() ^= 1;
        assert(!ResidentPack::validate(bytes.data(), bytes.size()));
    }
}

static void loadOnce(Bytes input, unsigned n, unsigned world = 0, bool still = false) {
    file                  = std::move(input);
    const unsigned before = reads;
    ResidentLoader loader;
    assert(loader.status() == PackStatus::Unused && !loader.get().image(0));
    blocked = true;
    loader.poll();
    assert(loader.status() == PackStatus::Loading);
    for (int i = 0; i < 50; i++) loader.poll();
    blocked        = false;
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (loader.status() == PackStatus::Loading && std::chrono::steady_clock::now() < end) {
        loader.poll();
        std::this_thread::yield();
    }
    if (n) {
        assert(loader.status() == PackStatus::Ready && loader.get().count == n);
        for (unsigned i = 0; i < n; ++i) assert(loader.get().image(i)[18] == 42 + i);
        assert(!loader.get().image(n));
        loader.releaseBytes();
        assert(!loader.get().image(0) && loader.get().count == n);
        assert(loader.get().world == world && loader.get().still == still);
    } else
        assert(loader.status() == PackStatus::Unavailable);
    for (int i = 0; i < 600; ++i) loader.poll();
    assert(reads == before + 1);
}

static void loader() {
    loadOnce({}, 0);
    loadOnce(example(1), 1);
    loadOnce(example(3), 3);
    loadOnce(sceneExample(8, 3, 1), 8, 3, true);
    loadOnce(compact(sceneExample(8, 2, 1)), 8, 2, true);
    loadOnce(example(9), 0);
    auto truncated = compact(sceneExample(1, 1, 0));
    truncated.pop_back();
    loadOnce(std::move(truncated), 0);
    file              = compact(sceneExample(8, 1, 0));
    const auto before = reads.load();
    {
        ResidentLoader closing;
        closing.poll();
    }
    assert(reads == before + 1);
}

static void switcher() {
    using R = Residents;
    using P = PackStatus;
    for (unsigned count = 1; count <= 8; ++count) {
        unsigned heroes = 0, custom = 0;
        ResidentCast cast;
        auto upload = [&](R bank, unsigned i) {
            auto &n = bank == R::Heroes ? heroes : custom;
            assert(i == n && i < 8);
            ++n;
            return true;
        };
        for (unsigned i = 0; i < 8; ++i) {
            assert(cast.advance(R::Mixed, P::Unused, 0, upload) == (i == 7));
            assert(heroes == i + 1 && !custom);
            assert(cast.current() == (i < 7 ? R::Visitors : R::Mixed));
        }
        for (unsigned i = 0; i < 16; ++i) {
            auto resident = cast.at(i, 0);
            assert(resident.kind == (i % 2 ? R::Heroes : R::Visitors) && resident.index == i / 2);
        }
        assert(cast.advance(R::Heroes, P::Unused, 0, upload));
        assert(!cast.advance(R::Custom, P::Loading, 0, upload));
        for (unsigned i = 0; i < count; ++i) {
            cast.advance(R::Custom, P::Ready, count, upload);
            assert(cast.current() == (i + 1 == count ? R::Custom : R::Heroes));
        }
        for (unsigned i = 0; i < 600; ++i) {
            assert(!cast.advance(R::Custom, P::Ready, count, upload));
            assert(cast.at(i, 7).index == i % count);
        }
        for (auto kind : {R::Visitors, R::Custom, R::Heroes, R::Mixed, R::Custom}) {
            assert(cast.advance(kind, P::Ready, count, upload));
            assert(cast.current() == kind);
        }
        assert(heroes == 8 && custom == count);
        cast.advance(R::Custom, P::Unavailable, 0, upload);
        assert(cast.current() == R::Visitors);
    }
    for (auto kind : {R::Heroes, R::Mixed, R::Custom}) {
        for (unsigned fail = 0; fail < 8; ++fail) {
            ResidentCast cast;
            unsigned calls = 0;
            for (int i = 0; i < 600; ++i) {
                cast.advance(kind, P::Ready, 8, [&](R, unsigned k) {
                    ++calls;
                    if (k == fail && (k % 2)) throw std::bad_alloc();
                    return k != fail;
                });
                assert(cast.current() == R::Visitors);
            }
            assert(calls == fail + 1 && cast.unavailable(kind));
        }
    }
}

int main(int argc, char **argv) {
    validation();
    sceneValidation();
    compactValidation();
    studioPacks();
    loader();
    switcher();
    for (int i = 1; i < argc; ++i) {
        const auto v    = readPack(argv[i]);
        const auto pack = takeCopy(v);
        assert(pack.count && pack.image(pack.count - 1));
    }
    std::cout << "Residents PASS (LPR1, LPR2, LPR3, six Studio packs, bounds, async ownership, 600 idle frames, fallback, allocation failures and cast changes)\n";
}
