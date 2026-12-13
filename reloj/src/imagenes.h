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
  // Bytes originales (JPEG) de las últimas descargas: la misma portada se usa chica (cola) y grande
  // (tablero); así se decodifica en el otro tamaño sin volver a descargarla. Solo los usa la tarea de imágenes.
  struct Bytes {
    String url;
    uint8_t* datos = nullptr;
    size_t largo = 0;
    uint32_t usado = 0;
  };
  static constexpr int NB = 6;  // hasta ~1 MB de PSRAM (las del Sonos pesan 60-160 KB)
  Bytes bytes_[NB];
  bool bytesGuardados(const char* url, uint8_t*& datos, size_t& largo);
  void guardarBytes(const char* url, uint8_t* datos, size_t largo);  // se queda con el búfer
  // Pedidos en camino (para no pedir dos veces la misma imagen mientras llega)
  static constexpr int NP = 32;
  String pendUrl_[NP];
  int16_t pendLado_[NP];
  uint8_t nPend_ = 0;
  SemaphoreHandle_t mtx_ = nullptr;
  QueueHandle_t cola_ = nullptr;
};

extern CacheImagenes imagenes;
