# Continue Playing

With the game grid active, press **ZR** or use **ZL → Quick menu**. If search is open, ZR refines results. Clear the search first or use ZL.

## Switch games

**Continue Playing** opens the most recently launched game or demo available in the current library. Press **Left** or **Right** on the D-pad to cycle through the available games. Each card shows its storage location, title ID and position. Touch **Next** or **Previous** to browse. With two titles both directions select the same alternative. With one title there is no navigation row.

Choose **Start** to launch. Changing cards never starts software. Use **All recent launches** for the complete list, including homebrew and entries still waiting for USB. When there are no available games, **Recent launches** remains accessible from the Quick menu. Use **Previous game** to skip the highlighted title and go directly to the confirmation for the next eligible recent game.

- Save in the running game, then use the system HOME Menu to close it normally. Launchiine starts a fresh session through the existing launch checks. The game handles loading save data. There is no suspended process or automatic save.
- On startup, only titles listed by the system are candidates. The carousel holds IDs for its lifetime, so a later scan cannot redirect Start to a different game with the same name. Reopen the Quick menu to include newly available games.
- **Favorites** remains available even when history is off. Manage the current favorite on the card. Use **Menu preferences → Recent launches** to clear and disable history for the active library. This hides Continue Playing and Previous game. Wii U activity records remain unchanged.

## Find another game

**Quick menu → Discover games** offers up to five picks. Use **Next** if the Quick menu spans pages. Games on the recent list are excluded when history is enabled. In a personal library, favorites among the ten most played games lead the list, followed by remaining favorites and other most-played games. If activity data is unavailable, the menu falls back to favorites.

Shared libraries and libraries with history turned off never request play records for suggestions. The feature reads the console's existing play statistics on demand. It sends no data, starts no background job and creates no new history file.

Select **Later arrivals** to see up to twelve games or demos first detected after the initial successful scan of this menu session. The newest scan appears first. Within a batch, order follows the reverse of the loader's insertion order. These titles can include long-installed games on a slow drive. No installation date is inferred. Choose **Refresh** to rebuild the list from the latest discovery results.

## Verification

Run `CXX=clang++ tests/run.sh quick_actions` for the production menu callbacks with simulated presentation, storage, activity and launch endpoints. The tests cover duplicate labels, changing USB availability, wraparound, history privacy, unavailable activity data and explicit Start. Run `CXX=clang++ tests/run.sh boundary` for the launch boundary tests. On physical hardware verify Left and Right on the GamePad and paired controllers, tap through cards, cancel with B and launch a known-working game. Check display selection for a Wii title and normal return via HOME. Test personal and shared profiles separately.
