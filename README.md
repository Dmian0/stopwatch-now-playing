# StopWatch Now Playing

Convierte el **M5Stack StopWatch** (ESP32-S3, pantalla AMOLED redonda táctil) en un mini tablero de música: portada, canción, artista y progreso, controlado con gestos, una rueda de volumen y los dos botones del reloj. Funciona con Spotify.

> **Estado (v0.1, en desarrollo):** la interfaz completa ya funciona en el reloj con canciones de prueba. La conexión con Spotify es el siguiente paso.

Proyecto independiente: no está afiliado ni respaldado por Spotify ni por M5Stack.

## Qué hace

Tres vistas, que se cambian deslizando ↑ / ↓ (los puntos de la izquierda marcan cuál está activa):

1. **Reproduciendo:** portada, título, artista y tiempo. El progreso es un anillo alrededor del borde.
2. **A continuación:** las siguientes 3 canciones; toca una para reproducirla.
3. **Sonando en:** tus dispositivos (bocina, computadora, teléfono); toca uno para pasar la música ahí.

| En la pantalla | Acción |
|---|---|
| Girar el dedo en cualquier parte | Volumen (horario sube, antihorario baja) |
| Toque | Pausa / play |
| Mantener | Me gusta ♥ |
| Deslizar ← / → | Siguiente / anterior |
| Deslizar ↑ / ↓ | Cambiar de vista |

| Botón | Clic | Doble clic | Mantener |
|---|---|---|---|
| **G1** | Pausa / play | Me gusta ♥ | Siguiente vista |
| **G2** | Siguiente | Anterior | Bloquear / desbloquear el táctil |

Cada acción confirma con una vibración corta.

## Lo que necesitas

- Un **M5Stack StopWatch** (SKU C152) y un cable USB-C **de datos**
- Una computadora (las instrucciones son para macOS; en Linux o Windows es lo mismo con `arduino-cli`)
- Para la parte de Spotify (próximamente): cuenta **Premium**, necesaria para que la API controle la reproducción

## Instalación paso a paso

**1. Instala `arduino-cli`** (en macOS con Homebrew):

```sh
brew install arduino-cli
```

**2. Agrega las placas de M5Stack y las librerías:**

```sh
arduino-cli config init
arduino-cli config add board_manager.additional_urls https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json
arduino-cli core update-index
arduino-cli core install m5stack:esp32
arduino-cli lib install M5Unified M5GFX
```

Probado con: core `m5stack:esp32` 3.3.10, M5Unified 0.3.1, M5GFX 0.3.1.

**3. (Recomendado) Respalda el firmware de fábrica** antes de subir nada. Con el reloj en modo descarga (paso 4):

```sh
ESPTOOL=~/Library/Arduino15/packages/m5stack/tools/esptool_py/*/esptool
mkdir -p respaldo_fabrica
for i in $(seq 0 15); do
  $ESPTOOL --port /dev/cu.usbmodem* --no-stub --after no-reset \
    read-flash $((i*1048576)) 1048576 respaldo_fabrica/parte$i.bin
done
cat respaldo_fabrica/parte*.bin > respaldo_fabrica/fabrica_16MB.bin
```

Para restaurarlo: `$ESPTOOL --port /dev/cu.usbmodem* write-flash 0 respaldo_fabrica/fabrica_16MB.bin`. También puedes restaurarlo con [M5Burner](https://docs.m5stack.com/en/guide/restore_factory/stopwatch), la herramienta oficial. La carpeta `respaldo_fabrica/` está en `.gitignore`, porque el respaldo contiene datos de tu aparato.

**4. Pon el reloj en modo descarga:** conéctalo por USB y mantén el botón de encendido unos 2 segundos hasta que el LED verde **parpadee**. LED fijo significa que está encendido normal.

**5. Compila y sube:**

```sh
herramientas/subir.sh
```

**6. Da un clic al botón de encendido** para que arranque. La pantalla aparece a los ~1.5 s.

## Estructura

```
reloj/                     firmware (Arduino)
  reloj.ino                arranque, bucle y reacción a eventos
  src/config.h             ajustes del hardware (botones, vibración, brillo)
  src/entrada.*            táctil (rueda, deslizar, toque, mantener) y botones
  src/pantalla.*           dibujo de las vistas
  src/modelo.*             estado de reproducción + ReproductorDemo (datos de prueba)
  src/secretos.ejemplo.h   plantilla de WiFi y Spotify (copiar a secretos.h)
  src/fuentes/             Inter y Space Grotesk convertidas a VLW (OFL)
herramientas/
  subir.sh                 compila y sube al reloj
  hacer_fuentes.py         regenera las fuentes (requiere Pillow)
pruebas/
  BarGraph/                ejemplo oficial de M5GFX
  diagnostico_pantalla/    prueba de dibujo directo y con lienzo
```

## Notas del hardware (aprendidas probando)

Útiles si programas tu propio firmware para el StopWatch:

- **Espera ~1.5 s antes de `M5.begin()`.** Si inicias de inmediato, el chip de energía no termina de alimentar la pantalla: M5GFX registra `power_on stopped after board confirmation` y la pantalla queda negra, aunque el táctil y los botones funcionen.
- **La pantalla usa memoria intermedia:** después de `pushSprite` llama a `M5.Display.display()`.
- La pantalla reporta **468×468** (centro 234); el área visible es redonda.
- **Después de subir, un clic al botón de encendido:** el reinicio automático deja el reloj en modo descarga.
- Botones en M5Unified: `BtnA` = GPIO2 = **G2**, `BtnB` = GPIO1 = **G1**.
- Vibración: `M5.Power.setVibration(nivel)`.
- Para bordes suaves usa `fillSmoothCircle`, `fillSmoothRoundRect` o `drawWideLine`; `fillCircle` y `fillArc` se ven escalonados.
- WiFi solo de 2.4 GHz. En el hotspot del iPhone activa "Maximizar compatibilidad".
- El pin trasero `BAT` venía mal rotulado en la v1.0 (en realidad es entrada de 5 V): no conectes nada ahí.
- `esptool` con stub se cuelga al **leer** la flash cerca de 0x210000; para leer usa `--no-stub`.

## Spotify (próximamente)

- El reloj hablará directo con la Web API de Spotify por WiFi, sin depender de que tu computadora esté encendida.
- El inicio de sesión (Authorization Code con PKCE) se hará una sola vez con un script en tu computadora, que guarda el token en el reloj por USB.
- Cada quien crea su propia app en el [Spotify Developer Dashboard](https://developer.spotify.com/dashboard): nombre, descripción y Redirect URI `http://127.0.0.1:8888/callback`. Las apps nuevas entran en el **tier Personal** (antes "modo desarrollo"; uso personal y no comercial): como máximo 5 usuarios, y el dueño necesita Premium.
- Verificado con la [guía de migración de febrero de 2026](https://developer.spotify.com/documentation/web-api/tutorials/february-2026-migration-guide) y el [changelog de diciembre de 2026](https://developer.spotify.com/documentation/web-api/references/changes/december-2026): siguen disponibles en el tier Personal los endpoints de `/me/player` (play, pausa, siguiente, anterior, volumen, cola, dispositivos, transferir) y `PUT /me/library` para "Me gusta".

## Licencia

[MIT](LICENSE). Las fuentes Inter y Space Grotesk se distribuyen con la SIL Open Font License 1.1.
