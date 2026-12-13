# StopWatch Now Playing

Convierte el **M5Stack StopWatch** (ESP32-S3, pantalla AMOLED redonda táctil) en un mini tablero de música: portada, canción, artista y progreso, controlado con gestos, una rueda de volumen y los dos botones del reloj. Funciona con Spotify.

> **Estado (en desarrollo):** funciona con Spotify (canción, portada, cola, me gusta, play/pausa, siguiente/anterior, volumen, cambiar dispositivo) y controla bocinas **Sonos directo por la red local**. Se configura **desde el celular, sin computadora** (WiFi + inicio de sesión en Spotify con códigos QR).

Proyecto independiente: no está afiliado ni respaldado por Spotify ni por M5Stack.

## 🤖 Instálalo con tu agente de IA

¿Prefieres no hacerlo a mano? En **[docs/INSTALAR_CON_IA.md](docs/INSTALAR_CON_IA.md)** hay un prompt listo para copiar y pegar en tu agente de IA (por ejemplo, Claude Code). El agente instala las herramientas, compila y sube el firmware a tu reloj, y te guía en los pasos que solo tú puedes hacer: crear tu app de Spotify, poner el reloj en modo descarga y escanear los QR.

## Qué hace

Cuatro vistas, que se cambian deslizando ↑ / ↓ (los puntos de la izquierda marcan cuál está activa):

1. **Reproduciendo:** portada, título, artista y tiempo. El progreso es un anillo alrededor del borde.
2. **A continuación:** las siguientes 3 canciones; toca una para reproducirla.
3. **Sonando en:** tus dispositivos (bocina, computadora, teléfono); toca uno para pasar la música ahí.
4. **Mis playlists:** lo que escuchaste recientemente, "Tus Me gusta" y tus playlists, con miniatura. Toca una para ponerla a sonar. Arriba, botones de aleatorio y repetir.

Arriba al centro se ve la **batería** (verde con rayo al cargar, roja debajo de 15 %). Sin configurar, el reloj ofrece un **demo con recorrido** que explica cada gesto y botón.

| En la pantalla | Acción |
|---|---|
| Girar el dedo empezando en la orilla | Volumen (horario sube, antihorario baja), como el bisel táctil de Wear OS |
| Toque | Pausa / play |
| Mantener | Me gusta ♥ |
| Deslizar ← / → | Siguiente / anterior |
| Deslizar ↑ / ↓ | Cambiar de vista |

| Botón | Clic | Doble clic | Mantener |
|---|---|---|---|
| **G1** | Pausa / play | Me gusta ♥ | Siguiente vista |
| **G2** | Siguiente | Anterior | Bloquear / desbloquear el táctil |
| **G1 + G2** | | | Tres segundos: volver a la configuración (WiFi o cuenta) |

Cada acción confirma con una vibración corta.

## Lo que necesitas

- Un **M5Stack StopWatch** (SKU C152) y un cable USB-C **de datos**
- Una computadora (las instrucciones son para macOS; en Linux o Windows es lo mismo con `arduino-cli`)
- Cuenta de Spotify **Premium** (la API solo controla la reproducción con Premium)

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

**6. Da un clic al botón de encendido** para que arranque. Verás **"Configura tu reloj"** con un código QR (y un botón **"Ver demo"** con un recorrido que explica cada gesto y botón).

**7. Crea tu app de Spotify:** en el [Developer Dashboard](https://developer.spotify.com/dashboard) haz clic en *Create app*, ponle nombre y descripción, y en **Redirect URIs** agrega `https://dmian0.github.io/stopwatch-now-playing/callback.html`. Guarda y copia el **Client ID** (el Client Secret no se usa). Más detalle, con un ejemplo, en [docs/INSTALAR_CON_IA.md](docs/INSTALAR_CON_IA.md#crear-tu-app-de-spotify-ejemplo-con-datos-inventados).

**8. Configura desde el celular:**
1. Escanea el QR del reloj con la cámara: el celular se une a la red del reloj (`StopWatch-XXXX`) y se abre su página.
2. Elige tu red WiFi (2.4 GHz), escribe la contraseña y pega tu Client ID.
3. El reloj se conecta y muestra un segundo QR. Con el celular en tu red de casa, escanéalo y toca **Iniciar sesión con Spotify**.
4. Al aceptar en Spotify, el celular y el reloj muestran **"¡Listo!"**.

Para cambiar de WiFi o de cuenta: mantén **G1 + G2** tres segundos.

**Alternativa por USB (desde la computadora):** `python3 herramientas/configurar.py` pide las redes, abre el navegador para iniciar sesión y guarda todo en el reloj. Requiere agregar también `http://127.0.0.1:8888/callback` como Redirect URI. Opciones: `--solo-wifi` y `--solo-spotify`.

## Estructura

```
reloj/                     firmware (Arduino)
  reloj.ino                arranque, bucle y reacción a eventos
  src/config.h             ajustes del hardware (botones, vibración, brillo)
  src/entrada.*            táctil (rueda, deslizar, toque, mantener) y botones
  src/pantalla.*           dibujo de las vistas
  src/modelo.*             estado de reproducción + ReproductorDemo (datos de prueba)
  src/configuracion.*      modo configuración: red propia, portal cautivo, inicio de sesión PKCE
  src/spotify.*            Spotify Web API (tarea de red en el núcleo 0)
  src/sonos.*              control local de bocinas Sonos (UPnP)
  src/imagenes.*           caché y descarga de portadas
  src/ajustes.*            configuración guardada en la memoria del reloj (NVS)
  src/fuentes/             Inter y Space Grotesk convertidas a VLW (OFL)
docs/
  callback.html            página puente de GitHub Pages para el inicio de sesión
  INSTALAR_CON_IA.md       guía y prompt para instalar con un agente de IA
herramientas/
  subir.sh                 compila y sube al reloj
  configurar.py            configuración alternativa por USB
  hacer_certificados.sh    regenera el paquete de autoridades raíz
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

## Cómo funciona la conexión con Spotify

- El reloj habla directo con la Web API de Spotify por WiFi, sin depender de una computadora. Valida los certificados con el paquete de autoridades raíz (`reloj/src/certificados.h`, se regenera con `herramientas/hacer_certificados.sh`).
- El inicio de sesión es Authorization Code con PKCE, sin Client Secret. El reloj guarda el token de renovación en su memoria (NVS) y lo renueva solo.
- La red corre en una tarea aparte (núcleo 0): las acciones se ven al instante en pantalla y se envían en segundo plano.
- Cada quien usa su propia app de Spotify. Las apps nuevas están en el **tier Personal** (antes "modo desarrollo"; uso personal, no comercial): como máximo 5 usuarios, y el dueño necesita Premium.
- Endpoints: `/me/player` (estado, play, pausa, siguiente, anterior, volumen, transferir), `/me/player/queue`, `/me/player/devices`, `/me/library` (me gusta). Verificado con la [guía de migración de febrero de 2026](https://developer.spotify.com/documentation/web-api/tutorials/february-2026-migration-guide) y el [changelog de diciembre de 2026](https://developer.spotify.com/documentation/web-api/references/changes/december-2026).
- **Sonos:** Spotify marca las bocinas Sonos como *Restricted device* y rechaza sus órdenes (HTTP 403). El reloj las detecta por SSDP, lee la topología de grupos y manda play/pausa/siguiente/anterior y volumen de grupo **directo a la coordinadora** por UPnP (puerto 1400), en ~50-100 ms. Requisito: misma red WiFi.
- **Sonos en "Sonando en":** Spotify no lista los dispositivos restringidos, así que el reloj agrega los grupos de Sonos que encuentra en la red y los marca como activos cuando la música suena ahí.
- **No se puede mandar la música a un Sonos desde el reloj.** Spotify no da identificador a los Sonos y no acepta órdenes para ellos ("no Web API commands will be accepted", [doc](https://developer.spotify.com/documentation/web-api/reference/get-information-about-the-users-current-playback)). La app de Spotify sí puede porque usa el protocolo interno de Spotify Connect. Hay que pasarla desde la app de Spotify; el reloj lo indica con un aviso.
- **Experimento (`pruebas/sonos_sharelink/`):** mandar la canción con la cuenta de Spotify propia del Sonos (como el ShareLink de SoCo) **sí suena**, pero **Spotify no se entera**: no aparece en `/me/player` ni en la app, y el reloj pierde la canción y la portada.
- **Limitaciones:** el iPhone no acepta cambios de volumen por la API.
- **Lección aprendida:** Spotify responde `204 No Content` al transferir y al cambiar el volumen. Leer el cuerpo de una respuesta 204 con `HTTPClient::getString()` bloquea hasta que se cierra la conexión (el bucle de lectura no tiene límite de tiempo), y eso atoraba la red del reloj por minutos. No leer el cuerpo en respuestas 204.

## Pendientes e ideas

- **Sonos: aleatorio, repetir y poner playlists.** No se puede por la vía actual: Spotify bloquea el Sonos y la bocina acepta `SetPlayMode` pero lo ignora cuando suena por Spotify Connect (probado). Hoy el reloj los muestra atenuados y avisa. La única vía es el "modo Sonos" de abajo.
- **"Modo Sonos" (para evaluar):** mandar la música al Sonos con su cuenta propia de Spotify (ver el experimento de arriba) y, mientras suene así, leer título, artista y portada **del Sonos** (`GetPositionInfo`) en lugar de Spotify. Se perdería la cola de Spotify, "Me gusta" y que la app de Spotify sepa qué suena. Pros: el reloj podría mandar música al Sonos. Contras: una segunda forma de funcionar dentro del reloj.
- Release v0.1.

## Licencia

[MIT](LICENSE). Las fuentes Inter y Space Grotesk se distribuyen con la SIL Open Font License 1.1.
