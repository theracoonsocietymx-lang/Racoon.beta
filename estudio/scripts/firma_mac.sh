#!/bin/bash
# Firma de macOS para Racoon. Se carga con "source" desde make_dmg.sh.
# Sin RACOON_SIGN_ID: firma local (ad hoc), igual que siempre; sirve en la Mac que compila.
# Con RACOON_SIGN_ID="Developer ID Application: Nombre (EQUIPO)": firma de Apple con hardened runtime y sello de tiempo,
# lista para notarizar; asi el .dmg abre en cualquier Mac sin el aviso de "danado".
RACOON_SIGN_ID="${RACOON_SIGN_ID:--}"
RACOON_ENTITLEMENTS="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/Resources/Racoon.entitlements"

# racoon_sign <bundle> [app]   ("app" agrega los permisos de Racoon: cargar plugins de otros y grabar)
racoon_sign () {
  local target="$1" kind="$2"
  if [ "$RACOON_SIGN_ID" = "-" ]; then
    codesign --force --deep -s - "$target"
  elif [ "$kind" = "app" ]; then
    codesign --force --options runtime --timestamp --entitlements "$RACOON_ENTITLEMENTS" -s "$RACOON_SIGN_ID" "$target"
  else
    codesign --force --deep --options runtime --timestamp -s "$RACOON_SIGN_ID" "$target"
  fi
}
