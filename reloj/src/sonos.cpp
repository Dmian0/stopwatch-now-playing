#include "sonos.h"

#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiUdp.h>

namespace {
String entreEtiquetas(const String& s, const char* etiqueta) {
  String a = String("<") + etiqueta + ">", b = String("</") + etiqueta + ">";
  int i = s.indexOf(a);
  if (i < 0) return "";
  int j = s.indexOf(b, i);
  return j < 0 ? "" : s.substring(i + a.length(), j);
}

String atributo(const String& s, int desde, int hasta, const char* nombre) {
  String clave = String(" ") + nombre + "=\"";
  int i = s.indexOf(clave, desde);
  if (i < 0 || i > hasta) return "";
  i += clave.length();
  int j = s.indexOf('"', i);
  return j < 0 ? "" : s.substring(i, j);
}

String desescapar(String s) {
  s.replace("&lt;", "<");
  s.replace("&gt;", ">");
  s.replace("&quot;", "\"");
  s.replace("&apos;", "'");
  s.replace("&amp;", "&");
  return s;
}

IPAddress ipDeLocation(const String& loc) {  // "http://192.168.1.20:1400/xml/..."
  int i = loc.indexOf("//"), j = loc.indexOf(':', i + 2);
  IPAddress ip;
  if (i >= 0 && j > i) ip.fromString(loc.substring(i + 2, j));
  return ip;
}

String minusculas(String s) {
  s.toLowerCase();
  s.trim();
  return s;
}
}  // namespace

void Sonos::descubrir() {
  ultimo_ = millis();
  WiFiUDP udp;
  if (!udp.begin(0)) return;
  const char* busqueda =
      "M-SEARCH * HTTP/1.1\r\n"
      "HOST: 239.255.255.250:1900\r\n"
      "MAN: \"ssdp:discover\"\r\n"
      "MX: 1\r\n"
      "ST: urn:schemas-upnp-org:device:ZonePlayer:1\r\n\r\n";
  for (int k = 0; k < 2; k++) {  // dos envíos: UDP puede perderse
    udp.beginPacket(IPAddress(239, 255, 255, 250), 1900);
    udp.write((const uint8_t*)busqueda, strlen(busqueda));
    udp.endPacket();
    delay(100);
  }
  IPAddress encontradas[8];
  uint8_t ne = 0;
  uint32_t fin = millis() + 2000;
  while (millis() < fin) {
    if (udp.parsePacket() <= 0) {
      delay(20);
      continue;
    }
    char buf[600];
    int l = udp.read(buf, sizeof(buf) - 1);
    buf[max(l, 0)] = 0;
    if (!strstr(buf, "ZonePlayer") && !strstr(buf, "Sonos")) continue;
    IPAddress ip = udp.remoteIP();
    bool repetida = false;
    for (int i = 0; i < ne; i++) repetida |= (encontradas[i] == ip);
    if (!repetida && ne < 8) encontradas[ne++] = ip;
  }
  udp.stop();

  n = 0;
  for (int i = 0; i < ne && n == 0; i++) leerTopologia(encontradas[i]);  // cualquiera conoce la topología
  Serial.printf("Sonos: %u bocina(s) respondieron, %u grupo(s)\n", ne, n);
}

bool Sonos::leerTopologia(const IPAddress& ip) {
  String resp;
  if (soap(ip, "/ZoneGroupTopology/Control", "ZoneGroupTopology", "GetZoneGroupState", "", &resp) != 200) return false;
  String xml = desescapar(entreEtiquetas(resp, "ZoneGroupState"));
  int pos = 0;
  while (n < MAX_GRUPOS) {
    int g = xml.indexOf("<ZoneGroup ", pos);
    if (g < 0) break;
    int gFin = xml.indexOf("</ZoneGroup>", g);
    if (gFin < 0) break;
    String coord = atributo(xml, g, gFin, "Coordinator");
    Grupo& grupo = grupos[n];
    grupo.nMiembros = 0;
    int m = g;
    while ((m = xml.indexOf("<ZoneGroupMember ", m + 1)) > 0 && m < gFin) {
      int mFin = xml.indexOf('>', m);
      if (atributo(xml, m, mFin, "Invisible") == "1") continue;  // subwoofer, traseras, etc.
      String uuid = atributo(xml, m, mFin, "UUID");
      String nombre = atributo(xml, m, mFin, "ZoneName");
      if (uuid == coord) {
        grupo.coordinadora = ipDeLocation(atributo(xml, m, mFin, "Location"));
        grupo.uuid = uuid;
        // la coordinadora va primero
        for (int k = min<int>(grupo.nMiembros, MAX_MIEMBROS - 1); k > 0; k--) grupo.nombres[k] = grupo.nombres[k - 1];
        grupo.nombres[0] = nombre;
        if (grupo.nMiembros < MAX_MIEMBROS) grupo.nMiembros++;
      } else if (grupo.nMiembros < MAX_MIEMBROS) {
        grupo.nombres[grupo.nMiembros++] = nombre;
      }
    }
    if (grupo.nMiembros && grupo.coordinadora != IPAddress()) {
      Serial.printf("Sonos grupo: %s (+%u) coordinadora %s\n", grupo.nombres[0].c_str(), grupo.nMiembros - 1,
                    grupo.coordinadora.toString().c_str());
      n++;
    }
    pos = gFin;
  }
  return n > 0;
}

int Sonos::buscar(const String& nombreSpotify) const {
  String buscado = minusculas(nombreSpotify);
  // Spotify puede usar el nombre de la habitación o el del grupo ("Sala + 1"): comparar con cada miembro
  for (int g = 0; g < n; g++)
    for (int m = 0; m < grupos[g].nMiembros; m++) {
      String nm = minusculas(grupos[g].nombres[m]);
      if (nm == buscado || buscado.startsWith(nm + " +")) return g;
    }
  for (int g = 0; g < n; g++)
    for (int m = 0; m < grupos[g].nMiembros; m++) {
      String nm = minusculas(grupos[g].nombres[m]);
      if (nm.length() && (buscado.indexOf(nm) >= 0 || nm.indexOf(buscado) >= 0)) return g;
    }
  return n == 1 ? 0 : -1;  // si solo hay un grupo, es ese
}

int Sonos::soap(const IPAddress& ip, const char* ruta, const char* servicio, const char* accion, const String& args,
                String* resp) {
  HTTPClient http;
  http.setTimeout(3000);
  if (!http.begin("http://" + ip.toString() + ":1400" + ruta)) return -1;
  http.addHeader("Content-Type", "text/xml; charset=\"utf-8\"");
  http.addHeader("SOAPACTION", String("\"urn:schemas-upnp-org:service:") + servicio + ":1#" + accion + "\"");
  String cuerpo = String(
                      "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
                      "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
                      "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>"
                      "<u:") +
                  accion + " xmlns:u=\"urn:schemas-upnp-org:service:" + servicio + ":1\">" + args + "</u:" + accion +
                  "></s:Body></s:Envelope>";
  int codigo = http.POST(cuerpo);
  String r = codigo > 0 ? http.getString() : "";
  http.end();
  if (codigo != 200) {
    String err = entreEtiquetas(r, "errorCode");
    Serial.printf("Sonos %s -> HTTP %d%s%s\n", accion, codigo, err.length() ? " UPnP " : "", err.c_str());
    if (err.length()) codigo = 1000 + err.toInt();  // p. ej. 1701 = "transición no disponible"
  }
  if (resp) *resp = r;
  return codigo;
}

int Sonos::orden(int g, const char* accion) {
  if (g < 0 || g >= n) return -1;
  String args = "<InstanceID>0</InstanceID>";
  if (strcmp(accion, "Play") == 0) args += "<Speed>1</Speed>";
  return soap(grupos[g].coordinadora, "/MediaRenderer/AVTransport/Control", "AVTransport", accion, args, nullptr);
}

int Sonos::reiniciarCancion(int g) {
  if (g < 0 || g >= n) return -1;
  return soap(grupos[g].coordinadora, "/MediaRenderer/AVTransport/Control", "AVTransport", "Seek",
              "<InstanceID>0</InstanceID><Unit>REL_TIME</Unit><Target>0:00:00</Target>", nullptr);
}

int Sonos::fijarVolumen(int g, int v) {
  if (g < 0 || g >= n) return -1;
  const IPAddress& ip = grupos[g].coordinadora;
  // Como SoCo: tomar la "foto" del volumen del grupo y luego fijarlo (reparte proporcional entre miembros)
  soap(ip, "/MediaRenderer/GroupRenderingControl/Control", "GroupRenderingControl", "SnapshotGroupVolume",
       "<InstanceID>0</InstanceID>", nullptr);
  return soap(ip, "/MediaRenderer/GroupRenderingControl/Control", "GroupRenderingControl", "SetGroupVolume",
              "<InstanceID>0</InstanceID><DesiredVolume>" + String(constrain(v, 0, 100)) + "</DesiredVolume>",
              nullptr);
}

int Sonos::fijarModo(int g, bool aleatorio, uint8_t repetir) {
  if (g < 0 || g >= n) return -1;
  // Modos de AVTransport en Sonos (como SoCo: PLAY_MODES)
  const char* modo = aleatorio ? (repetir == 2 ? "SHUFFLE_REPEAT_ONE" : repetir == 1 ? "SHUFFLE" : "SHUFFLE_NOREPEAT")
                               : (repetir == 2 ? "REPEAT_ONE" : repetir == 1 ? "REPEAT_ALL" : "NORMAL");
  return soap(grupos[g].coordinadora, "/MediaRenderer/AVTransport/Control", "AVTransport", "SetPlayMode",
              String("<InstanceID>0</InstanceID><NewPlayMode>") + modo + "</NewPlayMode>", nullptr);
}

bool Sonos::leerModo(int g, bool& aleatorio, uint8_t& repetir) {
  if (g < 0 || g >= n) return false;
  String resp;
  if (soap(grupos[g].coordinadora, "/MediaRenderer/AVTransport/Control", "AVTransport", "GetTransportSettings",
           "<InstanceID>0</InstanceID>", &resp) != 200)
    return false;
  String m = entreEtiquetas(resp, "PlayMode");
  if (!m.length()) return false;
  aleatorio = m.startsWith("SHUFFLE");
  repetir = m.endsWith("REPEAT_ONE") ? 2 : (m == "REPEAT_ALL" || m == "SHUFFLE") ? 1 : 0;
  return true;
}

namespace {
String escaparXml(const String& s) {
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

uint32_t aMs(const String& hms) {  // "0:03:33" -> ms
  int h = 0, m = 0, sg = 0;
  sscanf(hms.c_str(), "%d:%d:%d", &h, &m, &sg);
  return ((h * 60 + m) * 60 + sg) * 1000UL;
}

// Lo mismo que el ShareLink de SoCo: prefijo, id del elemento y clase según el tipo
bool datosShareLink(const String& uri, String& encolar, String& id, String& clase) {
  String cod = uri;
  cod.replace(":", "%3a");
  if (uri.startsWith("spotify:track:")) {
    encolar = cod;
    id = "00032020" + cod;
    clase = "object.item.audioItem.musicTrack";
  } else if (uri.startsWith("spotify:playlist:")) {
    encolar = "x-rincon-cpcontainer:1006206c" + cod;
    id = "1006206c" + cod;
    clase = "object.container.playlistContainer";
  } else if (uri.startsWith("spotify:album:")) {
    encolar = "x-rincon-cpcontainer:1004206c" + cod;
    id = "00040000" + cod;
    clase = "object.container.album.musicAlbum";
  } else {
    return false;
  }
  return true;
}
}  // namespace

int Sonos::reproducirSpotify(int g, const String* uris, int cuantos) {
  if (g < 0 || g >= n || !grupos[g].uuid.length()) return -1;
  const IPAddress& ip = grupos[g].coordinadora;
  const char* AV = "/MediaRenderer/AVTransport/Control";
  soap(ip, AV, "AVTransport", "RemoveAllTracksFromQueue", "<InstanceID>0</InstanceID>", nullptr);
  int agregadas = 0;
  for (int i = 0; i < cuantos; i++) {
    String encolar, id, clase;
    if (!datosShareLink(uris[i], encolar, id, clase)) continue;
    const int servicios[] = {3079, 2311};
    for (int sv : servicios) {
      if (servicio_ && sv != servicio_) continue;  // ya sabemos cuál funciona
      String meta = "<DIDL-Lite xmlns:dc=\"http://purl.org/dc/elements/1.1/\" "
                    "xmlns:upnp=\"urn:schemas-upnp-org:metadata-1-0/upnp/\" "
                    "xmlns:r=\"urn:schemas-rinconnetworks-com:metadata-1-0/\" "
                    "xmlns=\"urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/\"><item id=\"" +
                    id + "\" parentID=\"-1\" restricted=\"true\"><dc:title></dc:title><upnp:class>" + clase +
                    "</upnp:class><desc id=\"cdudn\" nameSpace=\"urn:schemas-rinconnetworks-com:metadata-1-0/\">"
                    "SA_RINCON" + String(sv) + "_X_#Svc" + String(sv) + "-0-Token</desc></item></DIDL-Lite>";
      int r = soap(ip, AV, "AVTransport", "AddURIToQueue",
                   "<InstanceID>0</InstanceID><EnqueuedURI>" + escaparXml(encolar) + "</EnqueuedURI><EnqueuedURIMetaData>" +
                       escaparXml(meta) +
                       "</EnqueuedURIMetaData><DesiredFirstTrackNumberEnqueued>0</DesiredFirstTrackNumberEnqueued>"
                       "<EnqueueAsNext>0</EnqueueAsNext>",
                   nullptr);
      if (r == 200) {
        servicio_ = sv;
        agregadas++;
        break;
      }
    }
  }
  if (!agregadas) return -2;
  soap(ip, AV, "AVTransport", "SetAVTransportURI",
       "<InstanceID>0</InstanceID><CurrentURI>x-rincon-queue:" + grupos[g].uuid +
           "#0</CurrentURI><CurrentURIMetaData></CurrentURIMetaData>",
       nullptr);
  irAPista(g, 1);
  return orden(g, "Play");
}

int Sonos::irAPista(int g, int pista) {
  if (g < 0 || g >= n) return -1;
  return soap(grupos[g].coordinadora, "/MediaRenderer/AVTransport/Control", "AVTransport", "Seek",
              "<InstanceID>0</InstanceID><Unit>TRACK_NR</Unit><Target>" + String(pista) + "</Target>", nullptr);
}

bool Sonos::leerEstado(int g, EstadoSonos& e) {
  if (g < 0 || g >= n) return false;
  const IPAddress& ip = grupos[g].coordinadora;
  const char* AV = "/MediaRenderer/AVTransport/Control";
  String r;
  if (soap(ip, AV, "AVTransport", "GetMediaInfo", "<InstanceID>0</InstanceID>", &r) != 200) return false;
  e.enCola = entreEtiquetas(r, "CurrentURI").startsWith("x-rincon-queue:");
  if (soap(ip, AV, "AVTransport", "GetTransportInfo", "<InstanceID>0</InstanceID>", &r) != 200) return false;
  String st = entreEtiquetas(r, "CurrentTransportState");
  e.reproduciendo = st == "PLAYING" || st == "TRANSITIONING";
  e.pausado = st == "PAUSED_PLAYBACK";
  if (!e.enCola) return true;
  if (soap(ip, AV, "AVTransport", "GetPositionInfo", "<InstanceID>0</InstanceID>", &r) != 200) return false;
  e.pista = entreEtiquetas(r, "Track").toInt();
  e.posMs = aMs(entreEtiquetas(r, "RelTime"));
  e.durMs = aMs(entreEtiquetas(r, "TrackDuration"));
  String md = desescapar(entreEtiquetas(r, "TrackMetaData"));
  e.titulo = desescapar(entreEtiquetas(md, "dc:title"));
  e.artista = desescapar(entreEtiquetas(md, "dc:creator"));
  String arte = desescapar(entreEtiquetas(md, "upnp:albumArtURI"));
  e.arte = arte.startsWith("http") ? arte : "http://" + ip.toString() + ":1400" + arte;
  String uriPista = entreEtiquetas(r, "TrackURI");
  int i = uriPista.indexOf("spotify%3atrack%3a");
  e.uriSpotify = i >= 0 ? "spotify:track:" + uriPista.substring(i + 18, i + 40) : String();
  return true;
}

int Sonos::leerCola(int g, int desde, int cuantos, String* titulos, String* artistas, String* artes) {
  if (g < 0 || g >= n || desde < 1) return 0;
  String r;
  if (soap(grupos[g].coordinadora, "/MediaServer/ContentDirectory/Control", "ContentDirectory", "Browse",
           "<ObjectID>Q:0</ObjectID><BrowseFlag>BrowseDirectChildren</BrowseFlag>"
           "<Filter>dc:title,dc:creator,upnp:albumArtURI</Filter><StartingIndex>" +
               String(desde - 1) + "</StartingIndex><RequestedCount>" + String(cuantos) +
               "</RequestedCount><SortCriteria></SortCriteria>",
           &r) != 200)
    return 0;
  String res = desescapar(entreEtiquetas(r, "Result"));
  int leidas = 0, pos = 0;
  while (leidas < cuantos) {
    int a = res.indexOf("<item ", pos);
    if (a < 0) break;
    int b = res.indexOf("</item>", a);
    if (b < 0) break;
    String it = res.substring(a, b);
    titulos[leidas] = desescapar(entreEtiquetas(it, "dc:title"));
    artistas[leidas] = desescapar(entreEtiquetas(it, "dc:creator"));
    String arte = desescapar(entreEtiquetas(it, "upnp:albumArtURI"));
    artes[leidas] = arte.length() && !arte.startsWith("http")
                        ? "http://" + grupos[g].coordinadora.toString() + ":1400" + arte
                        : arte;
    leidas++;
    pos = b;
  }
  return leidas;
}

int Sonos::leerVolumen(int g) {
  if (g < 0 || g >= n) return -1;
  String resp;
  if (soap(grupos[g].coordinadora, "/MediaRenderer/GroupRenderingControl/Control", "GroupRenderingControl",
           "GetGroupVolume", "<InstanceID>0</InstanceID>", &resp) != 200)
    return -1;
  String v = entreEtiquetas(resp, "CurrentVolume");
  return v.length() ? v.toInt() : -1;
}
