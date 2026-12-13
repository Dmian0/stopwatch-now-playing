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

// Página puente para el inicio de sesión desde el celular (GitHub Pages del repositorio).
// Spotify solo regresa a páginas HTTPS; esta página reenvía al reloj en tu red local.
// Si haces un fork y publicas tu propia página, cambia esta dirección.
#define REDIRECT_URI_PUENTE "https://dmian0.github.io/stopwatch-now-playing/callback.html"
