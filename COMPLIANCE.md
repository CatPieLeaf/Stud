# Stud and Roblox's Terms of Use

On 11 December 2026 Roblox published [A Reminder About Third-Party Apps, Launchers, and Extensions](https://devforum.roblox.com/t/a-reminder-about-third-party-apps-launchers-and-extensions/5027773), listing what third-party launchers may and may not do. Roblox staff answered some questions about it in the same thread. This file goes through the list and says what Stud does for each point.

Stud is not affiliated with Roblox, and this is not legal advice. It describes what Stud's code does, so you can judge for yourself.

## Compatibility layers

Stud runs the macOS Roblox client on Linux through Rosemary, a compatibility layer that supplies the macOS interfaces the client expects.

Asked whether Linux compatibility layers are allowed, Roblox staff [answered](https://devforum.roblox.com/t/a-reminder-about-third-party-apps-launchers-and-extensions/5027773/35) that compatibility layers for platforms Roblox doesn't officially support do not infringe the Terms of Use, and that Roblox never intentionally takes action against them, as long as they:

1. **don't redistribute code or data produced from Roblox apps.** Stud ships no part of Roblox. Each user's Stud downloads the client from Roblox's own servers onto their own machine.
2. **don't modify the Roblox client or its assets.** The client's code is never patched, and Stud replaces none of its files. See [below](#modifying-the-app-its-files-or-its-memory).
3. **don't enable behaviour the announcement forbids.** See the points below.
4. **respect privacy controls and don't scrape or harvest user data.** See [Logs and data](#logs-and-data).

That answer was given to a question that asked, among others, whether a client running on another platform and reporting itself as its own platform counts as spoofing. It's how Stud works: the macOS client only runs on a Mac, so Rosemary presents one.

## Point by point

### Modifying the app, its files or its memory

Stud doesn't. Rosemary runs the client's own code as Roblox shipped it, and before each launch Stud checks that the client's code is still exactly what it unpacked from Roblox's download.

Stud doesn't replace or recolour any of the client's files or assets, including the "custom UI themes, cursors, or fonts" the announcement names.

What Stud still writes are settings, in the places the client reads them from:

- **FastFlags**, in `ClientAppSettings.json`, the file Roblox provides for local flags. The announcement allows adjusting "allowlisted local performance settings", so only flags on Roblox's allowlist are written. Stud ignores every flag that isn't on it.
- **Roblox's own settings** (volume, sensitivity, camera inversion, fullscreen, reduced motion and the like), in the settings file the client itself saves when you change them in its menu.
- **The frame rate cap**, in that same file. With frame generation on, or when Stud doesn't wait for the display, Stud raises it so Roblox doesn't cap itself below the display.
- **The client's update check.** Stud clears Roblox's cached record of its last check, so the client checks for updates again instead of trusting an old answer.

### Branding, or acting as an alternative client

Stud is a launcher. Everything you see after launch is Roblox's own client and interface. Stud doesn't replace discovery, the catalog, chat or any other part of Roblox.

Its game history (off by default) lists only the experiences and servers you joined yourself, and rejoins them through the official client.

### Unauthorized versions

Stud installs the build Roblox currently serves, from the channel Roblox assigns to your account. It can't hold back updates, install an older build or pick a channel by itself.

### Multiple instances, automation

Stud runs one Roblox at a time, and refuses to start a second. It has no automation of any kind: it never sends input to the client, plays for you or touches its security checks.

### Ads, telemetry and platform signals

Stud blocks nothing. The client's analytics, telemetry, crash reports, ads and video reach Roblox as they would on a Mac. Stud adds no firewall, hosts rules, DNS filter or proxy.

Staff [explained](https://devforum.roblox.com/t/a-reminder-about-third-party-apps-launchers-and-extensions/5027773/23) why this matters: changes to the app that block telemetry, ads or platform signals aren't allowed, and since Roblox can't easily tell them from cheats, they put an account at risk of moderation.

### Logs and data

Some features read the log the client writes on your own machine:

- **Game and server history** records the places and servers you join. It's off until you turn it on, stays on your computer and is never uploaded. You can clear it at any time.
- **Discord Rich Presence** (on by default, except in the Flatpak) shows the game you're in on your Discord profile, and what the game itself publishes through BloxstrapRPC or CorestrapRPC. Only Discord running on your machine receives it, and you can turn it off.
- **Server location.** With server history or the server region notification on (both are off by default), Stud sends the server's IP address to [ipwho.is](https://ipwho.is) to show its city and country. Nothing about you or your account is sent with it.

Stud reads nothing about other players.

### Credentials

The announcement asks you never to share your password or session cookie. You sign in inside Roblox's own client, never in Stud. Between sessions Stud moves the client's cookie file into your system's keyring, and back when Roblox starts. Stud never reads, logs or sends the cookie.

## Graphics

Upscaling and frame generation work on the finished picture, after the client has drawn it, the way a graphics driver or compositor feature does. They change nothing inside the client.

## Questions

If Roblox staff believe Stud still doesn't comply in any way, please contact me at [catpieleaf@proton.me](mailto:catpieleaf@proton.me) before taking any action against this repository.
