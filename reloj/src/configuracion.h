// Modo configuración desde el celular, sin computadora:
//  0. Si el reloj ya estaba configurado, primero ofrece: cambiar solo el WiFi, configurar todo o regresar.
//  1. El reloj crea su propia red WiFi (con contraseña aleatoria) y muestra un QR para unirse.
//  2. El celular abre la página del reloj (portal cautivo): red WiFi de casa, contraseña y Client ID.
//  3. El reloj se conecta a la red de casa y muestra otro QR con su dirección.
//  4. Esa página lleva a Spotify (Authorization Code con PKCE, sin Client Secret); Spotify regresa a la
//     página puente de GitHub (REDIRECT_URI_PUENTE), que reenvía al reloj. El reloj guarda el token.
#pragma once
#include <Arduino.h>

enum class PasoConfig : uint8_t { Opciones, RedReloj, Conectando, ErrorWifi, Login, Listo };

struct EstadoConfig {
  PasoConfig paso = PasoConfig::RedReloj;
  String qrRedReloj;  // texto del QR para unirse a la red del reloj
  String nombreRed;   // red propia del reloj (StopWatch-XXXX)
  String redCasa;     // red elegida por la persona
  String urlReloj;    // http://<ip>/ en la red de casa
  String error;
  bool soloWifi = false;  // "Cambiar solo el WiFi": conserva la sesión de Spotify
};

class Configuracion {
 public:
  void iniciar();
  // Desde la pantalla de opciones: arranca la red del reloj y el portal
  void elegir(bool soloWifi);
  void actualizar();  // llamar seguido desde loop()
  const EstadoConfig& estado() const { return e_; }

 private:
  void iniciarPortal();
  void iniciarRedReloj();
  void escanear();
  void paginaInicio();
  void paginaGuardar();
  void paginaLogin();
  void paginaCallback();
  bool cambiarCodigoPorToken(const String& codigo, String& error);
  String urlAutorizar();

  EstadoConfig e_;
  String clave_;          // contraseña de la red del reloj
  String redesVistas_;    // HTML con las redes encontradas
  String pendRed_, pendClave_, pendCliente_;
  uint32_t desde_ = 0;
  String verificador_, nonce_;
};
