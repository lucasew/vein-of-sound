# Third-party software

Bloodym's own code is under the [MIT license](LICENSE). The app also contains the following work by others.

| Part | License | Text |
| --- | --- | --- |
| [Blood](https://github.com/anomalyco/blood) runtime and packages | MIT, with its own notices | `assets/licenses` |
| [FFmpeg](https://ffmpeg.org) 9.1, in the Mac and Linux downloads | LGPL 2.1 or later | `FFmpeg-LGPL.txt` in the app, or in `/usr/share/doc/bloodym` |
| [wgpu-native](https://github.com/gfx-rs/wgpu-native), in the Linux download only | MIT or Apache 2.0 | `linux/wgpu-native-LICENSE.txt` |
| [yt-dlp/ejs](https://github.com/yt-dlp/ejs), with meriyah and astring | Unlicense, ISC and MIT | `assets/solver` |
| [Geist](https://github.com/vercel/geist-font) font | SIL Open Font License 1.1 | `assets/fonts/Geist-OFL.txt` |
| [Grenze Gotisch](https://github.com/Omnibus-Type/Grenze-Gotisch) font | SIL Open Font License 1.1 | `assets/fonts/GrenzeGotisch-OFL.txt` |
| [Hind](https://github.com/itfoundry/hind) font, for Hindi on Linux | SIL Open Font License 1.1 | `assets/fonts/Hind-OFL.txt` |

## FFmpeg

The Mac app links unmodified FFmpeg statically into the executable. The Linux package keeps the same four libraries in `/usr/lib/bloodym/lib`. The source code is attached to every release next to the downloads; `scripts/ffmpeg-macos` builds the static Mac libraries and `scripts/ffmpeg` builds the Linux ones.
