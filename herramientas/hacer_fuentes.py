#!/usr/bin/env python3
"""Genera fuentes suavizadas (.vlw) como cabeceras C para M5GFX.

Uso: python3 herramientas/hacer_fuentes.py <carpeta_con_ttf> <carpeta_salida>
Requiere Pillow. Fuentes: Inter y Space Grotesk (licencia OFL).
"""
import struct
import sys
from pathlib import Path

from PIL import ImageFont

# ASCII imprimible + Latin-1 + Latin Extended-A + comillas/guiones tipográficos
CHARSET = (
    list(range(0x20, 0x7F))
    + list(range(0xA0, 0x100))
    + list(range(0x100, 0x180))
    + [0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026]
    + [0x2190, 0x2191, 0x2192, 0x2193, 0x2665]  # flechas y corazón (recorrido del demo, avisos)
)

# nombre C, archivo, variante, tamaño px, caracteres (None = CHARSET)
FUENTES = [
    ("fuente_titulo", "SpaceGrotesk.ttf", b"Bold", 34, None),
    ("fuente_artista", "Inter.ttf", b"Regular", 26, None),
    ("fuente_chica", "Inter.ttf", b"Medium", 22, None),
    ("fuente_etiqueta", "Inter.ttf", b"Bold", 20, None),
    ("fuente_lista", "Inter.ttf", b"Medium", 24, None),
    ("fuente_numero", "SpaceGrotesk.ttf", b"Bold", 110, [ord(c) for c in " 0123456789%"]),
]


def vlw(ttf: Path, variante: bytes, size: int, chars):
    font = ImageFont.truetype(str(ttf), size)
    font.set_variation_by_name(variante)
    ascent, descent = font.getmetrics()
    glifos = []
    for cp in sorted(set(chars)):
        ch = chr(cp)
        if font.getmask(ch).size == (0, 0) and cp != 0x20:
            # Pillow devuelve vacío si no existe el glifo; lo omitimos
            if cp not in (0xA0,):
                continue
        mask, (ox, oy) = font.getmask2(ch, mode="L")
        w, h = mask.size
        bitmap = bytes(mask) if w and h else b""
        adv = int(round(font.getlength(ch)))
        glifos.append((cp, h, w, adv, ascent - oy, ox, bitmap))
    out = bytearray(struct.pack(">6i", len(glifos), 11, size, 0, ascent, descent))
    for cp, h, w, adv, dy, dx, _ in glifos:
        out += struct.pack(">7i", cp, h, w, adv, dy, dx, 0)
    for *_, bmp in glifos:
        out += bmp
    return bytes(out), len(glifos)


def main():
    src, dst = Path(sys.argv[1]), Path(sys.argv[2])
    dst.mkdir(parents=True, exist_ok=True)
    nombres = []
    for nombre, archivo, var, size, chars in FUENTES:
        data, n = vlw(src / archivo, var, size, chars or CHARSET)
        filas = ",".join(str(b) for b in data)
        (dst / f"{nombre}.h").write_text(
            f"// Generado por herramientas/hacer_fuentes.py: {archivo} {var.decode()} {size}px, {n} glifos\n"
            f"#pragma once\n#include <stdint.h>\n"
            f"static const uint8_t {nombre}[] = {{{filas}}};\n"
        )
        nombres.append(nombre)
        print(f"{nombre}: {n} glifos, {len(data) // 1024} KB")
    (dst / "fuentes.h").write_text(
        "#pragma once\n" + "".join(f'#include "{n}.h"\n' for n in nombres)
    )


if __name__ == "__main__":
    main()
