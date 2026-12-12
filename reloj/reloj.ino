// Tablero Spotify para M5Stack StopWatch — versión 1: interfaz con datos de prueba (sin red).
#include <M5Unified.h>

#include "src/config.h"
#include "src/entrada.h"
#include "src/modelo.h"
#include "src/pantalla.h"

Pantalla pantalla;
Entrada entrada;
ReproductorDemo demo;
Reproductor& rep = demo;
EstadoUI ui;

uint32_t vibraHasta = 0;
uint32_t ultimoDibujo = 0;
bool sucio = true;

void vibrar(uint16_t ms = VIBRA_MS) {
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
  vibrar(20);
}

void playPausa() {
  rep.playPausa();
  avisar(rep.estado().reproduciendo ? "Play" : "Pausa");
  vibrar();
}
void siguiente() { rep.siguiente(); avisar("Siguiente"); vibrar(); }
void anterior() { rep.anterior(); avisar("Anterior"); vibrar(); }
void meGusta() {
  rep.alternarMeGusta();
  avisar(rep.estado().meGusta ? "Guardada en Me gusta" : "Quitada de Me gusta");
  vibrar(60);
}

void manejar(const EventoEntrada& ev) {
  uint32_t ahora = millis();
  Serial.printf("evento %d x=%d y=%d pasos=%d\n", (int)ev.tipo, ev.x, ev.y, ev.pasos);

  // Con el táctil bloqueado solo responden los botones
  bool esTactil = ev.tipo <= Evento::Giro;
  if (ui.bloqueado && esTactil) {
    if (ev.tipo == Evento::Toque) avisar("Bloqueado · mantén G2");
    return;
  }

  switch (ev.tipo) {
    case Evento::Giro:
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
      } else {
        int f = pantalla.filaEn(ui.vista, ev.y, rep.estado().nDispositivos);
        if (f >= 0) {
          rep.elegirDispositivo(f);
          avisar("Pasando a " + rep.estado().dispositivos[f].nombre);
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
      avisar(ui.bloqueado ? "Táctil bloqueado" : "Táctil desbloqueado");
      vibrar(80);
      break;
    default: break;
  }
  sucio = true;
}

void setup() {
  // El chip de energía necesita tiempo tras encender antes de alimentar la pantalla.
  // Sin esta espera M5GFX avisa "power_on stopped after board confirmation" y la pantalla queda negra.
  Serial.begin(115200);
  delay(1500);
  auto cfg = M5.config();
  M5.begin(cfg);
  M5.Display.setBrightness(BRILLO);
  if (!pantalla.iniciar()) Serial.println("ERROR: no hay memoria para el lienzo");
  rep.iniciar();
  Serial.printf("Pantalla %dx%d, rotacion %d\n", M5.Display.width(), M5.Display.height(), M5.Display.getRotation());
}

void loop() {
  M5.update();
  uint32_t ahora = millis();

  ColaEventos cola;
  entrada.actualizar(cola);
  for (uint8_t i = 0; i < cola.n; i++) manejar(cola.items[i]);

  rep.actualizar(ahora);

  if (vibraHasta && ahora >= vibraHasta) {
    M5.Power.setVibration(0);
    vibraHasta = 0;
  }

  // Redibujar al haber cambios, mientras hay capas temporales o el dedo está encima, y 4 veces por segundo para el progreso
  bool animando = ahora < ui.volumenHasta + 50 || ahora < ui.avisoHasta + 50 || entrada.dedoEnPantalla();
  if (sucio || (animando && ahora - ultimoDibujo >= 33) || ahora - ultimoDibujo >= 250) {
    pantalla.dibujar(rep.estado(), ui, ahora);
    ultimoDibujo = ahora;
    sucio = false;
  }
  delay(5);
}
