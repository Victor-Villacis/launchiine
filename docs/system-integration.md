# System access in Launchiine

Open **ZL → System apps** and use **Next** to reach later pages. Native shortcuts depend on the installed titles the console reports. If a shortcut is missing, wait for the scan and reopen the list. **ZL → Original Wii U Menu** remains available separately.

## Where each task runs

| Task | Route from System apps | Who handles it |
| --- | --- | --- |
| System Settings, Mii Maker, Daily Log, Parental Controls, Notifications | Choose the detected title | Launchiine checks the [regional system ID](https://github.com/devkitPro/wut/blob/master/include/sysapp/title.h) against the scanned title and app type. Nintendo handles permissions and parental prompts. |
| Data Management | **Data Management → Open System Settings** | Select [Data Management](https://en-americas-support.nintendo.com/app/answers/detail/a_id/1516/p/603/c/947) there. The shortcut never moves or deletes data. |
| GamePad Quick Start | **GamePad Quick Start → Open System Settings** | Choose [Power Settings → Quick Start Menu](https://en-americas-support.nintendo.com/app/answers/detail/a_id/8033/~/how-to-turn-the-quick-start-menu-on/off). Quick Start can launch a title directly. Use the console power button to start the launcher. |
| Controller pairing | **Pair controllers** | Controller Center opens the system sync screen with separate instructions for Wii Remotes and Bluetooth pads. Refresh when you return. |
| Users, account defaults and profile Mii | **Users**, **Account settings**, **Edit user Mii** | Launchiine asks before handing a switch to the original menu. Use the [original menu's user settings](https://en-americas-support.nintendo.com/app/answers/detail/a_id/1084/p/50/c/495) to create users, change the default or edit the profile Mii. |
| WaraWara Plaza | **WaraWara Plaza** | Swap the grid and animated plaza with X in Nintendo's menu. The [local companion](plaza.md) stays inside Launchiine. |
| Wii mode and discs | **Wii Menu and channels**, **Game discs** | Select the Wii Menu or disc icon in Nintendo's menu. Have a Wii Remote ready for Wii software. |
| Downloads, Internet Browser and other applets | Choose a detected applet | The OS handles the switch. An installed applet can still depend on a retired online service. |
| Game updates | **Game updates** | Compare installed patch versions, check Download Management or start the game in Nintendo's menu for installation. Cached results can be incomplete. |
| Nintendo HOME Menu | **Nintendo HOME Menu** explains the physical HOME button and offers only **Back** | The OS and running software control availability. Save before closing a game. |

Guides offering a handoff start on **Cancel**. The two settings guides offer Nintendo's menu if System Settings hasn't been detected. Choosing **Open original Wii U Menu once** uses the [matching helper and reversible SD rename](../README.md#return-to-the-original-menu). Nintendo's menu retains its own icon limit.

## Dashboard snapshots

**ZL → System dashboard** samples [console time](https://github.com/devkitPro/wut/blob/master/include/coreinit/time.h), GamePad battery and [application network state](https://github.com/devkitPro/wut/blob/master/include/nn/ac/ac_c.h). Choose **Refresh** to sample again. Connected describes local connectivity only. This view never attempts to connect or contact an online service.

**Storage and free space** requests [free bytes](https://github.com/devkitPro/wut/blob/master/include/coreinit/filesystem.h) for internal storage and the SD volume. Launchiine queries the exact USB volume reported by the latest successful scan, including a volume such as `/vol/storage_usb02`. An incomplete device list, ambiguous mounts or a failed scan suppress the USB space check. Reads run synchronously on demand, so a slow drive may pause this view. Values round down to tenths of a GiB. Unknown means the read was unavailable. No polling, mounting or formatting occurs. **USB scan details** shows the scan history.

## Verification

Run `tests/run.sh system_apps`, `tests/run.sh startup` and `tests/run.sh player_actions` for regional settings handoffs and cancellation, HOME guidance, USB mount selection, profiles and failed service calls. [Cemu's network implementation](https://github.com/cemu-project/Cemu/blob/v2.6/src/Cafe/OS/libs/nn_ac/nn_ac.cpp#L250-L258) and [device enumeration](https://github.com/cemu-project/Cemu/blob/v2.6/src/Cafe/OS/libs/coreinit/coreinit_MCP.cpp#L258-L294) cannot establish physical console behavior.

On hardware, compare free space against Data Management, check clock and network after Refresh, cancel both settings guides, then try each handoff. Confirm HOME behavior in a saved game and return through the original menu once. Check controller pairing, profile isolation and Quick Start separately. Follow the [USB checklist](usb-startup.md#console-checks-before-release) and fully power off before changing any connections.
