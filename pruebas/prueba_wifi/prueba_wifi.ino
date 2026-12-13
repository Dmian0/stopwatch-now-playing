// Prueba de WiFi mínima: ¿la red se muere a los ~3 minutos sin el resto del programa?
// Usa las redes guardadas por herramientas/configurar.py (no imprime nombres ni contraseñas).
// Cada 2 s: conexión TCP al router, DNS y, cada 6 s, una petición HTTPS a Spotify con conexión reutilizada.
#include <HTTPClient.h>
#include <M5Unified.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_log.h>
#include <esp_wifi.h>

#include "../../reloj/src/certificados.h"

NetworkClientSecure tls;
HTTPClient http;
uint32_t inicio, ultimoTls = 0;

void pantalla(const char* l1, const String& l2) {
  M5.Display.fillScreen(TFT_BLACK);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setTextSize(3);
  M5.Display.drawString(l1, 234, 200);
  M5.Display.setTextSize(2);
  M5.Display.drawString(l2, 234, 260);
}

void setup() {
  Serial.setRxBufferSize(1024);
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
  delay(1500);
  auto cfg = M5.config();
  M5.begin(cfg);
  esp_log_level_set("wifi", ESP_LOG_DEBUG);  // mensajes internos del chip WiFi

  // Elegir, de las redes guardadas, la visible con mejor señal (sin WiFiMulti)
  Preferences p;
  p.begin("tablero", true);
  uint8_t nr = p.getUChar("nredes", 0);
  String nombres[5], claves[5];
  for (int i = 0; i < nr && i < 5; i++) {
    nombres[i] = p.getString(("rn" + String(i)).c_str(), "");
    claves[i] = p.getString(("rc" + String(i)).c_str(), "");
  }
  p.end();
  WiFi.mode(WIFI_STA);
  int encontradas = WiFi.scanNetworks();
  int elegida = -1, mejor = -1000;
  for (int k = 0; k < encontradas; k++)
    for (int i = 0; i < nr && i < 5; i++)
      if (WiFi.SSID(k) == nombres[i] && WiFi.RSSI(k) > mejor) { mejor = WiFi.RSSI(k); elegida = i; }
  WiFi.scanDelete();
  if (elegida < 0) {
    pantalla("Sin redes", "ninguna guardada a la vista");
    Serial.println("Ninguna red guardada a la vista");
    return;
  }
  Serial.printf("Usando la red guardada #%d (señal %d dBm)\n", elegida + 1, mejor);
  String nombre = nombres[elegida], clave = claves[elegida];
  WiFi.onEvent([](arduino_event_id_t ev, arduino_event_info_t info) {
    uint32_t s = (millis() - inicio) / 1000;
    if (ev == ARDUINO_EVENT_WIFI_STA_DISCONNECTED)
      Serial.printf("[%lus] EVENTO desconectado motivo=%u rssi=%d\n", s, info.wifi_sta_disconnected.reason,
                    info.wifi_sta_disconnected.rssi);
    else if (ev == ARDUINO_EVENT_WIFI_STA_CONNECTED)
      Serial.printf("[%lus] EVENTO asociado canal=%u authmode=%u\n", s, info.wifi_sta_connected.channel,
                    info.wifi_sta_connected.authmode);
    else if (ev == ARDUINO_EVENT_WIFI_STA_GOT_IP)
      Serial.printf("[%lus] EVENTO IP %s gw %s\n", s, WiFi.localIP().toString().c_str(),
                    WiFi.gatewayIP().toString().c_str());
    else if (ev == ARDUINO_EVENT_WIFI_STA_LOST_IP)
      Serial.printf("[%lus] EVENTO perdió IP\n", s);
  });
  inicio = millis();
  WiFi.begin(nombre.c_str(), clave.c_str());
  tls.setCACertBundle(CERTIFICADOS, CERTIFICADOS_LEN);
  tls.setHandshakeTimeout(6);
  tls.setTimeout(6000);
  pantalla("Prueba WiFi", "conectando...");
}

void loop() {
  M5.update();
  static uint32_t ultimo = 0;
  if (millis() - ultimo < 2000) { delay(10); return; }
  ultimo = millis();
  uint32_t s = (ultimo - inicio) / 1000;

  if (WiFi.status() != WL_CONNECTED) {
    Serial.printf("[%lus] sin conexion (status %d)\n", s, WiFi.status());
    pantalla("Sin conexion", String(s) + " s");
    return;
  }
  // 1) Router: abrir TCP al puerto 80 del gateway
  uint32_t t0 = millis();
  NetworkClient c;
  bool gw = c.connect(WiFi.gatewayIP(), 80, 1500);
  c.stop();
  uint32_t tGw = millis() - t0;
  // 2) DNS
  t0 = millis();
  IPAddress ip;
  bool dns = WiFi.hostByName("api.spotify.com", ip) == 1;
  uint32_t tDns = millis() - t0;
  // 3) HTTPS cada 6 s, conexión reutilizada como el tablero
  String tlsTxt = "-";
  if (millis() - ultimoTls >= 6000) {
    ultimoTls = millis();
    t0 = millis();
    http.setReuse(true);
    http.setConnectTimeout(5000);
    http.setTimeout(6000);
    int cod = -99;
    if (http.begin(tls, "https://api.spotify.com/v1/me")) {
      cod = http.GET();  // sin token: 401 esperado
      http.getString();
      http.end();
    }
    if (cod < 0) tls.stop();
    tlsTxt = String(cod) + " " + String(millis() - t0) + "ms";
  }
  Serial.printf("[%lus] rssi=%d router=%s(%lums) dns=%s(%lums) https=%s\n", s, WiFi.RSSI(), gw ? "ok" : "FALLA", tGw,
                dns ? "ok" : "FALLA", tDns, tlsTxt.c_str());
  pantalla(gw && dns ? "Red OK" : "FALLA", String(s) + " s  rssi " + String(WiFi.RSSI()));
}
