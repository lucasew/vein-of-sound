package main

import (
	"bytes"
	"encoding/binary"
	"image"
	"image/color"
	"image/draw"
	"image/png"
	"os"
)

// icnsType is one modern PNG-backed representation in an Apple icon file.
type icnsType struct {
	kind string
	size int
}

// Include all 1x and Retina representations plus the legacy icp4/icp5/icp6
// names. Finder's volume titlebar asks for small legacy aliases in some macOS
// versions, and a file with only the 128+ entries renders as garbage there.
var icnsTypes = []icnsType{
	{"icp4", 16},
	{"icp5", 32},
	{"icp6", 64},
	{"ic07", 128},
	{"ic08", 256},
	{"ic09", 512},
	{"ic10", 1024},
	{"ic11", 32},
	{"ic12", 64},
	{"ic13", 256},
	{"ic14", 512},
}

// encodeICNS writes a complete .icns file with a TOC and PNG entries for every
// standard icon representation. It does not depend on macOS iconutil.
func encodeICNS(path, imagePath string) error {
	f, err := os.Open(imagePath)
	if err != nil {
		return err
	}
	img, _, err := image.Decode(f)
	f.Close()
	if err != nil {
		return err
	}
	img = squareImage(img)
	rgba := img.(*image.RGBA)

	encoded := map[int][]byte{}
	type entry struct {
		kind string
		png  []byte
	}
	var entries []entry
	for _, t := range icnsTypes {
		data, ok := encoded[t.size]
		if !ok {
			var buf bytes.Buffer
			if err := png.Encode(&buf, resizeSquare(rgba, t.size)); err != nil {
				return err
			}
			data = buf.Bytes()
			encoded[t.size] = data
		}
		entries = append(entries, entry{kind: t.kind, png: data})
	}

	// Header + TOC + icon elements.
	total := 8 + 8 + 8*len(entries)
	for _, e := range entries {
		total += 8 + len(e.png)
	}
	var out bytes.Buffer
	out.Grow(total)
	writeBE := func(v uint32) {
		var b [4]byte
		binary.BigEndian.PutUint32(b[:], v)
		out.Write(b[:])
	}
	writeChunk := func(kind string, payload []byte) {
		out.WriteString(kind)
		writeBE(uint32(8 + len(payload)))
		out.Write(payload)
	}

	out.WriteString("icns")
	writeBE(uint32(total))

	// TOC payload: each entry is the type and the full element length (header
	// included), matching iconutil and Pillow.
	var toc bytes.Buffer
	for _, e := range entries {
		toc.WriteString(e.kind)
		var b [4]byte
		binary.BigEndian.PutUint32(b[:], uint32(8+len(e.png)))
		toc.Write(b[:])
	}
	writeChunk("TOC ", toc.Bytes())

	for _, e := range entries {
		writeChunk(e.kind, e.png)
	}
	return os.WriteFile(path, out.Bytes(), 0o644)
}

func squareImage(src image.Image) *image.RGBA {
	b := src.Bounds()
	w, h := b.Dx(), b.Dy()
	side := w
	if h < side {
		side = h
	}
	dst := image.NewRGBA(image.Rect(0, 0, side, side))
	x0 := b.Min.X + (w-side)/2
	y0 := b.Min.Y + (h-side)/2
	draw.Draw(dst, dst.Bounds(), src, image.Pt(x0, y0), draw.Src)
	return dst
}

func resizeSquare(src *image.RGBA, size int) *image.RGBA {
	sw := src.Bounds().Dx()
	if sw == size {
		return src
	}
	dst := image.NewRGBA(image.Rect(0, 0, size, size))
	if size < sw {
		for dy := 0; dy < size; dy++ {
			sy0 := dy * sw / size
			sy1 := (dy + 1) * sw / size
			if sy1 <= sy0 {
				sy1 = sy0 + 1
			}
			for dx := 0; dx < size; dx++ {
				sx0 := dx * sw / size
				sx1 := (dx + 1) * sw / size
				if sx1 <= sx0 {
					sx1 = sx0 + 1
				}
				var rAcc, gAcc, bAcc, aAcc uint64
				var n uint64
				for sy := sy0; sy < sy1; sy++ {
					for sx := sx0; sx < sx1; sx++ {
						c := src.RGBAAt(sx, sy)
						rAcc += uint64(c.R)
						gAcc += uint64(c.G)
						bAcc += uint64(c.B)
						aAcc += uint64(c.A)
						n++
					}
				}
				dst.SetRGBA(dx, dy, color.RGBA{
					R: uint8(rAcc / n),
					G: uint8(gAcc / n),
					B: uint8(bAcc / n),
					A: uint8(aAcc / n),
				})
			}
		}
		return dst
	}
	// Bilinear upscale for the 1024px representation from a 512px source.
	for dy := 0; dy < size; dy++ {
		fy := (float64(dy)+0.5)*float64(sw)/float64(size) - 0.5
		y0 := int(fy)
		if y0 < 0 {
			y0 = 0
		}
		if y0 >= sw-1 {
			y0 = sw - 2
		}
		if y0 < 0 {
			y0 = 0
		}
		y1 := y0 + 1
		if y1 >= sw {
			y1 = sw - 1
		}
		ty := fy - float64(y0)
		if ty < 0 {
			ty = 0
		}
		if ty > 1 {
			ty = 1
		}
		for dx := 0; dx < size; dx++ {
			fx := (float64(dx)+0.5)*float64(sw)/float64(size) - 0.5
			x0 := int(fx)
			if x0 < 0 {
				x0 = 0
			}
			if x0 >= sw-1 {
				x0 = sw - 2
			}
			if x0 < 0 {
				x0 = 0
			}
			x1 := x0 + 1
			if x1 >= sw {
				x1 = sw - 1
			}
			tx := fx - float64(x0)
			if tx < 0 {
				tx = 0
			}
			if tx > 1 {
				tx = 1
			}
			c00 := src.RGBAAt(x0, y0)
			c10 := src.RGBAAt(x1, y0)
			c01 := src.RGBAAt(x0, y1)
			c11 := src.RGBAAt(x1, y1)
			lerp := func(a, b, c, d uint8) uint8 {
				top := float64(a)*(1-tx) + float64(b)*tx
				bot := float64(c)*(1-tx) + float64(d)*tx
				v := top*(1-ty) + bot*ty
				if v < 0 {
					v = 0
				}
				if v > 255 {
					v = 255
				}
				return uint8(v + 0.5)
			}
			dst.SetRGBA(dx, dy, color.RGBA{
				R: lerp(c00.R, c10.R, c01.R, c11.R),
				G: lerp(c00.G, c10.G, c01.G, c11.G),
				B: lerp(c00.B, c10.B, c01.B, c11.B),
				A: lerp(c00.A, c10.A, c01.A, c11.A),
			})
		}
	}
	return dst
}
