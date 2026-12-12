#include "modelo.h"

namespace {
Pista pista(const char* t, const char* a, uint32_t d, uint32_t c1, uint32_t c2, uint32_t c3, int16_t cx) {
  Pista p;
  p.titulo = t; p.artista = a; p.duracionMs = d;
  p.c1 = c1; p.c2 = c2; p.c3 = c3; p.cx = cx;
  return p;
}
const Pista PISTAS[] = {
    pista("Luz de neón", "Los Satélites", 214000, 0x2B3A67, 0xFF8A3D, 0xF3E8D2, 120),
    pista("Marea alta", "Valeria Costa", 187000, 0x0F4C45, 0x9BE3C8, 0xF2C14E, 70),
    pista("Kilómetro cero", "Banda Norte", 245000, 0x5B1E2D, 0xF28C8C, 0xFCE4D6, 95),
    pista("Sin señal", "Orquesta Digital", 201000, 0x222222, 0x6EA8FF, 0xE0E0E0, 130),
};
constexpr int N = sizeof(PISTAS) / sizeof(PISTAS[0]);
const char* DISPOSITIVOS[] = {"Sonos Sala", "MacBook", "iPhone"};
}  // namespace

void ReproductorDemo::iniciar() {
  idx_ = 0;
  e_.volumen = 35;
  e_.reproduciendo = true;
  e_.nDispositivos = 3;
  for (int i = 0; i < 3; i++) {
    e_.dispositivos[i].nombre = DISPOSITIVOS[i];
    e_.dispositivos[i].activo = (i == 0);
  }
  cargar();
  e_.posMs = 47000;
  ultimo_ = millis();
}

void ReproductorDemo::cargar() {
  e_.actual = PISTAS[idx_];
  e_.hayPista = true;
  e_.nCola = 3;
  for (int k = 0; k < 3; k++) e_.cola[k] = PISTAS[(idx_ + k + 1) % N];
  e_.meGusta = gustos_[idx_];
  e_.posMs = 0;
}

void ReproductorDemo::saltar(int d) {
  idx_ = ((idx_ + d) % N + N) % N;
  cargar();
  e_.reproduciendo = true;
}

void ReproductorDemo::alternarMeGusta() {
  gustos_[idx_] = !gustos_[idx_];
  e_.meGusta = gustos_[idx_];
}

void ReproductorDemo::elegirDispositivo(uint8_t i) {
  for (int k = 0; k < e_.nDispositivos; k++) e_.dispositivos[k].activo = (k == i);
}

void ReproductorDemo::actualizar(uint32_t ahora) {
  uint32_t dt = ahora - ultimo_;
  ultimo_ = ahora;
  if (!e_.reproduciendo) return;
  e_.posMs += dt;
  if (e_.posMs >= e_.actual.duracionMs) saltar(1);
}
