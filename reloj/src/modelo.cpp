#include "modelo.h"

#include "ajustes.h"

namespace {
Pista pista(const char* t, const char* a, uint32_t d, uint32_t c1, uint32_t c2, uint32_t c3, int16_t cx) {
  Pista p;
  p.titulo = t; p.artista = a; p.duracionMs = d;
  p.c1 = c1; p.c2 = c2; p.c3 = c3; p.cx = cx;
  return p;
}
// Canciones y playlists inventadas del demo, en los dos idiomas (índice: 0 inglés, 1 español)
struct PistaDemo { const char* titulo[2]; const char* artista[2]; uint32_t dur, c1, c2, c3; int16_t cx; };
const PistaDemo PISTAS_DEMO[] = {
    {{"Neon Light", "Luz de neón"}, {"The Satellites", "Los Satélites"}, 214000, 0x2B3A67, 0xFF8A3D, 0xF3E8D2, 120},
    {{"High Tide", "Marea alta"}, {"Valerie Coast", "Valeria Costa"}, 187000, 0x0F4C45, 0x9BE3C8, 0xF2C14E, 70},
    {{"Mile Zero", "Kilómetro cero"}, {"North Band", "Banda Norte"}, 245000, 0x5B1E2D, 0xF28C8C, 0xFCE4D6, 95},
    {{"No Signal", "Sin señal"}, {"Digital Orchestra", "Orquesta Digital"}, 201000, 0x222222, 0x6EA8FF, 0xE0E0E0, 130},
};
constexpr int N = sizeof(PISTAS_DEMO) / sizeof(PISTAS_DEMO[0]);
Pista PISTAS[N];
const char* DISPOSITIVOS[2][3] = {{"Living Room Sonos", "MacBook", "iPhone"}, {"Sonos Sala", "MacBook", "iPhone"}};
struct ListaDemo { bool enc; const char* nombre[2]; const char* detalle[2]; uint32_t c1, c2; };
const ListaDemo LISTAS[] = {
    {true, {"RECENT", "RECIENTES"}, {"", ""}, 0, 0},
    {false, {"Running", "Para correr"}, {"Playlist", "Playlist"}, 0x0F4C45, 0x9BE3C8},
    {false, {"Mile Zero", "Kilómetro cero"}, {"Album · North Band", "Álbum · Banda Norte"}, 0x5B1E2D, 0xF28C8C},
    {true, {"YOUR PLAYLISTS", "TUS PLAYLISTS"}, {"", ""}, 0, 0},
    {false, {"Liked Songs ♥", "Tus Me gusta ♥"}, {"412 songs", "412 canciones"}, 0x2B3A67, 0x1ED760},
    {false, {"Road Trip", "Viaje en carretera"}, {"58 songs", "58 canciones"}, 0x3A2B5B, 0xC9A7FF},
    {false, {"Focus", "Concentración"}, {"120 songs", "120 canciones"}, 0x1F3B2D, 0xA7E3B5},
    {false, {"Sunday at Home", "Domingo en casa"}, {"34 songs", "34 canciones"}, 0x4A3520, 0xF2C14E},
    {false, {"Dinner", "Para la cena"}, {"41 songs", "41 canciones"}, 0x2D2D3A, 0xE0E0E0},
};
}  // namespace

void ReproductorDemo::iniciar() {
  idx_ = 0;
  int id = ajustes.idioma == Ajustes::IDIOMA_ES ? 1 : 0;
  for (int i = 0; i < N; i++)
    PISTAS[i] = pista(PISTAS_DEMO[i].titulo[id], PISTAS_DEMO[i].artista[id], PISTAS_DEMO[i].dur, PISTAS_DEMO[i].c1,
                      PISTAS_DEMO[i].c2, PISTAS_DEMO[i].c3, PISTAS_DEMO[i].cx);
  e_.volumen = 35;
  e_.reproduciendo = true;
  e_.nDispositivos = 3;
  for (int i = 0; i < 3; i++) {
    e_.dispositivos[i].nombre = DISPOSITIVOS[id][i];
    e_.dispositivos[i].activo = (i == 0);
  }
  e_.nListas = 0;
  for (const ListaDemo& l : LISTAS) {
    ElementoLista& x = e_.listas[e_.nListas++];
    x.encabezado = l.enc;
    x.nombre = l.nombre[id];
    x.detalle = l.detalle[id];
    x.uri = l.enc ? "" : "demo";
    x.c1 = l.c1;
    x.c2 = l.c2;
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

void ReproductorDemo::reproducirLista(uint8_t i) {
  if (i >= e_.nListas || e_.listas[i].encabezado) return;
  saltar(1);  // en el demo, "poner una playlist" solo cambia de canción
}

void ReproductorDemo::actualizar(uint32_t ahora) {
  uint32_t dt = ahora - ultimo_;
  ultimo_ = ahora;
  if (!e_.reproduciendo) return;
  e_.posMs += dt;
  if (e_.posMs >= e_.actual.duracionMs) saltar(1);
}
