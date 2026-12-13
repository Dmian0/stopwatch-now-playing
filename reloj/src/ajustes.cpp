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

  if (cmd == "PING") {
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
