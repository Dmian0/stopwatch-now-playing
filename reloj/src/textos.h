// Idioma de la interfaz: inglés por defecto, español opcional (Ajustes → Language).
// Uso: TX("texto en español", "text in English"). Cambiar el idioma reinicia el reloj (al tocar "Listo").
#pragma once
#include "ajustes.h"

#define TX(es, en) (ajustes.idioma == Ajustes::IDIOMA_ES ? (es) : (en))
