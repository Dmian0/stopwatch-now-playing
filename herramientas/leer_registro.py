#!/usr/bin/env python3
"""Lee el registro (puerto serie USB) del reloj y lo guarda en un archivo mientras llega.

Uso:
    python3 herramientas/leer_registro.py [segundos] [archivo]     # por defecto: 300 s, registro.txt

Notas:
- Solo LEE: abre el puerto sin tocar las líneas DTR/RTS. Si se mueven (como hace esptool para reiniciar),
  el ESP32-S3 puede quedar en modo descarga.
- Guarda todo en vivo, así se puede revisar a media prueba (p. ej. con grep) sin esperar a que termine.
- Si el reloj se reinicia o se desconecta, vuelve a abrir el puerto solo.
- El firmware nunca bloquea si nadie lee el puerto (Serial.setTxTimeoutMs(0)), así que leerlo o no
  leerlo no cambia el comportamiento del reloj.
"""
import glob
import os
import sys
import time


def puerto():
    p = sorted(glob.glob("/dev/cu.usbmodem*")) + sorted(glob.glob("/dev/ttyACM*"))
    return p[0] if p else None


def main():
    segundos = float(sys.argv[1]) if len(sys.argv) > 1 else 300
    salida = sys.argv[2] if len(sys.argv) > 2 else "registro.txt"
    ruta = puerto()
    if not ruta:
        sys.exit("No encuentro el reloj por USB.")
    fd = None
    fin = time.time() + segundos
    with open(salida, "ab", buffering=0) as out:
        while time.time() < fin:
            if fd is None:
                try:
                    fd = os.open(ruta, os.O_RDONLY | os.O_NOCTTY | os.O_NONBLOCK)
                except OSError:
                    time.sleep(0.5)
                    continue
            try:
                datos = os.read(fd, 4096)
                if datos:
                    out.write(datos)
                else:
                    time.sleep(0.05)
            except BlockingIOError:
                time.sleep(0.05)
            except OSError:  # reinicio o desconexión: reabrir
                os.close(fd)
                fd = None
                time.sleep(0.5)
    print(f"Registro guardado en {salida}")


if __name__ == "__main__":
    main()
