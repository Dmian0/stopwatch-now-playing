// Dibuja las vistas en un lienzo en PSRAM y lo manda a la pantalla.
#pragma once
#include <M5Unified.h>

#include "modelo.h"

enum class Vista : uint8_t { Reproduciendo = 0, Cola = 1, Dispositivos = 2 };
constexpr uint8_t NUM_VISTAS = 3;

struct EstadoUI {
  Vista vista = Vista::Reproduciendo;
  bool bloqueado = false;
  uint32_t volumenHasta = 0;  // millis hasta los que se muestra el volumen
  String aviso;
  uint32_t avisoHasta = 0;
  uint8_t desplazamiento = 0;  // primera fila visible en "Sonando en"
};

constexpr uint8_t FILAS_DISPOSITIVOS = 5;  // filas visibles a la vez

class Pantalla {
 public:
  bool iniciar();
  void dibujar(Reproductor& r, const EstadoUI& ui, uint32_t ahora);
  // Fila tocada en las vistas de lista (-1 si ninguna)
  int filaEn(Vista v, int16_t y, uint8_t nFilas, uint8_t desplazamiento = 0) const;

 private:
  void anillo(float fraccion, uint32_t color);
  void puntosVista(Vista v);
  void vistaReproduciendo(const EstadoReproduccion& e, M5Canvas* img);
  void vistaMensaje(const String& msg);
  void vistaCola(const EstadoReproduccion& e, Reproductor& r);
  void vistaDispositivos(const EstadoReproduccion& e, uint8_t desplazamiento);
  void capaVolumen(const EstadoReproduccion& e);
  void avisoAbajo(const String& txt);
  void candado();
  void portada(const Pista& p, M5Canvas* img, int x, int y, int lado, bool pausada);
  void corazon(int x, int y, int r, uint32_t color);
  String recortar(const String& s, int anchoMax);

  M5Canvas lienzo_{&M5.Display};
};
