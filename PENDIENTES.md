# Pendientes e ideas

Lo que falta, con lo que ya se sabe de cada cosa. Al terminar algo, quitarlo de aquí y anotarlo en
[CHANGELOG.md](CHANGELOG.md).

## Por hacer

- **Portadas más rápidas.** Tardan de 0.2 a 3 s (registro `imagen ... lista en N ms`): el reloj decodifica
  JPEG de 640 px y los reduce. Ideas por medir: pedir imágenes más chicas cuando existan (Spotify da 300 y
  64 px; las del Sonos son de 640), y escalar en múltiplos de 1/2, 1/4, 1/8 que el decodificador hace nativo.
- **Apagar la pantalla sola** tras un rato sin uso, para ahorrar batería; encender con toque o botón.
- **Avisos de GitHub y Claude Code** en el reloj (meta original): PRs, issues y avisos de sesiones de Claude Code.
  Sin diseñar: hay que decidir qué mostrar y de dónde sacarlo (probablemente vía un servicio, no directo).
- **Release v0.1** en GitHub, con notas de la versión, y **post de LinkedIn** que apunte a la guía de
  instalación con IA (`docs/INSTALAR_CON_IA.md`).

## Por investigar

- **Reinicios por bajo voltaje** (`E BOD: Brownout detector was triggered`). Pasó con batería al 100 % y
  conectado por USB, durante el demo y al girar la rueda. Sin causa confirmada. El registro `rendimiento:`
  ya incluye voltaje y estado de carga para la próxima vez.
- **Desconexiones del WiFi** (motivos 1, 3 y 8 en el registro). Después de arreglar el bloqueo por la
  respuesta 204 casi desaparecieron; vigilar si vuelven y en qué momento.

## Limitaciones conocidas (por ahora sin solución)

- Con un Sonos tocando por **Spotify Connect**: no se pueden poner playlists, ni aleatorio/repetir desde el
  reloj (Spotify bloquea el dispositivo y la bocina ignora el cambio). Usar el modo Sonos.
- En **modo Sonos**, la app de Spotify no ve lo que suena.
- El **iPhone** no acepta cambios de volumen por la API de Spotify; algunos Echo tampoco (lo dice `supports_volume`).
- "Tus Me gusta" no es una playlist en la API: se ponen las últimas 50 (Spotify) o 30 (Sonos) canciones guardadas.
