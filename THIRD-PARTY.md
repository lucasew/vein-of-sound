# Third-party software

Vein of Sound's own code is under the [MIT license](LICENSE). The app also contains the following work by others.

| Part | License | Text |
| --- | --- | --- |
| [Blood](https://github.com/anomalyco/blood) runtime and packages | MIT, with its own notices | `assets/licenses` |
| [FFmpeg](https://ffmpeg.org) 9.1, in the Mac and Linux downloads | LGPL 2.1 or later | `FFmpeg-LGPL.txt` in the app, or in `/usr/share/doc/vein-of-sound` |
| [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) 3.6.4, in the Linux downloads | Apache 2.0 or GPL 2.0 or later | `/usr/share/doc/vein-of-sound/MbedTLS-LICENSE.txt` |
| [yt-dlp/ejs](https://github.com/yt-dlp/ejs), with meriyah and astring | Unlicense, ISC and MIT | `assets/solver` |
| [Geist](https://github.com/vercel/geist-font) font | SIL Open Font License 1.1 | `assets/fonts/Geist-OFL.txt` |
| [Grenze Gotisch](https://github.com/Omnibus-Type/Grenze-Gotisch) font | SIL Open Font License 1.1 | `assets/fonts/GrenzeGotisch-OFL.txt` |
| [Hind](https://github.com/itfoundry/hind) font, for Hindi on Linux | SIL Open Font License 1.1 | `assets/fonts/Hind-OFL.txt` |

## FFmpeg

Both the Mac and Linux builds link unmodified FFmpeg statically into the executable. The source code is attached to every release next to the downloads; `scripts/ffmpeg-macos` builds the static Mac libraries and `scripts/ffmpeg` builds the static Linux ones with mbedTLS.
