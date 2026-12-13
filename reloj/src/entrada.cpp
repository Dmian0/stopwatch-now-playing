#include "entrada.h"

#include <M5Unified.h>
#include <math.h>

#include "config.h"

namespace {
constexpr float CX = 234.0f, CY = 234.0f;
constexpr float PASO_RUEDA = 0.14f;      // radianes por punto de volumen (~8°)
// Rueda de volumen = la orilla de la pantalla, como el "touch bezel" de Wear OS
// (https://developer.android.com/training/wearables/ui/rotary-input). Empezar en el centro nunca es volumen.
constexpr float R_ORILLA = 165.0f;       // px desde el centro (radio visible ~233): anillo de ~5 mm
constexpr float ARRANQUE_RUEDA = 8.0f;   // px de movimiento en la orilla para activar la rueda
constexpr int UMBRAL_DESLIZAR = 40;

// En la mitad de abajo, los toques caen más abajo de lo que se ve (medido en el registro: ~25 px a la
// altura de y=343 y ~40 px en y=420; arriba caen exactos). Se corrige en proporción a qué tan abajo están.
constexpr float CORRECCION_ABAJO = 0.21f;
int16_t corregirY(int16_t y) { return y > CY ? y - (int16_t)((y - CY) * CORRECCION_ABAJO) : y; }
constexpr uint32_t MS_MANTENER = 600;
constexpr uint32_t MS_DOBLE = 300;

float envolver(float a) {
  while (a > M_PI) a -= 2 * M_PI;
  while (a < -M_PI) a += 2 * M_PI;
  return a;
}
float anguloCentro(float x, float y) { return atan2f(y - CY, x - CX); }
}  // namespace

uint8_t BotonGestos::actualizar(bool p, uint32_t ahora) {
  uint8_t r = 0;
  if (p && !antes_) {  // bajada
    tBajada_ = ahora;
    mantenido_ = false;
  } else if (p && antes_) {
    if (!mantenido_ && ahora - tBajada_ >= MS_MANTENER) {
      mantenido_ = true;
      clics_ = 0;
      r = 3;
    }
  } else if (!p && antes_) {  // subida
    if (!mantenido_) {
      clics_++;
      tSubida_ = ahora;
      if (clics_ >= 2) {
        clics_ = 0;
        r = 2;
      }
    }
  } else if (clics_ == 1 && ahora - tSubida_ >= MS_DOBLE) {
    clics_ = 0;
    r = 1;
  }
  antes_ = p;
  return r;
}

void Entrada::actualizar(ColaEventos& cola) {
  uint32_t ahora = millis();

  // Botones físicos
  static const Evento EV_G1[] = {Evento::Ninguno, Evento::G1Clic, Evento::G1Doble, Evento::G1Mantener};
  static const Evento EV_G2[] = {Evento::Ninguno, Evento::G2Clic, Evento::G2Doble, Evento::G2Mantener};
  bool p1 = BOTON_G1.isPressed(), p2 = BOTON_G2.isPressed();
  uint8_t r1 = g1_.actualizar(p1, ahora);
  uint8_t r2 = g2_.actualizar(p2, ahora);
  // G1 + G2 juntos = gesto de "volver a configurar": suprime las funciones normales de ambos
  if (p1 && p2) {
    if (!comboDesde_) comboDesde_ = ahora;
    comboActivo_ = true;
    g1_.cancelar();
    g2_.cancelar();
  } else {
    comboDesde_ = 0;
    if (!p1 && !p2) comboActivo_ = false;
  }
  if (comboActivo_) {
    r1 = r2 = 0;
    if (p1) g1_.cancelar();
    if (p2) g2_.cancelar();
  }
  if (r1) cola.meter({EV_G1[r1]});
  if (r2) cola.meter({EV_G2[r2]});

  // Táctil
  auto t = M5.Touch.getDetail();
  if (t.wasPressed()) {
    activo_ = true;
    modo_ = Modo::Ninguno;
    x0_ = xu_ = t.x;
    y0_ = yu_ = t.y;
    t0_ = ahora;
    largo_ = 0;
    acumulado_ = 0;
    angTotal_ = 0;
    tang_ = rad_ = 0;
    orilla_ = hypotf(t.x - CX, t.y - CY) >= R_ORILLA;
    angulo_ = anguloCentro(t.x, t.y);
    np_ = 0;
    px_[np_] = t.x;
    py_[np_++] = t.y;
  } else if (activo_ && t.isPressed()) {
    mover(t.x, t.y, cola);
  }

  if (activo_ && t.isPressed() && modo_ == Modo::Ninguno && largo_ < 20 && ahora - t0_ >= MS_MANTENER) {
    modo_ = Modo::Hecho;
    cola.meter({Evento::Mantener, xu_, corregirY(yu_)});
  }

  if (activo_ && !t.isPressed()) {
    soltar(cola);
    activo_ = false;
  }
}

void Entrada::mover(int16_t x, int16_t y, ColaEventos& cola) {
  float d = hypotf(x - xu_, y - yu_);
  if (d < 3) return;
  xu_ = x;
  yu_ = y;
  largo_ += d;
  float a = anguloCentro(x, y);
  float da = envolver(a - angulo_);
  angulo_ = a;
  angTotal_ += da;

  bool recienDecidido = false;
  if (modo_ == Modo::Ninguno && orilla_ && largo_ >= ARRANQUE_RUEDA) {
    modo_ = Modo::Rueda;
    acumulado_ = angTotal_;  // no perder lo girado al arrancar
    recienDecidido = true;
    Serial.println("gesto: rueda (orilla)");
  }

  if (modo_ == Modo::Rueda) {
    if (!recienDecidido) acumulado_ += da;
    int16_t pasos = 0;
    while (fabsf(acumulado_) >= PASO_RUEDA) {
      int s = acumulado_ > 0 ? 1 : -1;
      acumulado_ -= s * PASO_RUEDA;
      pasos += s;
    }
    if (pasos) cola.meter({Evento::Giro, x, y, pasos});
  }
}

void Entrada::soltar(ColaEventos& cola) {
  if (modo_ == Modo::Rueda || modo_ == Modo::Hecho) return;
  int dx = xu_ - x0_, dy = yu_ - y0_;
  if (abs(dx) > UMBRAL_DESLIZAR && abs(dx) > abs(dy)) {
    cola.meter({dx < 0 ? Evento::DeslizaIzq : Evento::DeslizaDer});
  } else if (abs(dy) > UMBRAL_DESLIZAR) {
    cola.meter({dy < 0 ? Evento::DeslizaArriba : Evento::DeslizaAbajo});
  } else if (largo_ <= 20) {
    cola.meter({Evento::Toque, x0_, corregirY(y0_)});
  }
}
