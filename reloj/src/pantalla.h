// Dibuja las vistas en un lienzo en PSRAM y lo manda a la pantalla.
#pragma once
#include <M5Unified.h>

#include "ajustes.h"
#include "configuracion.h"
#include "modelo.h"

enum class Vista : uint8_t { Reproduciendo = 0, Cola = 1, Listas = 2, Dispositivos = 3 };
constexpr uint8_t NUM_VISTAS = 4;

struct EstadoUI {
  Vista vista = Vista::Reproduciendo;
  bool bloqueado = false;
  uint32_t volumenHasta = 0;  // millis hasta los que se muestra el volumen
  String aviso;
  uint32_t avisoHasta = 0;
  uint8_t desplazamiento = 0;  // primera fila visible en "Sonando en"
  int8_t bateria = -1;         // % de batería (-1 = desconocido)
  bool cargando = false;
};

constexpr uint8_t FILAS_DISPOSITIVOS = 5;  // filas visibles a la vez

class Pantalla {
 public:
  bool iniciar();
  // Cada cuadro: dibujar (o dibujarConfig), superposiciones opcionales y luego enviar()
  void dibujar(Reproductor& r, const EstadoUI& ui, uint32_t ahora);
  void dibujarConfig(const EstadoConfig& c, uint32_t ahora);
  // Pantalla del recorrido del demo, sola sobre fondo negro (sin el tablero detrás: oscurecerlo píxel por
  // píxel triplicaba el tiempo de cada cuadro y el táctil dejaba de detectar deslizamientos)
  // boton: 0 ninguno, 1 marca G1 en la orilla, 2 marca G2
  void dibujarTutorial(int paso, int total, const char* titulo, const char* texto, const char* pista,
                       bool resaltarOrilla, int boton = 0);
  void dibujarFinTutorial();
  // Fin del recorrido: 0 = seguir en el demo, 1 = salir, -1 = nada
  // Zonas de toque más grandes hacia abajo: en la parte baja de la pantalla los toques caen 25-40 px
  // por debajo del botón dibujado (medido en el registro: "Salir", dibujado en y=382, recibió toques en y=408-452)
  int botonFinTutorial(int16_t x, int16_t y) const {
    if (abs(x - 234) > 140) return -1;
    if (y >= 290 && y < 356) return 0;
    if (y >= 356 && y <= 466) return 1;
    return -1;
  }
  void superponerReconfig(float fraccion);
  void superponerAviso(const String& txt) { avisoAbajo(txt); }
  void enviar();
  bool tocaBotonDemo(int16_t x, int16_t y) const { return abs(x - 234) < 100 && y >= 358 && y <= 466; }
  // Pantalla de opciones: 0 = ajustes, 1 = solo WiFi, 2 = configurar todo, 3 = regresar, -1 = ninguna
  int botonOpcion(int16_t x, int16_t y) const {
    if (abs(x - 234) > 155) return -1;
    for (int i = 0; i < 4; i++)
      if (abs(y - (172 + i * 62)) < 29) return i;
    return -1;
  }
  // Pantalla de ajustes: 0-5 = fila (atenuar, tiempo, brillo, vibración, color, idioma), 6 = Listo, -1 = nada
  int botonAjustes(int16_t x, int16_t y) const {
    if (abs(y - 392) < 26 && abs(x - 234) < 90) return 6;
    if (abs(x - 234) > 170) return -1;
    for (int i = 0; i < 6; i++)
      if (abs(y - (132 + i * 42)) < 21) return i;
    return -1;
  }
  void dibujarAjustes(const Ajustes& a);
  void fijarColorPrincipal(uint32_t color);
  // Fila tocada en las vistas de lista (-1 si ninguna)
  int filaEn(Vista v, int16_t y, uint8_t nFilas, uint8_t desplazamiento = 0) const;
  // Mis playlists: elemento tocado (-1 si ninguno) y botones de arriba (0 aleatorio, 1 repetir, -1 ninguno)
  int elementoListaEn(int16_t y, const EstadoReproduccion& e, uint8_t desplazamiento) const;
  int chipListaEn(int16_t x, int16_t y) const;

 private:
  void anillo(float fraccion, uint32_t color);
  void puntosVista(Vista v);
  void vistaReproduciendo(const EstadoReproduccion& e, M5Canvas* img);
  void vistaMensaje(const String& msg);
  void vistaCola(const EstadoReproduccion& e, Reproductor& r);
  void vistaDispositivos(const EstadoReproduccion& e, uint8_t desplazamiento);
  void vistaListas(const EstadoReproduccion& e, uint8_t desplazamiento, Reproductor& r);
  void capaVolumen(const EstadoReproduccion& e);
  void avisoAbajo(const String& txt);
  void candado(int x);
  void arcoOrilla(float grados, float medioAncho, uint32_t color);
  void iconoAleatorio(int x, int y, uint32_t color);
  void iconoRepetir(int x, int y, uint32_t color, bool una);
  void bateria(int nivel, bool cargando);
  void portada(const Pista& p, M5Canvas* img, int x, int y, int lado, bool pausada);
  void corazon(int x, int y, int r, uint32_t color);
  String recortar(const String& s, int anchoMax);
  void textoCentrado(const String& s, int y, int anchoMax);
  void qr(const String& texto, int lado, int y);

  M5Canvas lienzo_{&M5.Display};

 public:
  // Manda por USB el último cuadro dibujado, renglón por renglón en base64 (herramientas/captura.py)
  void enviarCaptura();

 private:
};
