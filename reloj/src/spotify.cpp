#include "spotify.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <WiFiMulti.h>

#include "ajustes.h"
#include "certificados.h"

namespace {
const char* API = "https://api.spotify.com/v1";
constexpr int LADO_PORTADA = 200;
constexpr int LADO_MINI = 52;

// Solo se usan desde la tarea de red
WiFiMulti wifiMulti;
NetworkClientSecure clienteApi;    // api.spotify.com (conexión reutilizada)
NetworkClientSecure clienteOtros;  // accounts.spotify.com e imágenes

class Candado {
 public:
  explicit Candado(SemaphoreHandle_t m) : m_(m) { xSemaphoreTake(m_, portMAX_DELAY); }
  ~Candado() { xSemaphoreGive(m_); }

 private:
  SemaphoreHandle_t m_;
};

String codificarUri(String uri) {
  uri.replace(":", "%3A");
  return uri;
}

String unirArtistas(JsonArrayConst artistas) {
  String r;
  for (JsonObjectConst a : artistas) {
    if (r.length()) r += ", ";
    r += a["name"].as<const char*>();
  }
  return r;
}

// Elige la imagen más cercana al tamaño deseado (Spotify da 640, 300 y 64 px)
String elegirImagen(JsonArrayConst imagenes, int deseado, int16_t& ancho) {
  String mejor;
  ancho = 0;
  int mejorDif = INT_MAX;
  for (JsonObjectConst im : imagenes) {
    int w = im["width"] | 0;
    int dif = abs(w - deseado) + (w < deseado ? 1000 : 0);  // preferir la que no sea más chica
    if (dif < mejorDif) {
      mejorDif = dif;
      mejor = im["url"].as<const char*>();
      ancho = w;
    }
  }
  return mejor;
}

// Oscurece las esquinas de una imagen para que quede redondeada y con borde suave
void redondear(M5Canvas* c, int lado, int r) {
  for (int esq = 0; esq < 4; esq++) {
    int ox = (esq & 1) ? lado - r : 0, oy = (esq & 2) ? lado - r : 0;
    float cx = (esq & 1) ? lado - r - 0.5f : r - 0.5f, cy = (esq & 2) ? lado - r - 0.5f : r - 0.5f;
    for (int y = oy; y < oy + r; y++) {
      for (int x = ox; x < ox + r; x++) {
        float d = hypotf(x - cx, y - cy);
        float cob = r + 0.5f - d;  // 1 dentro, 0 fuera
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

// ---------------------------------------------------------------- interfaz (tarea principal)

void ReproductorSpotify::iniciar() {
  mtx_ = xSemaphoreCreateMutex();
  cola_ = xQueueCreate(16, sizeof(Comando));
  comp_.mensaje = "Conectando a WiFi…";
  version_++;
  xTaskCreatePinnedToCore(tarea, "spotify", 16384, this, 1, nullptr, 0);
}

void ReproductorSpotify::actualizar(uint32_t ahora) {
  {
    Candado c(mtx_);
    if (version_ != versionVista_) {
      vista_ = comp_;
      versionVista_ = version_;
      posBase_ = comp_.posMs;
      marcaVista_ = marcaPos_;
    }
  }
  // El progreso avanza solo entre consultas
  if (vista_.reproduciendo && vista_.hayPista) {
    uint32_t p = posBase_ + (ahora - marcaVista_);
    vista_.posMs = min(p, vista_.actual.duracionMs);
  }
}

void ReproductorSpotify::mandar(Orden o, int32_t valor, const String& texto) {
  Comando c{o, valor, {0}};
  strlcpy(c.texto, texto.c_str(), sizeof(c.texto));
  xQueueSend(cola_, &c, 0);
}

void ReproductorSpotify::avisar(const String& t) {
  Candado c(mtx_);
  aviso_ = t;
}

String ReproductorSpotify::tomarAviso() {
  Candado c(mtx_);
  String a = aviso_;
  aviso_ = "";
  return a;
}

void ReproductorSpotify::playPausa() {
  bool reproducir;
  {
    Candado c(mtx_);
    reproducir = !comp_.reproduciendo;
    comp_.reproduciendo = reproducir;
    comp_.posMs = vista_.posMs;
    marcaPos_ = millis();
    version_++;
  }
  mandar(reproducir ? Orden::Play : Orden::Pausa);
}

void ReproductorSpotify::siguiente() {
  {
    Candado c(mtx_);
    if (comp_.nCola > 0) {  // mostrar ya la siguiente de la cola
      comp_.actual = comp_.cola[0];
      for (int i = 0; i + 1 < comp_.nCola; i++) comp_.cola[i] = comp_.cola[i + 1];
      comp_.nCola--;
      comp_.posMs = 0;
      comp_.meGusta = false;
      marcaPos_ = millis();
      version_++;
    }
  }
  mandar(Orden::Siguiente);
}

void ReproductorSpotify::anterior() { mandar(Orden::Anterior); }

void ReproductorSpotify::cambiarVolumen(int delta) {
  Candado c(mtx_);
  if (!volumenDisponible_) {
    aviso_ = "Este dispositivo no permite volumen";
    return;
  }
  comp_.volumen = constrain(comp_.volumen + delta, 0, 100);
  volObjetivo_ = comp_.volumen;
  version_++;
}

void ReproductorSpotify::alternarMeGusta() {
  String uri;
  bool guardar;
  {
    Candado c(mtx_);
    if (!comp_.hayPista) return;
    guardar = !comp_.meGusta;
    comp_.meGusta = guardar;
    uri = comp_.actual.uri;
    version_++;
  }
  mandar(guardar ? Orden::MeGusta : Orden::QuitarMeGusta, 0, uri);
}

void ReproductorSpotify::reproducirDeCola(uint8_t i) {
  {
    Candado c(mtx_);
    if (i >= comp_.nCola) return;
    comp_.actual = comp_.cola[i];
    comp_.posMs = 0;
    comp_.reproduciendo = true;
    marcaPos_ = millis();
    version_++;
  }
  mandar(Orden::SaltarN, i + 1);
}

void ReproductorSpotify::elegirDispositivo(uint8_t i) {
  String id;
  {
    Candado c(mtx_);
    if (i >= comp_.nDispositivos) return;
    for (int k = 0; k < comp_.nDispositivos; k++) comp_.dispositivos[k].activo = (k == i);
    id = comp_.dispositivos[i].id;
    version_++;
  }
  mandar(Orden::Transferir, 0, id);
}

void ReproductorSpotify::pedirDispositivos() { mandar(Orden::Dispositivos); }

M5Canvas* ReproductorSpotify::portada() {
  Candado c(mtx_);
  return portada_;
}

M5Canvas* ReproductorSpotify::miniatura(uint8_t i) {
  Candado c(mtx_);
  return i < 3 ? mini_[i] : nullptr;
}

// ---------------------------------------------------------------- red (tarea en núcleo 0)

void ReproductorSpotify::tarea(void* yo) { static_cast<ReproductorSpotify*>(yo)->bucleRed(); }

bool ReproductorSpotify::asegurarWifi() {
  if (WiFi.status() == WL_CONNECTED) return true;
  {
    Candado c(mtx_);
    if (!comp_.hayPista) {
      comp_.mensaje = "Conectando a WiFi…";
      version_++;
    }
  }
  if (wifiMulti.run(15000) == WL_CONNECTED) {
    Serial.printf("WiFi conectado a %s\n", WiFi.SSID().c_str());
    return true;
  }
  Candado c(mtx_);
  comp_.mensaje = "Sin WiFi · revisa tus redes";
  version_++;
  return false;
}

bool ReproductorSpotify::renovarToken() {
  HTTPClient http;
  http.setTimeout(8000);
  if (!http.begin(clienteOtros, "https://accounts.spotify.com/api/token")) return false;
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  String cuerpo = "grant_type=refresh_token&refresh_token=" + ajustes.refreshToken + "&client_id=" + ajustes.clientId;
  int codigo = http.POST(cuerpo);
  String resp = http.getString();
  http.end();
  if (codigo != 200) {
    Serial.printf("Renovar token: HTTP %d\n", codigo);
    if (codigo == 400 || codigo == 401) {
      Candado c(mtx_);
      comp_.hayPista = false;
      comp_.mensaje = "Sesión vencida · corre configurar.py";
      version_++;
    }
    return false;
  }
  JsonDocument doc;
  if (deserializeJson(doc, resp)) return false;
  token_ = doc["access_token"].as<String>();
  uint32_t vence = doc["expires_in"] | 3600;
  tokenVence_ = millis() + (vence - 120) * 1000;
  if (doc["refresh_token"].is<const char*>()) ajustes.guardarRefreshToken(doc["refresh_token"].as<String>());
  Serial.println("Token renovado");
  return token_.length() > 0;
}

int ReproductorSpotify::api(const char* metodo, const String& ruta, const String& cuerpo, String* resp) {
  for (int intento = 0; intento < 2; intento++) {
    if (!token_.length() || (int32_t)(millis() - tokenVence_) > 0) {
      if (!renovarToken()) return -1;
    }
    HTTPClient http;
    http.setReuse(true);
    http.setTimeout(8000);
    if (!http.begin(clienteApi, String(API) + ruta)) return -1;
    http.addHeader("Authorization", "Bearer " + token_);
    const char* claves[] = {"Retry-After"};
    http.collectHeaders(claves, 1);
    int codigo;
    if (cuerpo.length()) {
      http.addHeader("Content-Type", "application/json");
      codigo = http.sendRequest(metodo, cuerpo);
    } else if (strcmp(metodo, "GET") == 0) {
      codigo = http.GET();
    } else {
      http.addHeader("Content-Length", "0");
      codigo = http.sendRequest(metodo, (uint8_t*)nullptr, 0);
    }
    if (resp) *resp = (codigo > 0) ? http.getString() : "";
    String espera = http.header("Retry-After");
    http.end();

    if (codigo == 401 && intento == 0) {  // token vencido antes de tiempo
      token_ = "";
      continue;
    }
    if (codigo == 429) {
      int s = espera.toInt();
      proximaConsulta_ = millis() + max(5, s) * 1000;
      Serial.printf("Spotify pide esperar %d s\n", s);
    }
    if (codigo < 0) Serial.printf("%s %s -> error %d\n", metodo, ruta.c_str(), codigo);
    return codigo;
  }
  return -1;
}

void ReproductorSpotify::ejecutar(const Comando& c) {
  int r = 0;
  switch (c.orden) {
    case Orden::Play: r = api("PUT", "/me/player/play", "", nullptr); break;
    case Orden::Pausa: r = api("PUT", "/me/player/pause", "", nullptr); break;
    case Orden::Siguiente: r = api("POST", "/me/player/next", "", nullptr); break;
    case Orden::Anterior: r = api("POST", "/me/player/previous", "", nullptr); break;
    case Orden::SaltarN:
      for (int i = 0; i < c.valor; i++) r = api("POST", "/me/player/next", "", nullptr);
      break;
    case Orden::MeGusta: r = api("PUT", "/me/library?uris=" + codificarUri(c.texto), "", nullptr); break;
    case Orden::QuitarMeGusta: r = api("DELETE", "/me/library?uris=" + codificarUri(c.texto), "", nullptr); break;
    case Orden::Transferir:
      r = api("PUT", "/me/player", String("{\"device_ids\":[\"") + c.texto + "\"],\"play\":true}", nullptr);
      break;
    case Orden::Dispositivos: consultarDispositivos(); return;
  }
  Serial.printf("orden %d -> HTTP %d\n", (int)c.orden, r);
  if (r == 404) avisar("Abre Spotify en algún dispositivo");
  else if (r == 403) avisar("Spotify no permitió esa acción");
  else if (r < 0) avisar("Sin conexión con Spotify");
  // Dar tiempo a Spotify de aplicar el cambio antes de volver a preguntar
  proximaConsulta_ = millis() + 700;
}

void ReproductorSpotify::enviarVolumenSiToca() {
  int objetivo;
  {
    Candado c(mtx_);
    objetivo = volObjetivo_;
  }
  if (objetivo < 0 || millis() - ultimoVolumen_ < 300) return;
  {
    Candado c(mtx_);
    volObjetivo_ = -1;
  }
  ultimoVolumen_ = millis();
  respetarVolumenHasta_ = millis() + 2500;
  int r = api("PUT", "/me/player/volume?volume_percent=" + String(objetivo), "", nullptr);
  Serial.printf("volumen %d -> HTTP %d\n", objetivo, r);
  if (r == 403 || r == 404) {
    Candado c(mtx_);
    volumenDisponible_ = false;
    aviso_ = "Este dispositivo no permite volumen";
  }
}

void ReproductorSpotify::consultarEstado() {
  String resp;
  int r = api("GET", "/me/player", "", &resp);
  if (r == 204 || (r == 200 && resp.length() == 0)) {
    Candado c(mtx_);
    comp_.hayPista = false;
    comp_.reproduciendo = false;
    comp_.mensaje = "Nada sonando · pon música en Spotify";
    version_++;
    return;
  }
  if (r != 200) return;

  JsonDocument filtro;
  filtro["is_playing"] = true;
  filtro["progress_ms"] = true;
  filtro["device"]["id"] = true;
  filtro["device"]["name"] = true;
  filtro["device"]["volume_percent"] = true;
  filtro["device"]["supports_volume"] = true;
  filtro["item"]["name"] = true;
  filtro["item"]["uri"] = true;
  filtro["item"]["duration_ms"] = true;
  filtro["item"]["artists"][0]["name"] = true;
  filtro["item"]["album"]["images"][0]["url"] = true;
  filtro["item"]["album"]["images"][0]["width"] = true;
  filtro["item"]["show"]["name"] = true;  // podcasts
  filtro["item"]["images"][0]["url"] = true;
  filtro["item"]["images"][0]["width"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, resp, DeserializationOption::Filter(filtro))) return;

  JsonObjectConst item = doc["item"];
  String uri = item["uri"] | "";
  bool cambio;
  {
    Candado c(mtx_);
    comp_.reproduciendo = doc["is_playing"] | false;
    comp_.posMs = doc["progress_ms"] | 0;
    marcaPos_ = millis();
    if (millis() > respetarVolumenHasta_ && volObjetivo_ < 0 && !doc["device"]["volume_percent"].isNull())
      comp_.volumen = doc["device"]["volume_percent"];
    volumenDisponible_ = doc["device"]["supports_volume"] | true;
    if (item.isNull()) {
      comp_.hayPista = false;
      comp_.mensaje = "Sonando algo sin datos (¿anuncio?)";
    } else {
      comp_.hayPista = true;
      comp_.mensaje = "";
      comp_.actual.titulo = item["name"] | "";
      comp_.actual.uri = uri;
      comp_.actual.duracionMs = item["duration_ms"] | 0;
      comp_.actual.artista = item["artists"].size() ? unirArtistas(item["artists"]) : String(item["show"]["name"] | "");
      JsonArrayConst imgs = item["album"]["images"].isNull() ? item["images"] : item["album"]["images"];
      comp_.actual.imagenUrl = elegirImagen(imgs, 300, comp_.actual.imagenAncho);
    }
    version_++;
    cambio = (uri != uriAnterior_);
  }
  if (cambio && uri.length()) {
    uriAnterior_ = uri;
    consultarMeGusta(uri);
    consultarCola();
  }
  // Portada nueva (si cambió la imagen)
  String url;
  int ancho;
  {
    Candado c(mtx_);
    url = comp_.actual.imagenUrl;
    ancho = comp_.actual.imagenAncho;
  }
  if (url.length() && url != imagenAnterior_) {
    imagenAnterior_ = url;
    M5Canvas* img = bajarImagen(url, ancho, LADO_PORTADA, 18);
    Candado c(mtx_);
    if (basura_[0]) delete basura_[0];
    basura_[0] = portada_;  // se borra en el siguiente cambio: la interfaz ya no la estará usando
    portada_ = img;
    version_++;
  }
}

void ReproductorSpotify::consultarMeGusta(const String& uri) {
  String resp;
  if (api("GET", "/me/library/contains?uris=" + codificarUri(uri), "", &resp) != 200) return;
  JsonDocument doc;
  if (deserializeJson(doc, resp)) return;
  Candado c(mtx_);
  comp_.meGusta = doc[0] | false;
  version_++;
}

void ReproductorSpotify::consultarCola() {
  String resp;
  if (api("GET", "/me/player/queue", "", &resp) != 200) return;
  JsonDocument filtro;
  filtro["queue"][0]["name"] = true;
  filtro["queue"][0]["uri"] = true;
  filtro["queue"][0]["duration_ms"] = true;
  filtro["queue"][0]["artists"][0]["name"] = true;
  filtro["queue"][0]["album"]["images"][0]["url"] = true;
  filtro["queue"][0]["album"]["images"][0]["width"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, resp, DeserializationOption::Filter(filtro))) return;
  JsonArrayConst q = doc["queue"];
  Pista nuevas[3];
  uint8_t n = 0;
  for (JsonObjectConst it : q) {
    if (n >= 3) break;
    nuevas[n].titulo = it["name"] | "";
    nuevas[n].uri = it["uri"] | "";
    nuevas[n].duracionMs = it["duration_ms"] | 0;
    nuevas[n].artista = unirArtistas(it["artists"]);
    nuevas[n].imagenUrl = elegirImagen(it["album"]["images"], 64, nuevas[n].imagenAncho);
    n++;
  }
  M5Canvas* minis[3] = {nullptr, nullptr, nullptr};
  for (int i = 0; i < n; i++)
    if (nuevas[i].imagenUrl.length()) minis[i] = bajarImagen(nuevas[i].imagenUrl, nuevas[i].imagenAncho, LADO_MINI, 8);
  Candado c(mtx_);
  // basura_: 0 = portada anterior, 1..3 = miniaturas anteriores (se borran en el siguiente cambio)
  for (int i = 0; i < 3; i++) {
    if (basura_[1 + i]) delete basura_[1 + i];
    basura_[1 + i] = mini_[i];
    mini_[i] = minis[i];
  }
  for (int i = 0; i < n; i++) comp_.cola[i] = nuevas[i];
  comp_.nCola = n;
  version_++;
}

void ReproductorSpotify::consultarDispositivos() {
  String resp;
  if (api("GET", "/me/player/devices", "", &resp) != 200) return;
  JsonDocument doc;
  if (deserializeJson(doc, resp)) return;
  Candado c(mtx_);
  comp_.nDispositivos = 0;
  for (JsonObjectConst d : doc["devices"].as<JsonArrayConst>()) {
    if (comp_.nDispositivos >= 6) break;
    Dispositivo& x = comp_.dispositivos[comp_.nDispositivos++];
    x.id = d["id"] | "";
    x.nombre = d["name"] | "";
    x.activo = d["is_active"] | false;
  }
  version_++;
}

M5Canvas* ReproductorSpotify::bajarImagen(const String& url, int anchoOriginal, int lado, int radio) {
  HTTPClient http;
  http.setTimeout(8000);
  if (!http.begin(clienteOtros, url)) return nullptr;
  int codigo = http.GET();
  int largo = http.getSize();
  if (codigo != 200 || largo <= 0 || largo > 400000) {
    Serial.printf("imagen: HTTP %d, %d bytes\n", codigo, largo);
    http.end();
    return nullptr;
  }
  uint8_t* buf = (uint8_t*)heap_caps_malloc(largo, MALLOC_CAP_SPIRAM);
  if (!buf) {
    http.end();
    return nullptr;
  }
  NetworkClient* s = http.getStreamPtr();
  int leidos = 0;
  uint32_t limite = millis() + 8000;
  while (leidos < largo && millis() < limite) {
    int disp = s->available();
    if (disp > 0) leidos += s->readBytes(buf + leidos, min(disp, largo - leidos));
    else delay(5);
  }
  http.end();

  M5Canvas* c = nullptr;
  if (leidos == largo) {
    c = new M5Canvas();
    c->setPsram(true);
    c->setColorDepth(16);
    if (c->createSprite(lado, lado)) {
      c->fillScreen(TFT_BLACK);
      // Las portadas de Spotify son cuadradas: se escalan al lado pedido
      float escala = anchoOriginal > 0 ? (float)lado / anchoOriginal : 1.0f;
      c->drawJpg(buf, largo, 0, 0, lado, lado, 0, 0, escala, escala);
      redondear(c, lado, radio);
    } else {
      delete c;
      c = nullptr;
    }
  }
  heap_caps_free(buf);
  return c;
}

void ReproductorSpotify::bucleRed() {
  clienteApi.setCACertBundle(CERTIFICADOS, CERTIFICADOS_LEN);
  clienteOtros.setCACertBundle(CERTIFICADOS, CERTIFICADOS_LEN);
  WiFi.mode(WIFI_STA);
  for (uint8_t i = 0; i < ajustes.nRedes; i++)
    wifiMulti.addAP(ajustes.redes[i].nombre.c_str(), ajustes.redes[i].clave.c_str());

  for (;;) {
    if (!asegurarWifi()) {
      vTaskDelay(pdMS_TO_TICKS(3000));
      continue;
    }
    Comando c;
    while (xQueueReceive(cola_, &c, 0) == pdTRUE) ejecutar(c);
    enviarVolumenSiToca();
    if ((int32_t)(millis() - proximaConsulta_) >= 0) {
      bool sonando;
      {
        Candado k(mtx_);
        sonando = comp_.reproduciendo;
      }
      proximaConsulta_ = millis() + (sonando ? 3000 : 5000);
      consultarEstado();
    }
    // Esperar órdenes nuevas sin gastar CPU
    if (xQueuePeek(cola_, &c, pdMS_TO_TICKS(50)) != pdTRUE) continue;
  }
}
