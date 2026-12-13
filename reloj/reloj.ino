// StopWatch Now Playing — tablero de música para el M5Stack StopWatch.
// Modos: Normal (Spotify), Config (configuración desde el celular) y Demo (canciones de prueba con recorrido).
// Sin configurar arranca en Config; mantener G1 + G2 tres segundos entra (o sale) de Config.
#include <M5Unified.h>

#include "src/ajustes.h"
#include "src/config.h"
#include "src/configuracion.h"
#include "src/entrada.h"
#include "src/imagenes.h"
#include "src/modelo.h"
#include "src/pantalla.h"
#include "src/spotify.h"
#include "src/textos.h"

Pantalla pantalla;
Entrada entrada;
ReproductorDemo demo;
ReproductorSpotify spotify;
Reproductor* repPtr = &demo;
#define rep (*repPtr)
EstadoUI ui;
Configuracion config;

enum class Modo : uint8_t { Normal, Config, Demo, Ajustes };

// Atenuar la pantalla tras un rato sin uso (no se apaga). El primer toque o botón solo la despierta.
constexpr uint8_t BRILLO_ATENUADO = 8;
bool atenuada = false;
bool despertando = false;  // la interacción que despierta la pantalla no hace nada más
uint32_t ultimaActividad = 0;
Modo modo = Modo::Normal;
uint32_t listoDesde = 0;

// Recorrido del demo: cada paso explica un gesto o botón y avanza cuando la persona lo hace
struct PasoTutorial {
  const char* titulo;
  const char* texto;  // hasta tres renglones separados con '\n'
  const char* tituloEn;
  const char* textoEn;
  Evento esperado1, esperado2, esperado3;
  bool orilla;
};
const PasoTutorial TUTORIAL[] = {
    {"Gira desde la orilla", "Sube o baja el volumen,\ncomo una rueda", "Turn from the edge",
     "Raise or lower the volume,\nlike a wheel", Evento::Giro, Evento::Giro, Evento::Giro, true},
    {"Toca la pantalla", "Pausa o reanuda\nla música", "Tap the screen", "Pause or resume\nthe music", Evento::Toque,
     Evento::Toque, Evento::Toque, false},
    {"Mantén el dedo", "Guarda la canción\nen tus Me gusta", "Hold your finger", "Save the song\nto your Liked Songs",
     Evento::Mantener, Evento::Mantener, Evento::Mantener, false},
    {"Desliza a los lados", "← siguiente canción\n→ anterior", "Swipe sideways", "← next song\n→ previous",
     Evento::DeslizaIzq, Evento::DeslizaDer, Evento::DeslizaDer, false},
    {"Desliza arriba o abajo", "Cambia de vista: canción,\ncola, playlists\ny bocinas", "Swipe up or down",
     "Switch views: song,\nqueue, playlists\nand speakers", Evento::DeslizaArriba, Evento::DeslizaAbajo,
     Evento::DeslizaAbajo, false},
    {"Botón G1", "Clic: pausa o play\nDoble: me gusta ♥\nMantener: cambiar vista", "Button G1",
     "Click: pause or play\nDouble: like ♥\nHold: switch view", Evento::G1Clic, Evento::G1Doble,
     Evento::G1Mantener, false},
    {"Botón G2", "Clic: siguiente\nDoble: anterior\nMantener: bloquear táctil", "Button G2",
     "Click: next\nDouble: previous\nHold: lock touch", Evento::G2Clic, Evento::G2Doble, Evento::G2Mantener, false},
};
constexpr int PASOS_TUTORIAL = sizeof(TUTORIAL) / sizeof(TUTORIAL[0]);
int pasoTutorial = PASOS_TUTORIAL;  // PASOS_TUTORIAL = terminado
uint32_t tutorialPausaHasta = 0;    // tras cada paso, un momento para ver el efecto
bool finTutorial = false;           // pantalla "¡Terminaste!" con seguir / salir

// Medición (diagnóstico): cuánto tardan los cuadros y las vueltas del programa
uint32_t ultimaBateria = 0;
int medBateriaMv = 0;
uint32_t medCuadros = 0, medDibujoTotal = 0, medDibujoMax = 0, medVueltaMax = 0, medDesde = 0, medVueltaAnt = 0;

uint32_t vibraHasta = 0;
uint32_t ultimaListaDispositivos = 0;
uint32_t ultimasListas = 0;
uint32_t volverAReproduciendo = 0;  // tras poner una playlist, regresar a la canción
int pasosLista = 0;  // giro acumulado para desplazar la lista de dispositivos
uint32_t ultimoDibujo = 0;
bool sucio = true;

void vibrar(uint16_t ms = VIBRA_MS) {
  if (!ajustes.vibracion) return;  // se puede desactivar en Ajustes
  M5.Power.setVibration(VIBRA_NIVEL);
  vibraHasta = millis() + ms;
}

void avisar(const String& t, uint32_t ms = 1100) {
  ui.aviso = t;
  ui.avisoHasta = millis() + ms;
  sucio = true;
}

void cambiarVista(int d) {
  int v = (static_cast<int>(ui.vista) + d + NUM_VISTAS) % NUM_VISTAS;
  ui.vista = static_cast<Vista>(v);
  ui.desplazamiento = 0;
  if (ui.vista == Vista::Dispositivos) {
    rep.pedirDispositivos();
    ultimaListaDispositivos = millis();
  }
  if (ui.vista == Vista::Listas) {
    rep.pedirListas();
    ultimasListas = millis();
  }
  vibrar(20);
}

void playPausa() {
  rep.playPausa();
  avisar(rep.estado().reproduciendo ? "Play" : TX("Pausa", "Pause"));
  vibrar();
}
void siguiente() { rep.siguiente(); avisar(TX("Siguiente", "Next")); vibrar(); }
void anterior() { rep.anterior(); avisar(TX("Anterior", "Previous")); vibrar(); }
void meGusta() {
  rep.alternarMeGusta();
  avisar(rep.estado().meGusta ? TX("Guardada en Me gusta", "Saved to Liked Songs") : TX("Quitada de Me gusta", "Removed from Liked Songs"));
  vibrar(60);
}

void manejar(const EventoEntrada& ev) {
  uint32_t ahora = millis();
  Serial.printf("evento %d x=%d y=%d pasos=%d\n", (int)ev.tipo, ev.x, ev.y, ev.pasos);

  if (modo == Modo::Ajustes) {  // cada fila cambia al siguiente valor; se guarda y se aplica al instante
    if (ev.tipo != Evento::Toque) return;
    int b = pantalla.botonAjustes(ev.x, ev.y);
    if (b < 0) return;
    if (b == 6) {  // Listo: volver al tablero (reiniciar aplica el idioma en todo)
      ajustes.marcarConfiguracion(false);
      vibrar();
      delay(150);
      ESP.restart();
    }
    if (b == 0) ajustes.atenuar = !ajustes.atenuar;
    if (b == 1) ajustes.tiempoAtenuar = (ajustes.tiempoAtenuar + 1) % Ajustes::N_TIEMPOS;
    if (b == 2) {
      ajustes.brillo = (ajustes.brillo + 1) % Ajustes::N_BRILLOS;
      M5.Display.setBrightness(ajustes.valorBrillo());
    }
    if (b == 3) ajustes.vibracion = !ajustes.vibracion;
    if (b == 4) {
      ajustes.color = (ajustes.color + 1) % Ajustes::N_COLORES;
      pantalla.fijarColorPrincipal(ajustes.colorPrincipal());
    }
    if (b == 5) ajustes.idioma = ajustes.idioma == Ajustes::IDIOMA_ES ? Ajustes::IDIOMA_EN : Ajustes::IDIOMA_ES;
    ajustes.guardarPreferencias();
    vibrar();
    sucio = true;
    return;
  }

  if (modo == Modo::Config) {  // en configuración solo cuentan los botones de la pantalla
    if (ev.tipo == Evento::Toque && config.estado().paso == PasoConfig::Opciones) {
      int op = pantalla.botonOpcion(ev.x, ev.y);
      if (op == 0) {  // Ajustes: no necesita red
        vibrar();
        modo = Modo::Ajustes;
      } else if (op == 1 || op == 2) {
        vibrar();
        config.elegir(op == 1);  // 1: solo WiFi, 2: todo
      } else if (op == 3) {      // Regresar: salir sin cambiar nada
        vibrar();
        ajustes.marcarConfiguracion(false);
        delay(150);
        ESP.restart();
      }
      sucio = true;
      return;
    }
    if (ev.tipo == Evento::Toque && config.estado().paso == PasoConfig::RedReloj && pantalla.tocaBotonDemo(ev.x, ev.y)) {
      modo = Modo::Demo;
      repPtr = &demo;
      demo.iniciar();
      ui = EstadoUI();
      ultimaBateria = 0;  // volver a leer la batería en seguida
      pasoTutorial = 0;
      tutorialPausaHasta = 0;
      finTutorial = false;
      vibrar();
    }
    sucio = true;
    return;
  }

  if (modo == Modo::Demo && finTutorial) {
    if (ahora < tutorialPausaHasta || ev.tipo != Evento::Toque) return;
    int b = pantalla.botonFinTutorial(ev.x, ev.y);
    if (b == 0) {  // seguir probando el demo libremente
      finTutorial = false;
      vibrar();
    } else if (b == 1) {  // salir: al tablero si ya estaba configurado; si no, a la configuración
      vibrar();
      if (ajustes.configurado()) {
        ajustes.marcarConfiguracion(false);
        delay(150);
        ESP.restart();
      }
      finTutorial = false;
      modo = Modo::Config;
    }
    sucio = true;
    return;
  }

  if (modo == Modo::Demo && pasoTutorial < PASOS_TUTORIAL) {
    if (ahora < tutorialPausaHasta) return;  // viendo el efecto del paso anterior
    const PasoTutorial& p = TUTORIAL[pasoTutorial];
    if (ev.tipo != p.esperado1 && ev.tipo != p.esperado2 && ev.tipo != p.esperado3) return;
    pasoTutorial++;
    tutorialPausaHasta = ahora + (ev.tipo == Evento::Giro ? 1800 : 1300);
    if (pasoTutorial == PASOS_TUTORIAL) {
      ui.bloqueado = false;
      finTutorial = true;  // tras ver el efecto del último paso aparece "¡Terminaste!"
    }
  }

  // Con el táctil bloqueado solo responden los botones
  bool esTactil = ev.tipo <= Evento::Giro;
  if (ui.bloqueado && esTactil) {
    if (ev.tipo == Evento::Toque) avisar(TX("Bloqueado · mantén G2", "Locked · hold G2"));
    return;
  }

  switch (ev.tipo) {
    case Evento::Giro:
      if ((ui.vista == Vista::Dispositivos && rep.estado().nDispositivos > FILAS_DISPOSITIVOS) ||
          (ui.vista == Vista::Listas && rep.estado().nListas > 4)) {
        // En listas largas, girar desde la orilla desplaza la lista (3 pasos = 1 fila)
        pasosLista += ev.pasos;
        int maxDesp = ui.vista == Vista::Listas ? rep.estado().nListas - 4
                                                : rep.estado().nDispositivos - FILAS_DISPOSITIVOS;
        while (pasosLista >= 3) { pasosLista -= 3; if (ui.desplazamiento < maxDesp) ui.desplazamiento++; }
        while (pasosLista <= -3) { pasosLista += 3; if (ui.desplazamiento > 0) ui.desplazamiento--; }
        break;
      }
      rep.cambiarVolumen(ev.pasos);
      ui.volumenHasta = ahora + 1200;
      break;
    case Evento::Toque:
      if (ui.vista == Vista::Reproduciendo) playPausa();
      else if (ui.vista == Vista::Cola) {
        int f = pantalla.filaEn(ui.vista, ev.y, rep.estado().nCola);
        if (f >= 0) {
          String t = rep.estado().cola[f].titulo;
          rep.reproducirDeCola(f);
          ui.vista = Vista::Reproduciendo;
          avisar(t);
          vibrar();
        }
      } else if (ui.vista == Vista::Listas) {
        int chip = pantalla.chipListaEn(ev.x, ev.y);
        // El aviso se calcula con el valor NUEVO (el estado en pantalla se actualiza en la siguiente vuelta)
        bool bloqueado = rep.estado().modoBloqueado;  // con Sonos el propio reproductor avisa
        if (chip == 0) {
          bool nuevo = !rep.estado().aleatorio;
          rep.alternarAleatorio();
          if (!bloqueado) avisar(nuevo ? TX("Aleatorio activado", "Shuffle on") : TX("Aleatorio desactivado", "Shuffle off"));
          vibrar();
        } else if (chip == 1) {
          uint8_t nuevo = (rep.estado().repetir + 1) % 3;
          rep.alternarRepetir();
          const char* t[] = {TX("Repetir desactivado", "Repeat off"), TX("Repetir la lista", "Repeat playlist"),
                             TX("Repetir la canción", "Repeat song")};
          if (!bloqueado) avisar(t[nuevo]);
          vibrar();
        } else {
          int i = pantalla.elementoListaEn(ev.y, rep.estado(), ui.desplazamiento);
          if (i >= 0) {
            avisar("▶ " + rep.estado().listas[i].nombre, 1800);
            rep.reproducirLista(i);
            volverAReproduciendo = ahora + 2000;
            vibrar();
          }
        }
      } else {
        int f = pantalla.filaEn(ui.vista, ev.y, rep.estado().nDispositivos, ui.desplazamiento);
        if (f >= 0) {
          rep.elegirDispositivo(f);
          avisar(TX("Pasando a ", "Switching to ") + rep.estado().dispositivos[f].nombre);
          vibrar();
        }
      }
      break;
    case Evento::Mantener: if (ui.vista == Vista::Reproduciendo) meGusta(); break;
    case Evento::DeslizaIzq: siguiente(); break;
    case Evento::DeslizaDer: anterior(); break;
    case Evento::DeslizaArriba: cambiarVista(1); break;
    case Evento::DeslizaAbajo: cambiarVista(-1); break;
    case Evento::G1Clic: playPausa(); break;
    case Evento::G1Doble: meGusta(); break;
    case Evento::G1Mantener: cambiarVista(1); break;
    case Evento::G2Clic: siguiente(); break;
    case Evento::G2Doble: anterior(); break;
    case Evento::G2Mantener:
      ui.bloqueado = !ui.bloqueado;
      avisar(ui.bloqueado ? TX("Táctil bloqueado", "Touch locked") : TX("Táctil desbloqueado", "Touch unlocked"));
      vibrar(80);
      break;
    default: break;
  }
  sucio = true;
}

void setup() {
  // El chip de energía necesita tiempo tras encender antes de alimentar la pantalla.
  // Sin esta espera M5GFX avisa "power_on stopped after board confirmation" y la pantalla queda negra.
  Serial.setRxBufferSize(4096);  // el token de Spotify llega en una línea de ~300 caracteres
  Serial.begin(115200);
  // Si el USB está conectado pero nadie lee el puerto, cada mensaje esperaba hasta ~2 s (HWCDC.cpp:
  // 100 ms x 20 reintentos) y trababa el reloj. Con 0 los mensajes se descartan sin esperar.
  Serial.setTxTimeoutMs(0);
  delay(1500);
  auto cfg = M5.config();
  M5.begin(cfg);
  M5.Display.setBrightness(BRILLO);
  if (!pantalla.iniciar()) Serial.println("ERROR: no hay memoria para el lienzo");
  ajustes.cargar();
  M5.Display.setBrightness(ajustes.valorBrillo());
  pantalla.fijarColorPrincipal(ajustes.colorPrincipal());
  ultimaActividad = millis();
  if (ajustes.configurado() && !ajustes.pedirConfiguracion) {
    modo = Modo::Normal;
    imagenes.iniciar();
    repPtr = &spotify;
    rep.iniciar();
    Serial.printf("Modo Spotify (%u redes guardadas)\n", ajustes.nRedes);
  } else {
    modo = Modo::Config;
    config.iniciar();
    Serial.println("Modo configuración: escanea el QR del reloj con tu celular");
  }
  Serial.printf("Pantalla %dx%d, rotacion %d\n", M5.Display.width(), M5.Display.height(), M5.Display.getRotation());
}

void loop() {
  M5.update();
  uint32_t ahora = millis();
  if (medVueltaAnt) medVueltaMax = max(medVueltaMax, ahora - medVueltaAnt);
  medVueltaAnt = ahora;
  if (ahora - medDesde >= 2000) {
    if (medCuadros)
      Serial.printf("rendimiento: modo=%d recorrido=%d cuadros=%lu dibujo_prom=%lums dibujo_max=%lums vuelta_max=%lums "
                    "bateria=%d%% %dmV cargando=%d\n",
                    (int)modo, modo == Modo::Demo && pasoTutorial < PASOS_TUTORIAL, medCuadros,
                    medDibujoTotal / medCuadros, medDibujoMax, medVueltaMax, ui.bateria, medBateriaMv, ui.cargando);
    medCuadros = medDibujoTotal = medDibujoMax = medVueltaMax = 0;
    medDesde = ahora;
  }

  if (ajustes.atenderSerie()) {  // configuración por USB terminada
    delay(200);
    ESP.restart();
  }

  ColaEventos cola;
  entrada.actualizar(cola);

  // Atenuación: cualquier toque o botón cuenta como actividad; si estaba atenuada, solo la despierta
  bool tocando = entrada.dedoEnPantalla() || BOTON_G1.isPressed() || BOTON_G2.isPressed();
  if (tocando || cola.n) {
    if (atenuada) {
      atenuada = false;
      despertando = true;
      M5.Display.setBrightness(ajustes.valorBrillo());
      sucio = true;
    }
    ultimaActividad = ahora;
  }
  if (despertando) {
    cola.n = 0;  // los gestos de esta interacción no hacen nada
    if (!tocando) despertando = false;
  }
  if (!atenuada && ajustes.atenuar && (modo == Modo::Normal || modo == Modo::Demo) &&
      ahora - ultimaActividad > ajustes.msAtenuar()) {
    atenuada = true;
    M5.Display.setBrightness(BRILLO_ATENUADO);
  }

  for (uint8_t i = 0; i < cola.n; i++) manejar(cola.items[i]);

  // G1 + G2 tres segundos: entrar a la configuración (o salir, si el reloj ya estaba configurado)
  uint32_t msCombo = entrada.msCombo();
  if (msCombo >= 3000) {
    bool entrar = (modo != Modo::Config && modo != Modo::Ajustes) || !ajustes.configurado();  // en Ajustes, sale
    ajustes.marcarConfiguracion(entrar);
    vibrar(120);
    delay(150);
    ESP.restart();
  }

  if (modo == Modo::Config || modo == Modo::Demo) {
    config.actualizar();
    // Si desde el celular avanzan la configuración, el reloj vuelve a mostrarla
    if (modo == Modo::Demo && config.estado().paso != PasoConfig::RedReloj) modo = Modo::Config;
    if (config.estado().paso == PasoConfig::Listo) {
      if (!listoDesde) listoDesde = ahora;
      if (ahora - listoDesde > 2500) ESP.restart();  // arrancar ya conectado a Spotify
    }
  }
  if (modo == Modo::Normal || modo == Modo::Demo) {
    rep.actualizar(ahora);
    if (ui.vista == Vista::Dispositivos && ahora - ultimaListaDispositivos > 8000) {  // mantener la lista al día
      rep.pedirDispositivos();
      ultimaListaDispositivos = ahora;
    }
    if (ui.vista == Vista::Listas && ahora - ultimasListas > 30000) {
      rep.pedirListas();
      ultimasListas = ahora;
    }
    if (volverAReproduciendo && ahora >= volverAReproduciendo) {
      volverAReproduciendo = 0;
      ui.vista = Vista::Reproduciendo;
      sucio = true;
    }
    String aviso = rep.tomarAviso();
    if (aviso.length()) avisar(aviso, 1800);
  }

  // Batería: cada 10 s (para la pantalla y para entender los reinicios por bajo voltaje)
  if (!ultimaBateria || ahora - ultimaBateria > 10000) {
    ultimaBateria = ahora;
    int nivel = M5.Power.getBatteryLevel();
    medBateriaMv = M5.Power.getBatteryVoltage();
    bool carga = M5.Power.isCharging();
    int8_t b = (nivel >= 0 && nivel <= 100) ? nivel : -1;
    if (b != ui.bateria || carga != ui.cargando) sucio = true;
    ui.bateria = b;
    ui.cargando = carga;
  }

  if (vibraHasta && ahora >= vibraHasta) {
    M5.Power.setVibration(0);
    vibraHasta = 0;
  }

  // Redibujar al haber cambios, mientras hay animaciones o el dedo está encima, y 4 veces por segundo
  bool animando = ahora < ui.volumenHasta + 50 || ahora < ui.avisoHasta + 50 || entrada.dedoEnPantalla() ||
                  msCombo > 0 || modo == Modo::Config;
  bool toca = sucio || (animando && ahora - ultimoDibujo >= 33) || ahora - ultimoDibujo >= 250;
  if (atenuada && !sucio && ahora - ultimoDibujo < 1000) toca = false;  // atenuada: 1 cuadro por segundo
  if (toca) {
    if (modo == Modo::Ajustes) {
      pantalla.dibujarAjustes(ajustes);
    } else if (modo == Modo::Config) {
      pantalla.dibujarConfig(config.estado(), ahora);
    } else if (modo == Modo::Demo && finTutorial && ahora >= tutorialPausaHasta) {
      pantalla.dibujarFinTutorial();
    } else if (modo == Modo::Demo && pasoTutorial < PASOS_TUTORIAL && ahora >= tutorialPausaHasta) {
      const PasoTutorial& p = TUTORIAL[pasoTutorial];
      int boton = pasoTutorial == 5 ? 1 : pasoTutorial == 6 ? 2 : 0;  // pasos de G1 y G2: marcar el botón
      bool es = ajustes.idioma == Ajustes::IDIOMA_ES;
      pantalla.dibujarTutorial(pasoTutorial + 1, PASOS_TUTORIAL, es ? p.titulo : p.tituloEn, es ? p.texto : p.textoEn,
                               TX("Inténtalo para seguir", "Try it to continue"), p.orilla, boton);
      if (ahora < ui.avisoHasta) pantalla.superponerAviso(ui.aviso);
    } else {
      pantalla.dibujar(rep, ui, ahora);
    }
    if (msCombo > 0) pantalla.superponerReconfig(msCombo / 3000.0f);
    pantalla.enviar();
    uint32_t tDibujo = millis() - ahora;
    medCuadros++;
    medDibujoTotal += tDibujo;
    medDibujoMax = max(medDibujoMax, tDibujo);
    ultimoDibujo = ahora;
    sucio = false;
  }
  delay(5);
}
