// Diagnóstico de pantalla: 3 pruebas de 4 s, cada una con su color.
#include <M5Unified.h>
M5Canvas lienzo(&M5.Display);

void paso(const char* n) { Serial.printf("\n=== %s  heap interno=%u dma=%u psram=%u\n", n,
  heap_caps_get_free_size(MALLOC_CAP_INTERNAL), heap_caps_get_free_size(MALLOC_CAP_DMA), ESP.getFreePsram()); }

void setup() {
  Serial.begin(115200);
  delay(1500);
  paso("antes de M5.begin");
  auto cfg = M5.config();
  M5.begin(cfg);
  paso("despues de M5.begin");
  Serial.printf("board=%d ancho=%d alto=%d psramTotal=%u\n", (int)M5.getBoard(), M5.Display.width(), M5.Display.height(), ESP.getPsramSize());
  M5.Display.setBrightness(160);
}

void loop() {
  // Prueba 1: dibujo directo ROJO con texto "1"
  paso("prueba 1: directo rojo");
  M5.Display.startWrite();
  M5.Display.fillScreen(TFT_RED);
  M5.Display.setTextColor(TFT_WHITE); M5.Display.setTextSize(8); M5.Display.setTextDatum(middle_center);
  M5.Display.drawString("1", 234, 234);
  M5.Display.endWrite();
  M5.Display.display();
  delay(4000);

  // Prueba 2: lienzo 468 en PSRAM, VERDE con "2"
  paso("prueba 2: lienzo psram verde");
  lienzo.setPsram(true); lienzo.setColorDepth(16);
  void* p = lienzo.createSprite(468, 468);
  Serial.printf("createSprite psram -> %p\n", p);
  if (p) {
    lienzo.fillScreen(TFT_DARKGREEN); lienzo.setTextColor(TFT_WHITE); lienzo.setTextSize(8); lienzo.setTextDatum(middle_center);
    lienzo.drawString("2", 234, 234);
    M5.Display.waitDisplay(); M5.Display.startWrite(); lienzo.pushSprite(0, 0); M5.Display.endWrite(); M5.Display.display();
  }
  delay(4000);

  // Prueba 3: mismo lienzo pero empujado SIN startWrite/endWrite (como nuestro programa), AZUL con "3"
  paso("prueba 3: lienzo sin startWrite azul");
  if (p) {
    lienzo.fillScreen(TFT_BLUE); lienzo.drawString("3", 234, 234);
    M5.Display.waitDisplay(); lienzo.pushSprite(0, 0); M5.Display.display();
  }
  lienzo.deleteSprite();
  delay(4000);
}
