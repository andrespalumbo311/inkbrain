#!/usr/bin/env python3
"""Compile and run the real C++ firmware framebuffer simulator to generate docs/screenshots/*.png.

This script compiles the EXACT firmware UI headers (epd_canvas.h, ttf_renderer.h,
ui_icons.h, ui_screens.h, text_keyboard.h, md_viewer.h) against minimal host shims
and FreeType2, ensuring every screenshot in docs/screenshots/ is a pixel-for-pixel
render of the real ESP32-S3 framebuffer.
"""

import glob
import os
import shutil
import subprocess
import sys
import tempfile

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SIM_DIR = os.path.join(REPO_ROOT, "tools", "sim")
OUT_DIR = os.path.join(REPO_ROOT, "docs", "screenshots")


def find_font(env_var: str, candidates: list[str]) -> str:
    env_p = os.environ.get(env_var, "")
    if env_p and os.path.isfile(env_p):
        return env_p
    for path in candidates:
        if path and os.path.isfile(path):
            return path
    return ""


def main() -> None:
    theme = "classic"
    if "--theme" in sys.argv:
        idx = sys.argv.index("--theme")
        if idx + 1 < len(sys.argv):
            theme = sys.argv[idx + 1].strip().lower()
    out_dir = os.path.join(OUT_DIR, "space-age") if theme in ("space-age", "astro") else OUT_DIR
    os.makedirs(out_dir, exist_ok=True)
    ft_flags = subprocess.check_output(
        ["pkg-config", "--cflags", "--libs", "freetype2"], text=True
    ).split()
    font_path = find_font("INKBRAIN_SIM_FONT", [
        "/usr/share/fonts/liberation-sans-fonts/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/adwaita-sans-fonts/AdwaitaSans-Regular.ttf",
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",
    ])
    bold_path = find_font("INKBRAIN_SIM_FONT_BOLD", [
        "/usr/share/fonts/liberation-sans-fonts/LiberationSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans-Bold.ttf",
    ])
    mono_path = find_font("INKBRAIN_SIM_FONT_MONO", [
        "/usr/share/fonts/adwaita-mono-fonts/AdwaitaMono-Regular.ttf",
        "/usr/share/fonts/JetBrainsMono/JetBrainsMonoNerdFontMono-Regular.ttf",
        "/usr/share/fonts/liberation-mono-fonts/LiberationMono-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
    ])
    if not font_path:
        raise RuntimeError("No TTF font found on host. Set INKBRAIN_SIM_FONT=/path/to/font.ttf")

    with tempfile.TemporaryDirectory(prefix="inkbrain_sim_") as tmp:
        sim_bin = os.path.join(tmp, "sim_screenshots")
        cmd = [
            "g++",
            "-O2",
            "-std=c++17",
            f"-I{os.path.join(SIM_DIR, 'shims')}",
            f"-I{os.path.join(REPO_ROOT, 'firmware', 'common')}",
            f"-I{os.path.join(REPO_ROOT, 'firmware', 'inkbrain', 'src')}",
            os.path.join(SIM_DIR, "sim_screenshots.cpp"),
            "-o",
            sim_bin,
            *ft_flags,
        ]
        subprocess.run(cmd, check=True)

        env = os.environ.copy()
        env["INKBRAIN_SIM_FONT"] = font_path
        if bold_path:
            env["INKBRAIN_SIM_FONT_BOLD"] = bold_path
        if mono_path:
            env["INKBRAIN_SIM_FONT_MONO"] = mono_path
        env["INKBRAIN_SIM_THEME"] = theme
        subprocess.run([sim_bin, tmp], check=True, env=env)

        ppms = sorted(glob.glob(os.path.join(tmp, "*.ppm")))
        if len(ppms) != 12:
            raise RuntimeError(f"Expected 12 PPMs, got {len(ppms)}")

        # Clean up legacy *_deck.png duplicates (single canonical theme now)
        for stale in glob.glob(os.path.join(OUT_DIR, "*_deck.png")):
            os.remove(stale)

        converter = shutil.which("magick") or shutil.which("convert")
        if converter:
            for ppm in ppms:
                png = os.path.join(out_dir, os.path.basename(ppm).replace(".ppm", ".png"))
                subprocess.run([converter, ppm, png], check=True)
        else:
            from PIL import Image

            for ppm in ppms:
                png = os.path.join(out_dir, os.path.basename(ppm).replace(".ppm", ".png"))
                Image.open(ppm).save(png)

    print(f"REAL_FIRMWARE_SCREENSHOTS_OK ({len(ppms)} PNGs -> {out_dir})")


if __name__ == "__main__":
    main()
