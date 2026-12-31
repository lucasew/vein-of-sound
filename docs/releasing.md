# Releasing

Releases are automated with [GoReleaser](https://goreleaser.com/) and `svu`.

The `.github/workflows/autorelease.yml` workflow handles checks, tags, builds and publishing. On pushes and pull requests it runs the quality gate, macOS tests and packager check. A pushed tag or a manual `workflow_dispatch` (`patch`, `minor` or `major` with `svu`) builds the artifacts on the platform runners and publishes the GitHub release with GoReleaser. The macOS job builds and signs `Vein of Sound.app` and creates `Vein-of-Sound.dmg`; the Linux jobs build `Vein-of-Sound-amd64.deb`, `Vein-of-Sound-arm64.deb` and the FFmpeg source archive. The publish job writes `checksums.txt` and runs `goreleaser release --clean`, which uploads every artifact to the GitHub release.

`.svu.yml` keeps tags without a `v` prefix (`0.2.0`). The version in the tag becomes the app and package version.

You can also create a release by hand:

```sh
git tag 0.2.0
git push origin 0.2.0
```

or let `mise release patch` / `mise release minor` / `mise release major` tag and push it.

Before releasing, run `scripts/live-check` on your own connection: it plays a real song. `CODESIGN_IDENTITY="Developer ID Application" scripts/test-update` tries an update with your real signature.

The published release contains the files the in-app updates expect: `Vein-of-Sound.dmg` for macOS and `Vein-of-Sound-amd64.deb` / `Vein-of-Sound-arm64.deb` for Linux. Keep the same Developer ID team and bundle identifier (`io.github.lucasew.vein-of-sound`), because installed apps refuse an update from another signer.

## One-time setup

In the GitHub repository, open **Settings → Environments** and create an environment named `release`. Add yourself as a required reviewer, so that only trusted runs can start a signed build. Then add these environment secrets:

| Secret | Value |
| --- | --- |
| `MACOS_CERTIFICATE` | The Developer ID Application certificate with its private key, exported from Keychain Access as a `.p12` file and encoded with `base64 -i certificate.p12` |
| `MACOS_CERTIFICATE_PASSWORD` | The password chosen for that export |
| `NOTARY_KEY` | The full text of the App Store Connect API key, `AuthKey_<key id>.p8` |
| `NOTARY_KEY_ID` | The key ID in that file name |
| `NOTARY_ISSUER` | The issuer ID shown above the keys in App Store Connect |

Never commit any of these. Pull requests from forks cannot read them. Without `MACOS_CERTIFICATE`, the macOS job still builds an ad-hoc signed DMG for testing.

## On your own Mac

```sh
VERSION=0.2.0 \
CODESIGN_IDENTITY="Developer ID Application" \
NOTARY_KEY=~/path/to/AuthKey_XXXXXXXXXX.p8 \
NOTARY_ISSUER=xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx \
scripts/package-dmg.sh
```

Without `NOTARY_KEY` the image is signed but not notarized. Without `CODESIGN_IDENTITY` it is signed for your own Mac only, and other Macs refuse to open it.
