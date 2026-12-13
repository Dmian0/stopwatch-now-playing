#!/usr/bin/env python3
"""Saves exactly what the watch is showing as a PNG image, over USB.

Usage:
    python3 herramientas/captura.py name.png [--circulo]

--circulo  makes the corners outside the round screen transparent (for the README).

It sends 'CFG CAPTURA'; the watch answers with the next frame line by line ("IMG <y> <base64 RGB565>").
Like configurar.py, it opens the port without touching DTR/RTS (that would reboot the watch into download mode).
Needs Pillow: pip3 install pillow
"""
import base64
import glob
import os
import select
import sys
import termios
import time

from PIL import Image, ImageDraw


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    salida = sys.argv[1]
    circulo = "--circulo" in sys.argv
    puertos = sorted(glob.glob("/dev/cu.usbmodem*")) + sorted(glob.glob("/dev/ttyACM*"))
    if not puertos:
        sys.exit("Watch not found over USB.")
    fd = os.open(puertos[0], os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    attrs = termios.tcgetattr(fd)
    attrs[0] = attrs[1] = attrs[3] = 0
    attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
    attrs[4] = attrs[5] = termios.B115200
    termios.tcsetattr(fd, termios.TCSANOW, attrs)
    os.write(fd, b"\nCFG CAPTURA\n")

    ancho = alto = 0
    filas = {}
    buf = b""
    limite = time.time() + 20
    terminado = False
    while time.time() < limite and not terminado:
        r, _, _ = select.select([fd], [], [], 0.2)
        if not r:
            continue
        try:
            buf += os.read(fd, 65536)
        except BlockingIOError:
            continue
        while b"\n" in buf:
            linea, buf = buf.split(b"\n", 1)
            linea = linea.strip()
            if linea.startswith(b"IMG_INICIO"):
                _, a, b = linea.split()
                ancho, alto = int(a), int(b)
                filas = {}
            elif linea.startswith(b"IMG_FIN"):
                terminado = True
                break
            elif linea.startswith(b"IMG ") and ancho:
                try:
                    _, y, datos = linea.split(b" ", 2)
                    filas[int(y)] = base64.b64decode(datos)
                except ValueError:
                    pass
    os.close(fd)
    if not terminado or len(filas) < alto:
        sys.exit(f"Incomplete capture ({len(filas)}/{alto} rows). Try again.")

    img = Image.new("RGB", (ancho, alto))
    px = img.load()
    for y in range(alto):
        fila = filas[y]
        for x in range(ancho):
            v = (fila[2 * x] << 8) | fila[2 * x + 1]  # RGB565 big-endian (the sprite stores it swapped)
            r5, g6, b5 = v >> 11, (v >> 5) & 63, v & 31
            px[x, y] = (r5 * 255 // 31, g6 * 255 // 63, b5 * 255 // 31)
    if circulo:
        mascara = Image.new("L", (ancho * 4, alto * 4), 0)
        ImageDraw.Draw(mascara).ellipse((0, 0, ancho * 4 - 1, alto * 4 - 1), fill=255)
        img.putalpha(mascara.resize((ancho, alto), Image.LANCZOS))
    img.save(salida)
    print(f"Saved {salida} ({ancho}x{alto})")


if __name__ == "__main__":
    main()
