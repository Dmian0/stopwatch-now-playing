// Ajustes del hardware. Revisar en el reloj real.
#pragma once
#include <M5Unified.h>

// M5Unified: BtnA = GPIO2, BtnB = GPIO1. Suponemos que la serigrafía "G1"/"G2"
// se refiere al número de GPIO. POR CONFIRMAR en el reloj; si están al revés, intercambiar.
#define BOTON_G1 M5.BtnB
#define BOTON_G2 M5.BtnA

// Vibración (0-255) y duración de un pulso corto. POR AJUSTAR al gusto.
constexpr uint8_t VIBRA_NIVEL = 180;
constexpr uint16_t VIBRA_MS = 35;

// Brillo de la pantalla (0-255).
constexpr uint8_t BRILLO = 160;
