package main

import (
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"

	"github.com/anchore/quill/quill"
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
	if cfg.AllowNonMachO {
		return nil
	}
	if runtime.GOOS != "darwin" {
		signCfg, err := quill.NewSigningConfigFromPEMs(app, "", "", "", false)
		if err != nil {
			return fmt.Errorf("prepare bundle signature: %w", err)
		}
		if cfg.Entitlements != "" {
			if _, err := os.Stat(cfg.Entitlements); err == nil {
				signCfg = signCfg.WithEntitlements(cfg.Entitlements)
			}
		}
		if err := quill.Sign(*signCfg); err != nil {
			return fmt.Errorf("sign bundle: %w", err)
		}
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
