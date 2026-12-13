// Estado de la reproducción y la interfaz que lo alimenta.
// ReproductorDemo: datos de prueba. ReproductorSpotify (spotify.h): Spotify Web API.
#pragma once
#include <Arduino.h>

namespace m5gfx { class M5Canvas; }
using M5Canvas = m5gfx::M5Canvas;

struct Pista {
  String titulo;
  String artista;
  uint32_t duracionMs = 0;
  String uri;        // spotify:track:...
  String imagenUrl;  // portada (Spotify)
  int16_t imagenAncho = 0;  // ancho original en px
  String miniUrl;            // miniatura (cola)
  int16_t miniAncho = 0;
  // Portada dibujada (demo o sin imagen todavía)
  uint32_t c1 = 0x2A2A2A, c2 = 0x444444, c3 = 0x666666;
  int16_t cx = 95;
};

struct Dispositivo {
  String id;
  String nombre;
  bool activo = false;
};

// Elemento de "Mis playlists": encabezado de sección o algo que se puede poner a sonar
struct ElementoLista {
  bool encabezado = false;  // "RECIENTES" / "TUS PLAYLISTS"
  String nombre;
  String detalle;           // "Playlist", "Álbum · Artista", "412 canciones"
  String uri;               // spotify:playlist:..., spotify:album:..., o "me:gusta"
  String imagenUrl;
  int16_t imagenAncho = 0;
  uint32_t c1 = 0x2A2A2A, c2 = 0x444444;  // miniatura dibujada (demo o sin imagen)
};

struct EstadoReproduccion {
  Pista actual;
  bool hayPista = false;
  Pista cola[3];
  uint8_t nCola = 0;
  Dispositivo dispositivos[10];
  uint8_t nDispositivos = 0;
  bool reproduciendo = false;
  uint32_t posMs = 0;  // posición en la canción
  int volumen = 0;     // 0..100
  bool meGusta = false;
  String mensaje;      // estado de conexión cuando no hay pista ("Conectando…")
  ElementoLista listas[24];
  uint8_t nListas = 0;
  bool aleatorio = false;
  uint8_t repetir = 0;  // 0 no, 1 la lista, 2 la canción
  bool modoBloqueado = false;  // dispositivo restringido (Sonos): aleatorio/repetir solo desde la app de Spotify
  bool enSonos = false;        // modo Sonos: la bocina reproduce su propia cola (etiqueta "SONOS")
  bool destinoSonos = false;   // las playlists se pondrán en un Sonos
};

class Reproductor {
 public:
  virtual ~Reproductor() {}
  virtual void iniciar() = 0;
  virtual void actualizar(uint32_t ahora) = 0;  // avanza tiempo / recoge datos de la red
  virtual const EstadoReproduccion& estado() const = 0;
  virtual void playPausa() = 0;
  virtual void siguiente() = 0;
  virtual void anterior() = 0;
  virtual void cambiarVolumen(int delta) = 0;
  virtual void alternarMeGusta() = 0;
  virtual void reproducirDeCola(uint8_t i) = 0;
  virtual void elegirDispositivo(uint8_t i) = 0;
  virtual void pedirDispositivos() {}
  // Mis playlists
  virtual void pedirListas() {}
  virtual void reproducirLista(uint8_t i) {}
  virtual void alternarAleatorio() {}
  virtual void alternarRepetir() {}
  virtual M5Canvas* miniaturaLista(uint8_t i) { return nullptr; }
  // Imágenes ya decodificadas (nullptr si no hay): portada grande y miniaturas de la cola
  virtual M5Canvas* portada() { return nullptr; }
  virtual M5Canvas* miniatura(uint8_t i) { return nullptr; }
  // Aviso que la UI debe mostrar una vez (errores, p. ej. "Volumen no disponible")
  virtual String tomarAviso() { return ""; }
};

class ReproductorDemo : public Reproductor {
 public:
  void iniciar() override;
  void actualizar(uint32_t ahora) override;
  const EstadoReproduccion& estado() const override { return e_; }
  void playPausa() override { e_.reproduciendo = !e_.reproduciendo; }
  void siguiente() override { saltar(1); }
  void anterior() override { saltar(-1); }
  void cambiarVolumen(int delta) override { e_.volumen = constrain(e_.volumen + delta, 0, 100); }
  void alternarMeGusta() override;
  void reproducirDeCola(uint8_t i) override { saltar(i + 1); }
  void elegirDispositivo(uint8_t i) override;
  void reproducirLista(uint8_t i) override;
  void alternarAleatorio() override { e_.aleatorio = !e_.aleatorio; }
  void alternarRepetir() override { e_.repetir = (e_.repetir + 1) % 3; }

 private:
  void saltar(int d);
  void cargar();
  EstadoReproduccion e_;
  int idx_ = 0;
  bool gustos_[4] = {false, false, false, false};
  uint32_t ultimo_ = 0;
};
