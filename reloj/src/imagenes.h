// Caché de imágenes (portadas y miniaturas) con descarga en una tarea propia.
// - Las órdenes a Spotify nunca esperan a que termine una descarga.
// - Guarda las últimas imágenes en PSRAM: volver a una canción reciente es instantáneo.
// - Permite pedir por adelantado la portada de la siguiente canción.
#pragma once
#include <M5Unified.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

class CacheImagenes {
 public:
  void iniciar();
  // Encola una descarga (si no está ya en caché). anchoOriginal: ancho de la imagen en Spotify.
  void pedir(const String& url, int anchoOriginal, int lado, int radio);
  // Devuelve la imagen si ya está lista (nullptr si no). Llamar desde la interfaz.
  M5Canvas* buscar(const String& url, int lado);

 private:
  static void tarea(void* yo);
  void bucle();
  M5Canvas* bajar(const char* url, int anchoOriginal, int lado, int radio);
  bool enCache(const String& url, int lado);

  struct Pedido {
    char url[240];  // las portadas del Sonos traen URLs largas
    int16_t ancho, lado, radio;
  };
  struct Entrada {
    String url;
    int16_t lado = 0;
    M5Canvas* img = nullptr;
    uint32_t usado = 0;  // última vez que la interfaz la pidió (para no borrar una en uso)
  };
  static constexpr int N = 32;  // portadas (~80 KB) + miniaturas de cola y playlists (~5 KB), < 1 MB de PSRAM
  Entrada cache_[N];
  SemaphoreHandle_t mtx_ = nullptr;
  QueueHandle_t cola_ = nullptr;
};

extern CacheImagenes imagenes;
