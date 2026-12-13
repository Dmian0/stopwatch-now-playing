// Traduce el táctil y los botones G1/G2 a eventos.
#pragma once
#include <Arduino.h>

enum class Evento : uint8_t {
  Ninguno,
  Toque,        // x, y
  Mantener,     // dedo quieto 600 ms
  DeslizaIzq,
  DeslizaDer,
  DeslizaArriba,
  DeslizaAbajo,
  Giro,         // pasos: + horario, - antihorario
  G1Clic, G1Doble, G1Mantener,
  G2Clic, G2Doble, G2Mantener,
};

struct EventoEntrada {
  Evento tipo = Evento::Ninguno;
  int16_t x = 0, y = 0;
  int16_t pasos = 0;
};

// Cola pequeña de eventos por vuelta del loop.
struct ColaEventos {
  EventoEntrada items[8];
  uint8_t n = 0;
  void meter(const EventoEntrada& e) { if (n < 8) items[n++] = e; }
};

// Botón con clic / doble clic / mantener (tiempos propios, sin el retraso de 500 ms de la librería).
class BotonGestos {
 public:
  // Devuelve 0 nada, 1 clic, 2 doble, 3 mantener
  uint8_t actualizar(bool presionado, uint32_t ahora);
  // Olvida el gesto en curso: al soltar no cuenta como clic (se usa con G1 + G2 juntos)
  void cancelar() { mantenido_ = true; clics_ = 0; }

 private:
  bool antes_ = false;
  bool mantenido_ = false;
  uint8_t clics_ = 0;
  uint32_t tBajada_ = 0, tSubida_ = 0;
};

class Entrada {
 public:
  void actualizar(ColaEventos& cola);
  bool dedoEnPantalla() const { return activo_; }
  // G1 y G2 mantenidos a la vez: ms que llevan juntos (0 si no)
  uint32_t msCombo() const { return comboDesde_ ? millis() - comboDesde_ : 0; }

 private:
  void mover(int16_t x, int16_t y, ColaEventos& cola);
  void soltar(ColaEventos& cola);

  enum class Modo : uint8_t { Ninguno, Rueda, Deslizar, Hecho };
  bool activo_ = false;
  Modo modo_ = Modo::Ninguno;
  int16_t x0_ = 0, y0_ = 0, xu_ = 0, yu_ = 0;
  uint32_t t0_ = 0;
  float largo_ = 0, angulo_ = 0, acumulado_ = 0;
  float angTotal_ = 0;        // giro alrededor del centro desde que tocó (para aplicarlo al decidir)
  float tang_ = 0, rad_ = 0;  // movimiento a lo largo del círculo vs hacia/desde el centro
  bool orilla_ = false;       // el dedo empezó en el anillo exterior: es la rueda de volumen
  static constexpr int MAXP = 64;
  int16_t px_[MAXP], py_[MAXP];
  uint8_t np_ = 0;
  BotonGestos g1_, g2_;
  uint32_t comboDesde_ = 0;
  bool comboActivo_ = false;  // hasta soltar ambos botones, no hay clics de G1/G2
};
