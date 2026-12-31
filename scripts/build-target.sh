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
    members: [".", "packages/innertube", "packages/audio", "packages/core", "packages/lanes", "packages/app", "packages/gui"]
    toolchain: "0.0.28"
    grants: [
        Grant { source: .Blood, via: ["http", "schedule"], caps: [.Clock] }
    ]
}
WORKSPACE
cat >"$app/package.blood" <<'PACKAGE'
Package {
    name: "bloodym_mac"
    version: "0.1.0"
    entry: "bloodym_mac.main"
    ffi: Ffi { symbols: ["*", "@indirect"] }
    deps: [
        Dep { name: "gui", caps: [.Clock, .Fs, .Net, .Process, .Random, .Scheduler], allow_ffi: true }
        Dep { name: "core", allow_ffi: true }
        Dep { name: "lanes", caps: [.Clock, .Fs, .Net, .Process, .Random, .Scheduler], allow_ffi: true }
        Dep { name: "innertube", caps: [.Clock, .Fs, .Net, .Process, .Random, .Scheduler], allow_ffi: true }
        Dep { name: "audio", allow_ffi: true }
        Dep { name: "http", source: .Blood, caps: [.Clock, .Fs, .Net, .Process, .Random, .Scheduler] }
        Dep { name: "tls", source: .Blood, caps: [.Fs] }
        Dep { name: "ui", source: .Blood, caps: [.Clock, .Fs, .Net, .Process, .Random, .Scheduler], allow_ffi: true, allow_callbacks: ["blood_ui_live_relayout_cb"] }
        Dep { name: "ui.app", source: .Blood, allow_ffi: true }
    ]
}
PACKAGE
cat >"$app/main.blood" <<'MAIN'
namespace bloodym_mac

pub fn main() -> u8 {
    let dns_key = std.crypto.SipKey.from_bytes([0x62u8, 0x6c, 0x6f, 0x6f, 0x64, 0x79, 0x6d, 0x31, 0x32, 0x30, 0x32, 0x36, 0x66, 0x61, 0x73, 0x74])
    provide { std.sys.Host, std.tasks.PoolTasks, http.DnsLookup, tls.Unaudited, ui.WindowHost, std.sys.ProcSys, std.os.Libc, std.os.ExitCleanup, audio.Native, innertube.JscUnlock, innertube.SixLine.Live, gui.Glass, gui.NowCenter } {
        provide { http.HostLookup.CachedWithKey(dns_key, 300_000_000_000u64) } {
            provide { http.Client.Live } {
                provide { http.Client.Decompress(8 * 1024 * 1024) } {
                    gui.dispatch(std.os.args())
                }
            }
        }
    }
}
MAIN
cat >"$app/eletrocromo.json" <<'JSON'
{
  "schema_version": 1,
  "package_id": "io.github.gusquadri.bloodym",
  "app_name": "Bloodym",
  "version_name": "0.1.0",
  "version_code": 1,
  "go_main": ".",
  "icon": "packaging/icon.png"
}
JSON
mkdir -p "$app/packaging"
cp "$root/packaging/icon.png" "$app/packaging/icon.png"
# In the staged copy make dispatch public for the root main wrapper.
sed -i 's/^priv fn dispatch(args: Vec<str>) -> u8 needs/pub fn dispatch(args: Vec<str>) -> u8 needs/' "$app/packages/gui/main.blood"

mkdir -p "$(dirname "$out")"
PATH="$(dirname "$blood_bin"):$PATH" ZIG="$prefix/bin/zig" BLOOD="$blood_bin" \
  "$prefix/bin/bloody-apps" build "$target" --dir "$app" --version "$version" --out "$out" "$@"
