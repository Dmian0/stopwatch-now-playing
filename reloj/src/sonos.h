// Control directo de bocinas Sonos por la red local (UPnP/SOAP, puerto 1400).
// Spotify marca las bocinas Sonos como "Restricted device" y no acepta órdenes por su API
// (https://developer.spotify.com/documentation/web-api/reference/get-information-about-the-users-current-playback);
// la bocina sí las acepta directo, como hace la app de Sonos.
// Las órdenes y el volumen van a la COORDINADORA del grupo (como SoCo y node-sonos-http-api).
// Requisito: el reloj y la bocina en la misma red WiFi.
#pragma once
#include <Arduino.h>
#include <IPAddress.h>

class Sonos {
 public:
  static constexpr uint8_t MAX_GRUPOS = 6;
  static constexpr uint8_t MAX_MIEMBROS = 6;
  struct Grupo {
    IPAddress coordinadora;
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
  // Nota: aleatorio/repetir NO se controlan aquí. Con Spotify Connect (fuente x-sonos-vli) la bocina acepta
  // SetPlayMode (HTTP 200) pero lo ignora: el modo lo maneja Spotify. Probado el 2026-12-12.

  Grupo grupos[MAX_GRUPOS];
  uint8_t n = 0;

 private:
  int soap(const IPAddress& ip, const char* ruta, const char* servicio, const char* accion, const String& args,
           String* resp);
  bool leerTopologia(const IPAddress& cualquiera);
  uint32_t ultimo_ = 0;
};
