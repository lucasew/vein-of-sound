package main

import (
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
)

func runTool(name string, args ...string) error {
	cmd := exec.Command(name, args...)
	out, err := cmd.CombinedOutput()
	if err != nil {
		return fmt.Errorf("%s %s: %w\n%s", name, strings.Join(args, " "), err, strings.TrimSpace(string(out)))
	}
	return nil
}

// signBundle codesigns the helper tools and the app bundle on macOS. Other
// platforms skip signing so the same packager remains usable for cross builds.
func signBundle(cfg config, app string) error {
	if runtime.GOOS != "darwin" || cfg.AllowNonMachO {
		return nil
	}
	identity := os.Getenv("CODESIGN_IDENTITY")
	if identity == "" {
		identity = "-"
	}
	base := []string{"--force", "--sign", identity}
	if identity != "-" {
		base = append(base, "--options", "runtime", "--timestamp")
	}
	idPrefix := "io.github.lucasew.vein-of-sound"
	helpers := []struct {
		name string
		id   string
	}{
		{"vein-signin", idPrefix + ".signin"},
		{"vein-unlock", idPrefix + ".unlock"},
		{"vein-update", idPrefix + ".update"},
	}
	for _, h := range helpers {
		path := filepath.Join(app, "Contents", "MacOS", h.name)
		if _, err := os.Stat(path); err != nil {
			continue
		}
		args := append([]string{}, base...)
		args = append(args, "--identifier", h.id)
		if h.name == "vein-unlock" && cfg.Entitlements != "" {
			if _, err := os.Stat(cfg.Entitlements); err == nil {
				args = append(args, "--entitlements", cfg.Entitlements)
			}
		}
		args = append(args, path)
		if err := runTool("codesign", args...); err != nil {
			return err
		}
	}
	args := append([]string{}, base...)
	if cfg.Entitlements != "" {
		if _, err := os.Stat(cfg.Entitlements); err == nil {
			args = append(args, "--entitlements", cfg.Entitlements)
		}
	}
	args = append(args, app)
	if err := runTool("codesign", args...); err != nil {
		return err
	}
	return runTool("codesign", "--verify", "--deep", "--strict", app)
}

// signAndNotarizeDMG signs and, when credentials are present, notarizes and
// staples the finished disk image on macOS.
func signAndNotarizeDMG(cfg config, path string) error {
	if runtime.GOOS != "darwin" || cfg.AllowNonMachO {
		return nil
	}
	identity := os.Getenv("CODESIGN_IDENTITY")
	if identity != "" && identity != "-" {
		if err := runTool("codesign", "--force", "--sign", identity, "--timestamp", path); err != nil {
			return err
		}
	}
	key := os.Getenv("NOTARY_KEY")
	if key == "" {
		return nil
	}
	if identity == "" || identity == "-" {
		return fmt.Errorf("NOTARY_KEY requires a Developer ID CODESIGN_IDENTITY")
	}
	issuer := os.Getenv("NOTARY_ISSUER")
	if issuer == "" {
		return fmt.Errorf("NOTARY_KEY requires NOTARY_ISSUER")
	}
	keyID := strings.TrimSuffix(strings.TrimPrefix(filepath.Base(key), "AuthKey_"), ".p8")
	if err := runTool("xcrun", "notarytool", "submit", path, "--key", key, "--key-id", keyID, "--issuer", issuer, "--wait"); err != nil {
		return err
	}
	return runTool("xcrun", "stapler", "staple", path)
}
