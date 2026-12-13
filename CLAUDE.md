# StopWatch Now Playing — guía para agentes

Firmware (Arduino, C++) para el **M5Stack StopWatch** (ESP32-S3, AMOLED redonda táctil) que lo convierte en un
tablero de música: Spotify por su Web API y bocinas Sonos por la red local. Configuración desde el celular.

Lee también: [docs/ARQUITECTURA.md](docs/ARQUITECTURA.md) (cómo está hecho), [PENDIENTES.md](PENDIENTES.md)
(qué falta) y [CHANGELOG.md](CHANGELOG.md) (qué se hizo). El [README](README.md) es para personas usuarias.

## Cómo se trabaja en este proyecto

- **Idioma:** todo en español (código, comentarios, commits, documentos y conversación).
- **El dueño no escribe código.** El agente programa; al dueño se le pregunta solo por funciones, diseño y
  decisiones de producto. Las decisiones técnicas las toma el agente, explicándolas en lenguaje simple.
- **Antes de programar algo visual**, mostrar una **vista previa en HTML** (un artifact/canvas de claude.ai) y
  esperar su visto bueno. Los textos del reloj se **miden con las fuentes reales** antes de subir (ver abajo).
- **No subir nada al reloj sin OK explícito.** Pedir que lo ponga en modo descarga y avisar qué probar.
- **Un commit + push por cada cambio probado en el reloj** y confirmado por el dueño. Lo no probado se queda
  en commits locales. Commits **sin** `Co-Authored-By` ni atribución a Claude. El repo usa el correo
  `noreply` de GitHub (configurado en `git config` local; no cambiarlo).
- **Nunca datos personales en el repo** (es público): ni Client ID, ni nombres de redes WiFi, ni IPs de la
  casa, ni nombres de la persona. Revisar antes de cada commit, por ejemplo:
  `git ls-files | xargs grep -lE "<client id>|<red wifi>|<ip de casa>|<nombre>"` (con los valores reales, sin escribirlos en archivos).
- **Sub-agentes:** preguntar antes con qué modelo lanzarlos (Haiku para tareas mecánicas, Sonnet cuando hace
  falta criterio). Darles el **síntoma y los datos**, nunca la conclusión.
- **Diagnóstico:** no proponer arreglos sin demostrar la causa. Preguntar qué estaba haciendo la persona,
  probar primero su pista, reproducir su caso real, un cambio a la vez, y tratar el dato que contradice la
  hipótesis como la pista principal. Ejemplo real: el reloj se "trababa" y se culpó al WiFi por un patrón de
  tiempo; la persona dijo que pasaba al cambiar de bocina, y la causa era la respuesta 204 (ver trampas).

## Compilar, subir y leer el registro

- Herramientas: `arduino-cli`, core `m5stack:esp32` 3.3.10, M5Unified 0.3.1, M5GFX 0.3.1, ArduinoJson 7.4.3.
  Placa (FQBN): `m5stack:esp32:m5stack_stopwatch`.
- **Compilar y subir:** `herramientas/subir.sh` (compila `reloj/` con `DebugLevel=warn` y sube).
  Solo compilar: `arduino-cli compile -b m5stack:esp32:m5stack_stopwatch:DebugLevel=warn --output-dir reloj/build reloj`.
- **Modo descarga (lo hace la persona):** con USB, mantener el botón de encendido ~2 s hasta que el LED verde
  **parpadee** (LED fijo = encendido normal). **Después de subir, un clic al botón de encendido** para
  arrancar: el reinicio automático deja el reloj en modo descarga.
- **Registro:** `python3 herramientas/leer_registro.py 600 registro.txt` (en segundo plano) y revisar con
  `grep`. El firmware imprime: eventos de gestos, órdenes con código HTTP y milisegundos, errores de Spotify
  con su cuerpo, `rendimiento:` cada 2 s (tiempo de cuadro, batería), cambios de dispositivo, Sonos.
  **No** abrir el puerto moviendo DTR/RTS: reinicia el chip en modo descarga.
- Respaldo del firmware de fábrica: carpeta `respaldo_fabrica/` (fuera de git). Leer la flash con
  `esptool --no-stub` (con stub se cuelga cerca de 0x210000).

## Trampas conocidas (cada una costó horas)

| Síntoma | Causa y regla |
|---|---|
| Pantalla negra al arrancar, táctil y botones sí funcionan | Esperar ~1.5 s antes de `M5.begin()` (el chip de energía no alimentó la pantalla: M5GFX registra `power_on stopped`) |
| Pantalla negra aunque se dibuja | La pantalla usa memoria intermedia: llamar `M5.Display.display()` tras `pushSprite` |
| El reloj se traba si está conectado por USB sin nadie leyendo | `Serial.setTxTimeoutMs(0)`; si no, cada mensaje espera hasta ~2 s |
| Órdenes atoradas minutos, luego se cae el WiFi y salen órdenes viejas | **No leer el cuerpo de respuestas 204** (`HTTPClient::getString()` espera hasta que se cierre la conexión; Spotify responde 204 al transferir y al cambiar volumen) |
| Conexión segura que tarda minutos | Por defecto el saludo TLS espera 120 s y cada lectura 30 s: usar `setHandshakeTimeout(6)` y `setTimeout(6000)` |
| Bocina Sonos: 403 "Restricted device" | Spotify no acepta órdenes para Sonos ni lo lista en `/me/player/devices`: el reloj lo controla por UPnP (puerto 1400) a la **coordinadora** del grupo |
| Sonos ignora aleatorio/repetir (responde 200) | Con Spotify Connect (fuente `x-sonos-vli`) los maneja Spotify. Solo funcionan en **modo Sonos** (cola propia, `x-rincon-queue`) |
| Portadas del Sonos no aparecen | Llegan `chunked`, sin tamaño: leer con `HTTPClient::writeToStream` |
| Aleatorio "se marca y se desmarca" | La orden debe llevar el valor elegido al tocar; no leerlo al ejecutarla (una consulta lo pisa) |
| Toques en la parte baja no entran | Caen 25-40 px por debajo de lo dibujado: `corregirY()` en `entrada.cpp` (21 % de la distancia al centro) |
| Deslizamientos se registran como toques | Cuadros lentos = el táctil se lee poco. Medir con `rendimiento:`; no oscurecer la pantalla píxel por píxel en cada cuadro |
| Texto cortado o caracteres en blanco | Medir el ancho con las fuentes VLW (ver abajo); los caracteres fuera de `CHARSET` de `herramientas/hacer_fuentes.py` no existen |
| 403 "Insufficient client scope" | Falta un permiso en `ALCANCES` (`configuracion.cpp` y `herramientas/configurar.py`); hay que volver a iniciar sesión |
| Reinicios "Brownout detector was triggered" | Sin causa confirmada (pasó con batería al 100 % y USB). Vigilar `rendimiento:` (voltaje) |

## Spotify y Sonos: lo esencial

- Cada usuario usa **su propia app** de Spotify (tier Personal: máx. 5 usuarios, dueño con Premium).
  Inicio de sesión PKCE sin Client Secret. Redirect URI: `https://dmian0.github.io/stopwatch-now-playing/callback.html`
  (página puente en `docs/`, GitHub Pages) y `http://127.0.0.1:8888/callback` para el script de USB.
- Cambios de la API de 2026 verificados en la [guía de febrero](https://developer.spotify.com/documentation/web-api/tutorials/february-2026-migration-guide)
  y el [changelog de diciembre](https://developer.spotify.com/documentation/web-api/references/changes/december-2026):
  "Me gusta" es `PUT/DELETE /me/library?uris=`; en playlists `tracks` pasó a `items`. Verificar contra la
  documentación antes de usar un endpoint nuevo.
- Sonos: descubrimiento SSDP, topología con `GetZoneGroupState`, órdenes y volumen de grupo a la
  coordinadora, `Previous` con error 701 → reiniciar canción. Modo Sonos = ShareLink (como SoCo).

## Medir textos antes de subir

Las fuentes son VLW generadas con `herramientas/hacer_fuentes.py` (Inter y Space Grotesk). Para medir un
texto, leer los anchos de avance del `.h` correspondiente en `reloj/src/fuentes/` y sumarlos (formato VLW:
encabezado de 24 bytes y 28 bytes por glifo, big-endian; el 4.º entero es el avance). La pantalla es redonda:
cerca del borde de arriba o de abajo cabe menos.
