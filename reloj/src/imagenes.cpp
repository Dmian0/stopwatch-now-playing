#include "imagenes.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>

#include "certificados.h"

CacheImagenes imagenes;

namespace {
// Stream que guarda en PSRAM lo que recibe (para respuestas sin tamaño, como las portadas del Sonos)
class BufferPsram : public Stream {
 public:
  uint8_t* datos = nullptr;
  size_t largo = 0, capacidad = 0;
  ~BufferPsram() { if (datos) heap_caps_free(datos); }
  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t* b, size_t n) override {
    if (largo + n > 400000) return 0;  // tope de seguridad
    if (largo + n > capacidad) {
      size_t nueva = max(capacidad * 2, largo + n + 65536);
      uint8_t* d = (uint8_t*)heap_caps_realloc(datos, nueva, MALLOC_CAP_SPIRAM);
      if (!d) return 0;
      datos = d;
      capacidad = nueva;
    }
    memcpy(datos + largo, b, n);
    largo += n;
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
};

NetworkClientSecure clienteImagenes;  // solo desde la tarea de imágenes (i.scdn.co, HTTPS)
NetworkClient clienteLocal;           // portadas del Sonos en la red local (http://ip:1400/getaa?...)
HTTPClient httpImagenes;              // mismo objeto siempre: reutiliza la conexión
HTTPClient httpLocal;

class Candado {
 public:
  explicit Candado(SemaphoreHandle_t m) : m_(m) { xSemaphoreTake(m_, portMAX_DELAY); }
  ~Candado() { xSemaphoreGive(m_); }

 private:
  SemaphoreHandle_t m_;
};

// Oscurece las esquinas para que la imagen quede redondeada y con borde suave
void redondear(M5Canvas* c, int lado, int r) {
  for (int esq = 0; esq < 4; esq++) {
    int ox = (esq & 1) ? lado - r : 0, oy = (esq & 2) ? lado - r : 0;
    float cx = (esq & 1) ? lado - r - 0.5f : r - 0.5f, cy = (esq & 2) ? lado - r - 0.5f : r - 0.5f;
    for (int y = oy; y < oy + r; y++) {
      for (int x = ox; x < ox + r; x++) {
        float cob = r + 0.5f - hypotf(x - cx, y - cy);
        if (cob >= 1) continue;
        if (cob <= 0) {
          c->drawPixel(x, y, (uint16_t)0);
          continue;
        }
        uint16_t p = c->readPixel(x, y);
        uint8_t k = cob * 255;
        uint16_t rr = ((p >> 11) & 0x1F) * k / 255, gg = ((p >> 5) & 0x3F) * k / 255, bb = (p & 0x1F) * k / 255;
        c->drawPixel(x, y, (uint16_t)((rr << 11) | (gg << 5) | bb));
      }
    }
  }
}
}  // namespace

void CacheImagenes::iniciar() {
  mtx_ = xSemaphoreCreateMutex();
  cola_ = xQueueCreate(32, sizeof(Pedido));  // "Mis playlists" pide hasta ~24 miniaturas de golpe
  xTaskCreatePinnedToCore(tarea, "imagenes", 12288, this, 1, nullptr, 0);
}

bool CacheImagenes::enCache(const String& url, int lado) {
  Candado c(mtx_);
  for (auto& e : cache_)
    if (e.img && e.lado == lado && e.url == url) return true;
  return false;
}

void CacheImagenes::pedir(const String& url, int anchoOriginal, int lado, int radio) {
  if (!url.length() || url.length() >= sizeof(Pedido::url) || enCache(url, lado)) return;
  {
    // ¿Ya viene en camino? (el registro mostró la misma imagen descargada dos veces seguidas)
    Candado c(mtx_);
    for (int i = 0; i < nPend_; i++)
      if (pendLado_[i] == lado && pendUrl_[i] == url) return;
    if (nPend_ < NP) {
      pendUrl_[nPend_] = url;
      pendLado_[nPend_++] = lado;
    }
  }
  Pedido p;
  strlcpy(p.url, url.c_str(), sizeof(p.url));
  p.ancho = anchoOriginal;
  p.lado = lado;
  p.radio = radio;
  if (xQueueSend(cola_, &p, 0) != pdTRUE) {  // fila llena: que no quede marcada "en camino" para siempre
    Candado c(mtx_);
    for (int i = 0; i < nPend_; i++)
      if (pendLado_[i] == lado && pendUrl_[i] == url) {
        pendUrl_[i] = pendUrl_[nPend_ - 1];
        pendLado_[i] = pendLado_[nPend_ - 1];
        nPend_--;
        break;
      }
  }
}

M5Canvas* CacheImagenes::buscar(const String& url, int lado) {
  if (!url.length()) return nullptr;
  Candado c(mtx_);
  for (auto& e : cache_) {
    if (e.img && e.lado == lado && e.url == url) {
      e.usado = millis();
      return e.img;
    }
  }
  return nullptr;
}

void CacheImagenes::tarea(void* yo) { static_cast<CacheImagenes*>(yo)->bucle(); }

void CacheImagenes::bucle() {
  clienteImagenes.setCACertBundle(CERTIFICADOS, CERTIFICADOS_LEN);
  clienteImagenes.setHandshakeTimeout(6);  // por defecto 120 s
  clienteImagenes.setTimeout(6000);
  Pedido p;
  for (;;) {
    if (xQueueReceive(cola_, &p, portMAX_DELAY) != pdTRUE) continue;
    uint32_t t0 = millis();
    M5Canvas* img = enCache(p.url, p.lado) ? nullptr : bajar(p.url, p.ancho, p.lado, p.radio);
    {
      Candado c(mtx_);  // ya no está en camino
      for (int i = 0; i < nPend_; i++)
        if (pendLado_[i] == p.lado && pendUrl_[i] == p.url) {
          pendUrl_[i] = pendUrl_[nPend_ - 1];
          pendLado_[i] = pendLado_[nPend_ - 1];
          nPend_--;
          break;
        }
    }
    if (!img) continue;
    Serial.printf("imagen %dpx lista en %lu ms\n", p.lado, millis() - t0);
    Candado c(mtx_);
    // Reemplazar la entrada menos usada que no se haya dibujado en los últimos 3 s
    int elegido = -1;
    uint32_t masViejo = UINT32_MAX;
    for (int i = 0; i < N; i++) {
      if (!cache_[i].img) {
        elegido = i;
        break;
      }
      if (millis() - cache_[i].usado > 3000 && cache_[i].usado < masViejo) {
        masViejo = cache_[i].usado;
        elegido = i;
      }
    }
    if (elegido < 0) {  // todas en uso: descartar la nueva
      delete img;
      continue;
    }
    delete cache_[elegido].img;
    cache_[elegido].img = img;
    cache_[elegido].url = p.url;
    cache_[elegido].lado = p.lado;
    cache_[elegido].usado = millis() - 2500;  // nueva, pero desplazable si no se usa
  }
}

bool CacheImagenes::bytesGuardados(const char* url, uint8_t*& datos, size_t& largo) {
  for (auto& b : bytes_)
    if (b.datos && b.url == url) {
      b.usado = millis();
      datos = b.datos;
      largo = b.largo;
      return true;
    }
  return false;
}

void CacheImagenes::guardarBytes(const char* url, uint8_t* datos, size_t largo) {
  int elegido = 0;
  for (int i = 0; i < NB; i++) {
    if (!bytes_[i].datos) {
      elegido = i;
      break;
    }
    if (bytes_[i].usado < bytes_[elegido].usado) elegido = i;
  }
  if (bytes_[elegido].datos) heap_caps_free(bytes_[elegido].datos);
  bytes_[elegido].url = url;
  bytes_[elegido].datos = datos;
  bytes_[elegido].largo = largo;
  bytes_[elegido].usado = millis();
}

M5Canvas* CacheImagenes::bajar(const char* url, int anchoOriginal, int lado, int radio) {
  uint8_t* guardado = nullptr;
  size_t largoGuardado = 0;
  if (bytesGuardados(url, guardado, largoGuardado)) {  // ya descargada: solo decodificar en este tamaño
    uint32_t t0 = millis();
    M5Canvas* c = new M5Canvas();
    c->setPsram(true);
    c->setColorDepth(16);
    if (!c->createSprite(lado, lado)) {
      delete c;
      return nullptr;
    }
    c->fillScreen(TFT_BLACK);
    float escala = anchoOriginal > 0 ? (float)lado / anchoOriginal : 1.0f;
    c->drawJpg(guardado, largoGuardado, 0, 0, lado, lado, 0, 0, escala, escala);
    redondear(c, lado, radio);
    Serial.printf("imagen %dpx: sin descargar (ya estaba), decodificar %lu ms\n", lado, millis() - t0);
    return c;
  }
  uint32_t tInicio = millis();
  bool local = strncmp(url, "http://", 7) == 0;  // portada del Sonos (red local)
  HTTPClient& http = local ? httpLocal : httpImagenes;
  http.setReuse(!local);  // las de Spotify vienen del mismo servidor: reutilizar la conexión
  http.setConnectTimeout(5000);
  http.setTimeout(6000);
  bool ok = local ? http.begin(clienteLocal, url) : http.begin(clienteImagenes, url);
  if (!ok) return nullptr;
  int codigo = http.GET();
  if (codigo < 0 && !local) clienteImagenes.stop();  // conexión muerta: abrir una nueva la próxima vez
  int largo = http.getSize();
  if (codigo != 200 || largo > 400000) {
    Serial.printf("imagen: HTTP %d, %d bytes\n", codigo, largo);
    http.end();
    return nullptr;
  }
  uint8_t* buf = nullptr;
  int leidos = 0;
  BufferPsram sinTamano;
  if (largo <= 0) {
    // Sin tamaño (el Sonos manda las portadas "chunked" y cierra la conexión): que HTTPClient la arme completa
    http.writeToStream(&sinTamano);
    buf = sinTamano.datos;
    leidos = largo = sinTamano.largo;
    sinTamano.datos = nullptr;  // ahora el búfer es nuestro (se libera abajo)
    if (!buf || largo <= 0) {
      Serial.printf("imagen sin tamaño: no llegó nada\n");
      http.end();
      return nullptr;
    }
  } else {
    buf = (uint8_t*)heap_caps_malloc(largo, MALLOC_CAP_SPIRAM);
    if (!buf) {
      http.end();
      return nullptr;
    }
    NetworkClient* s = http.getStreamPtr();
    uint32_t limite = millis() + 8000;
    while (leidos < largo && millis() < limite) {
      int disp = s->available();
      if (disp > 0) leidos += s->readBytes(buf + leidos, min(disp, largo - leidos));
      else delay(5);
    }
  }
  http.end();
  uint32_t tDescarga = millis() - tInicio, tDeco0 = millis();

  M5Canvas* c = nullptr;
  if (leidos == largo) {
    c = new M5Canvas();
    c->setPsram(true);
    c->setColorDepth(16);
    if (c->createSprite(lado, lado)) {
      c->fillScreen(TFT_BLACK);
      float escala = anchoOriginal > 0 ? (float)lado / anchoOriginal : 1.0f;
      c->drawJpg(buf, largo, 0, 0, lado, lado, 0, 0, escala, escala);
      redondear(c, lado, radio);
    } else {
      delete c;
      c = nullptr;
    }
  }
  if (leidos == largo) guardarBytes(url, buf, largo);  // se queda con el búfer para el otro tamaño
  else heap_caps_free(buf);
  // Medición: ¿lo lento es descargar o decodificar?
  Serial.printf("imagen %dpx: %d bytes, descarga %lu ms, decodificar %lu ms (%s)\n", lado, largo, tDescarga,
                millis() - tDeco0, local ? "Sonos" : "Spotify");
  return c;
}
