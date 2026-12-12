#!/bin/zsh
# Compila y sube un sketch al M5Stack StopWatch.
# Uso: herramientas/subir.sh [carpeta_sketch]   (por defecto: reloj)
# Antes: reloj en modo descarga (mantener botón de encendido ~2 s hasta que el LED verde parpadee).
# Después: un clic al botón de encendido para que arranque.
set -e
cd "$(dirname "$0")/.."
SKETCH=${1:-reloj}
FQBN=m5stack:esp32:m5stack_stopwatch:DebugLevel=warn
PORT=$(ls /dev/cu.usbmodem* 2>/dev/null | head -1)
[ -z "$PORT" ] && { echo "No encuentro el reloj por USB"; exit 1; }
arduino-cli compile -b $FQBN --output-dir "$SKETCH/build" "$SKETCH"
arduino-cli upload -b $FQBN -p "$PORT" --input-dir "$SKETCH/build" "$SKETCH"
echo "Listo. Da un clic al botón de encendido."
