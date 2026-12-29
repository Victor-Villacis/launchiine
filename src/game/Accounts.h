#pragma once

#include <cstdint>
#include <string>
#include <vector>

/**
 * Wii U user accounts (nn::act). Render thread only.
 */
namespace Accounts {
    struct Account {
        uint8_t slot = 0;
        std::string name;            // Mii name, UTF-8
        std::vector<uint8_t> miiTga; // sanitized 32 bit TGA of the Mii, empty if unavailable
        bool isDefault = false;
        bool isNetwork = false; // linked to an online account (NNID / PNID)
    };

    // Always return every occupied slot in order. Only the account picker
    // needs a portrait for each user.
    enum class Images { All,
                        CurrentOnly,
                        None };
    std::vector<Account> list(Images images = Images::All);

    //! slot of the account that is loaded now (0 if unknown)
    uint8_t currentSlot();

    // Read the selected slot and its identity in one ACT session. A failed
    // lookup and an explicit "no user selected" need different guidance.
    struct Identity {
        uint8_t slot          = 0;
        uint32_t persistentId = 0;
        bool unselected       = false;

        bool active() const { return persistentId != 0; }
    };
    Identity currentIdentity();

    //! Stable local ID for preference files. Zero means no usable account.
    uint32_t currentPersistentId();

    //! slot of the account that starts automatically (0 if none is set)
    uint8_t defaultSlot();

    //! No default account and nobody was picked since the console was turned on.
    //! The Wii U Menu asks "who is using" in that case.
    bool shouldAskAtStart();

    //! remember that a user was picked during this boot
    void rememberChosenThisBoot();
} // namespace Accounts
