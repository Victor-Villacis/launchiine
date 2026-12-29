#include "Sounds.h"
#include "QuickSettings.h"
#include "resources/Resources.h"
#include "system/MenuAudio.h"
#include "utils/logger.h"
#include <coreinit/time.h>
#include <gui/GuiSound.h>
#include <string>
#include <sys/stat.h>

namespace {
    constexpr const char *NAMES[]  = {"select", "page", "open", "folder", "back", "launch", "menu", "error"};
    constexpr const char *USER_DIR = "fs:/vol/external01/wiiu/launchiine/sounds/";
    //! a sound effect is short; a big file would only eat memory (it is loaded completely)
    constexpr off_t MAX_USER_SIZE = 2 * 1024 * 1024;

    // A single owner for user and built-in effects. Explicit lifetime is
    // required: a stalled mixer must keep both its handler and these objects.
    GuiSound *sounds[(int) Sounds::Id::Count] = {};
    bool loaded                               = false;
    // The menu thread owns these timestamps. A queued AX voice can take
    // a frame to become visible to GuiSound::IsPlaying().
    OSTime lastPlay[(int) Sounds::Id::Count] = {};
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
                sounds[i] = new GuiSound(path.c_str());
                users++;
                break;
            }
            if (sounds[i] == nullptr) {
                std::string builtIn = std::string("sfx_") + NAMES[i] + ".mp3";
                const auto *bytes   = Resources::GetFile(builtIn.c_str());
                if (bytes) sounds[i] = new GuiSound(bytes, Resources::GetFileSize(builtIn.c_str()));
            }
        }
        DEBUG_FUNCTION_LINE("Sounds: %d of %d from the SD card", users, (int) Id::Count);
    }

    void shutdown() {
        for (auto &sound : sounds) {
            delete sound;
            sound = nullptr;
        }
        for (auto &time : lastPlay) time = 0;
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
        GuiSound *sound = sounds[(int) id];
        if (!sound) return;
        // libgui 20220109 Play calls Stop, which waits for the mixer.
        // Two panels can be created on one frame during a user check.
        // Let an active cue finish without restarting its decoder.
        auto &last     = lastPlay[(int) id];
        const auto now = OSGetTime();
        if ((last && now >= last && now - last < static_cast<OSTime>(OSMillisecondsToTicks(32))) || sound->IsPlaying()) return;
        sound->Play();
        last = OSGetTime();
    }
} // namespace Sounds
