# Historial de cambios

Lo más reciente arriba. Cada entrada corresponde a un cambio probado en el reloj (ver los commits para el detalle).

## 2026-12-13 · Ajustes y portadas más rápidas

- **Ajustes** (G1 + G2 → Ajustes): atenuar la pantalla tras 15 s / 30 s / 1 min / 5 min (baja el brillo, no
  se apaga; el primer toque solo la despierta), brillo, vibración y color principal (verde, azul, rojo,
  amarillo, morado, naranja). (`03c1e08`)
- **Portadas más rápidas:** se reutiliza la imagen ya descargada para el otro tamaño y no se pide dos veces;
  la portada grande pasó de ~0.9 s a ~0.4-0.7 s en modo Sonos. (`4063455`)

## 2026-12-12 · Modo Sonos y ajustes finos

- **Modo Sonos:** el Sonos reproduce con su propia cuenta de Spotify y el reloj le pregunta todo a la bocina
  (canción, portada, cola, volumen, aleatorio, repetir). Se entra desde "Sonando en" o "Mis playlists"; al
  elegir otro dispositivo la música sigue ahí por Spotify. Etiqueta "SONOS". (`037f9ae`)
- Portadas del Sonos (llegaban sin tamaño) y corrección de toques en la parte baja de la pantalla. (`7e82081`)
- Aleatorio sin falsos cambios (la orden lleva el valor elegido), "A continuación" se actualiza al cambiar el
  aleatorio, y nuevo orden de vistas: canción, a continuación, mis playlists, sonando en. (`e0738ab`, `7baee4d`)

## 2026-12-12 · Playlists, demo, batería y color

- **Mis playlists:** recientes, "Tus Me gusta" y tus playlists, con aleatorio y repetir; permisos nuevos de
  Spotify para leerlas. (`d5d7d79`, `32bad98`)
- **Batería** en pantalla y en el registro. (`9e35fdf`)
- **Demo con recorrido** de 7 pasos (más rápido: pantalla propia), marcas de G1/G2 en la orilla y pantalla
  "¡Terminaste!" con seguir/salir. (`9f6f051`, `32bad98`)
- **Opciones al reconfigurar:** cambiar solo el WiFi, configurar todo o regresar. (`1c7e0d1`)
- **Verde de Spotify** como color principal; aleatorio/repetir atenuados con Sonos por Connect. (`d9eee6f`)

## 2026-12-12 · Configuración desde el celular

- El reloj crea su red WiFi, muestra QR y un portal para elegir red y Client ID; el inicio de sesión de
  Spotify (PKCE) pasa por la página puente de GitHub Pages. G1+G2 para reconfigurar. (`6fcddbd`, `3eb3bae`)
- Guía para instalar con un agente de IA (`docs/INSTALAR_CON_IA.md`). (`aaeefa9`)

## 2026-12-12 · Sonos y estabilidad

- Control directo de Sonos por la red local (Spotify lo bloquea para su API); Sonos en "Sonando en". (`0dedc49`, `1688cf9`)
- **Arreglo del reloj "trabado":** no leer el cuerpo de respuestas 204 de Spotify. (`0dedc49`)
- Caché de imágenes, rueda de volumen en la orilla, límites de tiempo TLS. (`0dedc49`)
- Experimento documentado: un Sonos puede reproducir con su propia cuenta, pero Spotify no lo ve. (`e99e961`)

## 2026-12-12 · Primeras versiones

- Conexión con Spotify: estado, portada, cola, me gusta, controles y dispositivos; configuración por USB. (`1af8f16`)
- Interfaz completa con datos de prueba: vistas, gestos, botones, vibración, fuentes con acentos. (`96fa47a`)
