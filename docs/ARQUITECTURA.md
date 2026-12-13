# Arquitectura

Cómo está hecho el firmware y por qué. Para el flujo de trabajo y las trampas conocidas, ver [CLAUDE.md](../CLAUDE.md).

## Hardware

- **M5Stack StopWatch** (SKU C152, hardware v1.01): ESP32-S3R8 (2 núcleos, 8 MB PSRAM octal, 16 MB flash),
  pantalla AMOLED redonda CO5300 por QSPI que reporta **468×468** (centro 234), táctil CST820, chip de energía
  M5PM1, expansor M5IOE1, motor de vibración, IMU, RTC, batería de 450 mAh.
- **Botones:** M5Unified `BtnB` = GPIO1 = **G1** (arriba a la derecha, ~1:30); `BtnA` = GPIO2 = **G2**
  (arriba a la izquierda, ~10:30); el botón de encendido es aparte (clic = encender/reiniciar).
- Las librerías M5Unified/M5GFX detectan la placa solas; la pantalla usa un *framebuffer*.

## Estructura del código

```
reloj/reloj.ino      arranque, bucle principal, modos (Normal / Config / Demo), reacción a eventos,
                     recorrido del demo, G1+G2 para reconfigurar, medición de rendimiento y batería
reloj/src/
  config.h           constantes del hardware (botones, vibración, brillo, página puente)
  modelo.*           datos: Pista, Dispositivo, ElementoLista, EstadoReproduccion; interfaz Reproductor;
                     ReproductorDemo (canciones de prueba)
  spotify.*          ReproductorSpotify: Web API + decisión Spotify/Sonos + modo Sonos
  sonos.*            control local de Sonos por UPnP/SOAP (descubrimiento, grupos, órdenes, cola, modo)
  imagenes.*         caché de portadas en PSRAM con descarga en su propia tarea
  pantalla.*         dibujo de todas las pantallas en un lienzo de 468×468 en PSRAM
  entrada.*          táctil (toque, mantener, deslizar, rueda en la orilla) y botones (clic/doble/mantener)
  configuracion.*    modo configuración: red propia, portal cautivo, inicio de sesión PKCE
  ajustes.*          configuración guardada en NVS (redes, Client ID, token) y protocolo serie "CFG ..."
  certificados.h     autoridades raíz para TLS (generado por herramientas/hacer_certificados.sh)
  fuentes/           Inter y Space Grotesk en VLW (generado por herramientas/hacer_fuentes.py)
docs/callback.html   página puente (GitHub Pages) entre Spotify y el reloj
herramientas/        subir.sh, configurar.py (config por USB), leer_registro.py, generadores
pruebas/             programas y scripts de diagnóstico y experimentos (ver cada carpeta)
```

## Modos del reloj

| Modo | Cuándo | Qué corre |
|---|---|---|
| **Normal** | Configurado y sin pedido de configuración | `ReproductorSpotify` + caché de imágenes |
| **Config** | Sin configurar, o tras mantener **G1+G2** 3 s (bandera `modocfg` en NVS) | `Configuracion`: opciones → red propia → portal → inicio de sesión |
| **Demo** | Desde la pantalla del QR, botón "Ver demo" | `ReproductorDemo` + recorrido de 7 pasos; la configuración sigue activa por detrás |

G1+G2 3 s alterna: entra a Config (o sale, si ya estaba configurado). Entrar o salir de Config reinicia el
chip, para no mezclar el WiFi de configuración con el normal. Pasar de Config a Demo no reinicia.

## Tareas y núcleos

- **Núcleo 1 (loop de Arduino):** lee táctil y botones, aplica cambios optimistas, dibuja. Nunca hace red
  hacia internet.
- **Núcleo 0, tarea "spotify":** WiFi, Spotify Web API (TLS con conexión reutilizada), Sonos (HTTP local).
- **Núcleo 0, tarea "imagenes":** descarga y decodifica portadas (JPEG) a lienzos de 200 px y 52 px.
  Guarda los bytes de las últimas 6 descargas (para el otro tamaño) y no repite pedidos en camino.

### Datos compartidos

`ReproductorSpotify` tiene `comp_` (estado compartido, protegido con un mutex y un número de versión) y
`vista_` (copia que usa la interfaz, actualizada en `actualizar()` cuando cambia la versión). El progreso de
la canción avanza solo entre consultas (`posBase_ + tiempo transcurrido`).

### Órdenes

- La interfaz cambia `comp_` al instante (**optimista**) y mete una `Comando` en una cola de FreeRTOS.
- La orden **lleva el valor elegido** (p. ej. aleatorio/repetir en `valor`), no se lee al ejecutarla.
- La tarea de red: junta las órdenes pendientes, de varios play/pausa solo ejecuta el último, **descarta las
  de más de 5 s** (aviso "No se pudo enviar") y después consulta el estado.
- Ventanas para no pisar cambios del usuario: volumen y modo (aleatorio/repetir) se respetan 4 s.

## Quién reproduce: Spotify, Sonos por Connect o modo Sonos

En cada consulta (`consultarEstado`, cada 3 s sonando / 5 s en pausa, y 0.4 s después de una orden):

1. `GET /me/player`. Si Spotify reproduce en algún lado (`is_playing`), **manda Spotify**.
2. Si el dispositivo es **restringido** (un Sonos por Spotify Connect): se busca el grupo de Sonos por nombre
   y las órdenes y el volumen van **directo a la coordinadora** por UPnP. Aleatorio/repetir/playlists no se
   pueden (botones atenuados).
3. Si Spotify no reproduce (204 o en pausa) y un Sonos reproduce **su propia cola** (`x-rincon-queue`):
   **modo Sonos**. Canción, portada (`/getaa`, 640×640, http local), tiempo, cola (`Browse Q:0`), volumen y
   modo se leen de la bocina; "Me gusta" usa el `spotify:track:` que reporta.
4. Entrar al modo Sonos: tocar el Sonos en "Sonando en" (lleva canción actual + su playlist/álbum) o poner
   una playlist con el Sonos como destino (ShareLink: `RemoveAllTracksFromQueue`, `AddURIToQueue` con el
   servicio 3079 o 2311, `SetAVTransportURI` a la cola, `Seek`, `Play`).
5. Salir: elegir otro dispositivo → pausa el Sonos y `PUT /me/player/play?device_id=` con la misma playlist,
   canción y posición.

## Configuración desde el celular

1. (Si ya estaba configurado) pantalla de opciones: solo WiFi / todo / regresar.
2. Red propia `StopWatch-XXXX` con contraseña aleatoria de 8 dígitos dentro del QR (`WIFI:T:WPA;...`),
   DNS cautivo y servidor web en 192.168.4.1. Página A: redes vistas (solo 2.4 GHz), contraseña (vacía =
   conservar la guardada) y Client ID.
3. Conexión a la red de casa (20 s); se apaga la red propia. QR con `http://<ip>/`.
4. Página B: PKCE generado en el reloj (`code_verifier` aleatorio, reto SHA-256). `state = nonce~ip`.
   Spotify regresa a la página puente, que solo acepta IPs privadas y reenvía a `http://ip/callback`; el
   reloj cambia el código por el token (`POST /api/token`), lo guarda y reinicia.

Alternativa por USB: `herramientas/configurar.py` habla con `ajustes.cpp` por el puerto serie (`CFG PING`,
`WIFI_BORRAR`, `WIFI_AGREGAR <hex> <hex>`, `CLIENT_ID`, `TOKEN <hex>`, `REINICIAR`), en pedazos de 64 bytes.

## Lo guardado en el reloj (NVS, espacio `tablero`)

`nredes`, `rn0..4`/`rc0..4` (redes), `client` (Client ID), `refresh` (token de renovación; Spotify puede
rotarlo y se vuelve a guardar), `modocfg` (entrar a configuración al arrancar) y las preferencias de Ajustes:
`atn`, `tatn`, `bri`, `vib`, `col`. Subir firmware no lo borra.

## Interfaz

- Vistas (deslizar ↑/↓): **Reproduciendo**, **A continuación**, **Mis playlists**, **Sonando en**.
- Gestos: toque = pausa/play; mantener = me gusta; deslizar ←/→ = siguiente/anterior; **rueda = empezar a
  mover el dedo en la orilla** (radio ≥ 165 px) y girar; en listas largas la rueda desplaza la lista.
- Botones: G1 clic/doble/mantener = pausa/me gusta/vista; G2 = siguiente/anterior/bloquear táctil.
- Color principal: verde de Spotify `#1ED760` (`ACENTO` en `pantalla.cpp`).
- Arriba al centro: batería (gris, verde con rayo al cargar, roja < 15 %) y candado si el táctil está
  bloqueado. Etiqueta **SONOS** junto al tiempo en modo Sonos.
- Rendimiento medido: ~58-66 ms por cuadro en el tablero; redibujo cada 33 ms mientras hay dedo o
  animación, si no cada 250 ms.

## Seguridad

- TLS con paquete de autoridades raíz (no `setInsecure`). Tokens y contraseñas solo en NVS, nunca impresos.
- La red de configuración usa contraseña aleatoria. La página puente no guarda nada y solo redirige a IPs privadas.
