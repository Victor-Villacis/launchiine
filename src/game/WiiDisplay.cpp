#include "WiiDisplay.h"
#include "fs/FSUtils.h"
#include "utils/logger.h"
#include <charconv>
#include <cinttypes>
#include <coreinit/dynload.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
#include <map>
#include <memory>
#include <nn/acp/title.h>
#include <string_view>
#include <sys/stat.h>

namespace {
    constexpr const char *SETTINGS_DIR      = "fs:/vol/external01/wiiu/launchiine";
    constexpr const char *CHOICES_FILE      = "fs:/vol/external01/wiiu/launchiine/wiidisplay.txt";
    constexpr uint32_t META_XML_BUFFER_SIZE = 0x4000;

    //! values of the compat library's screen type
    constexpr int32_t SCREEN_TV   = 1;
    constexpr int32_t SCREEN_DRC  = 2;
    constexpr int32_t SCREEN_BOTH = 3;

    //! nn_cmpt.rpl is loaded at runtime, so the build doesn't depend on the wut version
    struct Cmpt {
        int32_t (*setScreenType)(int32_t)     = nullptr;
        int32_t (*setDrcCtrlEnabled)(int32_t) = nullptr;
        int32_t (*checkScreenState)()         = nullptr;
    };

    bool loadCmpt(Cmpt &cmpt) {
        static OSDynLoad_Module module = nullptr;
        if (module == nullptr && OSDynLoad_Acquire("nn_cmpt.rpl", &module) != OS_DYNLOAD_OK) {
            DEBUG_FUNCTION_LINE("Failed to load nn_cmpt.rpl");
            module = nullptr;
            return false;
        }
        bool ok = OSDynLoad_FindExport(module, {} /* function export */, "CMPTAcctSetScreenType", (void **) &cmpt.setScreenType) == OS_DYNLOAD_OK &&
                  OSDynLoad_FindExport(module, {} /* function export */, "CMPTCheckScreenState", (void **) &cmpt.checkScreenState) == OS_DYNLOAD_OK;
        // Older libraries may expose only the standard screen functions.
        if (OSDynLoad_FindExport(module, {}, "CMPTAcctSetDrcCtrlEnabled", (void **) &cmpt.setDrcCtrlEnabled) != OS_DYNLOAD_OK) {
            cmpt.setDrcCtrlEnabled = nullptr;
        }
        if (!ok) {
            DEBUG_FUNCTION_LINE("nn_cmpt.rpl: missing exports");
        }
        return ok;
    }

    std::map<uint64_t, int32_t> loadChoices() {
        std::map<uint64_t, int32_t> choices;
        uint8_t *buffer = nullptr;
        uint32_t size   = 0;
        if (FSUtils::LoadFileToMem(CHOICES_FILE, &buffer, &size) <= 0 || buffer == nullptr) {
            return choices;
        }
        std::string text((const char *) buffer, size);
        free(buffer);
        size_t pos = 0;
        while (pos < text.size()) {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos) {
                end = text.size();
            }
            std::string line = text.substr(pos, end - pos);
            pos              = end + 1;
            uint64_t titleId = 0;
            int32_t option   = 0;
            if (sscanf(line.c_str(), "%" SCNx64 "=%" SCNd32, &titleId, &option) == 2 && option >= 0 && option <= 3) {
                choices[titleId] = option;
            }
        }
        return choices;
    }
} // namespace

namespace WiiDisplay {
    namespace {
        // Only the two hex fields used by Wii-mode injects are needed. Missing
        // optional fields in a complete menu are zero. Reject partial values.
        bool readFlag(std::string_view xml, const std::string &tag, uint32_t &value) {
            const auto open = "<" + tag;
            auto start      = xml.find(open);
            if (start == xml.npos) {
                return true;
            }
            start += open.size();
            if (start >= xml.size() || std::string_view(" \t\r\n>").find(xml[start]) == xml.npos) {
                return false;
            }
            auto content = xml.find('>', start);
            if (content == xml.npos) {
                return false;
            }
            auto end = xml.find("</" + tag + ">", ++content);
            if (end == xml.npos) {
                return false;
            }
            auto field = xml.substr(content, end - content);
            auto first = field.find_first_not_of(" \r\t\n");
            if (first == field.npos) {
                return false;
            }
            field = field.substr(first, field.find_last_not_of(" \r\t\n") - first + 1);
            if (field.substr(0, 2) == "0x" || field.substr(0, 2) == "0X") {
                field.remove_prefix(2);
            }
            auto parsed = std::from_chars(field.data(), field.data() + field.size(), value, 16);
            return parsed.ec == std::errc{} && parsed.ptr == field.data() + field.size();
        }

        using Metadata = std::unique_ptr<ACPMetaXml, decltype(&free)>;
        Metadata readMetadata(uint64_t id) {
            Metadata meta((ACPMetaXml *) memalign(0x40, META_XML_BUFFER_SIZE), free);
            if (meta) {
                memset(meta.get(), 0, META_XML_BUFFER_SIZE);
                if (ACPGetTitleMetaXml(id, meta.get()) < 0 || meta->title_id != id) {
                    meta.reset();
                }
            }
            return meta;
        }
    } // namespace

    Kind classify(uint64_t titleId, uint32_t appType, const char *titlePath) {
        if (appType == 0x8000002E) {
            return Kind::Wii;
        }
        // Prefer the exact MCP location. If that path is temporarily unreadable,
        // accept metadata from ACP only when it names the requested title.
        if (titlePath && titlePath[0]) {
            const auto path = std::string("fs:") + titlePath + "/meta/meta.xml";
            uint8_t *buffer = nullptr;
            uint32_t size   = 0;
            if (FSUtils::LoadFileToMem(path.c_str(), &buffer, &size) > 0 && buffer) {
                std::unique_ptr<uint8_t, decltype(&free)> owner(buffer, free);
                std::string_view xml((const char *) buffer, size);
                uint32_t flag2 = 0, flag6 = 0;
                const auto start = xml.find("<menu");
                const auto body  = xml.find('>', start);
                const auto end   = xml.find("</menu>");
                if (body < end && end != xml.npos && std::string_view(" \t\r\n>").find(xml[start + 5]) != xml.npos) {
                    auto fields = xml.substr(body + 1, end - body - 1);
                    if (readFlag(fields, "reserved_flag2", flag2) && readFlag(fields, "reserved_flag6", flag6)) {
                        return flag2 && flag6 ? Kind::Wii : Kind::Native;
                    }
                }
            }
        }
        auto meta = readMetadata(titleId);
        if (!meta) {
            DEBUG_FUNCTION_LINE("No reliable metadata for %016" PRIX64, titleId);
            return Kind::Unknown;
        }
        return meta->reserved_flag2 && meta->reserved_flag6 ? Kind::Wii : Kind::Native;
    }

    bool supportsGamePad(uint64_t titleId) {
        auto meta = readMetadata(titleId);
        return meta && (meta->drc_use & 0xFFFF) != 0;
    }

    std::vector<Option> optionsFor(bool gamePadSupported) {
        if (gamePadSupported) {
            return {Option::GamePadAsController, Option::TvOnly, Option::TvAndGamePad, Option::GamePadOnly};
        }
        return {Option::TvOnly, Option::TvAndGamePad, Option::GamePadOnly};
    }

    std::string label(Option option) {
        switch (option) {
            case Option::GamePadAsController:
                return "Use the GamePad as a controller";
            case Option::TvOnly:
                return "TV only";
            case Option::TvAndGamePad:
                return "TV and GamePad screen";
            case Option::GamePadOnly:
                return "GamePad screen only";
        }
        return "";
    }

    bool apply(Option option) {
        Cmpt cmpt;
        if (!loadCmpt(cmpt)) {
            return false;
        }
        int32_t screen = SCREEN_BOTH;
        switch (option) {
            case Option::GamePadAsController:
                screen = SCREEN_BOTH;
                break;
            case Option::TvOnly:
                screen = SCREEN_TV;
                break;
            case Option::TvAndGamePad:
                screen = SCREEN_BOTH;
                break;
            case Option::GamePadOnly:
                screen = SCREEN_DRC;
                break;
        }
        bool controller = option == Option::GamePadAsController;
        if (controller && !cmpt.setDrcCtrlEnabled) {
            return false;
        }
        int32_t drcResult = cmpt.setDrcCtrlEnabled ? cmpt.setDrcCtrlEnabled(controller ? 1 : 0) : 0;
        if (drcResult < 0) {
            return false;
        }
        int32_t screenResult = cmpt.setScreenType(screen);
        //! no TV connected (or not usable): fall back to the GamePad screen like the Wii U Menu
        int32_t state = cmpt.checkScreenState();
        if (state != 0) {
            DEBUG_FUNCTION_LINE("Screen state %d, falling back to the GamePad screen", state);
            screenResult = cmpt.setScreenType(SCREEN_DRC);
            state        = cmpt.checkScreenState();
        }
        DEBUG_FUNCTION_LINE("Wii display option %d: screen %d (%d), GamePad controller (%d)", (int32_t) option, screen, screenResult, drcResult);
        return screenResult == 0 && state == 0;
    }

    bool lastChoice(uint64_t titleId, Option &out) {
        auto choices = loadChoices();
        auto it      = choices.find(titleId);
        if (it == choices.end()) {
            return false;
        }
        out = (Option) it->second;
        return true;
    }

    void saveChoice(uint64_t titleId, Option option) {
        auto choices     = loadChoices();
        const auto saved = choices.find(titleId);
        if (saved != choices.end() && saved->second == (int32_t) option) return;
        choices[titleId] = (int32_t) option;
        std::string text;
        char line[48];
        for (auto &entry : choices) {
            snprintf(line, sizeof(line), "%016" PRIX64 "=%d\n", entry.first, (int) entry.second);
            text += line;
        }
        FSUtils::CreateSubfolder(SETTINGS_DIR);
        FSUtils::saveBufferToFile(CHOICES_FILE, (void *) text.data(), text.size());
    }
} // namespace WiiDisplay
