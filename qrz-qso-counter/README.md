# QRZ QSO Counter

[![Build](https://github.com/MidnightMan325/qrz-qso-counter/actions/workflows/build.yml/badge.svg)](https://github.com/MidnightMan325/qrz-qso-counter/actions/workflows/build.yml)

A small Linux desktop window that shows the live total of contacts in a
[QRZ.com](https://www.qrz.com) logbook. It's like a YouTube subscriber counter
for your log.

<!-- To add a screenshot: save it as docs/screenshot.png and uncomment the next line -->
<!-- ![QRZ QSO Counter](docs/screenshot.png) -->

## Features

- Shows your **total QSOs** and **confirmed** count from your public QRZ logbook stats page
- Refreshes automatically **once a minute**
- **Rolling-digit animation** when the count changes
- **Sound alert** when the count goes up: pick a built-in Ubuntu sound, your own file, or silence
- **Change callsign** at any time from the right-click menu, with no recompiling
- Remembers your callsign and sound choice between runs

Right-click the window for: **Refresh now**, **Change callsign…**,
**Sound on new QSO**, **Test: simulate a new QSO**, and **Quit**.

## Requirements

- Linux with Qt 5 (tested on Ubuntu 24.04)
- A QRZ.com logbook. The app reads the public page
  `https://logbook.qrz.com/lbstat/YOURCALL/`, so you don't need to log in or
  have an API key.
- `paplay` for sound. It comes with Ubuntu; if it's missing, install `pulseaudio-utils`.

## Install

### 1. Install the build tools (one time)

```bash
sudo apt update
sudo apt install git build-essential cmake qtbase5-dev
```

### 2. Download the source

```bash
git clone https://github.com/MidnightMan325/qrz-qso-counter.git ~/qrz-qso-counter
cd ~/qrz-qso-counter
```

### 3. Build and install

```bash
./install.sh
```

This installs for your user only, so no `sudo` is needed:

| What | Where |
|---|---|
| Program | `~/.local/bin/qrz-qso-counter` |
| App-menu entry | `~/.local/share/applications/qrz-qso-counter.desktop` |
| Icon | `~/.local/share/icons/hicolor/scalable/apps/qrz-qso-counter.svg` |

Start it by searching **QRZ QSO Counter** in the app menu, or by typing
`qrz-qso-counter` in a terminal. On the first run it asks which callsign to show.

> **Terminal says "command not found"?** Ubuntu adds `~/.local/bin` to your
> PATH only if the folder existed when you logged in. Log out and back in, or
> run `source ~/.profile`.

To install for all users instead, run `sudo PREFIX=/usr/local ./install.sh`.

## Update

Download the latest changes and rebuild:

```bash
cd ~/qrz-qso-counter
git pull
./install.sh
```

Your callsign and sound settings are kept.

## Usage

```bash
qrz-qso-counter            # uses your saved callsign
qrz-qso-counter K1ABC      # show a specific callsign this time only
```

### Desktop shortcut (optional)

```bash
cp ~/.local/share/applications/qrz-qso-counter.desktop "$(xdg-user-dir DESKTOP)/"
chmod +x "$(xdg-user-dir DESKTOP)/qrz-qso-counter.desktop"
gio set "$(xdg-user-dir DESKTOP)/qrz-qso-counter.desktop" metadata::trusted true
```

If the icon shows a red X, right-click it and choose **Allow Launching**.

## Uninstall

```bash
cd ~/qrz-qso-counter
xargs rm -f < build/install_manifest.txt
rm -rf ~/.config/qrz-qso-counter      # optional: remove saved settings
```

## Troubleshooting

| Message | What to do |
|---|---|
| CMake: *could not find a package configuration file provided by "Qt5"* | `sudo apt install qtbase5-dev`, then `rm -rf build && ./install.sh` |
| *Update failed…* | The app couldn't connect to QRZ. Check your internet connection. On minimal systems, also install `libssl3`. |
| *Couldn't find totals on the page* | The page loaded but the totals line wasn't found. QRZ may have changed its page; please open an issue. |
| No sound | Check `command -v paplay`; if it prints nothing, run `sudo apt install pulseaudio-utils`. |

## How it works

Once a minute the app downloads the public QRZ logbook stats page for your
callsign. It reads the `Book Totals: N QSOs` and `N confirmed` figures from
that page and updates the window. Nothing is sent anywhere else, and your
settings are stored in `~/.config/qrz-qso-counter/`.

## License

[MIT](LICENSE)

*Not affiliated with or endorsed by QRZ.com.* 73!
