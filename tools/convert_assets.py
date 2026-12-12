#!/usr/bin/env python3
"""Convert Robin .rtex textures (v1 RGBA8 bottom-first) to WebP and stage web/mobile assets."""
from __future__ import annotations

import argparse, fnmatch, json, shutil, struct, sys
from pathlib import Path
from typing import Any
from PIL import Image

BODY_TEX_SRGB = 1
LOSSLESS_PATS = ("*_N.rtex", "*_M.rtex", "*_A.rtex", "*Lightmap*.rtex", "Eye_E.rtex")
LOSSY_PATS = ("*_D.rtex", "Eff_MatCap_*.rtex")


def fmt_bytes(n: int) -> str:
    return f"{n} B" if n < 1024 else (f"{n / 1024:.2f} KiB" if n < 1048576 else f"{n / 1048576:.2f} MiB")


def read_rtex(path: Path) -> tuple[int, int, int, int, bytes]:
    data = path.read_bytes()
    if len(data) < 32 or data[:4] != b"RTEX":
        raise ValueError(f"{path}: invalid RTEX header")
    ver, w, h, ch, flags = struct.unpack_from("<5I", data, 4)
    px = data[32:]
    if ver != 1 or ch != 4 or w == 0 or h == 0 or len(px) != w * h * ch:
        raise ValueError(f"{path}: bad RTEX v{ver} {w}x{h}x{ch} ({len(px)} bytes)")
    return w, h, ch, flags, px


def is_lossless(name: str, srgb: bool) -> bool:
    if any(fnmatch.fnmatch(name, p) for p in LOSSLESS_PATS):
        return True
    if any(fnmatch.fnmatch(name, p) for p in LOSSY_PATS):
        return False
    return not srgb


def convert_one(src: Path, dst: Path, *, quality: int, method: int, flip_y: bool, verify: bool) -> dict[str, Any]:
    w, h, ch, flags, raw = read_rtex(src)
    srgb = bool(flags & BODY_TEX_SRGB)
    lossless = is_lossless(src.name, srgb)
    img = Image.frombytes("RGBA", (w, h), raw)
    if flip_y:
        img = img.transpose(Image.Transpose.FLIP_TOP_BOTTOM)

    dst.parent.mkdir(parents=True, exist_ok=True)
    img.save(dst, format="WEBP", lossless=lossless, quality=100 if lossless else quality, method=method, exact=True)

    if verify and lossless:
        with Image.open(dst) as dec:
            rgba = dec.convert("RGBA")
            if flip_y:
                rgba = rgba.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
            if rgba.tobytes() != raw:
                raise RuntimeError(f"Lossless verification failed for {src.name}")

    return {
        "name": src.stem, "rtex": f"textures/{src.name}", "webp": f"textures/{dst.name}",
        "width": w, "height": h, "channels": ch, "flags": flags, "srgb": srgb,
        "internal_format": "SRGB8_ALPHA8" if srgb else "RGBA8",
        "lossless": lossless, "quality": 100 if lossless else quality,
        "row_order": "top-to-bottom" if flip_y else "bottom-to-top",
        "webgl2_unpack_flip_y": flip_y,
        "rtex_bytes": src.stat().st_size, "webp_bytes": dst.stat().st_size,
    }


def main(argv: list[str] | None = None) -> int:
    root = Path(__file__).resolve().parents[2]
    ap = argparse.ArgumentParser(description="Convert .rtex textures to WebP and stage web assets.")
    ap.add_argument("input_dir", nargs="?", type=Path, default=root / "robin_live" / "pack")
    ap.add_argument("output_dir", nargs="?", type=Path, default=root / "robin_universal" / "web" / "assets")
    ap.add_argument("--quality", type=int, default=92, help="Lossy WebP quality (default: 92)")
    ap.add_argument("--method", type=int, default=6, choices=range(7), help="WebP effort 0-6 (default: 6)")
    ap.add_argument("--no-flip-y", action="store_true", help="Keep bottom-row-first .rtex orientation")
    ap.add_argument("--copy-pack", action=argparse.BooleanOptionalAction, default=True)
    ap.add_argument("--verify", action=argparse.BooleanOptionalAction, default=True)
    args = ap.parse_args(argv)

    in_dir, out_dir = args.input_dir.resolve(), args.output_dir.resolve()
    rtex_files = sorted((in_dir / "textures").glob("*.rtex"))
    if not rtex_files:
        print(f"Error: no .rtex files in {in_dir / 'textures'}", file=sys.stderr)
        return 1

    flip_y = not args.no_flip_y
    out_dir.mkdir(parents=True, exist_ok=True)
    textures: dict[str, Any] = {}
    tot_rtex = tot_webp = 0
    for src in rtex_files:
        e = convert_one(src, out_dir / "textures" / f"{src.stem}.webp",
                        quality=args.quality, method=args.method, flip_y=flip_y, verify=args.verify)
        textures[e["rtex"]] = e
        tot_rtex += e["rtex_bytes"]; tot_webp += e["webp_bytes"]
        mode = "lossless" if e["lossless"] else f"q={e['quality']}"
        print(f"{src.stem:<28} {e['width']}x{e['height']:<5} {mode:<9} "
              f"{fmt_bytes(e['rtex_bytes']):>10} -> {fmt_bytes(e['webp_bytes']):>10} "
              f"({e['webp_bytes'] / e['rtex_bytes'] * 100:5.1f}%)")

    staged: dict[str, dict[str, Any] | None] = {"pack": None, "sidecar": None}
    extra = 0
    if args.copy_pack:
        for key, fn in (("pack", "robin.pack"), ("sidecar", "look.side")):
            src = in_dir / fn
            if src.is_file():
                dst = out_dir / fn
                shutil.copy2(src, dst)
                sz = dst.stat().st_size
                staged[key] = {"file": fn, "bytes": sz}; extra += sz
            else:
                print(f"Warning: {src} not found, skipping.", file=sys.stderr)

    before, after = tot_rtex + extra, tot_webp + extra
    manifest = {
        "version": 1, "row_order": "top-to-bottom" if flip_y else "bottom-to-top",
        "flipped_from_rtex": flip_y,
        "webgl2_upload": {
            "unpack_flip_y": flip_y, "image_bitmap_orientation": "flipY" if flip_y else "none",
            "unpack_premultiply_alpha": False, "unpack_colorspace_conversion": "NONE",
        },
        "pack": staged["pack"], "sidecar": staged["sidecar"], "textures": textures,
        "totals": {
            "rtex_bytes": tot_rtex, "webp_bytes": tot_webp,
            "texture_ratio_pct": round(tot_webp / tot_rtex * 100, 2) if tot_rtex else 0.0,
            "total_before_bytes": before, "total_after_bytes": after,
            "total_savings_bytes": before - after,
            "total_ratio_pct": round(after / before * 100, 2) if before else 0.0,
        },
    }
    (out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Total: {fmt_bytes(before)} -> {fmt_bytes(after)} "
          f"({after / before * 100:.1f}%, saved {fmt_bytes(before - after)})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
