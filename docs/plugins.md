# Aroma plugin status and controls

Open **ZL → System dashboard → Aroma plugin files**. Launchiine takes a read-only snapshot when you enter this screen. Use **Refresh status** after returning from Aroma.

| Option | What it shows |
| --- | --- |
| **Loaded plugins** | Plugins the running Wii U Plugin System (WUPS) reports as linked and loaded. Select a row for the author and description. Versions appear alongside the names when supplied. |
| **Files on SD** | Up to 128 visible `.wps` filenames in `sd:/wiiu/environments/aroma/plugins/`. Open this view again to rescan. A file can remain on the card while its plugin is off. [Aroma skips names starting with an underscore](https://github.com/wiiu-env/WiiUPluginLoaderBackend/blob/main/source/utils/utils.cpp#L151-L159) during the scan. |
| **Manage in Aroma** | Controller shortcuts for opening the official overlay and reaching its controls. |
| **Refresh status** | A new live count, list and pending-reload check. Back and page changes reuse the current snapshot. |

A loaded plugin can have individual features disabled. The overview distinguishes a confirmed count of zero from **Live status unavailable**. A partial list means only some names were available or the list exceeded 128 records. The reload indicator reports whether WUPS has already queued a change for the next launch. Launchiine never requests a reload.

## Use the official controls

1. Choose **Manage in Aroma**. On a GamePad, Pro Controller or Classic Controller, hold **L + D-pad Down + Minus** together. On a Wii Remote, hold **B + Down + Minus**. Release the buttons when the overlay appears. [Aroma input handling](https://github.com/wiiu-env/WiiUPluginLoaderBackend/blob/e3e67f8a8ebee77b351a43ff79561ecb6955dea6/source/patcher/hooks_patcher_static.cpp)
2. On the GamePad, choose a plugin with **A** to see its settings. Use **X** at the top level to review which plugins are active. Follow the footer for other controllers. In the activation list, **B** discards pending changes. **Plus** applies changes and requests a reload. For a status check, use **B**. Keep `launchiine_helper.wps` active for the return from Nintendo’s menu. [Official menu actions](https://github.com/wiiu-env/WiiUPluginLoaderBackend/blob/e3e67f8a8ebee77b351a43ff79561ecb6955dea6/source/utils/config/ConfigRendererStates.cpp)
3. Close the overlay with **B** and return to the plugin overview. Select **Refresh status** to inspect the current session.

The [WUPS configuration API](https://github.com/wiiu-env/WiiUPluginSystem/blob/0e26d9fd2d9db6c356c973a1a79000757802d883/include/wups/config_api.h) exposes menu status and plugin configuration callbacks. It has no public command to open the overlay or select a plugin. The shortcut guide leaves all setting changes to Aroma. Launchiine does not simulate input, edit plugin settings, rename files or reboot.

## Compatibility and checks

The menu resolves optional read-only exports from `homebrew_wupsbackend` on request. It accepts backend API versions 2 and 3 and reads plugin metadata only when the returned record layout is version 2. The loader releases the module handle after each snapshot. The SD view works independently of those exports. Recovery mode skips the live check. [Backend exports](https://github.com/wiiu-env/WiiUPluginLoaderBackend/blob/e3e67f8a8ebee77b351a43ff79561ecb6955dea6/source/utils/exports.cpp) and [metadata layout](https://github.com/wiiu-env/libwupsbackend/blob/0db7d711002ba5e4fc944c6065e14e39267fe8e2/include/wups_backend/import_defines.h)

Run `CXX=clang++ tests/run.sh player_actions` for host tests using simulated module exports and a temporary directory. They cover missing services, incompatible versions, partial metadata, pagination, malformed labels, reload state, navigation and recovery. Cemu without Aroma can exercise the unavailable state. On a Wii U with Aroma, compare the displayed names and versions against the official overlay, cancel without applying changes and check that the dashboard still responds. The physical controller shortcuts and real backend require hardware validation.
