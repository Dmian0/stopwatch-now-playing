# Instalar StopWatch Now Playing con tu agente de IA

¿No quieres hacerlo a mano? Copia el prompt de abajo y pégalo en tu agente de IA con acceso a tu computadora (por ejemplo, Claude Code). El agente instala todo, compila y sube el firmware a tu reloj, y te guía en los pasos que solo tú puedes hacer: entrar a tu cuenta de Spotify, poner el reloj en modo descarga y escanear los códigos QR.

**Lo que necesitas antes de empezar:**
- Un **M5Stack StopWatch** (SKU C152) y un cable USB-C **de datos**.
- Una computadora (macOS, Linux o Windows).
- Una cuenta de **Spotify Premium**.

**Tiempo aproximado:** 20 a 30 minutos.

---

## El prompt

Copia todo el bloque y pégalo en tu agente:

````text
Quiero instalar el proyecto "StopWatch Now Playing" en mi reloj M5Stack StopWatch (SKU C152).
Repositorio: https://github.com/Dmian0/stopwatch-now-playing

Guíame paso a paso y haz tú todo lo que se pueda hacer desde la computadora.
Reglas:
- Detente y pregúntame en cada paso que solo yo puedo hacer (están marcados abajo como [TÚ]).
- Antes de subir algo al reloj, pídeme permiso.
- Nunca me pidas ni escribas en pantalla contraseñas, tokens ni mi Client ID completo, y no los
  guardes en archivos del proyecto ni en git.
- Si algo falla, pregúntame qué estaba haciendo y qué vi antes de proponer arreglos.
- Lee el README del repositorio: tiene los detalles y las notas del hardware.

Pasos:
1. Revisa mi sistema y clona el repositorio.
2. Instala arduino-cli (en macOS: `brew install arduino-cli`; en otros sistemas, la guía oficial
   https://arduino.github.io/arduino-cli/latest/installation/).
   Agrega las placas de M5Stack y las librerías:
     arduino-cli config init
     arduino-cli config add board_manager.additional_urls https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json
     arduino-cli core update-index
     arduino-cli core install m5stack:esp32
     arduino-cli lib install M5Unified M5GFX ArduinoJson
   Probado con: core m5stack:esp32 3.3.10, M5Unified 0.3.1, M5GFX 0.3.1, ArduinoJson 7.4.3.
3. [TÚ] Conectar el reloj por USB y ponerlo en MODO DESCARGA: mantener el botón de encendido
   unos 2 segundos hasta que el LED verde PARPADEE (LED fijo = encendido normal).
4. (Recomendado) Respalda el firmware de fábrica como indica el README, sección
   "Respalda el firmware de fábrica", en la carpeta respaldo_fabrica/ (no se sube a git).
5. Compila y sube el firmware: `herramientas/subir.sh` (macOS/Linux) o los comandos
   arduino-cli equivalentes con la placa m5stack:esp32:m5stack_stopwatch.
6. [TÚ] Dar un clic al botón de encendido para que arranque. Debe aparecer "Configura tu reloj"
   con un código QR.
7. [TÚ] Crear tu app de Spotify (el agente te explica cada pantalla):
   - Entra a https://developer.spotify.com/dashboard con tu cuenta y acepta los términos.
   - "Create app": nombre y descripción a tu gusto.
   - En "Redirect URIs" agrega exactamente:
       https://dmian0.github.io/stopwatch-now-playing/callback.html
   - Guarda y copia el "Client ID" (32 letras y números). El "Client Secret" NO se usa.
8. [TÚ] Configurar el reloj desde el celular:
   - Escanea el QR del reloj con la cámara: el celular se une a la red "StopWatch-XXXX" y se abre
     la página de configuración.
   - Elige tu red WiFi (solo 2.4 GHz), escribe la contraseña y pega tu Client ID.
   - El reloj se conecta y muestra un segundo QR. Con el celular de vuelta en tu red de casa,
     escanéalo y toca "Iniciar sesión con Spotify".
   - Al aceptar, el celular y el reloj muestran "¡Listo!".
9. Verifica conmigo que funciona: pon música en Spotify y revisa que el reloj muestre la canción.

Si algo sale mal, revisa la sección "Problemas comunes" de docs/INSTALAR_CON_IA.md.
````

---

## Pasos que solo tú puedes hacer

| Paso | Qué haces |
|---|---|
| Modo descarga | Con el USB conectado, mantén el botón de encendido ~2 s hasta que el LED verde **parpadee** |
| Arrancar el reloj | Después de cada subida, un clic al botón de encendido |
| Crear la app de Spotify | En developer.spotify.com, con tu cuenta (ver abajo) |
| Configurar | Escanear los dos QR del reloj con tu celular |

### Crear tu app de Spotify (ejemplo con datos inventados)

1. Entra a <https://developer.spotify.com/dashboard> y toca **Create app**.
2. **App name:** `Mi reloj` · **App description:** `Tablero para mi StopWatch`.
3. **Redirect URIs:** pega `https://dmian0.github.io/stopwatch-now-playing/callback.html`, toca **Add** y luego **Save**.
4. Abre la app y copia el **Client ID**. Se ve así (este es inventado): `a1b2c3d4e5f6a7b8c9d0e1f2a3b4c5d6`.

Cada persona crea **su propia app**. Las apps nuevas entran en el tier **Personal** de Spotify (uso personal, no comercial): como máximo 5 usuarios, y el dueño necesita Premium.

**¿Por qué esa dirección de GitHub?** Spotify solo regresa a páginas seguras (HTTPS) después de iniciar sesión. Esa página es la misma para todos: recibe la respuesta de Spotify en tu navegador y te regresa a tu reloj dentro de tu red. No guarda nada.

---

## Problemas comunes

| Lo que ves | Qué hacer |
|---|---|
| Pantalla negra después de subir | Un clic al botón de encendido: el reinicio automático deja el reloj en modo descarga |
| Spotify dice `Invalid redirect URI` | Falta agregar la dirección de GitHub en *Redirect URIs* de tu app (paso 3 de arriba) |
| El reloj no encuentra tu red | Solo funciona con 2.4 GHz. En el hotspot del iPhone activa «Maximizar compatibilidad» |
| "No se pudo conectar" en el reloj | Contraseña incorrecta o red de 5 GHz; vuelve a la página del reloj en tu celular |
| El segundo QR no abre la página | Tu celular debe estar en la misma red WiFi que el reloj |
| Quiero cambiar de WiFi o de cuenta | Mantén **G1 + G2** tres segundos: el reloj vuelve a la configuración |
| Bocina Sonos | Spotify no deja controlarla por su API; el reloj la controla directo en tu red. Para mandar la música al Sonos, hazlo desde la app de Spotify |
