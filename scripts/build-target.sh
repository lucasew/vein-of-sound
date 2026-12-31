#!/usr/bin/env bash
# Build one bloody-apps target from a staged copy of this repository.
# usage: scripts/build-target.sh <target> <out> [bloody-apps flags...]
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
if [[ "$target" == darwin-* ]]; then
  bash "$root/scripts/mac-helpers-lib.sh"
fi
version="${VERSION:-}"
if [[ -z "$version" ]]; then
  version="$(git -C "$root" describe --tags --exact-match 2>/dev/null || git -C "$root" describe --tags --always 2>/dev/null || echo 0.1.0)"
fi

app="$root/build/mac-src"
rm -rf "$app"
mkdir -p "$app"
cp -a "$root/packages" "$root/assets" "$root/fixtures" "$root/package.lock" "$root/workspace.blood" "$app/"
if [[ -d "$root/packages/audio/macdeps" ]]; then :; fi
cat >"$app/workspace.blood" <<'WORKSPACE'
Workspace {
    members: [".", "packages/innertube", "packages/audio", "packages/core", "packages/lanes", "packages/app", "packages/gui", "packages/helpers"]
    toolchain: "0.0.28"
    grants: [
        Grant { source: .Blood, via: ["http", "schedule"], caps: [.Clock] }
    ]
}
WORKSPACE
cat >"$app/package.blood" <<'PACKAGE'
Package {
    name: "vein_mac"
    version: "0.1.0"
    entry: "vein_mac.main"
    ffi: Ffi {
        symbols: ["*", "@indirect"]
        macos: Link {
            libs: ["vein_uimac"]
            ld_flags: ["-Lui-macdeps"]
        }
    }
    deps: [
        Dep { name: "vein", caps: [.Clock, .Env, .Fs, .Net, .Process, .Random, .Scheduler], allow_ffi: true }
        Dep { name: "gui", caps: [.Clock, .Fs, .Net, .Process, .Random, .Scheduler], allow_ffi: true }
        Dep { name: "helpers", allow_ffi: true }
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
namespace vein_mac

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
mkdir -p "$app/packaging"
cp "$root/packaging/icon.png" "$app/packaging/icon.png"
# SDK-free system framework stubs: enough for the Mach-O load commands; the
# frameworks themselves come from macOS at runtime.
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

mkdir -p "$(dirname "$out")"
if [[ "$target" == darwin-* ]]; then
  bash "$root/scripts/mac-ui-lib.sh" "$app/ui-macdeps"
fi
PATH="$(dirname "$blood_bin"):$PATH" ZIG="$prefix/bin/zig" BLOOD="$blood_bin" \
  "$prefix/bin/bloody-apps" build "$target" --dir "$app" --version "$version" --out "$out" "$@"
