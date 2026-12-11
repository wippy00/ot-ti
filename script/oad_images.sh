#!/usr/bin/env bash
#
# oad_images.sh - genera le immagini UAPP/OAD per MCUboot.
#
# Modalita':
#   app        solo ELF + binario app (nessuna firma)
#   signed     app + immagine MCUboot firmata (parte dell'immagine A)
#   ota        app + firmata + file per il Distributor (immagine B)
#   bootloader mcuboot.hex tramite Docker (una volta sola)
#   all        bootloader + firmata + file OAD
#
# Il file per il Distributor (UAPP_oad.bin) NON si flasha sulla board:
# contiene header TI OAD + immagine firmata + padding. Va caricato nel
# Distributor con `ot-ctl coap oad load`.
#
# Il flash dell'immagine A e' opzionale (--flash-a) e richiede USB/probe.
#
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build-mcuboot}"
SDK8="${SDK8:-$HOME/ti/simplelink_cc13xx_cc26xx_sdk_8_32_00_07}"
OTA_PROJECT="${OTA_PROJECT:-$HOME/Desktop/OpenThreadProject}"
FLASH_TOOL="${FLASH_TOOL:-$OTA_PROJECT/ot-ti-andrea/flash_tool}"
MCUBOOT_HEX="${MCUBOOT_HEX:-$OTA_PROJECT/builds/container/bin/mcuboot.hex}"
CCXML="${CCXML:-user_files/configs/cc1354p10.ccxml}"
UFSETTINGS="${UFSETTINGS:-user_files/settings/generated.ufsettings}"

MODE="signed"
VERSION="1.0.0"
SOFT_VERSION="0001"
FLASH_A=0
WITH_BOOTLOADER=0
DO_BUILD=1
KEY=""
IMGTOOL=""

usage() {
    cat <<'EOF'
Uso: script/oad_images.sh [opzioni]

Opzioni:
  --mode app|signed|ota|bootloader|all   cosa generare (default: signed)
  --version X.Y.Z                        versione MCUboot (default: 1.0.0)
  --soft-version NNNN                    softVer header TI (default: 0001)
  --build-dir DIR                        build dir MCUboot (default: build-mcuboot)
  --sdk8 DIR                             SDK 8.32 (default: ~/ti/simplelink_cc13xx_cc26xx_sdk_8_32_00_07)
  --key FILE                             chiave privata (default: SDK8 root-ec-p256.pem)
  --imgtool FILE                         imgtool (default: SDK8 tools/common/mcuboot/imgtool)
  --with-bootloader                      ricompila mcuboot.hex prima dell'app
  --flash-a                              flasha bootloader + app firmata (immagine A)
  --no-build                             non ricompilare l'app, usa l'esistente
  -h, --help                             questo aiuto

Immagini:
  A: build-mcuboot/bin/ot-uapp-mtd_signed.bin
     (con mcuboot.hex a 0x0 e questa a 0x6000)
  B: build-mcuboot/bin/UAPP_oad.bin
     (header TI OAD 0xA8 + immagine firmata + padding 512)

B non si flasha: va caricata nel Distributor.
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --mode) MODE="${2:?}"; shift 2 ;;
        --version) VERSION="${2:?}"; shift 2 ;;
        --soft-version) SOFT_VERSION="${2:?}"; shift 2 ;;
        --build-dir) BUILD_DIR="${2:?}"; shift 2 ;;
        --sdk8) SDK8="${2:?}"; shift 2 ;;
        --key) KEY="${2:?}"; shift 2 ;;
        --imgtool) IMGTOOL="${2:?}"; shift 2 ;;
        --with-bootloader) WITH_BOOTLOADER=1; shift ;;
        --flash-a) FLASH_A=1; shift ;;
        --no-build) DO_BUILD=0; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Opzione sconosciuta: $1" >&2; usage; exit 2 ;;
    esac
done

IMGTOOL="${IMGTOOL:-$SDK8/tools/common/mcuboot/imgtool}"
KEY="${KEY:-$SDK8/source/third_party/mcuboot/root-ec-p256.pem}"

APP_OUT="$BUILD_DIR/bin/ot-uapp-mtd.out"
APP_BIN="$BUILD_DIR/bin/ot-uapp-mtd.bin"
APP_SIGNED="$BUILD_DIR/bin/ot-uapp-mtd_signed.bin"
OAD_BIN="$BUILD_DIR/bin/UAPP_oad.bin"

need_file() {
    [[ -f "$1" ]] || { echo "File mancante: $1" >&2; exit 1; }
}

build_app() {
    echo "== build app (MCUboot layout) =="
    cmake --build "$BUILD_DIR" --target ot-uapp-mtd -j"$(nproc)"
    need_file "$APP_OUT"
    arm-none-eabi-objcopy -O binary "$APP_OUT" "$APP_BIN"
    echo "app bin: $APP_BIN"
}

sign_app() {
    echo "== firma MCUboot =="
    need_file "$APP_BIN"
    need_file "$IMGTOOL"
    need_file "$KEY"
    "$IMGTOOL" sign \
        --header-size 0x400 \
        --align 4 \
        --slot-size 0x7A000 \
        --version "$VERSION" \
        --pad-header \
        --key "$KEY" \
        "$APP_BIN" "$APP_SIGNED"
    echo "immagine firmata: $APP_SIGNED"
}

pack_ota() {
    echo "== pack OAD per il Distributor =="
    need_file "$APP_SIGNED"
    python3 "$ROOT/script/oad_pack.py" \
        --input "$APP_SIGNED" \
        --output "$OAD_BIN" \
        --version "$SOFT_VERSION"
    echo "immagine B (Distributor): $OAD_BIN"
    echo "NOTA: questa immagine non si flasha sulla board."
}

build_bootloader() {
    echo "== build bootloader MCUboot (Docker) =="
    ( cd "$OTA_PROJECT" && docker compose run --rm build )
    need_file "$MCUBOOT_HEX"
    echo "bootloader: $MCUBOOT_HEX"
}

flash_a() {
    echo "== flash immagine A =="
    need_file "$MCUBOOT_HEX"
    need_file "$APP_SIGNED"
    ( cd "$FLASH_TOOL" && ./dslite.sh --mode flash \
        -c "$CCXML" \
        -l "$UFSETTINGS" \
        -s VerifyAfterProgramLoad=2 \
        -e -f -v \
        "$MCUBOOT_HEX" \
        "$APP_SIGNED,0x6000" )
    echo "Fatto. Apri la UART PRIMA del reset: tio /dev/ttyACM0 -b 115200"
}

case "$MODE" in
    app)
        build_app
        ;;
    signed)
        build_app
        sign_app
        ;;
    ota)
        if [[ $WITH_BOOTLOADER -eq 1 ]]; then build_bootloader; fi
        build_app
        sign_app
        pack_ota
        ;;
    bootloader)
        build_bootloader
        ;;
    all)
        build_bootloader
        build_app
        sign_app
        pack_ota
        ;;
    *)
        echo "Modalita' sconosciuta: $MODE" >&2
        usage
        exit 2
        ;;
esac

if [[ $FLASH_A -eq 1 && "$MODE" != "app" && "$MODE" != "bootloader" ]]; then
    flash_a
fi

echo
echo "Riepilogo:"
echo "  app ELF        : $APP_OUT"
echo "  app bin        : $APP_BIN"
echo "  immagine A app : $APP_SIGNED"
echo "  immagine B OAD : $OAD_BIN"
echo "  bootloader     : $MCUBOOT_HEX"
