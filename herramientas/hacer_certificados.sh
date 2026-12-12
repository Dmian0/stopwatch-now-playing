#!/bin/zsh
# Regenera reloj/src/certificados.h: paquete de autoridades raíz (formato ESP-IDF)
# a partir de las raíces de confianza del sistema (/etc/ssl/cert.pem en macOS).
# Requiere: python3 con el paquete "cryptography" (pip install cryptography).
set -e
cd "$(dirname "$0")/.."
GEN=$(ls ~/Library/Arduino15/packages/m5stack/hardware/esp32/*/tools/gen_crt_bundle.py | tail -1)
TMP=$(mktemp -d)
cp /etc/ssl/cert.pem "$TMP/raices.pem"
(cd "$TMP" && python3 "$GEN" -q -i raices.pem)
python3 - "$TMP/x509_crt_bundle" reloj/src/certificados.h <<'PY'
import sys
d = open(sys.argv[1], 'rb').read()
filas = ",\n".join(",".join(str(b) for b in d[i:i+32]) for i in range(0, len(d), 32))
open(sys.argv[2], 'w').write(
    "// Generado por herramientas/hacer_certificados.sh: autoridades raíz de confianza (formato ESP-IDF).\n"
    "#pragma once\n#include <stdint.h>\n#include <stddef.h>\n"
    f"static const uint8_t CERTIFICADOS[] = {{\n{filas}\n}};\n"
    "static const size_t CERTIFICADOS_LEN = sizeof(CERTIFICADOS);\n")
print(f"{len(d)} bytes")
PY
rm -rf "$TMP"
