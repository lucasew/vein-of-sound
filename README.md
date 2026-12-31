# Vein of Sound

**YouTube Music without the browser.** A fast native player for Mac and Linux, with a desktop window, a terminal interface and its own audio engine.

![Vein of Sound's home page](docs/images/home.png)

- **Fast.** The app opens and draws its home page in about 0.1 seconds, and a skip silences the old song at once.
- **An audio engine that keeps playing.** It rides out dropped connections and lost speakers, and carries on from where you last heard it.
- **Your music, as you left it.** Sign in to get your own home page, playlists, likes and Premium quality, or just listen as a guest.
- **Lyrics that follow the song**, in the side drawer or on a full Now Playing page.
- **Built for the keyboard.** `⌘K` finds any song, playlist or command.
- **At home on your desktop.** Media keys and macOS's Now Playing controls work, Linux exposes the song and artwork over MPRIS 2, and the Mac session stays in the Keychain.
- **Small.** The Mac download is about 5 MB. No Electron, and no web page behind the player.

| Now Playing | Playlist and lyrics |
| --- | --- |
| ![Now Playing page with lyrics](docs/images/stage.png) | ![Playlist with the lyrics drawer](docs/images/lyrics.png) |

The covers in these pictures are samples.

## Speed

Measured on an Apple M4 with `scripts/perf-desktop`, the middle of three runs:

| | |
| --- | --- |
| Start the app, draw the home page and save a picture of it | 103 ms |
| First sound of a song, from a server 40 ms away | 53 ms |
| Engine stopped after a skip or stop | 0.13 ms |
| Jump to another part of the song, from the same server | 122 ms |
| Memory while opening, at its highest | 116 MB |

The test uses local samples and a simulated sound device, so YouTube's response time and the delay of your speakers come on top.

## The audio engine

Vein of Sound does not hand playback to a browser or a media player. Its engine is under 2,000 lines of C: FFmpeg decodes, and everything around it is written for streaming music.

- **Plays early, then reads ahead.** Sound starts while the song is still arriving. After that it keeps up to 2 MB ready, about a minute at Premium's 256 kbps.
- **Looks up the next song early**, so its address is ready when this one ends.
- **Survives a bad network.** A lost connection resumes at the exact byte with growing pauses between tries, while the music already loaded keeps playing.
- **Survives a lost speaker.** If the sound output fails, it opens the output again and replays from the last moment you heard.
- **Never waits for the network to obey.** Pause, skip and seek interrupt whatever it is doing.
- **Keeps honest time.** The clock subtracts the delay of your sound device, so lyrics match what you hear.

It plays straight to AudioToolbox on the Mac and PulseAudio or PipeWire on Linux. The tests break streams, stall servers and take sound devices away on purpose.

## Install

**Mac** (Apple Silicon, macOS 15 or later): download `Vein-of-Sound.dmg` from the [latest release](https://github.com/lucasew/vein-of-sound/releases/latest), open it and drag Vein of Sound to Applications.

The Mac app updates itself. It asks GitHub for a newer version when it opens and every hour after that, and a button above your account downloads it and restarts the app when you say so. It installs only versions signed by the same developer. The request says nothing about you or your music.

**Linux** (Ubuntu 24.04 or later, Debian 13 or later): download the file for your processor from the [latest release](https://github.com/lucasew/vein-of-sound/releases/latest), `Vein-of-Sound-amd64.deb` for Intel and AMD with AVX2 or `Vein-of-Sound-arm64.deb` for Armv8.2 with dot product, such as a Raspberry Pi 5. Then install it:

```sh
sudo apt install ./Vein-of-Sound-*.deb
```

Vein of Sound is then in your applications menu. `vein` opens the desktop app and `vein tui` starts the terminal version. The app asks GitHub for a newer version when it opens and every hour after that, and a button above your account opens the download page. Install the newer file the same way, then reopen Vein of Sound. On other systems, build it from source as described below.

## Build from source

Vein of Sound is written in [Blood](https://blood-lang.org) `0.0.28`.

### Mac

Install Blood, the Xcode Command Line Tools, zig and Go, then:

```sh
scripts/ffmpeg-macos
blood build vein.main --opt 3 -o out/vein
./out/vein gui   # desktop
./out/vein tui   # terminal
```

`./out/vein gui` opens the desktop app and `./out/vein tui` the terminal one. Signing in needs the packaged app: `scripts/package-dmg.sh` builds `artifacts/Vein-of-Sound-<version>.dmg` (set `VERSION` when not on a tag).

### Linux

Install clang, lld, pkg-config, FFmpeg, PulseAudio, Wayland, XCB, xkbcommon, fontconfig, HarfBuzz, FreeType, D-Bus and GnuTLS development packages, wgpu-native 29.0.1.1, Python 3 and `lizard` (the same packages installed by the Linux jobs in `.github/workflows/autorelease.yml`), then:

```sh
blood pkg fetch
blood build vein.main --opt 3 -o out/vein
./out/vein gui
```

`./out/vein tui` starts the terminal version. All modes live in the same binary: `vein gui`, `vein tui`, `vein signin`, `vein unlock`, `vein update`.

The Linux build embeds the helper scripts in the `vein` binary; they are started with `vein signin` and `vein unlock`. The package names are for Ubuntu and Debian.

If [yt-dlp](https://github.com/yt-dlp/yt-dlp) is installed, Vein of Sound falls back to it for songs it cannot open itself.

On x86-64, `scripts/package-linux` builds the `.deb` for x86-64-v2, so that it also runs on processors without AVX2; set `BLOOD_CPU=x86-64-v3` to build it for newer ones only.

### Try it offline

`vein gui --demo fixtures` or `vein tui --demo fixtures` opens either interface with sample data. `./out/vein --search "clair de lune"` prints search results and exits.

## Keys

In the desktop app, `⌘` on a Mac is `Ctrl` on Linux:

| Key | Action |
| --- | --- |
| `⌘K` / `⌘L` | Command palette / search |
| `⌘1` / `⌘2` | Home / Liked Songs |
| `⌘[` / `⌘]` | Back / forward |
| `I` | Now Playing page |
| `Q` / `L` | Queue / lyrics drawer |
| Right click, `O` or `Shift F10` | Options for a song: play it next, add it to the queue |
| `Alt ↑` / `Alt ↓` / `Delete` | Move or remove the focused song of the queue, which can also be dragged |

`Space`, `N`, `P`, `S`, `R`, `M`, `F` and `B` work as in the terminal, `A` and `Shift A` on the row picked with the arrows:

| Key | Action |
| --- | --- |
| `Ctrl+K` | Command palette |
| `/` | Search YouTube Music |
| `j` / `k` or `↑` / `↓` | Move selection |
| `Enter` | Play the selected track, or open the selected playlist, album or artist |
| `Esc` | Close the search box or palette, or go back to Home |
| `Space` | Play / pause |
| `n` / `p` | Next / previous track |
| `←` / `→` | Seek ±5s |
| `+` / `-` / `m` | Volume ±5% / mute |
| `s` / `r` | Shuffle / repeat |
| `f` / `F` | Like current / selected track |
| `a` / `A` | Add selected track to the end of the queue / play it next |
| `o` | Options for the selected track |
| `Tab` | Step into the queue and back: `J` / `K` move the song, `A` plays it next, `x` removes it |
| `1` / `3` | Home / Liked |
| `P` / `Q` / `L` | Now Playing / Queue / Lyrics drawer |
| `b` | Compact sidebar |
| `q` | Quit |

## Contributing

Run these before opening a pull request:

```sh
scripts/quality
blood test
```

`scripts/test-macos` tests the Mac helpers, `scripts/perf` measures speed, and `scripts/live-check` searches YouTube Music and plays a few seconds of a real song without sound. `./out/vein gui --shot out/shots` saves pictures of the main screens.

- [Architecture](docs/architecture.md): how the packages fit together
- [Releasing](docs/releasing.md): how a signed Mac release is made

## License

[MIT](LICENSE). Parts by others are listed in [THIRD-PARTY.md](THIRD-PARTY.md). To report a security problem, see [SECURITY.md](SECURITY.md).

## Not affiliated with YouTube

Vein of Sound is an independent project. It is not made, endorsed or supported by YouTube or Google, and YouTube Music is a trademark of Google LLC. It uses YouTube's private interfaces, which can change or stop working at any time.
