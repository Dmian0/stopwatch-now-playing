// Configuración guardada en la memoria del reloj (NVS): redes WiFi, Client ID y token de Spotify.
// Se escribe desde el celular (modo configuración) o por USB con herramientas/configurar.py;
// nunca vive en el código ni en el repositorio.
#pragma once
#include <Arduino.h>

struct RedGuardada {
  String nombre;
  String clave;
};

class Ajustes {
 public:
  static constexpr uint8_t MAX_REDES = 5;

  void cargar();
  bool configurado() const { return clientId.length() && refreshToken.length() && nRedes; }
  void guardarRefreshToken(const String& t);  // Spotify puede rotarlo al renovar
  void guardarClientId(const String& id);
  // Pone la red como la primera de la lista (la reemplaza si ya existía con ese nombre)
  void guardarRedPrincipal(const String& nombre, const String& clave);
  // Pedir que el siguiente arranque entre al modo configuración (G1 + G2 mantenidos)
  void marcarConfiguracion(bool pedir);
  bool pedirConfiguracion = false;

  // Preferencias de la pantalla "Ajustes" (se cambian en el reloj, fila por fila)
  static constexpr uint8_t N_TIEMPOS = 4, N_BRILLOS = 4, N_COLORES = 6;
  bool atenuar = true;
  uint8_t tiempoAtenuar = 1;  // índice en TIEMPOS_ATENUAR
  uint8_t brillo = 1;         // índice en BRILLOS
  bool vibracion = true;
  uint8_t color = 0;          // índice en COLORES
  static constexpr uint8_t IDIOMA_EN = 0, IDIOMA_ES = 1;
  uint8_t idioma = IDIOMA_EN;  // inglés por defecto
  bool capturaPedida = false;  // 'CFG CAPTURA' por USB: mandar la pantalla
  void guardarPreferencias();
  uint32_t msAtenuar() const;
  uint8_t valorBrillo() const;
  uint32_t colorPrincipal() const;
  const char* textoTiempo() const;
  const char* textoBrillo() const;
  const char* textoColor() const;
  const char* textoIdioma() const { return idioma == IDIOMA_ES ? "Español" : "English"; }

  // Atiende líneas "CFG ..." que llegan por el puerto serie. Devuelve true si pidió reiniciar.
  bool atenderSerie();

  RedGuardada redes[MAX_REDES];
  uint8_t nRedes = 0;
  String clientId;
  String refreshToken;

 private:
  void guardarRedes();
  void procesar(const String& linea);
  String linea_;
  bool reiniciar_ = false;
};

extern Ajustes ajustes;
