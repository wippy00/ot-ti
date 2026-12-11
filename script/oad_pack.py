#!/usr/bin/env python3
"""
oad_pack.py - compone il file OAD per il Distributor originale.

Il Distributor non va modificato: legge l'header TI OAD a offset fissi
(primi 44 byte) dal file caricato con `ot-ctl coap oad load FILE`.
L'immagine MCUboot, invece, deve iniziare con il proprio header
(magic 0x96F3B83D) nello slot secondario.

Questo script produce:

    [ header TI OAD 0xA8 ][ immagine MCUboot firmata ][ padding a 512 ]

- header TI OAD: 142 byte di struct + 26 byte di padding = 0xA8 (168);
- immagine MCUboot: output di `imgtool sign`;
- padding: zeri fino al multiplo di 512, perche' il Distributor invia
  sempre blocchi da OAD_BLOCK_SIZE = 512 byte.

Il campo `len` dell'header TI e' la lunghezza TOTALE del file (header +
immagine + padding): il target calcola totalBlocks = ceil(len / 512).

Non usa il vecchio `oad_image_tool`: ne replica solo i layout delle struct
(`img_common_header_t`, `img_seg_signature`, `img_seg_payload`) e non tocca
mai l'immagine MCUboot firmata, quindi la firma resta valida.

Esempio:
    python3 script/oad_pack.py \
        --input app_signed.bin \
        --output UAPP_oad.bin \
        --version 0002
"""

import argparse
import struct
import sys
import zlib
from pathlib import Path

TI_HDR_AREA = 0xA8          # 168 = struct imgHdr_t 142 + 26 padding
OAD_BLOCK_SIZE = 512
MCUBOOT_MAGIC = 0x96F3B83D

# Stessi layout di oad_image_header.h / del vecchio oad_image_tool.
# I formati sono little-endian e packed, quindi non serve nessun offset
# numerico: l'ordine dei campi e' quello delle struct TI.
COMMON_HEADER = struct.Struct("<8sIBBHBBBBIII4sIHH")  # 44 byte
SECURITY_SEGMENT = struct.Struct("<BHBIBI8s64s")       # 85 byte
PAYLOAD_SEGMENT = struct.Struct("<BHBII")              # 12 byte
LAST_SEGMENT = struct.Struct("<B")                     # 1 byte


def build_ti_header(signed, image_id, soft_ver, prg_entry):
    signed_len = len(signed)
    padding = (-(TI_HDR_AREA + signed_len)) % OAD_BLOCK_SIZE
    total_len = TI_HDR_AREA + signed_len + padding

    common = COMMON_HEADER.pack(
        image_id,                          # imgID
        zlib.crc32(signed) & 0xFFFFFFFF,   # crc32
        3,                                 # bimVer = BIM_V3_VER
        1,                                 # metaVer = META_VER
        0xFFDF,                            # techType = Thread
        0xFF,                              # imgCpStat = DEFAULT_STATE
        0xFF,                              # crcStat = DEFAULT_STATE
        1,                                 # imgType = OAD_IMG_TYPE_APP
        0,                                 # imgNo
        0xFF,                              # imgVld
        total_len,                         # len = intero stream OAD
        prg_entry,                         # prgEntry
        soft_ver,                          # softVer
        0,                                 # imgEndAddr (non usato)
        COMMON_HEADER.size,                # hdrLen
        0xFFFF,                            # rfu
    )

    # Segmento security: la firma TI non viene usata (firma MCUboot).
    security = SECURITY_SEGMENT.pack(
        3,                                 # IMG_SECURITY_SEG_ID
        0xFFDF,                            # OAD_WIRELESS_TECH_THREAD
        0xFF,                              # verifStat = DEFAULT_STATE
        0x55,                              # secSegLen
        1,                                 # SECURITY_VER
        0,                                 # secTimestamp
        b"\x00" * 8,                       # secSignerInfo
        b"\x00" * 64,                      # eccSign
    )

    # Segmento payload: descrive l'immagine MCUboot che segue l'header.
    payload = PAYLOAD_SEGMENT.pack(
        1,                                 # IMG_PAYLOAD_SEG_ID
        0xFFDF,                            # OAD_WIRELESS_TECH_THREAD
        0,                                 # rfu
        signed_len,                        # imgSegLen
        0,                                 # startAddr (non usato)
    )

    header = common + security + payload + LAST_SEGMENT.pack(0xFF)

    if len(header) > TI_HDR_AREA:
        sys.exit("errore interno: header TI piu' grande di 0xA8")

    # I 26 byte tra la fine di imgHdr_t (0x8E) e l'inizio dello slot (0xA8)
    # restano a zero, come nel linker originale.
    header += b"\x00" * (TI_HDR_AREA - len(header))

    return header, padding, total_len


def main():
    parser = argparse.ArgumentParser(
        description="Compone header TI OAD + immagine MCUboot + padding 512"
    )
    parser.add_argument("--input", required=True,
                        help="immagine MCUboot firmata (output di imgtool sign)")
    parser.add_argument("--output", required=True,
                        help="file OAD da caricare nel Distributor")
    parser.add_argument("--version", default="0002",
                        help="4 caratteri per il campo softVer (default: 0002)")
    parser.add_argument("--image-id", default="UAPP0001",
                        help="image ID di 8 caratteri (default: UAPP0001)")
    parser.add_argument("--prg-entry", type=lambda x: int(x, 0), default=0x6404,
                        help="prgEntry informativo (default: 0x6404)")
    args = parser.parse_args()

    signed = Path(args.input).read_bytes()
    if len(signed) < 4:
        sys.exit("input troppo corto")

    magic = struct.unpack_from("<I", signed, 0)[0]
    if magic != MCUBOOT_MAGIC:
        sys.exit(
            f"input non e' un'immagine MCUboot: magic=0x{magic:08X}, "
            f"atteso 0x{MCUBOOT_MAGIC:08X}"
        )

    image_id = args.image_id.encode("ascii")
    if len(image_id) != 8:
        sys.exit("--image-id deve essere lungo esattamente 8 caratteri")

    soft_ver = args.version.encode("ascii")
    if len(soft_ver) != 4:
        sys.exit("--version deve essere lungo esattamente 4 caratteri")

    header, padding, total_len = build_ti_header(
        signed, image_id, soft_ver, args.prg_entry
    )

    output = header + signed + (b"\x00" * padding)
    if len(output) != total_len:
        sys.exit("errore interno: dimensione output incoerente")

    Path(args.output).write_bytes(output)

    print(f"input firmato : {args.input} ({len(signed)} byte)")
    print(f"image ID      : {args.image_id}")
    print(f"softVer       : {args.version}")
    print(f"padding 512   : {padding} byte")
    print(f"file OAD      : {args.output} ({total_len} byte)")
    print(f"blocchi OAD   : {total_len // OAD_BLOCK_SIZE}")


if __name__ == "__main__":
    main()
