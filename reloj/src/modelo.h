// Estado de la reproducción y la interfaz que lo alimenta.
// Hoy: ReproductorDemo (datos de prueba). Después: ReproductorSpotify con la misma interfaz.
#pragma once
#include <Arduino.h>

struct Pista {
  String titulo;
  String artista;
  uint32_t duracionMs = 0;
  // Portada de prueba (dibujada); con Spotify será una imagen JPEG.
  uint32_t c1 = 0, c2 = 0, c3 = 0;
  int16_t cx = 95;
};

struct Dispositivo {
  String nombre;
  bool activo = false;
};

struct EstadoReproduccion {
  Pista actual;
  Pista cola[3];
  uint8_t nCola = 0;
  Dispositivo dispositivos[5];
  uint8_t nDispositivos = 0;
  bool reproduciendo = false;
  uint32_t posMs = 0;  // posición en la canción
  int volumen = 0;     // 0..100
  bool meGusta = false;
};

class Reproductor {
 public:
  virtual ~Reproductor() {}
  virtual void iniciar() = 0;
  virtual void actualizar(uint32_t ahora) = 0;  // avanza tiempo / consulta servidor
  virtual const EstadoReproduccion& estado() const = 0;
  virtual void playPausa() = 0;
  virtual void siguiente() = 0;
  virtual void anterior() = 0;
  virtual void cambiarVolumen(int delta) = 0;
  virtual void alternarMeGusta() = 0;
  virtual void reproducirDeCola(uint8_t i) = 0;
  virtual void elegirDispositivo(uint8_t i) = 0;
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

 private:
  void saltar(int d);
  void cargar();
  EstadoReproduccion e_;
  int idx_ = 0;
  bool gustos_[4] = {false, false, false, false};
  uint32_t ultimo_ = 0;
};
