# Releasing

Releases are automated with [GoReleaser](https://goreleaser.com/) and `svu`.

The single Ubuntu job in `.github/workflows/autorelease.yml` follows the same Autorelease flow as `rterm`: `mise run install`, `mise run ci`, and on manual `workflow_dispatch` (`patch`, `minor` or `major`) `mise release`. The release task tags with `svu`, runs `goreleaser release --clean`, and pushes the tag after publishing. GoReleaser cross-builds the macOS DMG, the Linux amd64 and arm64 `.deb` packages with `zig cc`, the FFmpeg source archive, `checksums.txt`, and publishes all of them to the GitHub release.

`.svu.yml` keeps tags without a `v` prefix (`0.2.0`). The version in the tag becomes the app and package version.

Run the workflow with `workflow_dispatch`, or run `mise release patch` / `mise release minor` / `mise release major` on the release host. The task tags, publishes with GoReleaser and pushes the tag after success.

Before releasing, run `scripts/live-check` on your own connection: it plays a real song. `CODESIGN_IDENTITY="Developer ID Application" scripts/test-update` tries an update with your real signature.

The published release contains the files the in-app updates expect: `Vein-of-Sound.dmg` for macOS and `Vein-of-Sound-amd64.deb` / `Vein-of-Sound-arm64.deb` for Linux. Keep the same Developer ID team and bundle identifier (`io.github.lucasew.vein-of-sound`), because installed apps refuse an update from another signer.

## Signing

The cross-built DMG is ad-hoc signed by the pure-Go packager so it opens on macOS. A notarized Developer ID build can still be made on your own Mac.

## On your own Mac

```sh
VERSION=0.2.0 \
CODESIGN_IDENTITY="Developer ID Application" \
NOTARY_KEY=~/path/to/AuthKey_XXXXXXXXXX.p8 \
NOTARY_ISSUER=xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx \
scripts/package-dmg.sh
```

Without `NOTARY_KEY` the image is signed but not notarized. Without `CODESIGN_IDENTITY` it is signed for your own Mac only, and other Macs refuse to open it.
