#!/usr/bin/env python3
"""Configura el reloj por USB: redes WiFi + inicio de sesión en Spotify.

Uso:
    python3 herramientas/configurar.py                 # todo: WiFi + Spotify
    python3 herramientas/configurar.py --solo-wifi     # solo cambiar las redes
    python3 herramientas/configurar.py --solo-spotify  # solo volver a iniciar sesión

Antes: el reloj encendido, con el firmware del proyecto y conectado por USB.

Qué hace:
  1. Pregunta tus redes WiFi (2.4 GHz) y las guarda en la memoria del reloj.
  2. Abre el navegador para que inicies sesión en Spotify (Authorization Code con PKCE,
     sin Client Secret) y guarda en el reloj el token de renovación.
Nada de esto se guarda en archivos del proyecto ni se imprime en pantalla.
Solo usa la biblioteca estándar de Python 3.
"""
import argparse
import base64
import getpass
import glob
import hashlib
import http.server
import json
import os
import secrets
import select
import sys
import termios
import threading
import time
import urllib.parse
import urllib.request
import webbrowser

PUERTO_LOCAL = 8888
REDIRECT_URI = f"http://127.0.0.1:{PUERTO_LOCAL}/callback"
ALCANCES = " ".join([
    "user-read-playback-state",
    "user-modify-playback-state",
    "user-read-currently-playing",
    "user-library-read",
    "user-library-modify",
    "playlist-read-private",
    "playlist-read-collaborative",
    "user-read-recently-played",
])


# ------------------------------------------------------------------ puerto serie

class Reloj:
    def __init__(self, ruta):
        self.fd = os.open(ruta, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        attrs = termios.tcgetattr(self.fd)
        attrs[0] = 0                                  # iflag
        attrs[1] = 0                                  # oflag
        attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        attrs[3] = 0                                  # lflag (sin eco, sin modo canónico)
        attrs[4] = attrs[5] = termios.B115200
        termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
        self.buf = b""

    def cerrar(self):
        os.close(self.fd)

    def _linea(self, limite):
        while time.time() < limite:
            if b"\n" in self.buf:
                linea, self.buf = self.buf.split(b"\n", 1)
                return linea.decode(errors="replace").strip()
            r, _, _ = select.select([self.fd], [], [], 0.1)
            if r:
                try:
                    self.buf += os.read(self.fd, 4096)
                except BlockingIOError:
                    pass
        return None

    def orden(self, texto, espera=3.0):
        """Manda 'CFG <texto>' y devuelve la respuesta OK/ERR (ignora los demás mensajes del reloj)."""
        self.buf = b""
        datos = f"\nCFG {texto}\n".encode()  # el \n inicial descarta restos de una línea anterior
        # En pedazos pequeños: el puerto USB del reloj tiene poco espacio de recepción
        for i in range(0, len(datos), 64):
            os.write(self.fd, datos[i:i + 64])
            time.sleep(0.03)
        limite = time.time() + espera
        while True:
            linea = self._linea(limite)
            if linea is None:
                return None
            if linea.startswith("OK") or linea.startswith("ERR"):
                return linea


def buscar_reloj():
    puertos = sorted(glob.glob("/dev/cu.usbmodem*")) + sorted(glob.glob("/dev/ttyACM*"))
    if not puertos:
        sys.exit("No encuentro el reloj por USB. ¿Está conectado y encendido (LED verde fijo)?")
    for p in puertos:
        try:
            r = Reloj(p)
        except OSError:
            continue
        for _ in range(3):
            if r.orden("PING", 2.0) == "OK PONG":
                return r
        r.cerrar()
    sys.exit("El reloj no responde. Revisa que tenga el firmware del proyecto y que esté encendido "
             "(no en modo descarga).")


def hexa(texto):
    return texto.encode("utf-8").hex()


# ------------------------------------------------------------------ WiFi

def pedir_redes():
    print("\nRedes WiFi (solo 2.4 GHz). En el hotspot del iPhone activa «Maximizar compatibilidad».")
    print("Escribe el nombre de cada red; deja el nombre vacío para terminar (máximo 5).")
    redes = []
    while len(redes) < 5:
        nombre = input(f"  Red {len(redes) + 1} — nombre: ").strip()
        if not nombre:
            break
        clave = getpass.getpass("           contraseña (no se muestra): ")
        redes.append((nombre, clave))
    return redes


def guardar_redes(reloj, redes):
    if reloj.orden("WIFI_BORRAR") != "OK":
        sys.exit("El reloj no aceptó borrar las redes.")
    for nombre, clave in redes:
        if reloj.orden(f"WIFI_AGREGAR {hexa(nombre)} {hexa(clave)}") != "OK":
            sys.exit(f"El reloj no aceptó la red «{nombre}».")
    print(f"  ✓ {len(redes)} red(es) guardada(s) en el reloj")


# ------------------------------------------------------------------ Spotify (PKCE)

def iniciar_sesion(client_id):
    verificador = secrets.token_urlsafe(64)[:100]
    reto = base64.urlsafe_b64encode(hashlib.sha256(verificador.encode()).digest()).rstrip(b"=").decode()
    estado = secrets.token_urlsafe(16)
    resultado = {}

    class Manejador(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            url = urllib.parse.urlparse(self.path)
            if url.path != "/callback":
                self.send_response(404)
                self.end_headers()
                return
            q = urllib.parse.parse_qs(url.query)
            if q.get("state", [""])[0] != estado:
                resultado["error"] = "state no coincide"
            elif "error" in q:
                resultado["error"] = q["error"][0]
            else:
                resultado["code"] = q.get("code", [""])[0]
            ok = "code" in resultado
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.end_headers()
            msg = ("Listo. Ya puedes cerrar esta pestaña y volver a la terminal." if ok
                   else f"No se pudo iniciar sesión: {resultado.get('error')}")
            self.wfile.write(f"<html><body style='font-family:sans-serif;padding:40px'><h2>{msg}</h2>"
                             "</body></html>".encode())

        def log_message(self, *a):
            pass

    servidor = http.server.HTTPServer(("127.0.0.1", PUERTO_LOCAL), Manejador)
    hilo = threading.Thread(target=lambda: [servidor.handle_request() for _ in range(5)], daemon=True)
    hilo.start()

    url = "https://accounts.spotify.com/authorize?" + urllib.parse.urlencode({
        "client_id": client_id,
        "response_type": "code",
        "redirect_uri": REDIRECT_URI,
        "code_challenge_method": "S256",
        "code_challenge": reto,
        "scope": ALCANCES,
        "state": estado,
    })
    print("\nAbriendo el navegador para iniciar sesión en Spotify…")
    print("Si no se abre, copia esta dirección en tu navegador:\n  " + url)
    webbrowser.open(url)

    limite = time.time() + 300
    while not resultado and time.time() < limite:
        time.sleep(0.2)
    servidor.server_close()
    if "code" not in resultado:
        sys.exit(f"No se completó el inicio de sesión ({resultado.get('error', 'tiempo agotado')}).")

    datos = urllib.parse.urlencode({
        "grant_type": "authorization_code",
        "code": resultado["code"],
        "redirect_uri": REDIRECT_URI,
        "client_id": client_id,
        "code_verifier": verificador,
    }).encode()
    pet = urllib.request.Request("https://accounts.spotify.com/api/token", data=datos,
                                 headers={"Content-Type": "application/x-www-form-urlencoded"})
    try:
        with urllib.request.urlopen(pet, timeout=20) as r:
            tokens = json.load(r)
    except urllib.error.HTTPError as e:
        sys.exit(f"Spotify rechazó el intercambio del código: HTTP {e.code} {e.read().decode(errors='replace')}")
    if "refresh_token" not in tokens:
        sys.exit("Spotify no devolvió token de renovación.")
    print("  ✓ Sesión iniciada en Spotify")
    return tokens["refresh_token"]


# ------------------------------------------------------------------ principal

def main():
    ap = argparse.ArgumentParser(description="Configura el reloj: WiFi + Spotify")
    ap.add_argument("--client-id", help="Client ID de tu app de Spotify")
    ap.add_argument("--solo-wifi", action="store_true")
    ap.add_argument("--solo-spotify", action="store_true")
    args = ap.parse_args()

    reloj = buscar_reloj()
    print("Reloj encontrado. Estado actual:", reloj.orden("ESTADO"))

    if not args.solo_spotify:
        redes = pedir_redes()
        if redes:
            guardar_redes(reloj, redes)
        else:
            print("  (sin cambios en las redes)")

    if not args.solo_wifi:
        client_id = args.client_id or input("\nClient ID de tu app de Spotify: ").strip()
        if len(client_id) != 32:
            sys.exit("Ese Client ID no parece válido (son 32 caracteres).")
        refresh = iniciar_sesion(client_id)
        if reloj.orden(f"CLIENT_ID {client_id}") != "OK" or reloj.orden(f"TOKEN {hexa(refresh)}") != "OK":
            sys.exit("El reloj no aceptó los datos de Spotify.")
        print("  ✓ Datos de Spotify guardados en el reloj")

    print("Estado final:", reloj.orden("ESTADO"))
    reloj.orden("REINICIAR")
    reloj.cerrar()
    print("\nListo: el reloj se reinicia y se conecta. Si la pantalla queda negra, da un clic al botón de encendido.")


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("\nCancelado.")
