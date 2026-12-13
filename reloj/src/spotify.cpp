#include "spotify.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <WiFiMulti.h>

#include "ajustes.h"
#include "certificados.h"
#include "imagenes.h"
#include "sonos.h"
#include "textos.h"

namespace {
const char* API = "https://api.spotify.com/v1";
constexpr int LADO_PORTADA = 200;
constexpr int LADO_MINI = 52;
constexpr uint32_t MS_RESPETAR_VOLUMEN = 4000;

// Solo se usan desde la tarea de red
WiFiMulti wifiMulti;
NetworkClientSecure clienteApi;    // api.spotify.com (conexión reutilizada)
NetworkClientSecure clienteOtros;  // accounts.spotify.com
HTTPClient httpApi;                // mismo objeto siempre: reutiliza la conexión con api.spotify.com
Sonos sonos;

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
    if (!w) {  // las playlists hechas por usuarios a veces no traen ancho: deducirlo de la dirección
      String u = im["url"].as<const char*>();
      w = u.indexOf("/60/") >= 0 ? 60 : u.indexOf("/300/") >= 0 ? 300 : 640;
    }
    int dif = abs(w - deseado) + (w < deseado ? 1000 : 0);  // preferir la que no sea más chica
    if (dif < mejorDif) {
      mejorDif = dif;
      mejor = im["url"].as<const char*>();
      ancho = w;
    }
  }
  return mejor;
}

}  // namespace

// ---------------------------------------------------------------- interfaz (tarea principal)

void ReproductorSpotify::iniciar() {
  mtx_ = xSemaphoreCreateMutex();
  cola_ = xQueueCreate(16, sizeof(Comando));
  comp_.mensaje = TX("Conectando a WiFi…", "Connecting to Wi-Fi…");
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
  Comando c{o, valor, {0}, millis()};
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
    aviso_ = TX("Este dispositivo no permite volumen", "No volume on this device");
    return;
  }
  if (volObjetivo_ < 0 && abs(delta) > 10) delta = delta > 0 ? 10 : -10;  // nunca saltos bruscos
  comp_.volumen = constrain(comp_.volumen + delta, 0, 100);
  volObjetivo_ = comp_.volumen;
  volTocadoEn_ = millis();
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
    if (comp_.dispositivos[i].id.startsWith("sonos:")) {
      // Spotify no permite pasar la música a un Sonos por su API: el reloj la lleva con la cuenta propia de la bocina
      if (comp_.dispositivos[i].activo) return;
      int g = comp_.dispositivos[i].id.substring(6).toInt();
      for (int k = 0; k < comp_.nDispositivos; k++) comp_.dispositivos[k].activo = (k == i);
      aviso_ = TX("Llevando la música al Sonos…", "Moving music to Sonos…");
      version_++;
      Comando cmd{Orden::LlevarASonos, g, {0}, millis()};
      xQueueSend(cola_, &cmd, 0);
      return;
    }
    for (int k = 0; k < comp_.nDispositivos; k++) comp_.dispositivos[k].activo = (k == i);
    id = comp_.dispositivos[i].id;
    version_++;
  }
  mandar(Orden::Transferir, 0, id);
}

void ReproductorSpotify::pedirDispositivos() { mandar(Orden::Dispositivos); }

void ReproductorSpotify::pedirListas() { mandar(Orden::Listas); }

void ReproductorSpotify::reproducirLista(uint8_t i) {
  String uri;
  {
    Candado c(mtx_);
    if (i >= comp_.nListas || comp_.listas[i].encabezado) return;
    uri = comp_.listas[i].uri;
  }
  mandar(Orden::Lista, 0, uri);
}

void ReproductorSpotify::alternarAleatorio() {
  bool nuevo;
  {
    Candado c(mtx_);
    if (comp_.modoBloqueado) {
      aviso_ = TX("Con Sonos, cámbialo en la app de Spotify", "Change it in the Spotify app");
      return;
    }
    nuevo = !comp_.aleatorio;
    comp_.aleatorio = nuevo;
    modoTocadoEn_ = millis();
    version_++;
    // La orden lleva los dos valores elegidos (bit 0 = aleatorio, bits 1-2 = repetir): si se leyeran al
    // ejecutarla, una consulta intermedia podía haberlos pisado y se mandaba lo contrario (visto en el registro)
    mandar(Orden::Aleatorio, (nuevo ? 1 : 0) | (comp_.repetir << 1));
  }
}

void ReproductorSpotify::alternarRepetir() {
  uint8_t nuevo;
  {
    Candado c(mtx_);
    if (comp_.modoBloqueado) {
      aviso_ = TX("Con Sonos, cámbialo en la app de Spotify", "Change it in the Spotify app");
      return;
    }
    nuevo = (comp_.repetir + 1) % 3;
    comp_.repetir = nuevo;
    modoTocadoEn_ = millis();
    version_++;
    mandar(Orden::Repetir, (comp_.aleatorio ? 1 : 0) | (nuevo << 1));
  }
}

M5Canvas* ReproductorSpotify::miniaturaLista(uint8_t i) {
  return i < vista_.nListas ? imagenes.buscar(vista_.listas[i].imagenUrl, LADO_MINI) : nullptr;
}

M5Canvas* ReproductorSpotify::portada() {
  return vista_.hayPista ? imagenes.buscar(vista_.actual.imagenUrl, LADO_PORTADA) : nullptr;
}

M5Canvas* ReproductorSpotify::miniatura(uint8_t i) {
  return i < vista_.nCola ? imagenes.buscar(vista_.cola[i].miniUrl, LADO_MINI) : nullptr;
}

// ---------------------------------------------------------------- red (tarea en núcleo 0)

void ReproductorSpotify::tarea(void* yo) { static_cast<ReproductorSpotify*>(yo)->bucleRed(); }

bool ReproductorSpotify::asegurarWifi() {
  if (WiFi.status() == WL_CONNECTED) return true;
  {
    Candado c(mtx_);
    if (!comp_.hayPista) {
      comp_.mensaje = TX("Conectando a WiFi…", "Connecting to Wi-Fi…");
      version_++;
    }
  }
  if (wifiMulti.run(15000) == WL_CONNECTED) {
    // Sin ahorro de energía: el modo por defecto agrega 50-300 ms a cada paquete
    // (https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/wifi-driver/wifi-performance-and-power-save.html)
    WiFi.setSleep(false);
    WiFi.setAutoReconnect(true);
    // Conexiones viejas ya no sirven tras reconectar (lwIP cierra los sockets)
    clienteApi.stop();
    clienteOtros.stop();
    Serial.printf("WiFi conectado, señal %d dBm\n", WiFi.RSSI());
    return true;
  }
  Candado c(mtx_);
  comp_.mensaje = TX("Sin WiFi · revisa tus redes", "No Wi-Fi · check your networks");
  version_++;
  return false;
}

bool ReproductorSpotify::renovarToken() {
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(6000);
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
      comp_.mensaje = TX("Sesión vencida · mantén G1 + G2", "Session expired · hold G1 + G2");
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
    HTTPClient& http = httpApi;
    http.setReuse(true);
    http.setConnectTimeout(5000);
    http.setTimeout(6000);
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
    // Una respuesta 204 ("listo, sin contenido") no trae cuerpo ni tamaño: si se intenta leer, HTTPClient espera
    // hasta que se cierre la conexión (writeToStreamDataBlock no tiene límite de tiempo) y la red se queda atorada.
    // Spotify responde 204 al cambiar de dispositivo y al cambiar el volumen, entre otras órdenes.
    String cuerpoResp = (codigo > 0 && codigo != 204 && codigo != 304) ? http.getString() : "";
    String espera = http.header("Retry-After");
    http.end();
    if (codigo >= 400 && codigo != 401) Serial.printf("%s %s -> HTTP %d: %s\n", metodo, ruta.c_str(), codigo, cuerpoResp.c_str());
    ultimoError_ = codigo >= 400 ? cuerpoResp : String();
    if (resp) *resp = cuerpoResp;

    if (codigo == 401 && intento == 0) {  // token vencido antes de tiempo
      token_ = "";
      continue;
    }
    if (codigo == 429) {
      int s = espera.toInt();
      proximaConsulta_ = millis() + max(5, s) * 1000;
      Serial.printf("Spotify pide esperar %d s\n", s);
    }
    if (codigo < 0) {
      // Conexión muerta: cerrarla para que la siguiente petición abra una nueva
      clienteApi.stop();
      Serial.printf("%s %s -> error %d (WiFi %d, señal %d dBm)\n", metodo, ruta.c_str(), codigo, (int)WiFi.status(),
                    WiFi.RSSI());
    }
    return codigo;
  }
  return -1;
}

void ReproductorSpotify::ejecutar(const Comando& c) {
  int r = 0;
  uint32_t t0 = millis();
  int gs = grupoDestino();
  if (gs >= 0) {  // Sonos (Connect restringido o modo Sonos): mandar las órdenes directo por la red local
    const char* accion = nullptr;
    switch (c.orden) {
      case Orden::Play: accion = "Play"; break;
      case Orden::Pausa: accion = "Pause"; break;
      case Orden::Siguiente: accion = "Next"; break;
      case Orden::Anterior: accion = "Previous"; break;
      case Orden::SaltarN:
        if (enModoSonos() && pistaSonos_ > 0) r = sonos.irAPista(gs, pistaSonos_ + c.valor);
        else for (int i = 0; i < c.valor; i++) r = sonos.orden(gs, "Next");
        break;
      default: break;
    }
    if (accion) r = sonos.orden(gs, accion);
    if (r == 1701 && c.orden == Orden::Anterior) r = sonos.reiniciarCancion(gs);  // "anterior" no disponible
    if (r) {
      Serial.printf("Sonos orden %d -> HTTP %d (%lu ms)\n", (int)c.orden, r, millis() - t0);
      if (r != 200) avisar(TX("La bocina Sonos no respondió", "Sonos didn't respond"));
      proximaConsulta_ = millis() + 400;
      return;
    }
  }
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
      if (enModoSonos()) {
        // Salir del modo Sonos: pausar la bocina y seguir lo mismo en el dispositivo elegido, por Spotify
        String pista, cuerpo;
        uint32_t pos;
        {
          Candado k(mtx_);
          pista = comp_.actual.uri;
          pos = comp_.posMs;
        }
        sonos.orden(grupoSonos_, "Pause");
        if (contextoSonos_.startsWith("spotify:playlist:") || contextoSonos_.startsWith("spotify:album:"))
          cuerpo = "{\"context_uri\":\"" + contextoSonos_ + "\"" +
                   (pista.length() ? ",\"offset\":{\"uri\":\"" + pista + "\"}" : String("")) +
                   ",\"position_ms\":" + String(pos) + "}";
        else if (pista.length())
          cuerpo = "{\"uris\":[\"" + pista + "\"],\"position_ms\":" + String(pos) + "}";
        modoSonos_ = false;
        r = cuerpo.length() ? api("PUT", String("/me/player/play?device_id=") + c.texto, cuerpo, nullptr)
                            : api("PUT", "/me/player", String("{\"device_ids\":[\"") + c.texto + "\"],\"play\":true}", nullptr);
        Serial.printf("salir del modo Sonos -> HTTP %d\n", r);
        dispNombre_ = "";
        break;
      }
      r = api("PUT", "/me/player", String("{\"device_ids\":[\"") + c.texto + "\"],\"play\":true}", nullptr);
      // No seguir creyendo que suena en el dispositivo anterior: confirmar con Spotify antes de la siguiente orden
      dispNombre_ = "";
      dispRestringido_ = false;
      sonosIdx_ = -1;
      if (r == 200 || r == 202 || r == 204) {
        vTaskDelay(pdMS_TO_TICKS(800));  // Spotify tarda un instante en reflejar el cambio
        consultarEstado();
      }
      break;
    case Orden::Dispositivos: consultarDispositivos(); return;
    case Orden::Listas: consultarListas(); return;
    case Orden::Lista:
      if (grupoDestino() >= 0) {  // con un Sonos, la playlist se pone con la cuenta propia de la bocina
        ponerEnSonos(grupoDestino(), c.texto);
        return;
      }
      ponerLista(c.texto);
      return;
    case Orden::LlevarASonos:
      llevarASonos(c.valor);
      return;
    case Orden::Aleatorio:
    case Orden::Repetir:
      if (enModoSonos()) {  // en la cola propia del Sonos, aleatorio y repetir sí funcionan
        bool al = c.valor & 1;
        uint8_t re = (c.valor >> 1) % 3;
        r = sonos.fijarModo(grupoSonos_, al, re);
        pistaSonos_ = -1;  // volver a leer "A continuación" en la siguiente consulta
        Serial.printf("Sonos modo aleatorio=%d repetir=%u -> HTTP %d\n", al, re, r);
        if (r != 200) avisar(TX("La bocina Sonos no respondió", "Sonos didn't respond"));
        return;
      }
      if (c.orden == Orden::Aleatorio) {
        r = api("PUT", String("/me/player/shuffle?state=") + ((c.valor & 1) ? "true" : "false"), "", nullptr);
        delay(600);  // Spotify reordena la cola: volver a pedirla para "A continuación"
        consultarCola();
        break;
      }
      {
      const char* estados[] = {"off", "context", "track"};
      r = api("PUT", String("/me/player/repeat?state=") + estados[(c.valor >> 1) % 3], "", nullptr);
      break;
    }
  }
  Serial.printf("orden %d -> HTTP %d (%lu ms)\n", (int)c.orden, r, millis() - t0);
  if (r == 403 && !reintentando_ && ultimoError_.indexOf("Restricted device") >= 0) {
    // La música se movió a un dispositivo restringido (p. ej. Sonos): averiguar cuál y reenviar directo
    consultarEstado();
    if (usarSonos()) {
      reintentando_ = true;
      ejecutar(c);
      reintentando_ = false;
      return;
    }
  }
  if (r == 404) avisar(TX("Abre Spotify en algún dispositivo", "Open Spotify on a device"));
  else if (r == 403 && dispRestringido_) avisar(TX("Spotify bloquea esta bocina", "Spotify blocks this speaker"));
  else if (r == 403) avisar(TX("Spotify no permitió esa acción", "Spotify didn't allow that"));
  else if (r < 0) avisar(TX("Sin conexión con Spotify", "Can't reach Spotify"));
  // Dar tiempo a Spotify de aplicar el cambio antes de volver a preguntar
  proximaConsulta_ = millis() + 400;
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
  uint32_t t0 = millis();
  if (grupoDestino() >= 0) {
    int r = sonos.fijarVolumen(grupoDestino(), objetivo);
    Serial.printf("Sonos volumen %d -> HTTP %d (%lu ms)\n", objetivo, r, millis() - t0);
    if (r != 200) avisar(TX("La bocina Sonos no respondió", "Sonos didn't respond"));
    return;
  }
  int r = api("PUT", "/me/player/volume?volume_percent=" + String(objetivo), "", nullptr);
  Serial.printf("volumen %d -> HTTP %d (%lu ms)\n", objetivo, r, millis() - t0);
  if (r == 403 || r == 404) {
    Candado c(mtx_);
    volumenDisponible_ = false;
    sinVolumenId_ = dispId_.length() ? dispId_ : dispNombre_;  // los restringidos no traen id
    aviso_ = TX("Este dispositivo no permite volumen", "No volume on this device");
  }
}

void ReproductorSpotify::consultarEstado() {
  String resp;
  int r = api("GET", "/me/player", "", &resp);
  if (r == 204 || (r == 200 && resp.length() == 0)) {
    if (consultarModoSonos()) return;  // Spotify no ve nada, pero el Sonos reproduce su propia cola
    Candado c(mtx_);
    comp_.hayPista = false;
    comp_.reproduciendo = false;
    comp_.mensaje = TX("Nada sonando · pon música en Spotify", "Nothing playing · play music on Spotify");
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
  filtro["device"]["is_restricted"] = true;
  filtro["item"]["name"] = true;
  filtro["item"]["uri"] = true;
  filtro["item"]["duration_ms"] = true;
  filtro["item"]["artists"][0]["name"] = true;
  filtro["item"]["album"]["images"][0]["url"] = true;
  filtro["item"]["album"]["images"][0]["width"] = true;
  filtro["item"]["show"]["name"] = true;  // podcasts
  filtro["item"]["images"][0]["url"] = true;
  filtro["item"]["images"][0]["width"] = true;
  filtro["shuffle_state"] = true;
  filtro["repeat_state"] = true;
  filtro["context"]["uri"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, resp, DeserializationOption::Filter(filtro))) return;
  contextoActual_ = doc["context"]["uri"] | "";
  if (doc["is_playing"] | false) {
    modoSonos_ = false;  // Spotify reproduce en algún lado: manda Spotify
  } else if (consultarModoSonos()) {
    return;  // Spotify en pausa y el Sonos con su propia cola: manda el Sonos
  }

  JsonObjectConst item = doc["item"];
  String uri = item["uri"] | "";

  // ¿Dispositivo restringido por Spotify? Buscar la bocina Sonos para controlarla directo
  String nombreDisp = doc["device"]["name"] | "";
  bool restringido = doc["device"]["is_restricted"] | false;
  if (nombreDisp != dispNombre_ || restringido != dispRestringido_) {
    Serial.printf("Dispositivo activo: %s (restringido=%d)\n", nombreDisp.c_str(), restringido);
    dispNombre_ = nombreDisp;
    dispRestringido_ = restringido;
    dispId_ = doc["device"]["id"] | "";
    sonosIdx_ = -1;
    volumenConocido_ = false;
    Candado c(mtx_);
    volObjetivo_ = -1;  // nunca mandar a un dispositivo el volumen pensado para otro
    volTocadoEn_ = 0;
  }
  if (dispRestringido_ && sonosIdx_ < 0) {
    if (sonos.n == 0 || sonos.buscar(dispNombre_) < 0) {
      if (sonos.ultimoDescubrimiento() == 0 || millis() - sonos.ultimoDescubrimiento() > 60000) sonos.descubrir();
    }
    sonosIdx_ = sonos.buscar(dispNombre_);
    if (sonosIdx_ >= 0) Serial.printf("Control directo por Sonos: grupo de %s\n", sonos.grupos[sonosIdx_].nombres[0].c_str());
  }
  int volSonos = -1;
  if (usarSonos()) volSonos = sonos.leerVolumen(sonosIdx_);
  bool cambio;
  {
    Candado c(mtx_);
    comp_.reproduciendo = doc["is_playing"] | false;
    if (millis() - modoTocadoEn_ > 4000) {  // no pisar un cambio que Spotify aún no aplica
      comp_.aleatorio = doc["shuffle_state"] | false;
      String rep = doc["repeat_state"] | "off";
      comp_.repetir = rep == "context" ? 1 : rep == "track" ? 2 : 0;
    }
    // Con un Sonos (Spotify Connect) el modo lo controla Spotify, que bloquea el dispositivo para la API, y la
    // bocina acepta SetPlayMode pero lo ignora (probado: responde 200 y sigue en NORMAL)
    comp_.modoBloqueado = dispRestringido_;
    comp_.enSonos = false;
    comp_.destinoSonos = usarSonos();
    comp_.posMs = doc["progress_ms"] | 0;
    marcaPos_ = millis();
    // No pisar el volumen mientras el usuario lo mueve o Spotify aún no aplica el cambio
    bool respetar = volumenConocido_ && (volObjetivo_ >= 0 || millis() - volTocadoEn_ < MS_RESPETAR_VOLUMEN);
    int volReal = -1;
    if (usarSonos()) volReal = volSonos;
    else if (!dispRestringido_ && !doc["device"]["volume_percent"].isNull()) volReal = doc["device"]["volume_percent"];
    if (volReal >= 0 && !respetar) {
      comp_.volumen = volReal;
      volumenConocido_ = true;
    }
    String idDisp = doc["device"]["id"] | "";
    bool aceptaVolumen = dispRestringido_ ? usarSonos() : (doc["device"]["supports_volume"] | false);
    // Solo se permite mover el volumen si el dispositivo lo acepta y ya sabemos su valor real
    String claveDisp = idDisp.length() ? idDisp : nombreDisp;
    bool rechazo = sinVolumenId_.length() && claveDisp == sinVolumenId_;
    volumenDisponible_ = aceptaVolumen && volumenConocido_ && !rechazo;
    if (item.isNull()) {
      comp_.hayPista = false;
      comp_.mensaje = TX("Sonando algo sin datos (¿anuncio?)", "No song info · maybe an ad");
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
  // Portada: la descarga la hace la caché en su propia tarea
  String url;
  int ancho;
  {
    Candado c(mtx_);
    url = comp_.actual.imagenUrl;
    ancho = comp_.actual.imagenAncho;
  }
  imagenes.pedir(url, ancho, LADO_PORTADA, 18);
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
    nuevas[n].imagenUrl = elegirImagen(it["album"]["images"], 300, nuevas[n].imagenAncho);
    nuevas[n].miniUrl = elegirImagen(it["album"]["images"], 64, nuevas[n].miniAncho);
    n++;
  }
  // Precargar la portada grande de la siguiente canción: "siguiente" la muestra al instante
  if (n > 0) imagenes.pedir(nuevas[0].imagenUrl, nuevas[0].imagenAncho, LADO_PORTADA, 18);
  for (int i = 0; i < n; i++) imagenes.pedir(nuevas[i].miniUrl, nuevas[i].miniAncho, LADO_MINI, 8);
  Candado c(mtx_);
  for (int i = 0; i < n; i++) comp_.cola[i] = nuevas[i];
  comp_.nCola = n;
  version_++;
}

// Pone a sonar una playlist o álbum (context_uri) o tus canciones guardadas ("me:gusta")
void ReproductorSpotify::ponerLista(const String& uri) {
  String cuerpo;
  if (uri == "me:gusta") {
    // "Tus Me gusta" no es una playlist: se mandan las últimas 50 canciones guardadas
    String resp;
    if (api("GET", "/me/tracks?limit=50", "", &resp) != 200) {
      avisar(TX("No pude leer tus Me gusta", "Couldn't load Liked Songs"));
      return;
    }
    JsonDocument filtro;
    filtro["items"][0]["track"]["uri"] = true;
    JsonDocument doc;
    if (deserializeJson(doc, resp, DeserializationOption::Filter(filtro))) return;
    cuerpo = "{\"uris\":[";
    bool primero = true;
    for (JsonObjectConst it : doc["items"].as<JsonArrayConst>()) {
      const char* u = it["track"]["uri"] | "";
      if (!*u) continue;
      if (!primero) cuerpo += ",";
      cuerpo += String("\"") + u + "\"";
      primero = false;
    }
    cuerpo += "]}";
  } else {
    cuerpo = "{\"context_uri\":\"" + uri + "\"}";
  }
  uint32_t t0 = millis();
  int r = api("PUT", "/me/player/play", cuerpo, nullptr);
  Serial.printf("poner lista -> HTTP %d (%lu ms)\n", r, millis() - t0);
  if (r == 404) avisar(TX("Abre Spotify en algún dispositivo", "Open Spotify on a device"));
  else if (r == 403) avisar(TX("Spotify no permitió esa acción", "Spotify didn't allow that"));
  else if (r < 0) avisar(TX("Sin conexión con Spotify", "Can't reach Spotify"));
  proximaConsulta_ = millis() + 500;
}

void ReproductorSpotify::consultarListas() {
  ElementoLista nuevas[24];
  uint8_t n = 0;

  // 1) Recientes: los últimos contextos (playlists y álbumes) que sonaron
  String resp;
  if (api("GET", "/me/player/recently-played?limit=30", "", &resp) == 200) {
    JsonDocument filtro;
    filtro["items"][0]["context"]["uri"] = true;
    filtro["items"][0]["context"]["type"] = true;
    filtro["items"][0]["track"]["album"]["name"] = true;
    filtro["items"][0]["track"]["album"]["images"][0]["url"] = true;
    filtro["items"][0]["track"]["album"]["images"][0]["width"] = true;
    filtro["items"][0]["track"]["artists"][0]["name"] = true;
    JsonDocument doc;
    if (!deserializeJson(doc, resp, DeserializationOption::Filter(filtro))) {
      String vistos[3];
      uint8_t nr = 0;
      for (JsonObjectConst it : doc["items"].as<JsonArrayConst>()) {
        if (nr >= 3) break;
        String uri = it["context"]["uri"] | "";
        String tipo = it["context"]["type"] | "";
        if (!uri.length() || (tipo != "playlist" && tipo != "album")) continue;
        bool repetido = false;
        for (int k = 0; k < nr; k++) repetido |= vistos[k] == uri;
        if (repetido) continue;
        ElementoLista x;
        x.uri = uri;
        if (tipo == "album") {
          x.nombre = it["track"]["album"]["name"] | "";
          x.detalle = String(TX("Álbum · ", "Album · ")) + (it["track"]["artists"][0]["name"] | "");
          x.imagenUrl = elegirImagen(it["track"]["album"]["images"], 64, x.imagenAncho);
        } else {  // playlist: pedir su nombre y su imagen
          String r2;
          String id = uri.substring(uri.lastIndexOf(':') + 1);
          if (api("GET", "/playlists/" + id + "?fields=name,images", "", &r2) != 200) continue;
          JsonDocument d2;
          if (deserializeJson(d2, r2)) continue;
          x.nombre = d2["name"] | "";
          x.detalle = "Playlist";
          x.imagenUrl = elegirImagen(d2["images"], 64, x.imagenAncho);
        }
        if (!x.nombre.length()) continue;
        vistos[nr++] = uri;
        if (n == 0) {
          nuevas[n].encabezado = true;
          nuevas[n++].nombre = TX("RECIENTES", "RECENT");
        }
        nuevas[n++] = x;
      }
    }
  }

  // 2) Tus playlists (primero "Tus Me gusta")
  nuevas[n].encabezado = true;
  nuevas[n++].nombre = TX("TUS PLAYLISTS", "YOUR PLAYLISTS");
  nuevas[n].nombre = TX("Tus Me gusta ♥", "Liked Songs ♥");
  nuevas[n].detalle = TX("Canciones guardadas", "Saved songs");
  nuevas[n].uri = "me:gusta";
  nuevas[n].c1 = 0x2B3A67;
  nuevas[n++].c2 = 0x1ED760;
  if (api("GET", "/me/playlists?limit=20", "", &resp) == 200) {
    JsonDocument filtro;
    filtro["items"][0]["name"] = true;
    filtro["items"][0]["uri"] = true;
    filtro["items"][0]["images"][0]["url"] = true;
    filtro["items"][0]["images"][0]["width"] = true;
    filtro["items"][0]["items"]["total"] = true;   // nombre desde febrero de 2026
    filtro["items"][0]["tracks"]["total"] = true;  // nombre anterior
    JsonDocument doc;
    if (!deserializeJson(doc, resp, DeserializationOption::Filter(filtro))) {
      for (JsonObjectConst it : doc["items"].as<JsonArrayConst>()) {
        if (n >= 24) break;
        String uri = it["uri"] | "";
        bool repetida = false;
        for (int k = 0; k < n; k++) repetida |= nuevas[k].uri == uri;
        if (!uri.length() || repetida) continue;
        ElementoLista& x = nuevas[n++];
        x.nombre = it["name"] | "";
        x.uri = uri;
        int total = it["items"]["total"] | (it["tracks"]["total"] | -1);
        x.detalle = total >= 0 ? String(total) + TX(" canciones", " songs") : String("Playlist");
        x.imagenUrl = elegirImagen(it["images"], 64, x.imagenAncho);
      }
    }
  }

  for (int i = 0; i < n; i++)
    if (nuevas[i].imagenUrl.length()) imagenes.pedir(nuevas[i].imagenUrl, nuevas[i].imagenAncho, LADO_MINI, 8);
  Candado c(mtx_);
  for (int i = 0; i < n; i++) comp_.listas[i] = nuevas[i];
  comp_.nListas = n;
  version_++;
  Serial.printf("Mis playlists: %u elementos\n", n);
}

// --- Modo Sonos ---------------------------------------------------------------
// El Sonos reproduce con su propia cuenta de Spotify (como el ShareLink de SoCo). Spotify no lo ve, así que
// el reloj lee canción, portada, tiempo, cola, volumen y modo directamente de la bocina.

bool ReproductorSpotify::consultarModoSonos() {
  if (sonos.n == 0) {
    if (sonos.ultimoDescubrimiento() && millis() - sonos.ultimoDescubrimiento() < 60000) return false;
    sonos.descubrir();
    if (sonos.n == 0) return false;
  }
  // Grupo a revisar: el que usamos la última vez, o el primero que tenga su cola sonando
  EstadoSonos es;
  int g = -1;
  if (grupoSonos_ >= 0 && grupoSonos_ < sonos.n && sonos.leerEstado(grupoSonos_, es) && es.enCola &&
      (es.reproduciendo || (es.pausado && modoSonos_)))
    g = grupoSonos_;
  for (int k = 0; g < 0 && k < sonos.n; k++)
    if (sonos.leerEstado(k, es) && es.enCola && es.reproduciendo) g = k;
  if (g < 0) {
    modoSonos_ = false;
    return false;
  }
  if (!modoSonos_) Serial.printf("Modo Sonos: %s reproduce su propia cola\n", sonos.grupos[g].nombres[0].c_str());
  modoSonos_ = true;
  grupoSonos_ = g;

  int vol = sonos.leerVolumen(g);
  bool al = false;
  uint8_t re = 0;
  bool modoOk = sonos.leerModo(g, al, re);
  bool cambio = es.pista != pistaSonos_ || es.titulo != tituloSonos_;
  pistaSonos_ = es.pista;
  tituloSonos_ = es.titulo;

  {
    Candado c(mtx_);
    comp_.hayPista = es.titulo.length() > 0;
    comp_.mensaje = comp_.hayPista ? "" : TX("Sonos sin canción", "Sonos has no song");
    comp_.actual.titulo = es.titulo;
    comp_.actual.artista = es.artista;
    comp_.actual.duracionMs = es.durMs;
    comp_.actual.uri = es.uriSpotify;
    comp_.actual.imagenUrl = es.arte;
    comp_.actual.imagenAncho = 640;  // las portadas del Sonos son de 640x640
    comp_.reproduciendo = es.reproduciendo;
    comp_.posMs = es.posMs;
    marcaPos_ = millis();
    bool respetar = volumenConocido_ && (volObjetivo_ >= 0 || millis() - volTocadoEn_ < MS_RESPETAR_VOLUMEN);
    if (vol >= 0 && !respetar) {
      comp_.volumen = vol;
      volumenConocido_ = true;
    }
    volumenDisponible_ = volumenConocido_;
    if (modoOk && millis() - modoTocadoEn_ > 4000) {  // no pisar un cambio recién hecho
      comp_.aleatorio = al;
      comp_.repetir = re;
    }
    comp_.modoBloqueado = false;
    comp_.enSonos = true;
    comp_.destinoSonos = true;
    version_++;
  }
  imagenes.pedir(es.arte, 640, LADO_PORTADA, 18);

  if (cambio) {  // canción nueva: siguientes de la cola del Sonos y si está en tus Me gusta
    String titulos[3], artistas[3], artes[3];
    int n = sonos.leerCola(g, es.pista + 1, 3, titulos, artistas, artes);
    {
      Candado c(mtx_);
      for (int i = 0; i < n; i++) {
        comp_.cola[i] = Pista();
        comp_.cola[i].titulo = titulos[i];
        comp_.cola[i].artista = artistas[i];
        comp_.cola[i].imagenUrl = artes[i];
        comp_.cola[i].imagenAncho = 640;
        comp_.cola[i].miniUrl = artes[i];
        comp_.cola[i].miniAncho = 640;
      }
      comp_.nCola = n;
      version_++;
    }
    for (int i = 0; i < n; i++) imagenes.pedir(artes[i], 640, LADO_MINI, 8);
    if (es.uriSpotify.length()) consultarMeGusta(es.uriSpotify);
  }
  return true;
}

void ReproductorSpotify::llevarASonos(int g) {
  // Lo que suena ahora (canción + su playlist o álbum) pasa a la cola propia del Sonos
  String pista;
  {
    Candado c(mtx_);
    pista = comp_.actual.uri;
  }
  String uris[2];
  int n = 0;
  if (pista.startsWith("spotify:track:")) uris[n++] = pista;
  if (contextoActual_.startsWith("spotify:playlist:") || contextoActual_.startsWith("spotify:album:"))
    uris[n++] = contextoActual_;
  if (!n) {
    avisar(TX("No sé qué poner en el Sonos", "Nothing to send to Sonos"));
    return;
  }
  if (!usarSonos()) api("PUT", "/me/player/pause", "", nullptr);  // pausar donde sonaba (si no era el propio Sonos)
  uint32_t t0 = millis();
  int r = sonos.reproducirSpotify(g, uris, n);
  Serial.printf("llevar al Sonos -> %d (%lu ms)\n", r, millis() - t0);
  if (r != 200) {
    avisar(TX("El Sonos no pudo reproducirla", "Sonos couldn't play it"));
    return;
  }
  modoSonos_ = true;
  grupoSonos_ = g;
  contextoSonos_ = n == 2 ? uris[1] : String();
  pistaSonos_ = -1;
  dispNombre_ = "";
  proximaConsulta_ = millis() + 800;
}

void ReproductorSpotify::ponerEnSonos(int g, const String& uri) {
  String uris[30];
  int n = 0;
  if (uri == "me:gusta") {  // tus Me gusta: las últimas 30 canciones guardadas, una por una
    String resp;
    if (api("GET", "/me/tracks?limit=30", "", &resp) != 200) {
      avisar(TX("No pude leer tus Me gusta", "Couldn't load Liked Songs"));
      return;
    }
    JsonDocument filtro;
    filtro["items"][0]["track"]["uri"] = true;
    JsonDocument doc;
    if (deserializeJson(doc, resp, DeserializationOption::Filter(filtro))) return;
    for (JsonObjectConst it : doc["items"].as<JsonArrayConst>())
      if (n < 30) uris[n++] = it["track"]["uri"] | "";
  } else {
    uris[n++] = uri;
  }
  uint32_t t0 = millis();
  int r = sonos.reproducirSpotify(g, uris, n);
  Serial.printf("playlist en el Sonos -> %d (%lu ms)\n", r, millis() - t0);
  if (r != 200) {
    avisar(TX("El Sonos no pudo reproducirla", "Sonos couldn't play it"));
    return;
  }
  modoSonos_ = true;
  grupoSonos_ = g;
  contextoSonos_ = uri == "me:gusta" ? String() : uri;
  pistaSonos_ = -1;
  dispNombre_ = "";
  proximaConsulta_ = millis() + 800;
}

void ReproductorSpotify::consultarDispositivos() {
  String resp;
  if (api("GET", "/me/player/devices", "", &resp) != 200) return;
  JsonDocument doc;
  if (deserializeJson(doc, resp)) return;
  // Spotify no lista los dispositivos restringidos (Sonos): se agregan los que el reloj encuentra en la red
  if (sonos.n == 0 && (sonos.ultimoDescubrimiento() == 0 || millis() - sonos.ultimoDescubrimiento() > 60000))
    sonos.descubrir();
  Candado c(mtx_);
  comp_.nDispositivos = 0;
  for (JsonObjectConst d : doc["devices"].as<JsonArrayConst>()) {
    if (comp_.nDispositivos >= 10) break;
    Dispositivo& x = comp_.dispositivos[comp_.nDispositivos++];
    x.id = d["id"] | "";
    x.nombre = d["name"] | "";
    x.activo = d["is_active"] | false;
    Serial.printf("disp: %s | tipo=%s activo=%d restringido=%d volumen=%d\n", x.nombre.c_str(), d["type"] | "?",
                  x.activo, (bool)(d["is_restricted"] | false), (bool)(d["supports_volume"] | false));
  }
  if (enModoSonos())  // en modo Sonos, ningún dispositivo de Spotify está sonando
    for (int k = 0; k < comp_.nDispositivos; k++) comp_.dispositivos[k].activo = false;
  for (int g = 0; g < sonos.n && comp_.nDispositivos < 10; g++) {
    Dispositivo& x = comp_.dispositivos[comp_.nDispositivos++];
    x.id = "sonos:" + String(g);  // no es un id de Spotify: no se puede transferir por la API
    x.nombre = sonos.grupos[g].nombres[0];
    if (sonos.grupos[g].nMiembros > 1) x.nombre += " +" + String(sonos.grupos[g].nMiembros - 1);
    x.activo = (usarSonos() && sonosIdx_ == g) || (enModoSonos() && grupoSonos_ == g);
  }
  version_++;
}

void ReproductorSpotify::bucleRed() {
  clienteApi.setCACertBundle(CERTIFICADOS, CERTIFICADOS_LEN);
  clienteOtros.setCACertBundle(CERTIFICADOS, CERTIFICADOS_LEN);
  // Límites de tiempo: por defecto el saludo TLS espera hasta 120 s y cada lectura/escritura 30 s
  // (NetworkClientSecure.cpp / ssl_client.cpp). Con el WiFi caído eso dejaba la red atorada minutos.
  for (NetworkClientSecure* cl : {&clienteApi, &clienteOtros}) {
    cl->setHandshakeTimeout(6);  // segundos
    cl->setTimeout(6000);        // ms, lectura y escritura del socket
  }
  // C: registrar cada desconexión del WiFi con su motivo
  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t info) {
    Serial.printf("WiFi desconectado (motivo %u) a los %lu s\n", info.wifi_sta_disconnected.reason, millis() / 1000);
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
  for (uint8_t i = 0; i < ajustes.nRedes; i++)
    wifiMulti.addAP(ajustes.redes[i].nombre.c_str(), ajustes.redes[i].clave.c_str());

  for (;;) {
    if (!asegurarWifi()) {
      vTaskDelay(pdMS_TO_TICKS(3000));
      continue;
    }
    Comando c;
    // D: juntar las órdenes pendientes; de varios play/pausa seguidos solo cuenta el último
    Comando pendientes[16];
    int np = 0;
    while (np < 16 && xQueueReceive(cola_, &pendientes[np], 0) == pdTRUE) np++;
    for (int i = 0; i < np; i++) {
      bool esPlayPausa = pendientes[i].orden == Orden::Play || pendientes[i].orden == Orden::Pausa;
      bool hayOtroDespues = false;
      for (int k = i + 1; k < np && esPlayPausa; k++)
        hayOtroDespues |= pendientes[k].orden == Orden::Play || pendientes[k].orden == Orden::Pausa;
      if (esPlayPausa && hayOtroDespues) continue;
      if (millis() - pendientes[i].creado > 5000) {  // una orden vieja nunca debe mover la música
        Serial.printf("orden %d descartada: %lu ms de antigüedad\n", (int)pendientes[i].orden, millis() - pendientes[i].creado);
        avisar(TX("No se pudo enviar", "Couldn't send"));
        continue;
      }
      ejecutar(pendientes[i]);
    }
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
