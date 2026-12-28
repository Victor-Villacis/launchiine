#include "PlazaView.h"
#include "Dashboard.h"
#include "Gallery.h"
#include "GuiIconGrid.h"
#include "PlazaWorld.h"
#include "RawImage.h"
#include "ResidentLoader.h"
#include "game/Theme.h"
#include "menu/TitleCatalog.h"
#include "resources/Resources.h"
#include "utils/AsyncExecutor.h"
#include "utils/logger.h"
#include <gui/GuiImage.h>
#include <gui/GuiText.h>

namespace {
    struct Sprite {
        GuiImageData *data = nullptr;
        std::unique_ptr<GuiImage> image;
        bool imported = false;
        ~Sprite() {
            image.reset();
            if (imported) AsyncExecutor::pushForDelete(data);
            else
                Resources::RemoveImageData(data);
        }
        bool loadCustom(const uint8_t *bytes) {
            if (!bytes) return false;
            imported = true;
            data     = new GuiImageData(bytes, Plaza::ResidentPack::IMAGE_BYTES, GX2_TEX_CLAMP_MODE_MIRROR);
            if (!data->getTexture()) return false;
            image = std::make_unique<GuiImage>(data);
            return true;
        }
        bool load(const std::string &file) {
            data = Resources::GetImageData((file == "background" ? "background.png" : "plaza_" + file + ".png").c_str());
            if (!data || !data->getTexture()) return false;
            image = std::make_unique<GuiImage>(data);
            return true;
        }
        void draw(CVideo *v, float x, float y, float s = 1, float alpha = 1, float angle = 0, float sy = 1) {
            image->setPosition(x, y);
            image->setScaleX(s);
            image->setScaleY(s * sy);
            image->setAngle(angle);
            image->setAlpha(alpha);
            image->draw(v);
        }
    };
    // Keep one background and at most one detail. A successful replacement
    // retires the prior image through the normal deferred resource queue.
    struct Environment {
        using World = Plaza::World;
        std::unique_ptr<Sprite> floor, detail;
        World shown = World::Automatic, requested = World::Automatic;
        bool pending = false, notice = false;
        bool load(World next) {
            if (next == requested) return floor != nullptr;
            requested = next;
            notice    = false;
            if (shown == next) return true;
            try {
                auto candidate = std::make_unique<Sprite>();
                if (candidate->load(Plaza::scenery(next, Theme::isDark()))) {
                    floor = std::move(candidate);
                    detail.reset();
                    shown   = next;
                    pending = Plaza::decoration(next) != nullptr;
                    DEBUG_FUNCTION_LINE("Plaza world ready=%d", int(next));
                    return true;
                }
            } catch (const std::bad_alloc &) {}
            notice = true;
            DEBUG_FUNCTION_LINE("Plaza world unavailable=%d", int(next));
            return floor != nullptr;
        }
        void advance(World next) {
            if (requested != next) {
                load(next);
                return;
            }
            if (!pending) return;
            pending = false;
            try {
                auto candidate = std::make_unique<Sprite>();
                if (candidate->load(Plaza::decoration(shown))) {
                    detail = std::move(candidate);
                    DEBUG_FUNCTION_LINE("Plaza prop ready=%d", int(shown));
                }
            } catch (const std::bad_alloc &) {}
        }
        void draw(CVideo *v, unsigned tick) {
            floor->draw(v, 0, 0, 1280.f / floor->image->getWidth());
            if (detail) {
                const auto p = Plaza::placement(shown, tick);
                detail->draw(v, p.x, p.y, 1.f, 1.f, p.degrees);
            }
        }
    };

    struct Retire {
        void operator()(RawImage *image) const { AsyncExecutor::pushForDelete(image); }
    };
    void picture(CVideo *v, GuiElement *image, float x, float y, float width, float height, float alpha) {
        if (!image || image->getWidth() <= 0 || image->getHeight() <= 0) return;
        // The center is the same GPU texture the details view uses.
        const auto oldX = image->getOffsetX(), oldY = image->getOffsetY();
        const auto oldScale = image->getScaleX(), oldAlpha = image->getAlpha();
        image->setScale(std::min(width / image->getWidth(), height / image->getHeight()));
        image->setPosition(x, y);
        image->setAlpha(alpha);
        image->draw(v);
        image->setAlpha(oldAlpha);
        image->setPosition(oldX, oldY);
        image->setScale(oldScale);
    }
} // namespace

struct PlazaView::Art {
    Plaza::Mode mode = Plaza::Mode::Off;
    Plaza::Scene scene;
    Environment environment;
    Sprite caption, shadow, limb, frame, backdrop, outfit;
    std::unique_ptr<GuiImage> portrait;
    std::array<Sprite, Plaza::ResidentCast::SIZE> residents, heroes, custom;
    Plaza::ResidentCast cast;
    Plaza::ResidentLoader loader;
    Plaza::Residents reported = Plaza::Residents::Visitors;
    bool unavailable(Plaza::Residents choice) const {
        return cast.unavailable(choice) || (choice == Plaza::Residents::Custom && loader.status() == Plaza::PackStatus::Unavailable);
    }

    Plaza::World world() const {
        const auto &prefs     = QuickSettings::get();
        const bool customPack = prefs.residents == Plaza::Residents::Custom &&
                                loader.status() == Plaza::PackStatus::Ready && !cast.unavailable(prefs.residents);
        return Plaza::sceneFor(prefs.world, customPack, loader.get().world);
    }
    bool updateCast(Plaza::Residents choice) {
        using Kind = Plaza::Residents;
        if (choice == Kind::Custom) loader.poll();
        const auto &pack    = loader.get();
        bool upload         = false;
        const bool switched = cast.advance(choice, loader.status(), pack.count, [&](Kind kind, unsigned i) {
            upload = true;
            if (kind == Kind::Custom) return custom[i].loadCustom(pack.image(i));
            return heroes[i].load("hero" + std::to_string(i));
        });
        if (switched) DEBUG_FUNCTION_LINE("Plaza residents ready=%d still=%d", int(cast.current()), int(still()));
        if (pack.bytes && (cast.current() == Kind::Custom || cast.unavailable(Kind::Custom))) loader.releaseBytes();
        return upload;
    }
    bool still() const {
        const auto choice = QuickSettings::get().residents;
        // Avoid a flash of motion while reading or uploading a still cast.
        return choice == Plaza::Residents::Custom && !unavailable(choice) &&
               (loader.status() != Plaza::PackStatus::Ready || loader.get().still);
    }

    std::array<Sprite, 5> bubbles;
    GuiText heading{"", 36, glm::vec4(1.f)};
    // The plaza's back row reaches y=283 at the crest of its bob.
    // Keep the entire nameplate above it, including the round end caps.
    static constexpr float PLAZA_LABEL_Y = 312.f, GALLERY_LABEL_Y = 277.f;
    std::string label;
    Gallery::Window ids{};
    Gallery::Cache<RawImage, Retire> cache;
    GameDb::Cover thumbnail;
    std::array<std::unique_ptr<GuiImage>, 5> icons;
    std::array<GuiImageData *, 5> sources{};
    uint32_t uploads = UINT32_MAX, orderVersion = UINT32_MAX;
    unsigned loaded = 0;
    Plaza::Failures failed;
    unsigned parts() const { return portrait ? 17u : 15u; }

    explicit Art(GuiImageData *currentPortrait) {
        if (currentPortrait && currentPortrait->getTexture()) portrait = std::make_unique<GuiImage>(currentPortrait);
        heading.setMaxWidth(540, GuiText::DOTTED);
    }

    // Populate at most one embedded asset per frame. No hidden scans,
    // menu-thread network calls, or retries on allocation failure.
    bool prepare(Plaza::Mode requested) {
        if (requested != Plaza::Mode::Gallery && QuickSettings::get().residents == Plaza::Residents::Custom) loader.poll();
        if (requested != Plaza::Mode::Background && !caption.image) {
            return failed.prepare(failed.caption, [&] { return caption.load("caption"); });
        }
        if (requested == Plaza::Mode::Gallery) {
            return failed.prepare(failed.gallery, [&] { return backdrop.image || backdrop.load("background"); });
        }
        if (loaded < parts()) {
            return failed.prepare(failed.crowd, [&] { return loadPart(); });
        }
        if (Plaza::companion(requested)) failed.courtyard = !environment.load(world());
        return !failed.blocks(requested);
    }
    bool loadPart() {
        const unsigned i = loaded++;
        if (i < bubbles.size()) return bubbles[i].load("bubble" + std::to_string(i));
        if (i == 5) return shadow.load("shadow");
        if (i == 6) return frame.load("frame");
        if (i < 15) return residents[i - 7].load("visitor" + std::to_string(i - 7));
        if (i == 15) return limb.load("limb");
        return outfit.load("outfit");
    }

    void crowd(CVideo *v, bool grid, float opacity) {
        const auto count = grid ? Plaza::promenade.size() : Plaza::square.size();
        for (unsigned i = 0; i < count; ++i) {
            const auto &path  = grid ? Plaza::promenade[i] : Plaza::square[i];
            const auto p      = scene.sample(path, i);
            const float h     = p.y + p.scale * (41 + p.bounce);
            const auto walker = cast.at(i, p.color);
            auto &sprites     = walker.kind == Plaza::Residents::Custom ? custom : walker.kind == Plaza::Residents::Heroes ? heroes
                                                                                                                           : residents;
            sprites[walker.index].draw(v, p.x, h, p.scale, opacity, p.step * 4);
            if (i % 4 == 1 && p.speech > 0)
                bubbles[p.icon].draw(v, p.x + 9 * p.scale, h + 77 * p.scale, .85f * p.scale * p.speech, opacity * p.speech);
        }
        if (portrait) {
            const auto p = scene.sample(grid ? Plaza::margin : Plaza::featured, 0, true);
            float x = p.x, y = p.y, s = p.scale, h = y + s * (57 + p.bounce);
            shadow.draw(v, x, y, s, opacity);
            for (int side : {-1, 1}) {
                limb.draw(v, x + s * (side * 13 + side * 5 * p.step), y + s * (8 + 9 * std::max(0.f, side * p.step)), s, opacity, side * p.step * 14);
                limb.draw(v, x + side * 28 * s, h + s * (-25 + (side < 0 ? p.step * 5 : p.wave)), .75f * s, opacity, side * 30);
            }
            outfit.draw(v, x, h - 25 * s, s, opacity, p.step * 3);
            picture(v, portrait.get(), x, h + 17 * s, 68 * s, 68 * s, opacity);
            if (p.speech > 0) bubbles[p.icon].draw(v, x + 12 * s, h + s * (83 + 7 * p.speech), .82f * s * p.speech, opacity * p.speech);
        }
    }
};

PlazaView::PlazaView(GuiImageData *currentPortrait) : art(std::make_unique<Art>(currentPortrait)) {}
PlazaView::~PlazaView() = default;
bool PlazaView::unavailable(Plaza::Mode mode) const { return art->failed.blocks(mode); }
bool PlazaView::residentsUnavailable(Plaza::Residents choice) const { return art->unavailable(choice); }
const char *PlazaView::residentNotice(Plaza::Residents choice) {
    if (art->environment.notice && !gallery()) {
        art->environment.notice = false;
        return "Scene unavailable. Keeping the previous view.";
    }
    if (gallery() || (!behindGrid() && !onCompanion())) return nullptr;
    if (!art->unavailable(choice)) {
        art->reported = Plaza::Residents::Visitors;
        return nullptr;
    }
    if (art->reported == choice) return nullptr;
    art->reported = choice;
    DEBUG_FUNCTION_LINE("Plaza residents unavailable=%d, using visitors", int(choice));
    return choice == Plaza::Residents::Custom ? "Pack unavailable. Using visitors." : "Heroes unavailable. Using visitors.";
}
bool PlazaView::gallery() const { return art->mode == Plaza::Mode::Gallery; }
bool PlazaView::behindGrid() const { return Plaza::background(art->mode); }
bool PlazaView::onCompanion() const { return Plaza::companion(art->mode) || gallery(); }

void PlazaView::advance(Plaza::Mode mode, bool motion, bool paused, uint64_t id, int slot, const TitleCatalog &catalog, GuiIconGrid &grid, uint32_t uploads) {
    auto &a = *art;
    if (mode != a.mode) {
        if (gallery()) a.cache.clear();
        a.mode = Plaza::Mode::Off;
        if (a.failed.courtyard && Plaza::companion(mode)) {
            if (QuickSettings::get().residents == Plaza::Residents::Custom) a.loader.poll();
            if (a.environment.requested != a.world()) a.failed.courtyard = false;
        }
        if (mode == a.mode || unavailable(mode)) return;
        if (!a.prepare(mode)) {
            DEBUG_FUNCTION_LINE("Optional plaza artwork unavailable, keeping standard views");
            return;
        }
        if (mode == Plaza::Mode::Gallery && !a.backdrop.image) return;
        if (mode != Plaza::Mode::Gallery && (a.loaded < a.parts() || (Plaza::companion(mode) && !a.environment.floor))) return;
        a.mode = mode;
        a.heading.setPosition(0, gallery() ? Art::GALLERY_LABEL_Y : Art::PLAZA_LABEL_Y);
        DEBUG_FUNCTION_LINE("View ready mode=%d motion=%u portrait=%u", int(mode), unsigned(motion), unsigned(bool(a.portrait)));
    } else if (mode != Plaza::Mode::Off && !gallery()) {
        const bool uploaded = a.updateCast(QuickSettings::get().residents);
        if (!uploaded && Plaza::companion(mode)) a.environment.advance(a.world());
    }
    if (mode == Plaza::Mode::Off) return;
    a.scene.advance(id, motion && (gallery() || !a.still()), paused);
    if (!onCompanion()) return;
    Gallery::Window ids{};
    ids    = gallery() ? Gallery::window(catalog.displayOrder(), slot, id) : Plaza::exhibits(catalog.displayOrder(), slot, id);
    ids[2] = id;
    if (a.ids != ids || a.uploads != uploads || a.orderVersion != grid.getDisplayOrderVersion()) {
        a.uploads      = uploads;
        a.orderVersion = grid.getDisplayOrderVersion();
        for (unsigned i = 0; i < ids.size(); ++i) {
            auto *source = ids[i] ? grid.displayIcon(ids[i]) : nullptr;
            if (source == a.sources[i]) continue;
            a.sources[i] = source;
            a.icons[i].reset();
            if (source && source->getTexture()) a.icons[i] = std::make_unique<GuiImage>(source);
        }
        a.ids = ids;
    }
    if (gallery() && !paused) a.cache.refresh(ids, catalog, [&](const GameDb::Cover &c) -> RawImage * {
        if (!Dashboard::thumbnail(c, a.thumbnail)) return nullptr;
        auto img = std::make_unique<RawImage>(a.thumbnail.width, a.thumbnail.height, a.thumbnail.pixels.data());
        return img->isValid() ? img.release() : nullptr;
    });
}

void PlazaView::drawBackground(CVideo *v) {
    art->crowd(v, true, .80f);
}

void PlazaView::drawCompanion(CVideo *v, RawImage *cover, const std::string &name) {
    auto &a      = *art;
    float offset = 0;
    if (!gallery()) {
        a.environment.draw(v, a.scene.ticks());
        const auto lift = a.scene.lift();
        for (unsigned i : {1, 3, 0, 4, 2}) {
            auto *tile = a.icons[i].get();
            if (!tile && (i != 2 || !cover)) continue;
            const auto &pos = Plaza::tiles[i];
            const float y   = pos.y + lift * (i % 2 ? -.65f : 1.f);
            a.shadow.draw(v, pos.x, pos.y - .92f * pos.size, pos.size / 76.f, .64f);
            a.frame.draw(v, pos.x, y, pos.size / 128.f);
            picture(v, tile ? static_cast<GuiElement *>(tile) : cover, pos.x, y, pos.size, pos.size, 1);
        }
        a.crowd(v, false, 1);
    } else {
        a.backdrop.draw(v, 0, 0, 1280.f / a.backdrop.image->getWidth());
        // Balance the actual group at either end without wrapping to a
        // different page or fetching remote covers.
        const auto span = [](bool near, bool far) { return far ? 430.f : (near ? 240.f : 0.f); };
        offset          = .5f * (span(a.ids[1], a.ids[0]) - span(a.ids[3], a.ids[4]));
        for (unsigned i : {0, 4, 1, 3}) {
            if (!a.ids[i]) continue;
            GuiElement *img = a.cache.cover(a.ids[i]);
            if (!img) img = a.icons[i].get();
            const bool inner = i == 1 || i == 3;
            picture(v, img, offset + (i < 2 ? -1 : 1) * (inner ? 306.f : 518.f), inner ? -32 : -57, inner ? 206 : 153, inner ? 293 : 216, inner ? .92f : .60f);
        }
    }
    GuiElement *center = cover;
    if (!center) center = a.icons[2].get();
    if (gallery()) picture(v, center, offset, -25, 345, 465, 1);
    if (!name.empty()) {
        if (a.label != name) {
            a.label      = name;
            auto display = name;
            for (char &c : display)
                if (c == '\r' || c == '\n') c = ' ';
            a.heading.setText(display.c_str());
        }
        if (gallery()) a.caption.draw(v, 0, Art::GALLERY_LABEL_Y);
        else
            a.caption.draw(v, 0, Art::PLAZA_LABEL_Y, .90f, 1, 0, .78f);
        a.heading.draw(v);
    }
}
