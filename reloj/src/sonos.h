// Control directo de bocinas Sonos por la red local (UPnP/SOAP, puerto 1400).
// Spotify marca las bocinas Sonos como "Restricted device" y no acepta órdenes por su API
// (https://developer.spotify.com/documentation/web-api/reference/get-information-about-the-users-current-playback);
// la bocina sí las acepta directo, como hace la app de Sonos.
// Las órdenes y el volumen van a la COORDINADORA del grupo (como SoCo y node-sonos-http-api).
// Requisito: el reloj y la bocina en la misma red WiFi.
#pragma once
#include <Arduino.h>
#include <IPAddress.h>

// Lo que suena en el Sonos cuando reproduce su propia cola (modo Sonos)
struct EstadoSonos {
  bool enCola = false;      // fuente = cola propia del Sonos (x-rincon-queue), no Spotify Connect
  bool reproduciendo = false;
  bool pausado = false;
  String titulo, artista, arte;  // arte: http://ip:1400/getaa?... (JPEG 640x640)
  String uriSpotify;             // spotify:track:<id> (para "Me gusta")
  uint32_t posMs = 0, durMs = 0;
  int pista = 0;                 // número de pista en la cola (1 = primera)
};

class Sonos {
 public:
  static constexpr uint8_t MAX_GRUPOS = 6;
  static constexpr uint8_t MAX_MIEMBROS = 6;
  struct Grupo {
    IPAddress coordinadora;
    String uuid;  // RINCON_... de la coordinadora (para usar su cola)
    String nombres[MAX_MIEMBROS];  // nombres de habitación de los miembros (el primero = coordinadora)
    uint8_t nMiembros = 0;
  };

  // Busca bocinas (SSDP) y lee la topología de grupos. Llamar desde la tarea de red.
  void descubrir();
  // Grupo cuyo nombre coincide con el que da Spotify (-1 si ninguno)
  int buscar(const String& nombreSpotify) const;
  uint32_t ultimoDescubrimiento() const { return ultimo_; }

  // Órdenes a la coordinadora: "Play", "Pause", "Next", "Previous". Devuelve el código HTTP.
  int orden(int g, const char* accion);
  int reiniciarCancion(int g);           // Seek a 0:00:00 (si "Previous" no está disponible)
  int fijarVolumen(int g, int volumen);  // volumen del grupo
  int leerVolumen(int g);                // -1 si falla
  // Aleatorio y repetir (repetir: 0 no, 1 la lista, 2 la canción). OJO: solo funcionan en modo Sonos (cola
  // propia). Con Spotify Connect (fuente x-sonos-vli) la bocina responde 200 pero los ignora (probado 2026-12-12).
  int fijarModo(int g, bool aleatorio, uint8_t repetir);
  bool leerModo(int g, bool& aleatorio, uint8_t& repetir);

  // --- Modo Sonos: la bocina reproduce con su propia cuenta de Spotify (como el ShareLink de SoCo) ---
  // Reemplaza la cola por estos URIs de Spotify (spotify:track:/playlist:/album:) y empieza a reproducir.
  int reproducirSpotify(int g, const String* uris, int n);
  bool leerEstado(int g, EstadoSonos& e);
  // Siguientes canciones de la cola a partir de la pista 'desde' (1 = primera). Devuelve cuántas leyó.
  int leerCola(int g, int desde, int n, String* titulos, String* artistas, String* artes);
  int irAPista(int g, int pista);

  Grupo grupos[MAX_GRUPOS];
  uint8_t n = 0;

 private:
  int soap(const IPAddress& ip, const char* ruta, const char* servicio, const char* accion, const String& args,
           String* resp);
  bool leerTopologia(const IPAddress& cualquiera);
  uint32_t ultimo_ = 0;
  int servicio_ = 0;  // número de servicio de Spotify en el Sonos que funcionó (3079 EE. UU., 2311 otros)
};
