#include "pantalla.h"

#include "textos.h"

#include <mbedtls/base64.h>

#include "fuentes/fuentes.h"

namespace {
constexpr int W = 468, C = 234;  // la pantalla reporta 468x468

// Colores (RGB888; la librería los convierte)
constexpr uint32_t NEGRO = 0x000000;
constexpr uint32_t TINTA = 0x111111;  // texto sobre botones de color
constexpr uint32_t BLANCO = 0xF2F2F2;
constexpr uint32_t GRIS = 0xA9A9A9;
constexpr uint32_t GRIS_OSCURO = 0x8A8A8A;
constexpr uint32_t PISTA_ANILLO = 0x222222;
uint32_t ACENTO = 0x1ED760;  // color principal: verde de Spotify por defecto (cambia en Ajustes)
constexpr uint32_t AZUL = 0x6EA8FF;
constexpr uint32_t APAGADO = 0x444444;

// Fuente VLW cargada desde un arreglo en flash
struct Fuente {
  lgfx::PointerWrapper datos;
  lgfx::VLWfont vlw;
  void cargar(const uint8_t* a) {
    datos.set(a);
    vlw.loadFont(&datos);
  }
};
Fuente fTitulo, fArtista, fChica, fEtiqueta, fLista, fNumero;

// Anillo con bordes suavizados: se precalcula qué píxeles toca, cuánto cubre cada uno
// y en qué ángulo está (0 = arriba, en sentido horario).
constexpr float ANILLO_R = 225.0f, ANILLO_MEDIO = 4.0f;
struct PixelAnillo { uint16_t x, y; uint16_t ang; uint8_t cob; };
PixelAnillo* anilloPx = nullptr;
uint32_t anilloN = 0;

void prepararAnillo() {
  const float rMin = ANILLO_R - ANILLO_MEDIO - 1, rMax = ANILLO_R + ANILLO_MEDIO + 1;
  uint32_t n = 0;
  for (int pasada = 0; pasada < 2; pasada++) {
    n = 0;
    for (int y = 0; y < W; y++) {
      for (int x = 0; x < W; x++) {
        float dx = x - C, dy = y - C, d = sqrtf(dx * dx + dy * dy);
        if (d < rMin || d > rMax) continue;
        float cob = ANILLO_MEDIO + 0.5f - fabsf(d - ANILLO_R);
        if (cob <= 0) continue;
        if (pasada == 1) {
          float a = atan2f(dx, -dy);  // 0 arriba, horario
          if (a < 0) a += 2 * M_PI;
          anilloPx[n] = {(uint16_t)x, (uint16_t)y, (uint16_t)(a / (2 * M_PI) * 65535), (uint8_t)(fminf(cob, 1) * 255)};
        }
        n++;
      }
    }
    if (pasada == 0) anilloPx = (PixelAnillo*)heap_caps_malloc(n * sizeof(PixelAnillo), MALLOC_CAP_SPIRAM);
    if (!anilloPx) return;
  }
  anilloN = n;
}

inline uint32_t escalar(uint32_t c, uint8_t k) {
  return (((c >> 16 & 0xFF) * k / 255) << 16) | (((c >> 8 & 0xFF) * k / 255) << 8) | ((c & 0xFF) * k / 255);
}
}  // namespace

bool Pantalla::iniciar() {
  fTitulo.cargar(fuente_titulo);
  fArtista.cargar(fuente_artista);
  fChica.cargar(fuente_chica);
  fEtiqueta.cargar(fuente_etiqueta);
  fLista.cargar(fuente_lista);
  fNumero.cargar(fuente_numero);

  prepararAnillo();

  lienzo_.setPsram(true);
  lienzo_.setColorDepth(16);
  return lienzo_.createSprite(W, W) != nullptr;
}

String Pantalla::recortar(const String& s, int anchoMax) {
  if (lienzo_.textWidth(s) <= anchoMax) return s;
  String r = s;
  const String puntos = "…";
  while (r.length() > 0 && lienzo_.textWidth(r + puntos) > anchoMax) {
    // quitar el último carácter UTF-8 completo
    int i = r.length() - 1;
    while (i > 0 && (static_cast<uint8_t>(r[i]) & 0xC0) == 0x80) i--;
    r.remove(i);
  }
  r.trim();
  return r + puntos;
}

void Pantalla::anillo(float f, uint32_t color) {
  if (f < 0) f = 0;
  if (f > 1) f = 1;
  uint32_t fin = (uint32_t)(f * 65535);
  for (uint32_t i = 0; i < anilloN; i++) {
    const PixelAnillo& p = anilloPx[i];
    lienzo_.drawPixel(p.x, p.y, escalar(p.ang <= fin && f > 0 ? color : PISTA_ANILLO, p.cob));
  }
  if (f <= 0) return;
  // puntas redondeadas y suavizadas
  float a = f * 2 * M_PI;
  lienzo_.fillSmoothCircle(C, C - (int)ANILLO_R, (int)ANILLO_MEDIO, color);
  lienzo_.fillSmoothCircle(C + ANILLO_R * sinf(a), C - ANILLO_R * cosf(a), (int)ANILLO_MEDIO, color);
}

void Pantalla::puntosVista(Vista v) {
  for (int i = 0; i < NUM_VISTAS; i++) {
    int y = C + i * 18 - (NUM_VISTAS - 1) * 9;  // columna centrada
    lienzo_.fillSmoothCircle(30, y, 4, i == static_cast<int>(v) ? BLANCO : APAGADO);
  }
}

void Pantalla::corazon(int x, int y, int r, uint32_t color) {
  int rc = r / 2 + 1;
  lienzo_.fillSmoothCircle(x - r / 2, y - r / 3, rc, color);
  lienzo_.fillSmoothCircle(x + r / 2, y - r / 3, rc, color);
  lienzo_.fillTriangle(x - r - 1, y - r / 6, x + r + 1, y - r / 6, x, y + r, color);
  lienzo_.drawWideLine(x - r - 1, y - r / 6, x, y + r, 0.6f, color);
  lienzo_.drawWideLine(x + r + 1, y - r / 6, x, y + r, 0.6f, color);
}

void Pantalla::portada(const Pista& p, M5Canvas* img, int x, int y, int lado, bool pausada) {
  if (img) {
    img->pushSprite(&lienzo_, x, y);
  } else {  // portada dibujada (demo, o mientras baja la imagen)
    float k = lado / 190.0f;  // mismas proporciones que la vista previa
    lienzo_.fillSmoothRoundRect(x, y, lado, lado, 18, p.c1);
    lienzo_.fillSmoothCircle(x + p.cx * k, y + 70 * k, 58 * k, p.c2);
    lienzo_.fillSmoothRoundRect(x + 20 * k, y + 118 * k, 150 * k, 40 * k, 20 * k, p.c3);
  }
  if (pausada) {
    lienzo_.fillRectAlpha(x, y, lado, lado, 140, NEGRO);
    int bw = lado / 12, bh = lado / 3, cx = x + lado / 2, cy = y + lado / 2;
    lienzo_.fillSmoothRoundRect(cx - bw * 2, cy - bh / 2, bw, bh, 3, BLANCO);
    lienzo_.fillSmoothRoundRect(cx + bw, cy - bh / 2, bw, bh, 3, BLANCO);
  }
}

static String mmss(uint32_t ms) {
  uint32_t s = ms / 1000;
  char b[12];
  snprintf(b, sizeof(b), "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
  return b;
}

void Pantalla::vistaMensaje(const String& msg) {
  // Nota musical
  lienzo_.fillSmoothCircle(C - 14, 176, 13, GRIS_OSCURO);
  lienzo_.fillSmoothCircle(C + 22, 166, 13, GRIS_OSCURO);
  lienzo_.drawWideLine(C - 3, 176, C - 3, 120, 2.5f, GRIS_OSCURO);
  lienzo_.drawWideLine(C + 33, 166, C + 33, 110, 2.5f, GRIS_OSCURO);
  lienzo_.drawWideLine(C - 3, 120, C + 33, 110, 4.0f, GRIS_OSCURO);
  // Texto en dos renglones si trae " · "
  lienzo_.setTextDatum(textdatum_t::middle_center);
  int sep = msg.indexOf(" · ");
  lienzo_.setFont(&fArtista.vlw);
  lienzo_.setTextColor(BLANCO);
  lienzo_.drawString(recortar(sep < 0 ? msg : msg.substring(0, sep), 320), C, 250);
  if (sep >= 0) {
    lienzo_.setFont(&fChica.vlw);
    lienzo_.setTextColor(GRIS);
    lienzo_.drawString(recortar(msg.substring(sep + 3), 300), C, 292);
  }
}

void Pantalla::vistaReproduciendo(const EstadoReproduccion& e, M5Canvas* img) {
  if (!e.hayPista) {
    vistaMensaje(e.mensaje.length() ? e.mensaje : String(TX("Cargando…", "Loading…")));
    return;
  }
  const int lado = 200;
  int y = 62;
  portada(e.actual, img, C - lado / 2, y, lado, !e.reproduciendo);
  y += lado + 30;

  lienzo_.setTextDatum(textdatum_t::middle_center);
  lienzo_.setFont(&fTitulo.vlw);
  lienzo_.setTextColor(BLANCO);
  lienzo_.drawString(recortar(e.actual.titulo, 330), C, y);
  y += 40;

  lienzo_.setFont(&fArtista.vlw);
  lienzo_.setTextColor(GRIS);
  lienzo_.drawString(recortar(e.actual.artista, 320), C, y);
  y += 40;

  lienzo_.setFont(&fChica.vlw);
  lienzo_.setTextColor(GRIS_OSCURO);
  String t = mmss(e.posMs) + "  ·  " + mmss(e.actual.duracionMs);
  // Renglón: tiempo [♥] [SONOS], centrado como grupo
  int wT = lienzo_.textWidth(t);
  lienzo_.setFont(&fEtiqueta.vlw);
  int wB = e.enSonos ? lienzo_.textWidth("SONOS") + 20 : 0;
  int total = wT + (e.meGusta ? 30 : 0) + (e.enSonos ? 12 + wB : 0);
  int x = C - total / 2;
  lienzo_.setFont(&fChica.vlw);
  lienzo_.setTextColor(GRIS_OSCURO);
  lienzo_.setTextDatum(textdatum_t::middle_left);
  lienzo_.drawString(t, x, y);
  x += wT;
  if (e.meGusta) {
    corazon(x + 18, y, 9, ACENTO);
    x += 30;
  }
  if (e.enSonos) {  // etiqueta "SONOS": la bocina reproduce su propia cola (modo Sonos)
    x += 12;
    lienzo_.drawRoundRect(x, y - 13, wB, 26, 13, ACENTO);
    lienzo_.drawRoundRect(x + 1, y - 12, wB - 2, 24, 12, ACENTO);
    lienzo_.setFont(&fEtiqueta.vlw);
    lienzo_.setTextColor(ACENTO);
    lienzo_.setTextDatum(textdatum_t::middle_center);
    lienzo_.drawString("SONOS", x + wB / 2, y + 1);
  }
  lienzo_.setTextDatum(textdatum_t::middle_center);
}

int Pantalla::filaEn(Vista v, int16_t y, uint8_t n, uint8_t desp) const {
  if (v == Vista::Cola) {
    if (y < 150) return -1;
    int i = (y - 150) / 76;
    return i < n ? i : -1;
  }
  const int y0 = 128, alto = 52;  // Sonando en
  if (y < y0) return -1;
  int i = (y - y0) / alto;
  if (i >= FILAS_DISPOSITIVOS) return -1;
  i += desp;
  return i < n ? i : -1;
}

void Pantalla::vistaCola(const EstadoReproduccion& e, Reproductor& r) {
  lienzo_.setTextDatum(textdatum_t::middle_center);
  lienzo_.setFont(&fEtiqueta.vlw);
  lienzo_.setTextColor(ACENTO);
  lienzo_.drawString(TX("A CONTINUACIÓN", "UP NEXT"), C, 115);

  for (int i = 0; i < e.nCola; i++) {
    const Pista& p = e.cola[i];
    int y = 150 + i * 76;
    M5Canvas* mini = r.miniatura(i);
    if (mini) {
      mini->pushSprite(&lienzo_, 88, y + 10);
    } else {
      lienzo_.fillSmoothRoundRect(88, y + 10, 52, 52, 8, p.c2);
      lienzo_.fillSmoothRoundRect(98, y + 20, 32, 32, 6, p.c1);
    }
    lienzo_.setTextDatum(textdatum_t::middle_left);
    lienzo_.setFont(&fLista.vlw);
    lienzo_.setTextColor(BLANCO);
    lienzo_.drawString(recortar(p.titulo, 230), 156, y + 25);
    lienzo_.setFont(&fChica.vlw);
    lienzo_.setTextColor(GRIS);
    lienzo_.drawString(recortar(p.artista, 230), 156, y + 52);
  }
}

void Pantalla::vistaDispositivos(const EstadoReproduccion& e, uint8_t desp) {
  lienzo_.setTextDatum(textdatum_t::middle_center);
  lienzo_.setFont(&fEtiqueta.vlw);
  lienzo_.setTextColor(AZUL);
  lienzo_.drawString(TX("SONANDO EN", "PLAYING ON"), C, 100);

  if (e.nDispositivos == 0) {
    lienzo_.setFont(&fChica.vlw);
    lienzo_.setTextColor(GRIS);
    lienzo_.drawString(TX("Buscando dispositivos…", "Looking for devices…"), C, C);
    return;
  }
  const int y0 = 128, alto = 52;
  for (int k = 0; k < FILAS_DISPOSITIVOS && desp + k < e.nDispositivos; k++) {
    const Dispositivo& d = e.dispositivos[desp + k];
    int y = y0 + k * alto + alto / 2;
    lienzo_.fillSmoothCircle(98, y, 6, d.activo ? AZUL : APAGADO);
    lienzo_.setTextDatum(textdatum_t::middle_left);
    lienzo_.setFont(&fLista.vlw);
    lienzo_.setTextColor(d.activo ? AZUL : BLANCO);
    lienzo_.drawString(recortar(d.nombre, 260), 116, y);
  }
  // Flechas si hay más dispositivos arriba o abajo (girar el dedo para desplazar)
  if (desp > 0) lienzo_.fillTriangle(C - 8, 122, C + 8, 122, C, 114, GRIS);
  if (desp + FILAS_DISPOSITIVOS < e.nDispositivos)
    lienzo_.fillTriangle(C - 8, y0 + FILAS_DISPOSITIVOS * alto + 4, C + 8, y0 + FILAS_DISPOSITIVOS * alto + 4, C,
                         y0 + FILAS_DISPOSITIVOS * alto + 12, GRIS);
}

void Pantalla::iconoAleatorio(int x, int y, uint32_t c) {
  // dos flechas que se cruzan
  lienzo_.drawWideLine(x - 7, y - 5, x + 5, y + 5, 1.2f, c);
  lienzo_.drawWideLine(x - 7, y + 5, x + 5, y - 5, 1.2f, c);
  lienzo_.fillTriangle(x + 8, y - 5, x + 3, y - 8, x + 3, y - 2, c);
  lienzo_.fillTriangle(x + 8, y + 5, x + 3, y + 2, x + 3, y + 8, c);
}

void Pantalla::iconoRepetir(int x, int y, uint32_t c, bool una) {
  // lazo con flecha; con "1" adentro si repite la canción
  lienzo_.drawWideLine(x - 7, y - 4, x + 5, y - 4, 1.2f, c);
  lienzo_.drawWideLine(x + 7, y + 4, x - 5, y + 4, 1.2f, c);
  lienzo_.drawWideLine(x - 7, y - 4, x - 7, y + 1, 1.2f, c);
  lienzo_.drawWideLine(x + 7, y + 4, x + 7, y - 1, 1.2f, c);
  lienzo_.fillTriangle(x + 8, y - 4, x + 3, y - 7, x + 3, y - 1, c);
  lienzo_.fillTriangle(x - 8, y + 4, x - 3, y + 1, x - 3, y + 7, c);
  if (una) lienzo_.fillRect(x - 1, y - 2, 2, 5, c);
}

// --- Mis playlists -----------------------------------------------------------
namespace {
constexpr int LISTA_Y0 = 166, LISTA_Y_MAX = 398, ALTO_ELEM = 52, ALTO_ENC = 30;
}

int Pantalla::chipListaEn(int16_t x, int16_t y) const {
  if (abs(y - 132) > 22 || abs(x - C) > 130) return -1;
  return x < C ? 0 : 1;
}

int Pantalla::elementoListaEn(int16_t y, const EstadoReproduccion& e, uint8_t desp) const {
  int yy = LISTA_Y0;
  for (int i = desp; i < e.nListas; i++) {
    int h = e.listas[i].encabezado ? ALTO_ENC : ALTO_ELEM;
    if (yy + h > LISTA_Y_MAX) break;
    if (y >= yy && y < yy + h) return e.listas[i].encabezado ? -1 : i;
    yy += h;
  }
  return -1;
}

void Pantalla::vistaListas(const EstadoReproduccion& e, uint8_t desp, Reproductor& r) {
  lienzo_.setTextDatum(textdatum_t::middle_center);
  lienzo_.setFont(&fEtiqueta.vlw);
  lienzo_.setTextColor(ACENTO);
  lienzo_.drawString(e.destinoSonos ? TX("MIS PLAYLISTS · SONOS", "MY PLAYLISTS · SONOS") : TX("MIS PLAYLISTS", "MY PLAYLISTS"), C, 92);

  // Aleatorio y repetir
  const char* rep[] = {TX("Repetir", "Repeat"), TX("Repetir", "Repeat"), TX("Repetir 1", "Repeat 1")};
  for (int k = 0; k < 2; k++) {
    bool activo = k == 0 ? e.aleatorio : e.repetir > 0;
    int cx = C + (k == 0 ? -66 : 66);
    // Con Sonos no se pueden cambiar: se ven atenuados (pero muestran el estado real)
    uint32_t fondo = e.modoBloqueado ? (activo ? 0x1C4A2E : 0x1A1A1C) : (activo ? ACENTO : 0x2A2A2C);
    uint32_t tinta = e.modoBloqueado ? GRIS_OSCURO : (activo ? 0x111111 : BLANCO);
    lienzo_.fillSmoothRoundRect(cx - 62, 132 - 18, 124, 36, 18, fondo);
    lienzo_.setFont(&fEtiqueta.vlw);
    String texto = k == 0 ? TX("Aleatorio", "Shuffle") : rep[e.repetir % 3];
    int x0 = cx - (16 + 6 + lienzo_.textWidth(texto)) / 2;  // ícono + espacio + texto, centrados
    if (k == 0) iconoAleatorio(x0 + 8, 132, tinta);
    else iconoRepetir(x0 + 8, 132, tinta, e.repetir == 2);
    lienzo_.setTextDatum(textdatum_t::middle_left);
    lienzo_.setTextColor(tinta);
    lienzo_.drawString(texto, x0 + 22, 132);
    lienzo_.setTextDatum(textdatum_t::middle_center);
  }

  if (e.nListas == 0) {
    lienzo_.setFont(&fChica.vlw);
    lienzo_.setTextColor(GRIS);
    lienzo_.drawString(TX("Cargando tus playlists…", "Loading your playlists…"), C, 250);
    return;
  }
  int y = LISTA_Y0, ultimo = desp;
  for (int i = desp; i < e.nListas; i++) {
    const ElementoLista& x = e.listas[i];
    int h = x.encabezado ? ALTO_ENC : ALTO_ELEM;
    if (y + h > LISTA_Y_MAX) break;
    lienzo_.setTextDatum(textdatum_t::middle_left);
    if (x.encabezado) {
      lienzo_.setFont(&fEtiqueta.vlw);
      lienzo_.setTextColor(GRIS_OSCURO);
      lienzo_.drawString(x.nombre, 92, y + h / 2 + 2);
    } else {
      M5Canvas* mini = r.miniaturaLista(i);
      if (mini) {
        float z = 40.0f / 52;
        mini->pushRotateZoom(&lienzo_, 92 + 20, y + h / 2, 0, z, z);
      } else {
        lienzo_.fillSmoothRoundRect(92, y + 6, 40, 40, 7, x.c2);
        lienzo_.fillSmoothRoundRect(100, y + 14, 24, 24, 5, x.c1);
      }
      lienzo_.setFont(&fLista.vlw);
      lienzo_.setTextColor(BLANCO);
      lienzo_.drawString(recortar(x.nombre, 236), 144, y + 17);
      lienzo_.setFont(&fChica.vlw);
      lienzo_.setTextColor(GRIS);
      lienzo_.drawString(recortar(x.detalle, 236), 144, y + 39);
    }
    y += h;
    ultimo = i;
  }
  // Flechas si hay más arriba o abajo (girar desde la orilla para recorrer)
  if (desp > 0) lienzo_.fillTriangle(C - 8, 160, C + 8, 160, C, 152, GRIS);
  if (ultimo < e.nListas - 1) lienzo_.fillTriangle(C - 8, 404, C + 8, 404, C, 412, GRIS);
}

void Pantalla::capaVolumen(const EstadoReproduccion& e) {
  lienzo_.fillRectAlpha(0, 0, W, W, 210, NEGRO);
  lienzo_.setTextDatum(textdatum_t::middle_center);
  lienzo_.setFont(&fEtiqueta.vlw);
  lienzo_.setTextColor(GRIS);
  lienzo_.drawString(TX("VOLUMEN", "VOLUME"), C, 140);
  lienzo_.setFont(&fNumero.vlw);
  lienzo_.setTextColor(AZUL);
  lienzo_.drawString(String(e.volumen), C, C);
  for (int i = 0; i < e.nDispositivos; i++) {
    if (!e.dispositivos[i].activo) continue;
    lienzo_.setFont(&fChica.vlw);
    lienzo_.setTextColor(GRIS);
    lienzo_.drawString(recortar(e.dispositivos[i].nombre, 260), C, 330);
  }
}

void Pantalla::avisoAbajo(const String& txt) {
  lienzo_.setFont(&fChica.vlw);
  int w = lienzo_.textWidth(txt) + 36;
  if (w > 330) w = 330;
  int h = 42, y = 372;
  lienzo_.fillSmoothRoundRect(C - w / 2, y - h / 2, w, h, h / 2, BLANCO);
  lienzo_.setTextDatum(textdatum_t::middle_center);
  lienzo_.setTextColor(TINTA);  // uint32_t: un int lo toma como RGB565 (salía azul)
  lienzo_.drawString(recortar(txt, w - 30), C, y);
}

void Pantalla::bateria(int nivel, bool cargando) {
  // Arriba al centro: ícono y porcentaje. Gris normal, verde cargando, rojo si queda poco.
  uint32_t color = cargando ? 0x9BE3C8 : (nivel < 15 ? 0xF28C8C : 0xCFCFCF);
  const int y = 44, x0 = C - 40;
  lienzo_.drawRoundRect(x0, y - 7, 24, 14, 3, color);
  lienzo_.drawRoundRect(x0 + 1, y - 6, 22, 12, 2, color);
  lienzo_.fillRoundRect(x0 + 24, y - 3, 3, 6, 1, color);
  if (cargando) {  // rayo
    lienzo_.fillTriangle(x0 + 13, y - 5, x0 + 8, y + 1, x0 + 12, y + 1, color);
    lienzo_.fillTriangle(x0 + 11, y - 1, x0 + 15, y - 1, x0 + 10, y + 5, color);
  } else {
    int ancho = max(2, min(18, nivel * 18 / 100));
    lienzo_.fillRect(x0 + 3, y - 4, ancho, 8, color);
  }
  lienzo_.setFont(&fChica.vlw);
  lienzo_.setTextDatum(textdatum_t::middle_left);
  lienzo_.setTextColor(color);
  lienzo_.drawString(String(nivel) + "%", x0 + 32, y);
}

void Pantalla::candado(int x) {
  // asa: media circunferencia hecha con segmentos gruesos suavizados
  const int yc = 34;
  const float r = 8.0f, grosor = 1.8f;
  float px = x - r, py = yc;
  for (int i = 1; i <= 12; i++) {
    float a = M_PI + M_PI * i / 12;  // de izquierda a derecha por arriba
    float nx = x + r * cosf(a), ny = yc + r * sinf(a);
    lienzo_.drawWideLine(px, py, nx, ny, grosor, BLANCO);
    px = nx; py = ny;
  }
  lienzo_.drawWideLine(x - r, yc, x - r, yc + 6, grosor, BLANCO);
  lienzo_.drawWideLine(x + r, yc, x + r, yc + 6, grosor, BLANCO);
  // cuerpo
  lienzo_.fillSmoothRoundRect(x - 13, yc + 5, 26, 19, 4, BLANCO);
}

void Pantalla::dibujar(Reproductor& r, const EstadoUI& ui, uint32_t ahora) {
  const EstadoReproduccion& e = r.estado();
  lienzo_.fillScreen(NEGRO);
  bool volumen = ahora < ui.volumenHasta;

  switch (ui.vista) {
    case Vista::Reproduciendo: vistaReproduciendo(e, r.portada()); break;
    case Vista::Cola: vistaCola(e, r); break;
    case Vista::Dispositivos: vistaDispositivos(e, ui.desplazamiento); break;
    case Vista::Listas: vistaListas(e, ui.desplazamiento, r); break;
  }
  if (volumen) capaVolumen(e);

  float f = 0;
  if (volumen) f = e.volumen / 100.0f;
  else if (ui.vista == Vista::Reproduciendo && e.hayPista && e.actual.duracionMs)
    f = (float)e.posMs / e.actual.duracionMs;
  anillo(f, volumen ? AZUL : ACENTO);

  puntosVista(ui.vista);
  if (ui.bateria >= 0) bateria(ui.bateria, ui.cargando);
  if (ui.bloqueado) candado(ui.bateria >= 0 ? C - 72 : C);  // con batería visible, el candado va a su izquierda
  if (ahora < ui.avisoHasta) avisoAbajo(ui.aviso);
}

void Pantalla::enviar() {
  M5.Display.waitDisplay();  // no pisar el envío anterior
  lienzo_.pushSprite(0, 0);
  M5.Display.display();      // esta pantalla usa memoria intermedia: hay que mandarla
  if (ajustes.capturaPedida) {
    ajustes.capturaPedida = false;
    enviarCaptura();
  }
}

void Pantalla::enviarCaptura() {
  // Cada renglón: "IMG <y> <base64 de 468 píxeles RGB565>". El prefijo permite separarlo de los demás mensajes.
  const uint8_t* px = (const uint8_t*)lienzo_.getBuffer();
  if (!px) return;
  Serial.setTxTimeoutMs(500);  // aquí sí esperar: si no, se pierden renglones
  static char b64[1300];
  Serial.printf("IMG_INICIO %d %d\n", W, W);
  for (int y = 0; y < W; y++) {
    size_t n = 0;
    mbedtls_base64_encode((unsigned char*)b64, sizeof(b64), &n, px + y * W * 2, W * 2);
    b64[n] = 0;
    Serial.printf("IMG %d %s\n", y, b64);
  }
  Serial.println("IMG_FIN");
  Serial.flush();
  Serial.setTxTimeoutMs(0);
}

void Pantalla::textoCentrado(const String& s, int y, int anchoMax) {
  lienzo_.setTextDatum(textdatum_t::middle_center);
  lienzo_.drawString(recortar(s, anchoMax), C, y);
}

void Pantalla::qr(const String& texto, int lado, int y) {
  lienzo_.fillSmoothRoundRect(C - lado / 2 - 10, y - 10, lado + 20, lado + 20, 12, BLANCO);
  lienzo_.qrcode(texto.c_str(), C - lado / 2, y, lado, 1);
}

void Pantalla::dibujarConfig(const EstadoConfig& c, uint32_t ahora) {
  lienzo_.fillScreen(NEGRO);
  switch (c.paso) {
    case PasoConfig::Opciones: {
      lienzo_.setFont(&fTitulo.vlw);
      lienzo_.setTextColor(BLANCO);
      textoCentrado(TX("Configuración", "Setup"), 108, 340);
      const char* textos[] = {TX("Ajustes", "Settings"), TX("Cambiar solo el WiFi", "Change Wi-Fi only"),
                             TX("Configurar todo", "Set up everything"), TX("Regresar", "Back")};
      for (int i = 0; i < 4; i++) {
        int y = 172 + i * 62;
        lienzo_.fillSmoothRoundRect(C - 150, y - 27, 300, 54, 27, i == 0 ? ACENTO : 0x2A2A2C);
        lienzo_.setFont(&fLista.vlw);
        lienzo_.setTextColor(i == 0 ? 0x111111 : BLANCO);
        textoCentrado(textos[i], y, 270);
      }
      break;
    }
    case PasoConfig::RedReloj:
      lienzo_.setFont(&fTitulo.vlw);
      lienzo_.setTextColor(BLANCO);
      textoCentrado(TX("Configura tu reloj", "Set up your watch"), 82, 340);
      qr(c.qrRedReloj, 180, 116);
      lienzo_.setFont(&fChica.vlw);
      lienzo_.setTextColor(GRIS);
      textoCentrado(TX("Escanéalo con tu celular", "Scan it with your phone"), 334, 320);
      lienzo_.fillSmoothRoundRect(C - 78, 388 - 22, 156, 44, 22, 0x2A2A2C);
      lienzo_.setFont(&fEtiqueta.vlw);
      lienzo_.setTextColor(BLANCO);
      textoCentrado(TX("Ver demo", "Try demo"), 388, 140);
      break;
    case PasoConfig::Conectando: {
      lienzo_.fillArc(C, 170, 34, 42, 0, 360, 0x2A2A2C);
      int a = (ahora / 4) % 360;
      lienzo_.fillArc(C, 170, 34, 42, a, a + 90, ACENTO);
      lienzo_.setFont(&fTitulo.vlw);
      lienzo_.setTextColor(BLANCO);
      textoCentrado(TX("Conectando…", "Connecting…"), 260, 340);
      lienzo_.setFont(&fArtista.vlw);
      lienzo_.setTextColor(GRIS);
      textoCentrado(c.redCasa, 304, 320);
      break;
    }
    case PasoConfig::ErrorWifi:
      lienzo_.setFont(&fTitulo.vlw);
      lienzo_.setTextColor(0xF28C8C);
      textoCentrado(TX("No se pudo conectar", "Couldn't connect"), 200, 360);
      lienzo_.setFont(&fChica.vlw);
      lienzo_.setTextColor(GRIS);
      textoCentrado(TX("Revisa la contraseña", "Check the password"), 250, 320);
      textoCentrado(TX("en tu celular", "on your phone"), 280, 320);
      break;
    case PasoConfig::Login:
      lienzo_.setFont(&fTitulo.vlw);
      lienzo_.setTextColor(BLANCO);
      textoCentrado(TX("Conecta tu Spotify", "Connect Spotify"), 82, 340);
      qr(c.urlReloj, 180, 116);
      lienzo_.setFont(&fChica.vlw);
      lienzo_.setTextColor(GRIS);
      textoCentrado(TX("Escanéalo con el celular", "Scan it with your phone"), 334, 320);
      textoCentrado(TX("en tu red de casa", "on your home Wi-Fi"), 364, 300);
      break;
    case PasoConfig::Listo:
      lienzo_.fillSmoothCircle(C, 170, 46, ACENTO);
      lienzo_.drawWideLine(C - 20, 172, C - 6, 186, 4.5f, NEGRO);
      lienzo_.drawWideLine(C - 6, 186, C + 22, 156, 4.5f, NEGRO);
      lienzo_.setFont(&fTitulo.vlw);
      lienzo_.setTextColor(BLANCO);
      textoCentrado(c.soloWifi ? TX("WiFi cambiado", "Wi-Fi changed") : TX("¡Listo!", "All set!"), 262, 340);
      lienzo_.setFont(&fArtista.vlw);
      lienzo_.setTextColor(GRIS);
      textoCentrado(c.soloWifi ? TX("Regresando al tablero", "Back to the dashboard") : TX("Ya puedes usar tu reloj", "Your watch is ready"), 304, 340);
      break;
  }
}

void Pantalla::arcoOrilla(float grados, float medioAncho, uint32_t color) {
  // Pinta un tramo del anillo del borde (0° = arriba, sentido horario), con bordes suaves
  int32_t centro = grados / 360.0f * 65536, ancho = medioAncho / 360.0f * 65536;
  for (uint32_t i = 0; i < anilloN; i++) {
    int32_t d = (int32_t)anilloPx[i].ang - centro;
    if (d > 32768) d -= 65536;
    if (d < -32768) d += 65536;
    if (abs(d) > ancho) continue;
    lienzo_.drawPixel(anilloPx[i].x, anilloPx[i].y, escalar(color, anilloPx[i].cob));
  }
}

void Pantalla::dibujarTutorial(int paso, int total, const char* titulo, const char* texto, const char* pista,
                               bool resaltarOrilla, int boton) {
  lienzo_.fillScreen(NEGRO);
  if (boton) {
    // G1 arriba a la derecha (~la 1:30) y G2 arriba a la izquierda (~las 10:30): ajustado viéndolo en el reloj
    float grados = boton == 1 ? 45.0f : 315.0f;
    uint32_t color = boton == 1 ? 0x4A7BF7 : 0xF5B841;
    arcoOrilla(grados, 16.0f, color);
    float a = grados * DEG_TO_RAD;
    lienzo_.setFont(&fEtiqueta.vlw);
    lienzo_.setTextDatum(textdatum_t::middle_center);
    lienzo_.setTextColor(color);
    lienzo_.drawString(boton == 1 ? "G1" : "G2", C + 188 * sinf(a), C - 188 * cosf(a));
  }
  if (resaltarOrilla) arcoOrilla(60.0f, 55.0f, AZUL);
  lienzo_.setFont(&fEtiqueta.vlw);
  lienzo_.setTextColor(resaltarOrilla ? AZUL : ACENTO);
  textoCentrado(String(paso) + TX(" DE ", " OF ") + String(total), 140, 300);
  lienzo_.setFont(&fTitulo.vlw);
  lienzo_.setTextColor(BLANCO);
  textoCentrado(titulo, 186, 360);
  lienzo_.setFont(&fArtista.vlw);
  lienzo_.setTextColor(GRIS);
  String t = texto;  // hasta tres renglones separados por '\n'
  int y = 234;
  while (t.length() && y <= 302) {
    int salto = t.indexOf('\n');
    textoCentrado(salto < 0 ? t : t.substring(0, salto), y, 340);
    t = salto < 0 ? String() : t.substring(salto + 1);
    y += 34;
  }
  lienzo_.setFont(&fChica.vlw);
  lienzo_.setTextColor(GRIS_OSCURO);
  textoCentrado(pista, 350, 300);
}

void Pantalla::fijarColorPrincipal(uint32_t color) { ACENTO = color; }

void Pantalla::dibujarAjustes(const Ajustes& a) {
  lienzo_.fillScreen(NEGRO);
  lienzo_.setFont(&fEtiqueta.vlw);
  lienzo_.setTextColor(ACENTO);
  textoCentrado(TX("AJUSTES", "SETTINGS"), 92, 300);
  const char* etiquetas[] = {TX("Atenuar", "Dim"),          TX("Tiempo", "Timeout"), TX("Brillo", "Brightness"),
                             TX("Vibración", "Vibration"), TX("Color", "Color"),    TX("Idioma", "Language")};
  const char* si = TX("Sí", "Yes");
  String valores[] = {a.atenuar ? si : "No", a.textoTiempo(), a.textoBrillo(), a.vibracion ? si : "No",
                      a.textoColor(), a.textoIdioma()};
  for (int i = 0; i < 6; i++) {
    int y = 132 + i * 42;
    lienzo_.setFont(&fLista.vlw);
    lienzo_.setTextDatum(textdatum_t::middle_left);
    lienzo_.setTextColor(BLANCO);
    lienzo_.drawString(etiquetas[i], 96, y);
    lienzo_.setTextDatum(textdatum_t::middle_right);
    lienzo_.setTextColor(ACENTO);
    lienzo_.drawString(valores[i], 372, y);
    if (i == 4) lienzo_.fillSmoothCircle(372 - lienzo_.textWidth(valores[i]) - 16, y, 8, ACENTO);  // muestra del color
    if (i < 5) lienzo_.drawFastHLine(96, y + 21, 276, 0x1C1C1E);
  }
  lienzo_.fillSmoothRoundRect(C - 70, 392 - 22, 140, 44, 22, ACENTO);
  lienzo_.setFont(&fLista.vlw);
  lienzo_.setTextColor(TINTA);  // uint32_t: un int lo toma como RGB565 (salía azul)
  textoCentrado(TX("Listo", "Done"), 392, 120);
}

void Pantalla::dibujarFinTutorial() {
  lienzo_.fillScreen(NEGRO);
  lienzo_.fillSmoothCircle(C, 148, 40, ACENTO);
  lienzo_.drawWideLine(C - 17, 150, C - 5, 162, 4.0f, NEGRO);
  lienzo_.drawWideLine(C - 5, 162, C + 19, 136, 4.0f, NEGRO);
  lienzo_.setFont(&fTitulo.vlw);
  lienzo_.setTextColor(BLANCO);
  textoCentrado(TX("¡Terminaste!", "You're done!"), 222, 340);
  lienzo_.setFont(&fArtista.vlw);
  lienzo_.setTextColor(GRIS);
  textoCentrado(TX("Ya sabes usar tu reloj", "Now you know the controls"), 260, 340);
  const char* textos[] = {TX("Seguir en el demo", "Keep exploring"), TX("Salir", "Exit")};
  for (int i = 0; i < 2; i++) {
    int y = 318 + i * 64;
    lienzo_.fillSmoothRoundRect(C - 130, y - 25, 260, 50, 25, i == 1 ? ACENTO : 0x2A2A2C);
    lienzo_.setFont(&fLista.vlw);
    lienzo_.setTextColor(i == 1 ? 0x111111 : BLANCO);
    textoCentrado(textos[i], y, 240);
  }
}

void Pantalla::superponerReconfig(float f) {
  lienzo_.fillRectAlpha(0, 0, W, W, 220, NEGRO);
  anillo(f, ACENTO);
  lienzo_.setFont(&fTitulo.vlw);
  lienzo_.setTextColor(BLANCO);
  textoCentrado(TX("Mantén G1 + G2", "Hold G1 + G2"), 214, 340);
  lienzo_.setFont(&fChica.vlw);
  lienzo_.setTextColor(GRIS);
  textoCentrado(TX("Abriendo la configuración…", "Opening setup…"), 258, 320);
}
