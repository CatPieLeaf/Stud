# Stud's environment variables

Every `STUD_*` variable Stud reads, and what it does.

Nothing here is needed for ordinary use: Settings covers what a session needs.
These exist for packaging and for investigating a specific question. Each one
works set before `stud` starts or in Settings' environment variables, which
Stud applies to itself as well as to the client every time it starts Roblox.

`tests/env_documented_test.cpp` fails the build if a `STUD_*` variable exists in
the source and is missing from this file, so this list cannot quietly go stale.

---

| variable | default | what it does |
|---|---|---|
| `STUD_LOG_FILE` | unset | The session log. Stud sets it at launch and writes its own output and the client's there; set beforehand, Stud uses that file instead of making one under `~/.local/state/stud/logs`. Tickets, tokens, access codes, account ids, player and home folder names, emails and most of an IP address are taken out of every line, and the same line is written once a minute with a count of the others. |
| `STUD_TEST_CLIENT` | unset | Tests only: the Roblox `.app` `code_signature_test` checks, instead of the Player Stud installed. |
| `STUD_TEST_IDENTIFIER` | unset | Tests only: the code identifier that client is signed as, `com.Roblox.RobloxStudio` for Studio; the Player's when unset. |
| `STUD_HOST_LD_LIBRARY_PATH` | unset | The host's `LD_LIBRARY_PATH`, restored for programs Stud starts on the desktop's behalf. A bundle sets this. |
| `STUD_SHOWCASE` | unset | Showcase mode, for taking screenshots: `16:9` or `4:3` (any `W:H` works) holds the Roblox and Studio windows to that shape however they are resized. |

## What Stud sets for the client

These are Rosemary's own variables, set from Settings when Roblox starts. The
`ROSEMARY_WINDOW_*`, `ROSEMARY_STATUS_ITEMS`, `ROSEMARY_BACKGROUND_FPS`, `ROSEMARY_NOTIFICATIONS`, `ROSEMARY_USER_NOTIFICATIONS`, `ROSEMARY_KEY_MAP`, `ROSEMARY_MAIN_THREAD_CORE`, `ROSEMARY_MAIN_THREAD_CORE_RESULT`, `ROSEMARY_SPARE_CPUS`, `ROSEMARY_MEMORY_SCOUT`, `ROSEMARY_HEALTH_LOG` and `ROSEMARY_REFUSED_PROGRAMS`
switches come from Stud's fork of Rosemary, [rosemary-stud](https://github.com/CatPieLeaf/rosemary-stud). The
ones below are Settings' to decide, `ROSEMARY_SCREEN_REFRESH_RATE` and
`ROSEMARY_BACKGROUND_FPS` aside: set in Stud's own environment, the others are
not passed on. Rosemary's other variables are, so `ROSEMARY_METAL_STATS=1`
before `stud` logs Rosemary's frame statistics once a second into the session
log.

| variable | from | value |
|---|---|---|
| `ROSEMARY_PREFIX` | always | Stud's prefix, `~/.local/share/stud/prefix`. |
| `ROSEMARY_DECORATIONS` | MacOS title bar | `client` for the macOS title bar, `server` for the desktop's own. |
| `ROSEMARY_MENU` | MacOS title bar | `titlebar` with the menu bar, `none` without. |
| `ROSEMARY_HEALTH_LOG` | always | `1`: a line a minute in the session log with the frame rate and what may limit it, what each thread waits in when Roblox stops responding, crashes, and changes of the window, display and sound. |
| `ROSEMARY_CONTROL_EDIT_KEYS` | the Player | `1`: Ctrl for copy, cut and paste. |
| `ROSEMARY_PLAIN_CTRL_CLICK` | the Player | `1`: a left click with Ctrl held reaches the game as a left click, not as the right click a Mac makes of it. |
| `ROSEMARY_COMMAND_KEY` | Studio | `ctrl`: Ctrl as Command in every shortcut, as Studio on Windows has it (Ctrl+S saves, Ctrl+1 to 4 pick tools, Ctrl-click adds to a selection); Super takes Control's place. |
| `ROSEMARY_SCREEN_REFRESH_RATE` | Presentation | `9999` for the two without VSync: the client paces itself to the refresh rate it is told, so they are uncapped. Without VSync, Stud also sets Roblox's maximum frame rate to no limit at each start, over any chosen one. With VSync a chosen one applies, and Roblox's default becomes the screen's refresh rate; turning VSync or frame generation on does the same to a chosen one. Set before `stud` or in Settings' environment variables, its value is passed on instead, which caps the client at that frame rate. |
| `VK_DRIVER_FILES`, `__GL_SHADER_DISK_CACHE_SKIP_CLEANUP` | an NVIDIA GPU | Only NVIDIA's Vulkan driver, and its shader cache never cleaned up. |
| `ROSEMARY_METAL_PRESENTATION_MODE` | Presentation, on Vulkan | `fifo` (VSync), `fifo_relaxed` (adaptive VSync), `mailbox` (no VSync, no tearing) or `immediate` (no VSync). |
| `ROSEMARY_METAL_MAP_MIX_TO_FMIX` | Fast shader blending, on Vulkan | `1` when on: Metal's `mix()` becomes the driver's own, cheaper but inexact with very large values. |
| `ROSEMARY_SWAP_INTERVAL` | Presentation, on OpenGL | `-1` for adaptive VSync, `0` for the two without VSync; unset for VSync. |
| `SDL_VIDEO_DRIVER` | Display server | `wayland` on a Wayland desktop, or `x11` when chosen there and XWayland runs. |
| `ROSEMARY_WINDOW_TITLE`, `ROSEMARY_WINDOW_ICON` | always | `Stud` (Roblox only) and Stud's icon, the red stud for Roblox and the blue one for Studio: the window's title bar names Stud, not the client. |
| `ROSEMARY_STATUS_ITEMS` | always | `0`: the client's menu bar extras stay out of the tray, beside Stud's own icon. |
| `ROSEMARY_BACKGROUND_FPS` | Background frame rate | The limit while no Roblox window has focus; unset for Unlimited. Set before `stud` or in Settings' environment variables, its value is passed on instead. |
| `ROSEMARY_WINDOW_STATE` | always | `~/.local/state/stud/window` (`window-studio` for Studio): the main window's size and whether it was maximized or fullscreen, written as it changes and restored at the next start |
| `ROSEMARY_NOTIFICATIONS` | always | `$XDG_RUNTIME_DIR/stud/notifications` (`notifications-studio` for Studio): a socket the client listens on and shows each notification Stud sends from as a Mac-style banner, used as Notifications decides. |
| `ROSEMARY_USER_NOTIFICATIONS` | Notifications from Roblox | `$XDG_RUNTIME_DIR/stud/roblox-notifications` (`studio-notifications` for Studio): a socket Stud listens on, where the client sends its own notifications for the desktop and hears which were clicked. |
| `ROSEMARY_KEY_MAP` | Keys (Roblox only) | Which keys act as another, as `from:to` SDL scancodes; unset when there are none. |
| `ROSEMARY_MAIN_THREAD_CORE` | always | `auto`: a core only the main thread uses takes turns with the usual arrangement while the main thread limits the frame rate, and the faster one stays. |
| `ROSEMARY_MAIN_THREAD_CORE_RESULT` | always | `~/.local/state/stud/main-thread-core` (`main-thread-core-studio` for Studio): which one was faster, kept until Roblox or Rosemary is updated. |
| `ROSEMARY_MEMORY_SCOUT` | always | `1`: on Intel processors, a helper thread fetches memory for the main thread, whose core then stays reserved. |
| `ROSEMARY_SPARE_CPUS` | a CPU with faster and slower cores | The processors Stud keeps the client off, such as a hybrid CPU's small cores, where its background threads go while a core is reserved. |
| `ROSEMARY_PROC_TRANSLATED` | always | `0`: the client is told it runs on an Intel Mac, as the CPU it sees says, rather than translated by Rosetta on Apple silicon. |
| `SDL_APP_ID` | always | Stud's application id with `.player` or `.studio` after it, whose hidden desktop entry gives the taskbar the red stud for Roblox and the blue one for Studio. |
| `ROSEMARY_REFUSED_PROGRAMS` | always | `RobloxPlayerInstaller:RobloxStudioInstaller`: Roblox's own installer is never run in the prefix, so it cannot put another build (a test channel's, say) over the one Stud installed and checked. |
| `SDL_APP_NAME`, `SDL_AUDIO_DEVICE_STREAM_NAME`, `SDL_AUDIO_DEVICE_APP_ICON_NAME` | always | `Stud`, `Roblox audio` and Stud's icon: the sound server lists the game's sound under Stud (Stud's fork makes Rosemary take the name over the bundle's). |
| `ROSEMARY_RENDER_SCALE` | Render resolution | The fraction of the window the game is drawn at, below 100%, applied to the backing scale the client is told; unset at 100%. |
| `ROSEMARY_UPSCALER` | Upscaler | `ravu-ar` (RAVU-Zoom AR) or `sgsr-ed` (SGSR1 ED), the filter that scales a smaller render back up; always `sgsr-ed` on OpenGL; unset at 100%. |
| `ROSEMARY_WINDOW_ASPECT` | `STUD_SHOWCASE` | Its value: the width to height the main window keeps as it is resized. |
| `MANGOHUD` | MangoHud overlay | `1` when on. |
| `ROSEMARY_SWAPCHAIN_MAIN_WINDOW_ONLY` | MangoHud overlay | `1` when on: only the main window presents through a Vulkan swapchain, the others by readback, so the overlay is drawn over the main window alone. |

With a launch wrapper, the GPU choice (`VK_DRIVER_FILES`, PRIME offload, `DRI_PRIME`,
`MESA_VK_DEVICE_SELECT_FORCE_DEFAULT_DEVICE`) and
MangoHud's variables are given to Rosemary alone, through `env` after the wrapper's own
arguments: a wrapper such as gamescope then picks its GPU itself and doesn't get the overlay.

Variables that make a process load code it did not ask for (`LD_*`, `DYLD_*`,
Vulkan layer and driver paths, `SDL_DYNAMIC_API`) are removed from the client's
environment.
