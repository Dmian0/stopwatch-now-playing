#include "configuracion.h"

#include <ArduinoJson.h>
#include <DNSServer.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WebServer.h>
#include <WiFi.h>
#include <mbedtls/sha256.h>

#include "ajustes.h"
#include "certificados.h"
#include "config.h"
#include "textos.h"

namespace {
WebServer servidor(80);
DNSServer dns;
bool redRelojActiva = false;
const IPAddress IP_RELOJ(192, 168, 4, 1);

const char* ALCANCES =
    "user-read-playback-state user-modify-playback-state user-read-currently-playing user-library-read "
    "user-library-modify playlist-read-private playlist-read-collaborative user-read-recently-played";

String escaparHtml(const String& s) {
  String r;
  for (char c : s) {
    if (c == '&') r += "&amp;";
    else if (c == '<') r += "&lt;";
    else if (c == '>') r += "&gt;";
    else if (c == '"') r += "&quot;";
    else r += c;
  }
  return r;
}

String codificarUrl(const String& s) {
  const char* hex = "0123456789ABCDEF";
  String r;
  for (uint8_t c : s) {
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') r += (char)c;
    else {
      r += '%';
      r += hex[c >> 4];
      r += hex[c & 15];
    }
  }
  return r;
}

String base64Url(const uint8_t* d, size_t n) {
  const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  String r;
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = d[i] << 16 | (i + 1 < n ? d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
    r += t[v >> 18 & 63];
    r += t[v >> 12 & 63];
    if (i + 1 < n) r += t[v >> 6 & 63];
    if (i + 2 < n) r += t[v & 63];
  }
  return r;
}

String aleatorio(int largo, const char* alfabeto) {
  String r;
  int n = strlen(alfabeto);
  for (int i = 0; i < largo; i++) r += alfabeto[esp_random() % n];
  return r;
}

// Estilo común de las páginas (mismo diseño que la vista previa)
String pagina(const String& titulo, const String& cuerpo) {
  return String("<!doctype html><html lang='") + TX("es", "en") +
         "'><head><meta charset='utf-8'>"
         "<meta name='viewport' content='width=device-width,initial-scale=1'><title>" +
         titulo +
         "</title><style>"
         "body{margin:0;background:#0d0d0e;color:#f2f2f2;font:16px/1.5 -apple-system,BlinkMacSystemFont,'Segoe "
         "UI',sans-serif}"
         "main{max-width:440px;margin:0 auto;padding:28px 20px 40px;display:flex;flex-direction:column;gap:16px}"
         ".marca{font-size:12px;font-weight:600;color:#8a8a8a;letter-spacing:.06em}"
         "h1{font-size:24px;line-height:1.15;margin:0}"
         "label,.lab{font-size:14px;font-weight:600;color:#cfcfcf;display:block;margin-bottom:6px}"
         "input[type=text],input[type=password]{width:100%;box-sizing:border-box;border:1px solid "
         "#333;border-radius:12px;background:#1a1a1c;color:#f2f2f2;font-size:16px;padding:12px}"
         ".red{display:flex;align-items:center;gap:10px;border:1px solid "
         "#333;border-radius:12px;padding:12px;background:#1a1a1c;margin-bottom:6px}"
         ".red input{accent-color:#1ED760;width:18px;height:18px}"
         ".btn{display:block;width:100%;box-sizing:border-box;border:none;border-radius:999px;background:#1ED760;"
         "color:#111;font-size:16px;font-weight:700;padding:15px;text-align:center;text-decoration:none}"
         ".sec{background:#2a2a2c;color:#f2f2f2}"
         ".ayuda{border:1px solid #333;border-radius:14px;padding:14px;background:#161618;font-size:14px;color:#bdbdbd;"
         "display:flex;flex-direction:column;gap:8px}"
         ".ayuda b{color:#f2f2f2}"
         ".ej{font:500 13px/1.4 ui-monospace,Menlo,monospace;color:#1ED760;word-break:break-all}"
         ".ok{color:#9BE3C8}.err{color:#f28c8c}"
         "</style></head><body><main><div class='marca'>STOPWATCH NOW PLAYING</div>" +
         cuerpo + "</main></body></html>";
}
}  // namespace

void Configuracion::iniciar() {
  if (ajustes.configurado()) {
    e_.paso = PasoConfig::Opciones;  // ya configurado: primero preguntar qué quiere cambiar
    return;
  }
  iniciarPortal();
}

void Configuracion::elegir(bool soloWifi) {
  e_.soloWifi = soloWifi;
  iniciarPortal();
}

void Configuracion::iniciarPortal() {
  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);
  escanear();
  iniciarRedReloj();

  servidor.on("/", HTTP_GET, [this]() { paginaInicio(); });
  servidor.on("/guardar", HTTP_POST, [this]() { paginaGuardar(); });
  servidor.on("/callback", HTTP_GET, [this]() { paginaCallback(); });
  servidor.on("/redes", HTTP_GET, [this]() {
    escanear();
    servidor.sendHeader("Location", "/");
    servidor.send(302);
  });
  // Portal cautivo: cualquier dirección que pida el celular lleva a la página del reloj
  servidor.onNotFound([]() {
    if (redRelojActiva) {
      servidor.sendHeader("Location", String("http://") + IP_RELOJ.toString() + "/");
      servidor.send(302);
    } else {
      servidor.send(404, "text/plain", "No encontrado");
    }
  });
  servidor.begin();
}

void Configuracion::iniciarRedReloj() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char nombre[24];
  snprintf(nombre, sizeof(nombre), "StopWatch-%02X%02X", mac[4], mac[5]);
  e_.nombreRed = nombre;
  clave_ = aleatorio(8, "23456789");  // contraseña nueva en cada configuración; va dentro del QR
  WiFi.softAPConfig(IP_RELOJ, IP_RELOJ, IPAddress(255, 255, 255, 0));
  WiFi.softAP(e_.nombreRed.c_str(), clave_.c_str());
  dns.start(53, "*", IP_RELOJ);
  redRelojActiva = true;
  e_.qrRedReloj = "WIFI:T:WPA;S:" + e_.nombreRed + ";P:" + clave_ + ";;";
  e_.paso = PasoConfig::RedReloj;
  Serial.printf("Configuración: red %s creada\n", e_.nombreRed.c_str());
}

void Configuracion::escanear() {
  int n = WiFi.scanNetworks();
  String html;
  String vistas[20];
  int nv = 0;
  for (int i = 0; i < n && nv < 20; i++) {  // ordenadas por señal; el ESP32 solo ve 2.4 GHz
    String ssid = WiFi.SSID(i);
    if (!ssid.length()) continue;
    bool repetida = false;
    for (int k = 0; k < nv; k++) repetida |= (vistas[k] == ssid);
    if (repetida) continue;
    vistas[nv++] = ssid;
    bool guardada = ajustes.nRedes && ajustes.redes[0].nombre == ssid;
    html += "<label class='red'><input type='radio' name='red' value='" + escaparHtml(ssid) + "'" +
            (nv == 1 || guardada ? " checked" : "") + "> " + escaparHtml(ssid) + "</label>";
  }
  WiFi.scanDelete();
  html += "<label class='red'><input type='radio' name='red' value=''> Otra red (escribe el nombre abajo)</label>";
  redesVistas_ = html;
}

void Configuracion::paginaInicio() {
  if (e_.paso == PasoConfig::Login || e_.paso == PasoConfig::Listo) {
    paginaLogin();
    return;
  }
  String clienteActual = escaparHtml(ajustes.clientId);
  String campoCliente =
      e_.soloWifi
          ? String("")
          : String("<div><label for='cliente'>") + TX("Client ID de tu app de Spotify", "Your Spotify app's Client ID") +
                "</label><input type='text' id='cliente' name='cliente' autocomplete='off' autocapitalize='off' "
                "value='" +
                clienteActual + "' placeholder='" + TX("32 letras y números", "32 letters and numbers") +
                "'></div><div class='ayuda'><b>" + TX("¿Dónde lo encuentro?", "Where do I find it?") + "</b><span>" +
                TX("Entra a developer.spotify.com con tu cuenta, abre la app que creaste y copia el <b>Client ID</b>.",
                   "Go to developer.spotify.com with your account, open the app you created and copy its <b>Client "
                   "ID</b>.") +
                "</span><span>" +
                TX("¿Aún no tienes app? Toca <b>Create app</b>: ponle un nombre y una descripción. Se ve así:",
                   "No app yet? Tap <b>Create app</b> and give it a name and a description. It looks like this:") +
                "</span><span class='ej'>a1b2c3d4e5f6a7b8c9d0e1f2a3b4c5d6</span></div>";
  String cuerpo =
      String(e_.soloWifi ? String("<h1>") + TX("Cambia la red WiFi", "Change the Wi-Fi network") +
                               "</h1><p style='margin:0;color:#bdbdbd'>" +
                               TX("Tu sesión de Spotify se queda igual.", "Your Spotify login stays the same.") + "</p>"
                         : String("<h1>") + TX("Conecta tu reloj a internet", "Connect your watch to the internet") +
                               "</h1>") +
      "<form method='post' action='/guardar' style='display:flex;flex-direction:column;gap:16px'>"
      "<div><span class='lab'>" + TX("Elige tu red WiFi", "Choose your Wi-Fi network") + "</span>" + redesVistas_ +
      "<input type='text' name='otra' placeholder='" + TX("Nombre de otra red (opcional)", "Another network's name (optional)") +
      "'><a href='/redes' style='color:#1ED760;font-size:14px'>" + TX("Buscar redes otra vez", "Scan again") +
      "</a></div><div><label for='clave'>" + TX("Contraseña de la red", "Network password") +
      "</label><input type='password' id='clave' name='clave' placeholder='" +
      TX("Si es la misma red de antes, puedes dejarla vacía", "Same network as before? You can leave it empty") +
      "'></div>" + campoCliente + "<button class='btn' type='submit'>" + TX("Guardar y conectar", "Save and connect") +
      "</button></form><p style='font-size:13px;color:#8a8a8a;margin:0'>" +
      TX("El reloj solo puede usar redes de 2.4 GHz. En el hotspot del iPhone activa «Maximizar compatibilidad».",
         "The watch can only use 2.4 GHz networks. On an iPhone hotspot, turn on “Maximize Compatibility”.") +
      "</p>";
  if (e_.error.length()) cuerpo = "<p class='err' style='margin:0'>" + escaparHtml(e_.error) + "</p>" + cuerpo;
  servidor.send(200, "text/html; charset=utf-8", pagina(TX("Configura tu reloj", "Set up your watch"), cuerpo));
}

void Configuracion::paginaGuardar() {
  String red = servidor.arg("otra");
  red.trim();
  if (!red.length()) red = servidor.arg("red");
  String clave = servidor.arg("clave");
  String cliente = e_.soloWifi ? ajustes.clientId : servidor.arg("cliente");
  cliente.trim();
  // Misma red de antes y contraseña vacía: conservar la guardada
  if (!clave.length())
    for (uint8_t i = 0; i < ajustes.nRedes; i++)
      if (ajustes.redes[i].nombre == red) clave = ajustes.redes[i].clave;

  String error;
  if (!red.length()) error = TX("Elige una red WiFi.", "Choose a Wi-Fi network.");
  else if (cliente.length() != 32)
    error = TX("El Client ID debe tener 32 letras y números.", "The Client ID must have 32 letters and numbers.");
  if (error.length()) {
    e_.error = error;
    paginaInicio();
    return;
  }
  e_.error = "";
  pendRed_ = red;
  pendClave_ = clave;
  pendCliente_ = cliente;
  e_.redCasa = red;
  e_.paso = PasoConfig::Conectando;
  desde_ = millis();
  servidor.send(200, "text/html; charset=utf-8",
                pagina(TX("Conectando", "Connecting"),
                       String("<h1>") + TX("Conectando a «", "Connecting to “") + escaparHtml(red) + TX("»…", "”…") +
                           "</h1><p>" +
                           TX("Mira el reloj. Cuando muestre un código QR nuevo, conecta tu celular a tu red de casa y "
                              "escanéalo.",
                              "Look at the watch. When it shows a new QR code, connect your phone to your home Wi-Fi "
                              "and scan it.") +
                           "</p>"));
  delay(300);  // que la respuesta salga antes de cambiar la radio
  WiFi.disconnect(false);
  WiFi.begin(pendRed_.c_str(), pendClave_.c_str());
}

String Configuracion::urlAutorizar() {
  uint8_t hash[32];
  mbedtls_sha256((const uint8_t*)verificador_.c_str(), verificador_.length(), hash, 0);
  String estado = nonce_ + "~" + WiFi.localIP().toString();
  return "https://accounts.spotify.com/authorize?client_id=" + codificarUrl(ajustes.clientId) +
         "&response_type=code&redirect_uri=" + codificarUrl(REDIRECT_URI_PUENTE) +
         "&code_challenge_method=S256&code_challenge=" + base64Url(hash, 32) + "&scope=" + codificarUrl(ALCANCES) +
         "&state=" + codificarUrl(estado);
}

void Configuracion::paginaLogin() {
  if (e_.paso == PasoConfig::Listo) {
    servidor.send(200, "text/html; charset=utf-8",
                  pagina(TX("Listo", "Done"), String("<h1>") + TX("¡Listo!", "All set!") + "</h1><p>" +
                                                  TX("Tu reloj ya está conectado a Spotify.",
                                                     "Your watch is now connected to Spotify.") +
                                                  "</p>"));
    return;
  }
  String cuerpo =
      String("<h1>") + TX("Conecta tu Spotify", "Connect Spotify") + "</h1><p class='ok' style='margin:0'>" +
      TX("✓ Reloj conectado a «", "✓ Watch connected to “") + escaparHtml(e_.redCasa) + TX("»", "”") +
      "</p><div class='ayuda'><b>" + TX("Solo la primera vez", "First time only") + "</b><span>" +
      TX("Spotify necesita saber a qué página puede regresarte después de que inicias sesión. Avísale una vez:",
         "Spotify needs to know which page it can send you back to after you log in. Tell it once:") +
      "</span><span>" +
      TX("1. En developer.spotify.com abre <b>la app que creaste</b> → <b>Settings</b>.",
         "1. On developer.spotify.com open <b>the app you created</b> → <b>Settings</b>.") +
      "</span><span>" +
      TX("2. En <b>Redirect URIs</b> pega esta dirección, toca <b>Add</b> y luego <b>Save</b>:",
         "2. Under <b>Redirect URIs</b> paste this address, tap <b>Add</b> and then <b>Save</b>:") +
      "</span><span class='ej' id='uri'>" REDIRECT_URI_PUENTE
      "</span><button class='btn sec' type='button' "
      "onclick=\"navigator.clipboard.writeText(document.getElementById('uri').textContent);this.textContent='" +
      TX("Copiada ✓", "Copied ✓") + "'\">" + TX("Copiar dirección", "Copy address") +
      "</button><span style='font-size:13px;color:#8a8a8a'>" +
      TX("Es la misma para todos: una página que solo te regresa a tu reloj. No guarda nada.",
         "It's the same for everyone: a page that only sends you back to your watch. It stores nothing.") +
      "</span></div><a class='btn' href='" + urlAutorizar() + "'>" +
      TX("Iniciar sesión con Spotify", "Log in with Spotify") +
      "</a><p style='font-size:13px;color:#8a8a8a;margin:0;text-align:center'>" +
      TX("Te llevará a Spotify para aceptar los permisos.", "It takes you to Spotify to accept the permissions.") +
      "</p>";
  servidor.send(200, "text/html; charset=utf-8", pagina(TX("Conecta tu Spotify", "Connect Spotify"), cuerpo));
}

void Configuracion::paginaCallback() {
  String reintentar = String("<a class='btn' href='/'>") + TX("Intentar otra vez", "Try again") + "</a>";
  if (servidor.hasArg("error")) {
    servidor.send(200, "text/html; charset=utf-8",
                  pagina(TX("Sin permiso", "No permission"),
                         String("<h1>") + TX("Spotify no dio permiso", "Spotify didn't give permission") +
                             "</h1><p class='err'>" + TX("Motivo: ", "Reason: ") + escaparHtml(servidor.arg("error")) +
                             "</p>" + reintentar));
    return;
  }
  String estadoEsperado = nonce_ + "~" + WiFi.localIP().toString();
  if (e_.paso != PasoConfig::Login || servidor.arg("state") != estadoEsperado) {
    servidor.send(200, "text/html; charset=utf-8",
                  pagina("Error", String("<h1>") + TX("Este enlace ya no es válido", "This link is no longer valid") +
                                      "</h1><p>" + TX("Vuelve a empezar desde el reloj.", "Start again from the watch.") +
                                      "</p>" + reintentar));
    return;
  }
  String error;
  if (!cambiarCodigoPorToken(servidor.arg("code"), error)) {
    servidor.send(200, "text/html; charset=utf-8",
                  pagina("Error", String("<h1>") + TX("No se pudo conectar", "Couldn't connect") +
                                      "</h1><p class='err'>" + escaparHtml(error) + "</p><p>" +
                                      TX("Revisa que el Redirect URI esté guardado en tu app de Spotify.",
                                         "Check that the Redirect URI is saved in your Spotify app.") +
                                      "</p>" + reintentar));
    return;
  }
  e_.paso = PasoConfig::Listo;
  servidor.send(200, "text/html; charset=utf-8",
                pagina(TX("Listo", "Done"), String("<div style='font-size:64px;line-height:1'>✓</div><h1>") +
                                                TX("¡Listo!", "All set!") + "</h1><p>" +
                                                TX("Tu reloj ya está conectado a Spotify. Ya puedes cerrar esta página.",
                                                   "Your watch is now connected to Spotify. You can close this page.") +
                                                "</p>"));
}

bool Configuracion::cambiarCodigoPorToken(const String& codigo, String& error) {
  NetworkClientSecure cliente;
  cliente.setCACertBundle(CERTIFICADOS, CERTIFICADOS_LEN);
  cliente.setHandshakeTimeout(8);
  cliente.setTimeout(8000);
  HTTPClient http;
  http.setConnectTimeout(6000);
  http.setTimeout(8000);
  if (!http.begin(cliente, "https://accounts.spotify.com/api/token")) {
    error = TX("Sin conexión con Spotify", "Can't reach Spotify");
    return false;
  }
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  String cuerpo = "grant_type=authorization_code&code=" + codificarUrl(codigo) +
                  "&redirect_uri=" + codificarUrl(REDIRECT_URI_PUENTE) + "&client_id=" + codificarUrl(ajustes.clientId) +
                  "&code_verifier=" + verificador_;
  int r = http.POST(cuerpo);
  String resp = r > 0 ? http.getString() : "";
  http.end();
  JsonDocument doc;
  if (r != 200 || deserializeJson(doc, resp) || !doc["refresh_token"].is<const char*>()) {
    error = TX("Spotify respondió ", "Spotify answered ") + String(r) + (doc["error_description"].is<const char*>()
                                                    ? String(": ") + doc["error_description"].as<const char*>()
                                                    : String(""));
    Serial.printf("Intercambio de código: HTTP %d\n", r);
    return false;
  }
  ajustes.guardarRefreshToken(doc["refresh_token"].as<String>());
  ajustes.marcarConfiguracion(false);
  Serial.println("Sesión de Spotify guardada desde el celular");
  return true;
}

void Configuracion::actualizar() {
  if (e_.paso == PasoConfig::Opciones) return;  // aún no se arranca la red ni el portal
  if (redRelojActiva) dns.processNextRequest();
  servidor.handleClient();

  switch (e_.paso) {
    case PasoConfig::Conectando:
      if (WiFi.status() == WL_CONNECTED && e_.soloWifi) {
        // Solo se cambiaba la red: la sesión de Spotify sigue igual, regresar al tablero
        ajustes.guardarRedPrincipal(pendRed_, pendClave_);
        ajustes.marcarConfiguracion(false);
        dns.stop();
        WiFi.softAPdisconnect(true);
        redRelojActiva = false;
        e_.paso = PasoConfig::Listo;
        Serial.println("Configuración: red WiFi cambiada");
      } else if (WiFi.status() == WL_CONNECTED) {
        ajustes.guardarRedPrincipal(pendRed_, pendClave_);
        ajustes.guardarClientId(pendCliente_);
        verificador_ = aleatorio(64, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~");
        nonce_ = aleatorio(16, "abcdefghijklmnopqrstuvwxyz0123456789");
        e_.urlReloj = "http://" + WiFi.localIP().toString() + "/";
        // Ya no hace falta la red propia del reloj
        dns.stop();
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_STA);
        redRelojActiva = false;
        e_.paso = PasoConfig::Login;
        Serial.printf("Configuración: conectado a la red de casa, página en %s\n", e_.urlReloj.c_str());
      } else if (millis() - desde_ > 20000) {
        e_.error = TX("No pude conectar a «", "Couldn't connect to “") + pendRed_ +
                    TX("». Revisa la contraseña y que sea de 2.4 GHz.", "”. Check the password and that it is 2.4 GHz.");
        e_.paso = PasoConfig::ErrorWifi;
        desde_ = millis();
        WiFi.disconnect(false);
      }
      break;
    case PasoConfig::ErrorWifi:
      if (millis() - desde_ > 5000) e_.paso = PasoConfig::RedReloj;  // el error se muestra en la página
      break;
    default:
      break;
  }
}
