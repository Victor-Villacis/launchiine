#pragma once

#include "Controllers.h"
#include <cstring>

// Mapping ABI from GaryOderNichts/Bloopair v1.1.0, libbloopair/include/
// bloopair/controllers/{common,*_controller}.h. Values are indexes, not masks.
namespace Controllers {
    enum class Model : uint8_t {
        DualSense = 0x10,
        DS3,
        DS4,
        Switch = 0x20,
        JoyLeft,
        JoyRight,
        JoyPair,
        SwitchPro,
        N64,
        XboxOne = 0x30,
        XboxSeries,
        Joy2Left = 0x40,
        Joy2Right,
        Joy2Pair,
        Switch2Pro,
        GameCube,
        Stadia = 0x50
    };

    namespace Detail {
        // Buttons in logical Wii U order. Physical codes index the source
        // controller's report, with the default mapping used as a fallback.
        struct Profile {
            const char *name;
            Labels labels;
            std::array<uint8_t, NINTENDO.size()> codes;
        };
        constexpr Labels PS5{"Circle", "Cross", "Triangle", "Square", "L2", "R2", "Options", "L1", "R1", "Create"};
        constexpr Labels PS4{"Circle", "Cross", "Triangle", "Square", "L2", "R2", "Options", "L1", "R1", "Share"};
        constexpr Labels PS3{"Circle", "Cross", "Triangle", "Square", "L2", "R2", "Start", "L1", "R1", "Select"};
        constexpr Labels XBOX{"B", "A", "Y", "X", "LT", "RT", "Menu", "LB", "RB", "View"};
        constexpr std::array<uint8_t, NINTENDO.size()> TARGET{4, 6, 3, 5, 7, 2, 10, 13, 9, 12};

        inline Profile profile(Model model) {
            switch (model) {
                case Model::DualSense:
                    return {"DualSense", PS5, {1, 2, 0, 3, 13, 12, 10, 15, 14, 11}};
                case Model::DS3:
                    return {"DualShock 3", PS3, {10, 9, 11, 8, 15, 14, 4, 13, 12, 7}};
                case Model::DS4:
                    return {"DualShock 4", PS4, {1, 2, 0, 3, 13, 12, 10, 15, 14, 11}};
                case Model::XboxOne:
                case Model::XboxSeries:
                    return {model == Model::XboxOne ? "Xbox One" : "Xbox Series", XBOX, {8, 9, 6, 7, 16, 15, 13, 5, 4, 14}};
                case Model::Switch:
                case Model::SwitchPro:
                case Model::JoyPair:
                    return {model == Model::SwitchPro ? "Switch Pro" : model == Model::JoyPair ? "Joy-Con pair"
                                                                                               : "Switch controller",
                            NINTENDO,
                            {4, 5, 6, 7, 14, 0, 12, 15, 1, 13}};
                case Model::Switch2Pro:
                case Model::Joy2Pair:
                    return {model == Model::Switch2Pro ? "Switch 2 Pro" : "Joy-Con 2 pair", NINTENDO, {4, 5, 6, 7, 15, 0, 13, 16, 1, 14}};
                case Model::JoyLeft:
                    return {"Joy-Con (L)", NINTENDO, {}};
                case Model::JoyRight:
                    return {"Joy-Con (R)", NINTENDO, {}};
                case Model::Joy2Left:
                    return {"Joy-Con 2 (L)", NINTENDO, {}};
                case Model::Joy2Right:
                    return {"Joy-Con 2 (R)", NINTENDO, {}};
                case Model::N64:
                    return {"Switch N64", NINTENDO, {}};
                case Model::GameCube:
                    return {"Switch 2 GameCube", NINTENDO, {}};
                case Model::Stadia:
                    return {"Stadia", NINTENDO, {}};
                default:
                    return {"Wii U Pro Controller", NINTENDO, {}};
            }
        }
    } // namespace Detail

    // Decode only known, unique bindings. Never reinterpret an unknown source
    // (such as a stick axis) as a face button. Keep model defaults marked.
    inline void identify(Device &device, Model model, const uint8_t *pairs, size_t count) {
        const auto profile = Detail::profile(model);
        device.name        = profile.name;
        device.labels      = profile.labels;
        device.source      = "Wii U labels";
        if (!profile.codes[0]) return;
        device.source = "Model defaults";
        if (!pairs || count > 255) return;

        // A returned map is authoritative, even if it is empty. A physical
        // button may be missing, drive several actions, or share an action
        // with another source. Guessing the default can show an unrelated
        // button or the same button for both Start and Back.
        std::array<uint8_t, 256> inputs{}, outputs{};
        for (size_t i = 0; i < count; ++i) {
            ++inputs[pairs[2 * i]];
            ++outputs[pairs[2 * i + 1]];
        }
        device.labels.fill("?");
        unsigned known = 0;
        for (size_t i = 0; i < count; ++i) {
            const auto from = pairs[2 * i], to = pairs[2 * i + 1];
            if (inputs[from] != 1 || outputs[to] != 1) continue;
            for (size_t j = 0; j < Detail::TARGET.size(); ++j) {
                if (Detail::TARGET[j] != to) continue;
                for (size_t k = 0; k < profile.codes.size(); ++k) {
                    if (profile.codes[k] != from) continue;
                    device.labels[j] = profile.labels[k];
                    ++known;
                    break;
                }
            }
        }
        device.source = known == device.labels.size() ? "Active mapping" : "Partial mapping";
    }

    inline const char *compact(const char *name) {
        if (std::strlen(name) <= 3) return name;
        if (!std::strcmp(name, "Triangle")) return "Tri";
        if (!std::strcmp(name, "Square")) return "Sq";
        if (!std::strcmp(name, "Circle")) return "O";
        if (!std::strcmp(name, "Cross")) return "X";
        if (!std::strcmp(name, "Options")) return "Opt";
        if (!std::strcmp(name, "Create")) return "Cr";
        if (!std::strcmp(name, "Share")) return "Sh";
        if (!std::strcmp(name, "Start")) return "St";
        if (!std::strcmp(name, "Select")) return "Sel";
        if (!std::strcmp(name, "Menu")) return "Mn";
        if (!std::strcmp(name, "View")) return "Vw";
        return "?";
    }
} // namespace Controllers
