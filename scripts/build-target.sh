#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
target="${1:-}"
out="${2:-}"
if [[ -z "$target" || -z "$out" ]]; then
  echo "usage: $0 <target> <out> [flags...]" >&2
  exit 2
fi
shift 2

prefix="$(bash "$root/scripts/prepare-bloody-cc.sh")"
blood_bin="${BLOOD:-$(command -v blood)}"
version="${VERSION:-}"
if [[ -z "$version" ]]; then
  version="$(git -C "$root" describe --tags --exact-match 2>/dev/null || git -C "$root" describe --tags --always 2>/dev/null || echo 0.1.0)"
fi

app="$root/build/cross-src/app"
rm -rf "$app"
mkdir -p "$app"
cp -a "$root/packages" "$root/assets" "$root/fixtures" "$root/package.lock" "$root/workspace.blood" "$app/"
rm -rf "$app/packages/audio/macdeps" "$app/packages/audio/lindeps" "$app/packages/gui/linux-stubs" "$app/packages/audio/linux-stubs"
mkdir -p "$app/packaging"
cp "$root/packaging/icon.png" "$app/packaging/icon.png"

case "$target" in
  linux-*)
    arch="${target#linux-}"
    arch="${arch%%-*}"
    ffmpeg="$root/out/ffmpeg-linux-$arch"
    if [[ ! -d "$ffmpeg/include" || ! -d "$ffmpeg/lib" ]]; then
      echo "build-target: missing $ffmpeg; run scripts/ffmpeg $arch first" >&2
      exit 1
    fi
    mkdir -p "$app/packages/audio/lindeps"
    cp -aL "$ffmpeg/include" "$app/packages/audio/lindeps/include"
    mkdir -p "$app/packages/audio/lindeps/lib"
    cp -L "$ffmpeg"/lib/*.a "$app/packages/audio/lindeps/lib/"
    if [[ "$arch" == amd64 ]]; then
      export BLOOD_CPU="${BLOOD_CPU:-x86-64-v2}"
    fi
    ;;
  darwin-*)
    if [[ ! -d "$root/out/ffmpeg-macos/include" || ! -d "$root/out/ffmpeg-macos/lib" ]]; then
      echo "build-target: missing out/ffmpeg-macos; run scripts/ffmpeg-macos first" >&2
      exit 1
    fi
    mkdir -p "$app/packages/audio/macdeps"
    cp -aL "$root/out/ffmpeg-macos/include" "$app/packages/audio/macdeps/include"
    mkdir -p "$app/packages/audio/macdeps/lib"
    cp -L "$root/out/ffmpeg-macos"/lib/*.a "$app/packages/audio/macdeps/lib/"
    ;;
esac

cat >"$app/workspace.blood" <<'WORKSPACE'
Workspace {
    members: [".", "packages/innertube", "packages/audio", "packages/assets", "packages/core", "packages/lanes", "packages/app", "packages/gui", "packages/helpers"]
    grants: [
        Grant { source: .Blood, via: ["http", "schedule"], caps: [.Clock] }
    ]
}
WORKSPACE
cat >"$app/package.blood" <<'PACKAGE'
Package {
    name: "vein_cross"
    version: "0.1.0"
    entry: "vein_cross.main"
    ffi: Ffi { symbols: ["*", "@indirect"] }
    deps: [
        Dep { name: "vein", caps: [.Clock, .Env, .Fs, .Net, .Process, .Random, .Scheduler], allow_ffi: true }
        Dep { name: "gui", caps: [.Clock, .Fs, .Net, .Process, .Random, .Scheduler], allow_ffi: true }
        Dep { name: "helpers", allow_ffi: true }
        Dep { name: "assets", allow_ffi: true }
        Dep { name: "core", allow_ffi: true }
        Dep { name: "lanes", caps: [.Clock, .Fs, .Net, .Process, .Random, .Scheduler], allow_ffi: true }
        Dep { name: "innertube", caps: [.Clock, .Fs, .Net, .Process, .Random, .Scheduler], allow_ffi: true }
        Dep { name: "audio", allow_ffi: true }
        Dep { name: "terminal", source: .Blood, caps: [.Env], allow_ffi: true }
        Dep { name: "http", source: .Blood, caps: [.Clock, .Fs, .Net, .Process, .Random, .Scheduler] }
        Dep { name: "tls", source: .Blood, caps: [.Fs] }
        Dep { name: "ui", source: .Blood, caps: [.Clock, .Fs, .Net, .Process, .Random, .Scheduler], allow_ffi: true, allow_callbacks: ["blood_ui_live_relayout_cb"] }
        Dep { name: "ui.app", source: .Blood, allow_ffi: true }
    ]
}
PACKAGE
cat >"$app/main.blood" <<'MAIN'
namespace vein_cross

pub fn main() -> u8 {
    let dns_key = std.crypto.SipKey.from_bytes([0x62u8, 0x6c, 0x6f, 0x6f, 0x64, 0x79, 0x6d, 0x31, 0x32, 0x30, 0x32, 0x36, 0x66, 0x61, 0x73, 0x74])
    provide {
        std.sys.Host,
        std.tasks.PoolTasks,
        std.mem.Arena,
        http.DnsLookup,
        tls.Unaudited,
        ui.WindowHost,
        std.sys.ProcSys,
        std.os.Libc,
        std.os.ExitCleanup,
        terminal.HostSys,
        terminal.TermWakeCtlSys,
        terminal.TermWakeSys,
        audio.Native,
        innertube.JscUnlock,
        innertube.SixLine.Live,
        gui.Glass,
        gui.NowCenter,
        helpers.MacHelpers,
        assets.Store,
    } {
        provide { http.HostLookup.CachedWithKey(dns_key, 300_000_000_000u64) } {
            provide { http.Client.Live } {
                provide { http.Client.Decompress(8 * 1024 * 1024) } {
                    vein.dispatch_top(std.os.args())
                }
            }
        }
    }
}
MAIN
cat >"$app/eletrocromo.json" <<'JSON'
{
  "schema_version": 1,
  "package_id": "io.github.lucasew.veinofsound",
  "app_name": "Vein of Sound",
  "version_name": "0.1.0",
  "version_code": 1,
  "go_main": ".",
  "icon": "packaging/icon.png"
}
JSON
if [[ "$target" == darwin-* ]]; then
  mkdir -p "$app/macstubs/frameworks"
  for fw in AppKit Cocoa Metal QuartzCore CoreText CoreGraphics ImageIO UniformTypeIdentifiers Carbon CoreVideo IOSurface MediaPlayer AudioToolbox CoreAudio Foundation JavaScriptCore WebKit Security; do
    mkdir -p "$app/macstubs/frameworks/$fw.framework"
    cat >"$app/macstubs/frameworks/$fw.framework/$fw.tbd" <<TBD
--- !tapi-tbd
tbd-version: 4
targets: [ x86_64-macos, arm64-macos ]
install-name: '/System/Library/Frameworks/$fw.framework/$fw'
exports:
  - targets: [ x86_64-macos, arm64-macos ]
    symbols: []
...
TBD
  done
fi

mkdir -p "$(dirname "$out")"
PATH="$(dirname "$blood_bin"):$PATH" ZIG="$prefix/bin/zig" BLOOD="$blood_bin" \
  "$prefix/bin/bloody-apps" build "$target" --dir "$app" --version "$version" --out "$out" "$@"
