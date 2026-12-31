/****************************************************************************
 * Copyright (C) 2015 Dimok
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 ****************************************************************************/
#include "Application.h"
#include "game/Accounts.h"
#include "game/QuickSettings.h"
#include "game/Sounds.h"
#include "game/Theme.h"
#include "gui/WPadInput.h"
#include "menu/ProfileHandoff.h"
#include "resources/Resources.h"
#include "system/BootTrace.h"
#include "system/Controllers.h"
#include "system/MenuAudio.h"
#include "system/MenuMusic.h"
#include "system/RenderThread.h"
#include "system/StartupHealth.h"
#include "system/UsbTrace.h"
#include "utils/AsyncExecutor.h"
#include "utils/CustomFont.h"
#include "utils/logger.h"
#include <coreinit/core.h>
#include <coreinit/foreground.h>
#include <coreinit/time.h>
#include <coreinit/title.h>
#include <cstdlib>
#include <gui/FreeTypeGX.h>
#include <gui/GuiSound.h>
#include <gui/VPadController.h>
#include <gui/memory.h>
#include <gx2/event.h>
#include <proc_ui/procui.h>
#include <sys/stat.h>
#include <sysapp/launch.h>
#ifdef LAUNCHIINE_CEMU_STRESS
#include "../tests/CemuStress.h"
#endif

//! every screen is laid out in these units (see src/video/CVideo.cpp)
static constexpr int32_t LAYOUT_WIDTH  = 1280;
static constexpr int32_t LAYOUT_HEIGHT = 720;

Application::Application()
    : bgMusic(nullptr), video(nullptr), mainWindow(nullptr), fontSystem(nullptr) {
    startedAt = OSGetTime();
    //! Select the resource set before any image enters the shared texture cache.
    BootTrace::session().begin();
    StartupHealth::session().begin();
    if (StartupHealth::session().recovering()) {
        if (StartupHealth::session().manual()) {
            DEBUG_FUNCTION_LINE("Recovery mode from safe-mode.txt");
        } else {
            DEBUG_FUNCTION_LINE("Recovery mode after two incomplete starts");
        }
        BootTrace::session().mark("recovery");
        QuickSettings::useRecoveryDefaults();
    } else {
        BootTrace::session().mark("preferences");
        Theme::load();
        startupUser = ProfileHandoff::start();
    }

    //! wireless controllers: the Wii U Menu enables them itself, so we have to as well.
    //! WPADEnableURCC turns on the Wii U Pro Controller.
    KPADInit();
    WPADEnableURCC(1);
    WPADEnableWiiRemote(1);

    controller[0] = new VPadController(GuiTrigger::CHANNEL_1);
    controller[1] = new WPadInput(GuiTrigger::CHANNEL_2);
    controller[2] = new WPadInput(GuiTrigger::CHANNEL_3);
    controller[3] = new WPadInput(GuiTrigger::CHANNEL_4);
    controller[4] = new WPadInput(GuiTrigger::CHANNEL_5);

    // A muted start should never create a decoder or register an audio
    // callback. Each channel can still be enabled later from Quick menu.
    const auto &prefs = QuickSettings::get();
    DEBUG_FUNCTION_LINE("Menu layout: %s", prefs.layout == QuickSettings::Layout::Rows ? "rows" : prefs.layout == QuickSettings::Layout::Covers ? "covers"
                                                                                                                                                : "classic");
    audioPending = prefs.ultraFast && (prefs.music || prefs.effects);
    if (!prefs.music && !prefs.effects) {
        BootTrace::session().mark("audio-off");
        DEBUG_FUNCTION_LINE("Audio disabled at startup");
    } else if (!audioPending) {
        startMenuAudio();
    }

    BootTrace::session().mark("process-init");
    ProcUIInit(OSSavesDone_ReadyToRelease);
}

void Application::startMenuAudio() {
    BootTrace::session().mark("audio-setup");
    const auto &prefs = QuickSettings::get();
    if (prefs.music && !bgMusic) {
        loadMusic();
        if (bgMusic) bgMusic->Play();
    }
    if (prefs.effects) Sounds::init();
}

void Application::loadMusic() {
    if (!MenuAudio::start()) return;
    //! menu music: your own file on the SD card if there is one, otherwise the built-in loop
    const char *userMusic[] = {"fs:/vol/external01/wiiu/launchiine/music.ogg", "fs:/vol/external01/wiiu/launchiine/music.mp3", "fs:/vol/external01/wiiu/launchiine/music.wav"};
    for (auto *path : userMusic) {
        struct stat st {};
        if (stat(path, &st) == 0 && st.st_size > 0) {
            //! a big file froze the console with a continuous buzz (decoded while the
            //! GameTDB covers were downloaded): only up to MAX_MUSIC_SIZE
            constexpr off_t MAX_MUSIC_SIZE = 5 * 1024 * 1024;
            if (st.st_size > MAX_MUSIC_SIZE) {
                DEBUG_FUNCTION_LINE("Music: %s is %d bytes, more than %d, not played", path, (int) st.st_size, (int) MAX_MUSIC_SIZE);
                continue;
            }
            bgMusic = MenuMusic::custom(path);
            DEBUG_FUNCTION_LINE("Music: %s (%d bytes)", path, (int) st.st_size);
            break;
        }
    }
    if (bgMusic == nullptr) {
        bgMusic = MenuMusic::bundled(Resources::GetFile("bgMusic.ogg"), Resources::GetFileSize("bgMusic.ogg"));
        DEBUG_FUNCTION_LINE("Music: built-in bgMusic.ogg (%d bytes)", (int) Resources::GetFileSize("bgMusic.ogg"));
    }
    bgMusic->SetVolume(50);
}

Application::~Application() {
    DEBUG_FUNCTION_LINE("Destroy controller");

    for (auto &i : controller) {
        delete i;
    }

    DEBUG_FUNCTION_LINE("Stop sound handler");
    MenuAudio::shutdown([this] {
        delete bgMusic;
        Sounds::shutdown();
        Resources::Clear();
    });
    AsyncExecutor::abandonDeletes();

    ProcUIShutdown();
}

int32_t Application::exec() {
    if (!RenderThread::run([](int32_t, const char **context) -> int32_t {
            reinterpret_cast<Application *>(context)->executeThread();
            return 0;
        },
                           this)) {
        DEBUG_FUNCTION_LINE("Cannot start or join GX2 render thread");
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

bool Application::procUI(int64_t &acquiredAt) {
    bool executeProcess = false;

    switch (ProcUIProcessMessages(true)) {
        case PROCUI_STATUS_EXITING: {
            DEBUG_FUNCTION_LINE("PROCUI_STATUS_EXITING");
            exitApplication = true;
            break;
        }
        case PROCUI_STATUS_RELEASE_FOREGROUND: {
            DEBUG_FUNCTION_LINE("PROCUI_STATUS_RELEASE_FOREGROUND");
            if (video != nullptr) {
                // we can turn ofF the screen but we don't need to and it will display the last image
                video->tvEnable(true);
                video->drcEnable(true);

                //! Keep the font alive: every GuiText stores a pointer to the font it was created
                //! with, and the glyph textures live in MEM2, which is not released here.

                BootTrace::session().mark("foreground-release");
                resetControllers();
                DEBUG_FUNCTION_LINE("delete video");
                delete video;
                video = nullptr;
                if (mainWindow) mainWindow->releaseVideo();

                libgui_memoryRelease();
            }
            ProcUIDrawDoneRelease();
            break;
        }
        case PROCUI_STATUS_IN_FOREGROUND: {
            if (video == nullptr) {
                acquiredAt = OSGetTime();
                DEBUG_FUNCTION_LINE("PROCUI_STATUS_IN_FOREGROUND");
                DEBUG_FUNCTION_LINE("initialize memory");
                libgui_memoryInitialize();

                DEBUG_FUNCTION_LINE("Initialize video");
                //! TV at the console's output resolution (up to 1080p), layout in 1280x720 units
#ifdef LAUNCHIINE_CEMU_STRESS
                // Model a foreground return with dirty allocator storage.
                void *storage = ::operator new(sizeof(CVideo));
                std::memset(storage, 0xa5, sizeof(CVideo));
                video = new (storage) CVideo(-1, GX2_DRC_RENDER_MODE_SINGLE);
#else
                video = new CVideo(-1, GX2_DRC_RENDER_MODE_SINGLE);
#endif
                DEBUG_FUNCTION_LINE("Video size %i x %i", video->getTvWidth(), video->getTvHeight());

                //! setup default Font (only once, see PROCUI_STATUS_RELEASE_FOREGROUND)
                if (fontSystem == nullptr) {
                    DEBUG_FUNCTION_LINE("Initialize main font system");
                    uint32_t customFontSize = 0;
                    const auto face         = StartupHealth::session().recovering() ? Theme::Typeface::Classic : Theme::typeface();
                    if (face == Theme::Typeface::Automatic && CustomFont::load(&customFont, &customFontSize)) {
                        fontSystem = new FreeTypeGX(customFont, customFontSize, true);
                    } else {
                        const bool readable = face == Theme::Typeface::Atkinson && Resources::HasFile("atkinson.ttf") && Resources::HasFile("atkinson_OFL.txt");
                        const char *file    = readable ? "atkinson.ttf" : "font.ttf";
                        DEBUG_FUNCTION_LINE("Bundled typeface: %s", file);
                        fontSystem = new FreeTypeGX(Resources::GetFile(file), Resources::GetFileSize(file), true);
                    }
                    GuiText::setPresetFont(fontSystem);
                }

                if (mainWindow == nullptr) {
                    BootTrace::session().mark("window-init");
                    DEBUG_FUNCTION_LINE("Initialize main window");
                    mainWindow                  = new MainWindow(LAYOUT_WIDTH, LAYOUT_HEIGHT, startupUser);
                    mainWindow->setMusicEnabled = [this](bool enabled) {
                        if (bgMusic) {
                            bgMusic->SetVolume(enabled ? 50 : 0);
                        } else if (enabled) {
                            loadMusic();
                            if (bgMusic) bgMusic->Play();
                        }
                    };
                } else {
                    mainWindow->resumeVideo();
                    BootTrace::session().mark("foreground-restored");
                }
            }
            executeProcess = true;
            break;
        }
        case PROCUI_STATUS_IN_BACKGROUND:
        default:
            break;
    }

    return executeProcess;
}

void Application::resetControllers() {
    inputs.reset();
    for (size_t i = 1; i < InputFrame::CHANNELS; ++i) static_cast<WPadInput *>(controller[i])->resetInput();
    mainWindow->cancelInput();
}

void Application::readControllers() {
    inputs.begin();
    for (size_t i = 0; i < InputFrame::CHANNELS; ++i) {
        auto *pad       = controller[i];
        const bool read = pad->update(LAYOUT_WIDTH, LAYOUT_HEIGHT);
        if (i) mainWindow->observeWireless(*static_cast<WPadInput *>(pad));
        if (read) inputs.sample<GuiTrigger>(i, pad->data, pad->lastData.touched);
        else if (!i && inputs.missingGamePad(Controllers::gamePadDisconnected()))
            mainWindow->cancelInput();
    }
    if (inputs.systemInput()) return mainWindow->systemInput();
    for (size_t i = 0; i < InputFrame::CHANNELS; ++i) {
        if (mainWindow->isInputBlocked() || mainWindow->isKeyboardOpen()) break;
        if (inputs.take(i)) mainWindow->update(controller[i]);
    }
}

static void reportStartup(StartupHealth::Result result) {
    if (result == StartupHealth::Result::Cleared) {
        BootTrace::session().mark("startup-complete");
    } else if (result == StartupHealth::Result::CleanupFailed) {
        DEBUG_FUNCTION_LINE("Startup marker cleanup failed. Check the SD before the next boot.");
        BootTrace::session().mark("marker-cleanup-failed");
    }
}

void Application::executeThread() {
    DEBUG_FUNCTION_LINE("Entering main loop, cores=%u render_core=%u budget_us=%u", OSGetCoreCount(), OSGetCoreId(), FrameMetrics::BUDGET_US);
    UsbTrace usbTrace;
    uint32_t renderedFrames = 0;
    OSTime previousStart    = 0;
    bool reportedLibrary    = false;
    bool updatesPending     = true;
    bool reportedDetails = false, interactive = false;
    uint32_t stableFrames = 0, previousIcons = 0;
    size_t previousDeferred = 0;
    const bool fast         = QuickSettings::get().ultraFast;

    //! main GX2 loop (60 Hz cycle with max priority on core 1)
    while (!exitApplication) {
        int64_t restoreStart = 0;
        if (!procUI(restoreStart)) {
            previousStart = 0;
            continue;
        }

        OSTime frameStart = OSGetTime();
        if (previousStart) mainWindow->recordInterval(OSTicksToMicroseconds(frameStart - previousStart));
        previousStart                            = frameStart;
        [[maybe_unused]] const bool keyboardRead = mainWindow->isKeyboardOpen();
        mainWindow->process(video);
        OSTime processDone = OSGetTime();

#ifdef LAUNCHIINE_CEMU_STRESS
        static CemuStress workload;
        workload.step(*mainWindow);
#if defined(LAUNCHIINE_CEMU_LIFECYCLE) || defined(LAUNCHIINE_CEMU_LIBRARY)
        if (workload.finished()) exitApplication = true;
#endif
#else
        // KeyboardHelper may have consumed the closing edge in process().
        // Never issue a second VPADRead in that same frame.
        if (!keyboardRead && !mainWindow->isKeyboardOpen()) readControllers();
        else if (keyboardRead && !mainWindow->isKeyboardOpen())
            resetControllers();
#endif
        OSTime inputDone = OSGetTime();

        //! start rendering DRC
        video->prepareDrcRendering();
        mainWindow->drawDrc(video);
        video->drcDrawDone();
        OSTime drcDone = OSGetTime();

        //! start rendering TV
        video->prepareTvRendering();
        mainWindow->drawTv(video);
        OSTime tvDrawn = OSGetTime();
        video->tvDrawDone();

        //! enable screen after first frame render
        if (video->getFrameCount() == 0) {
            video->tvEnable(true);
            video->drcEnable(true);
            DEBUG_FUNCTION_LINE("Enabled TV and GamePad on first frame");
        }

        //! as last point update the effects as it can drop elements
        mainWindow->updateEffects();

        //! a frame has ~16 ms; log the ones that make the menu stutter and where the time went
        OSTime frameEnd = OSGetTime();
        if (!renderedFrames) {
            BootTrace::session().mark("first-frame");
            DEBUG_FUNCTION_LINE("Menu first frame at %lld ms", OSTicksToMilliseconds(frameEnd - startedAt));
        }
        if (restoreStart && renderedFrames) {
            DEBUG_FUNCTION_LINE("Menu first restored frame in %lld ms", OSTicksToMilliseconds(frameEnd - restoreStart));
        }
        if (!reportedLibrary && mainWindow->hasScannedLibrary()) {
            reportedLibrary = true;
            BootTrace::session().mark("library-scan");
            DEBUG_FUNCTION_LINE("Menu first successful scan observed at %lld ms", OSTicksToMilliseconds(frameEnd - startedAt));
        }
        if (reportedLibrary && updatesPending && !exitApplication) updatesPending = !mainWindow->startUpdatesWhenReady();
        if (!reportedDetails && mainWindow->readyTitles()) {
            reportedDetails = true;
            BootTrace::session().mark("library-details");
            DEBUG_FUNCTION_LINE("Menu first details batch at %lld ms, %u titles", OSTicksToMilliseconds(frameEnd - startedAt), (unsigned) mainWindow->readyTitles());
        }
        if (!interactive && mainWindow->gridInteractive()) {
            interactive = true;
            BootTrace::session().mark("grid-interactive");
            DEBUG_FUNCTION_LINE("Menu first interactive grid at %lld ms", OSTicksToMilliseconds(frameEnd - startedAt));
        }
        if (fast && reportedDetails) {
            const auto uploaded = mainWindow->uploadedIcons();
            const auto deferred = mainWindow->deferredIcons();
            if (uploaded != previousIcons || deferred != previousDeferred) {
                previousIcons    = uploaded;
                previousDeferred = deferred;
                stableFrames     = 0;
            } else if (stableFrames < 120 && (++stableFrames == 30 || stableFrames == 120)) {
                DEBUG_FUNCTION_LINE("Fast grid settled: %u textures, %u deferred", uploaded, (unsigned) deferred);
            }
        }
        if (mainWindow->recordFrame(OSTicksToMicroseconds(frameEnd - frameStart))) {
            DEBUG_FUNCTION_LINE("Slow frame: %lld ms (process %lld, input %lld, GamePad %lld, TV %lld, TV done %lld)", OSTicksToMilliseconds(frameEnd - frameStart),
                                OSTicksToMilliseconds(processDone - frameStart), OSTicksToMilliseconds(inputDone - processDone),
                                OSTicksToMilliseconds(drcDone - inputDone), OSTicksToMilliseconds(tvDrawn - drcDone), OSTicksToMilliseconds(frameEnd - tvDrawn));
        }

        video->waitForVSync();
        if (!renderedFrames && !exitApplication) mainWindow->firstFramePresented();
#ifdef LAUNCHIINE_CEMU_LIBRARY
        const auto waited = OSTicksToMilliseconds(OSGetTime() - frameEnd);
        if (waited >= 50) DEBUG_FUNCTION_LINE("Search VSync ms=%lld", waited);
#endif
        // Keep decoder startup off the critical path to the first usable
        // frame. Empty libraries and the account picker still get audio.
        if (audioPending && (interactive || renderedFrames >= 119) && mainWindow->canStartAudio()) {
            audioPending      = false;
            const auto before = OSGetTime();
            startMenuAudio();
            DEBUG_FUNCTION_LINE("Deferred audio startup took %lld ms", OSTicksToMilliseconds(OSGetTime() - before));
        }

        //! GUI objects removed during the last frames are deleted here, on this thread
        AsyncExecutor::processDeletes();

        //! heartbeat: tells a frozen render thread apart from a stuck loader in the logs
        if (++renderedFrames % 30 == 0) {
            // A blocking profile picker can render for minutes before the
            // first usable grid. Do not retire crash markers behind it.
            auto &startup = StartupHealth::session();
            if (startup.pending()) reportStartup(startup.observe(renderedFrames, mainWindow->acceptsGridInput(), reportedLibrary));
            MenuAudio::reportActivity();
            if (BootTrace::session().requestedForSession()) {
                usbTrace.observe(mainWindow->libraryStatus(), BootTrace::session());
                MenuMusic::report();
            }
            DEBUG_FUNCTION_LINE_VERBOSE("render thread alive, frame %u", renderedFrames);
        }
    }

    // A deliberate exit or fast handoff is also a completed startup.
    BootTrace::session().mark("exit-begin");
    if (renderedFrames) reportStartup(StartupHealth::session().healthy());
    if (bgMusic) {
        bgMusic->SetVolume(0);
    }

    // Wait for outstanding draws before freeing textures owned by the menu.
    if (video) GX2DrawDone();
    DEBUG_FUNCTION_LINE("delete mainWindow");
    delete mainWindow;
    mainWindow = nullptr;

    //! the queued icons, buttons and textures go away with the process
    AsyncExecutor::abandonDeletes();

    DEBUG_FUNCTION_LINE("delete fontSystem");
    delete fontSystem;
    fontSystem = nullptr;
    //! FreeType reads the font from this buffer as long as the font is in use
    free(customFont);
    customFont = nullptr;

    if (video) {
        delete video;
        video = nullptr;
        libgui_memoryRelease();
    }
    BootTrace::session().mark("render-stopped");
}
