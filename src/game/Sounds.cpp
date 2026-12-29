#include "Sounds.h"
#include "QuickSettings.h"
#include "resources/Resources.h"
#include "system/MenuAudio.h"
#include "utils/logger.h"
#include <gui/GuiSound.h>
#include <gui/sounds/SoundHandler.hpp>
#include <string>
#include <sys/stat.h>

namespace {
    constexpr const char *NAMES[]  = {"select", "page", "open", "folder", "back", "launch", "menu", "error"};
    constexpr const char *USER_DIR = "fs:/vol/external01/wiiu/launchiine/sounds/";
    //! a sound effect is short; a big file would only eat memory (it is loaded completely)
    constexpr off_t MAX_USER_SIZE = 2 * 1024 * 1024;

    class Effect final : public GuiSound {
    public:
        using GuiSound::GuiSound;

        void playIfIdle() {
            // In libgui 20220109, Play calls Stop and waits for the mixer.
            // IsPlaying misses both a queued start and a pending stop.
            // Only this menu thread can start a stopped effect.
            auto *handler = SoundHandler::instance();
            auto *slot    = handler->getVoice(voice);
            if (!slot || !slot->getVoice() || slot->getState() != Voice::STATE_STOPPED || !handler->getDecoder(voice)) return;
            Play();
        }
    };

    // A single owner for user and built-in effects. Explicit lifetime is
    // required: a stalled mixer must keep both its handler and these objects.
    Effect *sounds[(int) Sounds::Id::Count] = {};
    bool loaded                             = false;
} // namespace

namespace Sounds {
    void init() {
        if (loaded) {
            return;
        }
        loaded = true;
        if (!MenuAudio::start()) return;
        int users = 0;
        for (int i = 0; i < (int) Id::Count; i++) {
            //! .mp3 / .ogg first: libgui plays a .wav only once (it doesn't rewind it right)
            for (const char *ext : {".mp3", ".ogg", ".wav"}) {
                std::string path = std::string(USER_DIR) + NAMES[i] + ext;
                struct stat st {};
                if (stat(path.c_str(), &st) != 0 || st.st_size <= 0) {
                    continue;
                }
                if (st.st_size > MAX_USER_SIZE) {
                    DEBUG_FUNCTION_LINE("Sound %s: %d bytes, too big (max %d), using the built-in one", path.c_str(), (int) st.st_size, (int) MAX_USER_SIZE);
                    break;
                }
                sounds[i] = new Effect(path.c_str());
                users++;
                break;
            }
            if (sounds[i] == nullptr) {
                std::string builtIn = std::string("sfx_") + NAMES[i] + ".mp3";
                const auto *bytes   = Resources::GetFile(builtIn.c_str());
                if (bytes) sounds[i] = new Effect(bytes, Resources::GetFileSize(builtIn.c_str()));
            }
        }
        DEBUG_FUNCTION_LINE("Sounds: %d of %d from the SD card", users, (int) Id::Count);
    }

    void shutdown() {
        for (auto &sound : sounds) {
            delete sound;
            sound = nullptr;
        }
        loaded = false;
    }

#ifdef LAUNCHIINE_CEMU_STRESS
    unsigned activeCount() {
        unsigned count = 0;
        for (auto *sound : sounds) count += sound != nullptr;
        return count;
    }
#endif

    void play(Id id) {
        if (id < Id::Select || id >= Id::Count) return;
        if (!QuickSettings::get().effects) return;
        if (!loaded) {
            init();
        }
        if (auto *sound = sounds[(int) id]) sound->playIfIdle();
    }
} // namespace Sounds
