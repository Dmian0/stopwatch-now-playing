// PLANTILLA. Copia este archivo como "secretos.h" (en esta misma carpeta) y llénalo.
// secretos.h está en .gitignore: nunca se sube al repositorio.
// (Se usará cuando el reloj se conecte a Spotify; la versión actual no lo necesita.)
#pragma once

// Redes WiFi, en orden de preferencia. Solo 2.4 GHz.
// Hotspot del iPhone: activa "Maximizar compatibilidad".
struct RedWifi { const char* nombre; const char* clave; };
static const RedWifi REDES_WIFI[] = {
  {"NOMBRE_DE_TU_RED", "TU_CONTRASEÑA"},
  // {"Hotspot de mi teléfono", "contraseña"},
};

// Client ID de TU app en https://developer.spotify.com/dashboard
// (no es secreto con PKCE, pero cada quien usa el suyo).
#define SPOTIFY_CLIENT_ID "TU_CLIENT_ID"
