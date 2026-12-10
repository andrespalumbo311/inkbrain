#!/usr/bin/env python3
"""Rasterize crisp Lucide-style SVGs into 2-bit (3-tone AA) C++ arrays for firmware flash."""

import os
import subprocess
import tempfile

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_H = os.path.join(REPO_ROOT, "firmware", "inkbrain", "src", "ui_icons_aa.h")

SVG_ICONS = {
    # 32x32 large icons (stroke-width 2.0 on 24x24 viewBox -> ~2.6px crisp stroke at 32px)
    "MIC_32": (32, """
      <path d="M12 2a3 3 0 0 0-3 3v7a3 3 0 0 0 6 0V5a3 3 0 0 0-3-3Z"/>
      <path d="M19 10v2a7 7 0 0 1-14 0v-2"/>
      <line x1="12" x2="12" y1="19" y2="22"/>
      <line x1="8" x2="16" y1="22" y2="22"/>
    """),
    "SYNC_32": (32, """
      <path d="M21 12a9 9 0 0 0-9-9 9.75 9.75 0 0 0-6.74 2.74L3 8"/>
      <path d="M3 3v5h5"/>
      <path d="M3 12a9 9 0 0 0 9 9 9.75 9.75 0 0 0 6.74-2.74L21 16"/>
      <path d="M16 16h5v5"/>
    """),
    "ASK_32": (32, """
      <path d="M21 15a2 2 0 0 1-2 2H7l-4 4V5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2z"/>
      <path d="M9.8 7.8a2.25 2.05 0 0 1 4.45.65c0 1.35-2.25 1.75-2.25 2.65"/>
      <circle cx="12" cy="13.75" r="1.15" fill="black" stroke="none"/>
    """),
    "FOLDER_32": (32, """
      <path d="M20 20a2 2 0 0 0 2-2V8a2 2 0 0 0-2-2h-7.9a2 2 0 0 1-1.69-.9L9.6 3.9A2 2 0 0 0 7.93 3H4a2 2 0 0 0-2 2v13a2 2 0 0 0 2 2Z"/>
    """),
    "FILE_32": (32, """
      <path d="M15 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V7Z"/>
      <path d="M14 2v4a2 2 0 0 0 2 2h4"/>
      <path d="M8 13h8"/>
      <path d="M8 17h6"/>
    """),
    "STOP_32": (32, """
      <rect x="4" y="4" width="16" height="16" rx="3" fill="black"/>
    """),
    "MARK_32": (32, """
      <path d="m19 21-7-4-7 4V5a2 2 0 0 1 2-2h10a2 2 0 0 1 2 2v16z"/>
    """),
    # 18x18 small icons + crisp UI glyphs (bigger 26x16 battery, chevrons, triangles, arrows)
    "CAL_18": (18, """
      <rect width="18" height="16" x="3" y="5" rx="2"/>
      <line x1="16" x2="16" y1="2" y2="6"/>
      <line x1="8" x2="8" y1="2" y2="6"/>
      <line x1="3" x2="21" y1="10" y2="10"/>
    """),
    "BAT_24": (24, """
      <rect width="18" height="11" x="2" y="6.5" rx="2"/>
      <line x1="22" x2="22" y1="9.5" y2="14.5" stroke-width="2.5"/>
      <rect width="11" height="5" x="5" y="9.5" rx="1" fill="black" stroke="none"/>
    """),
    "BT_18": (18, """
      <path d="m7 7 10 10-5 5V2l5 5L7 17"/>
    """),
    "WIFI_18": (18, """
      <path d="M12 20h.01"/>
      <path d="M2 8.82a15 15 0 0 1 20 0"/>
      <path d="M5 12.859a10 10 0 0 1 14 0"/>
      <path d="M8.5 16.429a5 5 0 0 1 7 0"/>
    """),
    "CHIP_18": (18, """
      <rect width="12" height="12" x="6" y="6" rx="2"/>
      <rect width="4" height="4" x="10" y="10" rx="0.5"/>
      <path d="M9 2v4M15 2v4M9 18v4M15 18v4M2 9h4M2 15h4M18 9h4M18 15h4"/>
    """),
    "FOLDER_18": (18, """
      <path d="M20 20a2 2 0 0 0 2-2V8a2 2 0 0 0-2-2h-7.9a2 2 0 0 1-1.69-.9L9.6 3.9A2 2 0 0 0 7.93 3H4a2 2 0 0 0-2 2v13a2 2 0 0 0 2 2Z"/>
    """),
    "ASK_18": (18, """
      <path d="M21 15a2 2 0 0 1-2 2H7l-4 4V5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2z"/>
      <path d="M9.8 7.8a2.25 2.05 0 0 1 4.45.65c0 1.35-2.25 1.75-2.25 2.65"/>
      <circle cx="12" cy="13.85" r="1.25" fill="black" stroke="none"/>
    """),
    "CHECK_16": (16, """
      <path d="M20 6 9 17l-5-5"/>
    """),
    "CHEV_DOWN_14": (14, """
      <path d="m5 9 7 7 7-7"/>
    """),
    "CHEV_UP_14": (14, """
      <path d="m5 15 7-7 7 7"/>
    """),
    "TRI_LEFT_10": (10, """
      <polygon points="18,4 6,12 18,20" fill="black" stroke="none"/>
    """),
    "TRI_UP_16": (16, """
      <polygon points="12,5 21,19 3,19" fill="black" stroke="none"/>
    """),
    "TRI_DOWN_16": (16, """
      <polygon points="12,19 21,5 3,5" fill="black" stroke="none"/>
    """),
    "ARROW_LEFT_16": (16, """
      <path d="m12 19-7-7 7-7"/>
      <path d="M19 12H5"/>
    """),
    "ARROW_RIGHT_16": (16, """
      <path d="M5 12h14"/>
      <path d="m12 5 7 7-7 7"/>
    """),
    "SYNC_18": (18, """
      <path d="M21 12a9 9 0 0 0-9-9 9.75 9.75 0 0 0-6.74 2.74L3 8"/>
      <path d="M3 3v5h5"/>
      <path d="M3 12a9 9 0 0 0 9 9 9.75 9.75 0 0 0 6.74-2.74L21 16"/>
      <path d="M16 16h5v5"/>
    """),
    # Astro Diner (Space-Age / Googie) 2-bit AA icons
    "STAR4_14": (14, """
      <path d="M12 2 L14.6 9.4 L22 12 L14.6 14.6 L12 22 L9.4 14.6 L2 12 L9.4 9.4 Z" fill="black" stroke="none"/>
    """),
    "STAR4_18": (18, """
      <path d="M12 1.5 L14.7 9.3 L22.5 12 L14.7 14.7 L12 22.5 L9.3 14.7 L1.5 12 L9.3 9.3 Z" fill="black" stroke="none"/>
    """),
    "ATOM_ORBIT_64": (64, """
      <ellipse cx="12" cy="12" rx="10.2" ry="4.4" transform="rotate(32 12 12)" stroke-width="1.35"/>
      <ellipse cx="12" cy="12" rx="10.2" ry="4.4" transform="rotate(-32 12 12)" stroke-width="1.35"/>
      <circle cx="12" cy="12" r="2.3" fill="black" stroke="none"/>
    """),
}


def rasterize_icon(name: str, size: int, body: str) -> bytes:
    stroke_w = "2.3" if size <= 18 else "2.1"
    svg = (
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" '
        f'viewBox="0 0 24 24" fill="none" stroke="black" stroke-width="{stroke_w}" '
        f'stroke-linecap="round" stroke-linejoin="round">{body}</svg>'
    )
    with tempfile.TemporaryDirectory() as tmp:
        svg_path = os.path.join(tmp, f"{name}.svg")
        pgm_path = os.path.join(tmp, f"{name}.pgm")
        with open(svg_path, "w") as f:
            f.write(svg)
        subprocess.run(
            ["magick", "-background", "white", svg_path, "-alpha", "remove", "-colorspace", "Gray", "-depth", "8", pgm_path],
            check=True,
        )
        with open(pgm_path, "rb") as f:
            data = f.read()
    # Parse P5 binary PGM header
    idx = 0
    tokens = []
    while len(tokens) < 4:
        while idx < len(data) and data[idx] in b" \t\r\n":
            idx += 1
        if data[idx:idx + 1] == b"#":
            while idx < len(data) and data[idx] != 10:
                idx += 1
            continue
        start = idx
        while idx < len(data) and data[idx] not in b" \t\r\n":
            idx += 1
        tokens.append(data[start:idx])
    idx += 1  # single whitespace byte after maxval
    raw = data[idx:]
    assert len(raw) == size * size, f"{name}: expected {size*size}, got {len(raw)}"

    # Pack 4 pixels per byte (2 bits/pixel: 0=transparent, 1=AA gray, 2=solid fg)
    packed = bytearray((size * size + 3) // 4)
    for i, lum in enumerate(raw):
        alpha = 255 - lum  # black ink on white background
        if alpha >= 152:
            val = 2
        elif alpha >= 56:
            val = 1
        else:
            val = 0
        packed[i >> 2] |= (val << ((3 - (i & 3)) * 2))
    return bytes(packed)


def main() -> None:
    lines = [
        "#pragma once",
        "#include <cstdint>",
        "",
        "// Auto-generated 2-bit (3-tone AA) SVG icon bitmaps (generated by tools/gen_icons.py).",
        "// Encoding: 2 bits/pixel (MSB first): 0 = transparent, 1 = AA gray edge, 2 = solid foreground.",
        "",
        "struct UiIconAA {",
        "  uint8_t size;",
        "  const uint8_t* data;",
        "};",
        "",
    ]
    total_bytes = 0
    for name, (size, body) in SVG_ICONS.items():
        packed = rasterize_icon(name, size, body)
        total_bytes += len(packed)
        hex_vals = ", ".join(f"0x{b:02X}" for b in packed)
        lines.append(f"static const uint8_t ICON_AA_{name}_DATA[{len(packed)}] = {{{hex_vals}}};")
        lines.append(f"static constexpr UiIconAA ICON_AA_{name} = {{{size}, ICON_AA_{name}_DATA}};")
        lines.append("")

    with open(OUT_H, "w") as f:
        f.write("\n".join(lines))
    print(f"GENERATED {OUT_H} ({len(SVG_ICONS)} icons, {total_bytes} bytes in Flash)")


if __name__ == "__main__":
    main()
