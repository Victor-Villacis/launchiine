#pragma once

#include <array>
#include <cstdint>
#include <string>

// Menu-thread snapshots. Channels use -1 for the GamePad and 0..3 for WPAD.
namespace Controllers {
    enum class Button : uint8_t { A,
                                  B,
                                  X,
                                  Y,
                                  ZL,
                                  ZR,
                                  Plus,
                                  L,
                                  R,
                                  Minus,
                                  Count };

    using Labels = std::array<const char *, static_cast<unsigned>(Button::Count)>;
    constexpr Labels NINTENDO{"A", "B", "X", "Y", "ZL", "ZR", "+", "L", "R", "-"};

    struct Device {
        bool connected = false;
        bool remote    = false;
        std::string name, battery;
        std::string source = "Wii U labels";
        Labels labels      = NINTENDO;

        const char *key(Button button) const {
            auto index = static_cast<unsigned>(button);
            return index < labels.size() ? labels[index] : "?";
        }
        bool hasExitChord() const {
            return key(Button::A)[0] != '?' && key(Button::B)[0] != '?';
        }
        const char *shortKey(Button button) const;
    };

    const Device &get(int channel);
    const std::string &bloopairStatus();
    // Only refresh for a user-requested snapshot. Activation reuses cached data.
    void refresh();
    void activate(int channel);
    bool gamePadDisconnected();
    void observeCharging(int channel, bool value);
    void disconnect(int channel);
} // namespace Controllers
