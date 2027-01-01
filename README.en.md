# Open-Playlink

[Polski](README.md) | **English**

Unofficial ports of **PlayLink** apps, the phone controllers for PS4 games, to other devices.

**Page that prepares a port: https://szczuru.github.io/Open-Playlink/**

Choose your own APK file there and download a finished package. The APK is not sent anywhere; everything runs in your browser.

## Apps

| App | Switch | PS Vita | iOS | Steam Deck | New 3DS |
|---|---|---|---|---|---|
| [Knowledge is Power / Wiedza to Potęga](apps/knowledge-is-power) | ✅ works | ✅ works | 🧪 | 🧪 | 🧪 |
| [Knowledge is Power: Decades / Wiedza to Potęga: Dekady](apps/knowledge-is-power-decades) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Hidden Agenda / Ukryty Plan](apps/hidden-agenda) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Ticket to Ride / Wsiąść do Pociągu](apps/ticket-to-ride) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Planet of the Apes: Last Frontier / Planeta Małp: Ostatnia granica](apps/planet-of-the-apes) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Frantics](apps/frantics) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [That's You! / To Jesteś Ty!](apps/thats-you) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Wordhunters / Łowcy słów](apps/wordhunters) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Chimparty / Szymparty](apps/chimparty) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Melbits World](apps/melbits-world) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [Erica](apps/erica) | 🧪 | 🧪 | 🧪 | 🧪 | — |
| [UNO](apps/uno) | 🧪 | 🧪 | 🧪 | 🧪 | — |

✅ tested on real hardware with a PS4. 🧪 ready to try: it passes tests with a simulated PS4, but nobody has confirmed a whole game on that device yet. `—` means that there is no port for this device. The 3DS version needs a **New** model (New 3DS, New 3DS XL, New 2DS XL).

## Language, screen rotation and PS4 address

A port asks for the language when it starts for the first time. To change it later, open the Open PlayLink menu: **hold +** (Switch), **START** (Vita) or **MENU** (Steam Deck), or tap the small sign with the language code that is visible outside gameplay. A short press of the button still belongs to the game. The same menu has:

- **Picture**: horizontal or upright, with the left or the right side of the console at the top. Frantics, Chimparty and That's You! start upright; Melbits World, Hidden Agenda, Erica and UNO start horizontally. Phones do not have this option.
- **PS4 IP address**: before connecting, in case the game does not find the console.

Texts that the PS4 sends during the game are in the language set on the PS4.

Knowledge is Power and Decades have the language choice and the address on their own start screen and do not use this menu.

## No game files

This repository contains only original code. Graphics, sounds, fonts, texts, screen layouts and the icon come from the user's APK. Do not add APK files, extracted assets or finished packages here.

## Layout

| Path | Contents |
|---|---|
| `apps/<app>/app.json` | description of the app for the page |
| `apps/<app>/port` | code of the port: common part and platforms |
| `apps/<app>/byo-apk` | Python tool that prepares the assets from the APK |
| `apps/<app>/docs` | notes from the analysis of the original |
| [`shared`](shared) | common part of the ports: platforms, drawing, sound, tools |
| `web` | the page; `build_site.py` puts it together from the app descriptions |

The documentation inside these folders is mostly in Polish.

## Adding an app

1. Create `apps/<name>/` with an `app.json` based on an [existing one](apps/knowledge-is-power/app.json). A platform without a port has the value `null`.
2. The module named in `module` must have a function `build(apk_path, target, program, progress)` that returns the finished package as `bytes`. Files from outside the tool's folder are listed in `shared`.
3. Add building the program to `.github/workflows/site.yml`.

An app can use the code of another one: Decades is a second edition of the Knowledge is Power port (`make EDITION=decades`), so its `app.json` points to the folders of that port.

## Branches

- `main`: all ports, for all platforms. The table above marks what has been tested on real hardware. The [page](https://szczuru.github.io/Open-Playlink/) is made from it.
- `dev`: changes on their way to `main`. It has its own [test page](https://szczuru.github.io/Open-Playlink/dev/).

Publishing one of them copies the other unchanged from the live page.

The iOS program needs a Mac, and GitHub is often short of them. It is therefore built only after its code changes, and the programs from `main` (without game files) are kept in the `ios-programs` release. When a new one cannot be built, the page uses the last released one. Add a new app to `.github/ios_programs.py`.

The Steam Deck program is an ordinary Linux program (SDL2, OpenGL 2.1). Its common part is in `shared/platform/deck`. Without a Deck you can look at it on any Linux, and `--picture FILE SECONDS` saves an image of the screen.

## Versions

The version of an app is in the `version` field of its `app.json`, e.g. `1.0`. The programs for all consoles and the page take it from there, so a new release only needs a change in that place. PS Vita accepts only the form `NN.NN`, so 1.0 is `01.00` in its system.

This project is not affiliated with Sony Interactive Entertainment or Days of Wonder. Names belong to their owners.
