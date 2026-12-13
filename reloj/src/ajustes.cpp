#include "ajustes.h"

#include <Preferences.h>

Ajustes ajustes;

namespace {
const char* ESPACIO = "tablero";

// Los textos viajan en hexadecimal para que espacios y símbolos no rompan el protocolo.
String deHex(const String& h) {
  String r;
  for (unsigned i = 0; i + 1 < h.length(); i += 2) {
    char b[3] = {h[i], h[i + 1], 0};
    r += (char)strtol(b, nullptr, 16);
  }
  return r;
}
}  // namespace

void Ajustes::cargar() {
  Preferences p;
  p.begin(ESPACIO, true);
  nRedes = min<uint8_t>(p.getUChar("nredes", 0), MAX_REDES);
  for (uint8_t i = 0; i < nRedes; i++) {
    redes[i].nombre = p.getString(("rn" + String(i)).c_str(), "");
    redes[i].clave = p.getString(("rc" + String(i)).c_str(), "");
  }
  clientId = p.getString("client", "");
  refreshToken = p.getString("refresh", "");
  pedirConfiguracion = p.getBool("modocfg", false);
  atenuar = p.getBool("atn", true);
  tiempoAtenuar = min<uint8_t>(p.getUChar("tatn", 1), N_TIEMPOS - 1);
  brillo = min<uint8_t>(p.getUChar("bri", 1), N_BRILLOS - 1);
  vibracion = p.getBool("vib", true);
  color = min<uint8_t>(p.getUChar("col", 0), N_COLORES - 1);
  idioma = p.getUChar("idi", IDIOMA_EN) == IDIOMA_ES ? IDIOMA_ES : IDIOMA_EN;
  p.end();
}

namespace {
const uint32_t TIEMPOS_ATENUAR[] = {15000, 30000, 60000, 300000};
const char* TEXTOS_TIEMPO[] = {"15 s", "30 s", "1 min", "5 min"};
const uint8_t BRILLOS[] = {70, 160, 210, 255};  // "Medio" = el brillo que se usaba antes
const char* TEXTOS_BRILLO[2][4] = {{"Low", "Medium", "High", "Max"}, {"Bajo", "Medio", "Alto", "Máximo"}};
const uint32_t COLORES[] = {0x1ED760, 0x3D8BFF, 0xFF4D5E, 0xFFC83D, 0xA66BFF, 0xFF8A3D};
const char* TEXTOS_COLOR[2][6] = {{"Green", "Blue", "Red", "Yellow", "Purple", "Orange"},
                                  {"Verde", "Azul", "Rojo", "Amarillo", "Morado", "Naranja"}};
}  // namespace

uint32_t Ajustes::msAtenuar() const { return TIEMPOS_ATENUAR[tiempoAtenuar % N_TIEMPOS]; }
uint8_t Ajustes::valorBrillo() const { return BRILLOS[brillo % N_BRILLOS]; }
uint32_t Ajustes::colorPrincipal() const { return COLORES[color % N_COLORES]; }
const char* Ajustes::textoTiempo() const { return TEXTOS_TIEMPO[tiempoAtenuar % N_TIEMPOS]; }
const char* Ajustes::textoBrillo() const { return TEXTOS_BRILLO[idioma == IDIOMA_ES][brillo % N_BRILLOS]; }
const char* Ajustes::textoColor() const { return TEXTOS_COLOR[idioma == IDIOMA_ES][color % N_COLORES]; }

void Ajustes::guardarPreferencias() {
  Preferences p;
  p.begin(ESPACIO, false);
  p.putBool("atn", atenuar);
  p.putUChar("tatn", tiempoAtenuar);
  p.putUChar("bri", brillo);
  p.putBool("vib", vibracion);
  p.putUChar("col", color);
  p.putUChar("idi", idioma);
  p.end();
}

void Ajustes::guardarClientId(const String& id) {
  clientId = id;
  Preferences p;
  p.begin(ESPACIO, false);
  p.putString("client", id);
  p.end();
}

void Ajustes::guardarRedPrincipal(const String& nombre, const String& clave) {
  RedGuardada nuevas[MAX_REDES];
  uint8_t n = 0;
  nuevas[n++] = {nombre, clave};
  for (uint8_t i = 0; i < nRedes && n < MAX_REDES; i++)
    if (redes[i].nombre != nombre) nuevas[n++] = redes[i];
  for (uint8_t i = 0; i < n; i++) redes[i] = nuevas[i];
  nRedes = n;
  guardarRedes();
}

void Ajustes::marcarConfiguracion(bool pedir) {
  pedirConfiguracion = pedir;
  Preferences p;
  p.begin(ESPACIO, false);
  p.putBool("modocfg", pedir);
  p.end();
}

void Ajustes::guardarRedes() {
  Preferences p;
  p.begin(ESPACIO, false);
  p.putUChar("nredes", nRedes);
  for (uint8_t i = 0; i < nRedes; i++) {
    p.putString(("rn" + String(i)).c_str(), redes[i].nombre);
    p.putString(("rc" + String(i)).c_str(), redes[i].clave);
  }
  p.end();
}

void Ajustes::guardarRefreshToken(const String& t) {
  if (t == refreshToken) return;
  refreshToken = t;
  Preferences p;
  p.begin(ESPACIO, false);
  p.putString("refresh", t);
  p.end();
}

bool Ajustes::atenderSerie() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (linea_.length()) procesar(linea_);
      linea_ = "";
    } else if (linea_.length() < 1024) {
      linea_ += c;
    }
  }
  return reiniciar_;
}

void Ajustes::procesar(const String& l) {
  if (!l.startsWith("CFG ")) return;
  String resto = l.substring(4);
  int sp = resto.indexOf(' ');
  String cmd = sp < 0 ? resto : resto.substring(0, sp);
  String arg = sp < 0 ? "" : resto.substring(sp + 1);

  if (cmd == "CAPTURA") {  // la pantalla se manda en el siguiente cuadro (herramientas/captura.py)
    capturaPedida = true;
  } else if (cmd == "PING") {
    Serial.println("OK PONG");
  } else if (cmd == "ESTADO") {
    // Nunca imprime claves ni tokens, solo si existen.
    Serial.printf("OK redes=%u client=%s token=%s\n", nRedes, clientId.length() ? "si" : "no",
                  refreshToken.length() ? "si" : "no");
  } else if (cmd == "WIFI_BORRAR") {
    nRedes = 0;
    guardarRedes();
    Serial.println("OK");
  } else if (cmd == "WIFI_AGREGAR") {  // <nombre hex> <clave hex>
    int s2 = arg.indexOf(' ');
    if (nRedes >= MAX_REDES || s2 < 0) {
      Serial.println("ERR redes");
      return;
    }
    redes[nRedes].nombre = deHex(arg.substring(0, s2));
    redes[nRedes].clave = deHex(arg.substring(s2 + 1));
    nRedes++;
    guardarRedes();
    Serial.println("OK");
  } else if (cmd == "CLIENT_ID") {
    clientId = arg;
    Preferences p;
    p.begin(ESPACIO, false);
    p.putString("client", clientId);
    p.end();
    Serial.println("OK");
  } else if (cmd == "TOKEN") {
    guardarRefreshToken(deHex(arg));
    Serial.println("OK");
  } else if (cmd == "REINICIAR") {
    Serial.println("OK");
    reiniciar_ = true;
  } else {
    Serial.println("ERR comando");
  }
}
