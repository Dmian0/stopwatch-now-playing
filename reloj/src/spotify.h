// Reproductor conectado a la Spotify Web API.
// La red corre en una tarea propia (núcleo 0) para que la interfaz nunca se trabe:
// las acciones se reflejan al instante en pantalla (optimista) y se envían en segundo plano.
#pragma once
#include <M5Unified.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

#include "modelo.h"

class ReproductorSpotify : public Reproductor {
 public:
  void iniciar() override;
  void actualizar(uint32_t ahora) override;
  const EstadoReproduccion& estado() const override { return vista_; }
  void playPausa() override;
  void siguiente() override;
  void anterior() override;
  void cambiarVolumen(int delta) override;
  void alternarMeGusta() override;
  void reproducirDeCola(uint8_t i) override;
  void elegirDispositivo(uint8_t i) override;
  void pedirDispositivos() override;
  void pedirListas() override;
  void reproducirLista(uint8_t i) override;
  void alternarAleatorio() override;
  void alternarRepetir() override;
  M5Canvas* miniaturaLista(uint8_t i) override;
  M5Canvas* portada() override;
  M5Canvas* miniatura(uint8_t i) override;
  String tomarAviso() override;

  enum class Orden : uint8_t {
    Play, Pausa, Siguiente, Anterior, MeGusta, QuitarMeGusta, SaltarN, Transferir, Dispositivos,
    Lista, Aleatorio, Repetir, Listas, LlevarASonos
  };
  struct Comando {
    Orden orden;
    int32_t valor;
    char texto[80];  // uri o id de dispositivo
    uint32_t creado; // millis al crearla: las órdenes viejas caducan
  };

 private:
  static void tarea(void* yo);
  void bucleRed();
  void mandar(Orden o, int32_t valor = 0, const String& texto = "");
  void avisar(const String& t);

  // Trabajo de red (solo desde la tarea)
  bool asegurarWifi();
  bool renovarToken();
  int api(const char* metodo, const String& ruta, const String& cuerpo, String* resp);
  void ejecutar(const Comando& c);
  void consultarEstado();
  void consultarCola();
  void consultarMeGusta(const String& uri);
  void consultarDispositivos();
  void consultarListas();
  void ponerLista(const String& uri);
  // Modo Sonos
  bool consultarModoSonos();  // true si el Sonos reproduce su propia cola (y llena el estado con sus datos)
  void llevarASonos(int g);
  void ponerEnSonos(int g, const String& uri);
  bool enModoSonos() const { return modoSonos_ && grupoSonos_ >= 0; }
  int grupoDestino() const { return usarSonos() ? sonosIdx_ : (enModoSonos() ? grupoSonos_ : -1); }
  void enviarVolumenSiToca();

  // Compartido entre tareas (proteger con mtx_)
  SemaphoreHandle_t mtx_ = nullptr;
  QueueHandle_t cola_ = nullptr;
  EstadoReproduccion comp_;
  uint32_t version_ = 0;
  uint32_t marcaPos_ = 0;  // millis en que se midió comp_.posMs
  String aviso_;
  int volObjetivo_ = -1;       // volumen pendiente de enviar
  uint32_t volTocadoEn_ = 0;   // última vez que el usuario movió el volumen
  uint32_t modoTocadoEn_ = 0;  // última vez que el usuario cambió aleatorio/repetir (no pisarlo al consultar)
  bool volumenDisponible_ = true;
  String sinVolumenId_;        // dispositivo que rechazó el volumen

  // Solo tarea de red
  String token_;
  uint32_t tokenVence_ = 0;
  uint32_t proximaConsulta_ = 0;
  uint32_t ultimoVolumen_ = 0;
  String uriAnterior_;
  String dispNombre_;           // dispositivo activo según Spotify
  String dispId_;
  bool dispRestringido_ = false; // Spotify no acepta órdenes para él (p. ej. Sonos)
  int sonosIdx_ = -1;            // grupo Sonos que corresponde (control local)
  bool volumenConocido_ = false; // ya leímos el volumen real del dispositivo actual
  String ultimoError_;           // cuerpo de la última respuesta de error de Spotify
  bool reintentando_ = false;
  bool usarSonos() const { return dispRestringido_ && sonosIdx_ >= 0; }
  bool modoSonos_ = false;   // el Sonos reproduce su propia cola (Spotify no lo ve)
  int grupoSonos_ = -1;      // grupo en modo Sonos (o el último usado)
  String contextoSonos_;     // playlist/álbum que el reloj puso en el Sonos (para salir del modo)
  String contextoActual_;    // contexto que reporta Spotify (para llevarlo al Sonos)
  int pistaSonos_ = -1;      // pista actual en la cola del Sonos (para detectar cambios)
  String tituloSonos_;

  // Solo tarea de interfaz
  EstadoReproduccion vista_;
  uint32_t versionVista_ = UINT32_MAX;
  uint32_t marcaVista_ = 0;
  uint32_t posBase_ = 0;
};
