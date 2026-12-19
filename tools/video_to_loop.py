#!/usr/bin/env python3
"""Converte sauron_eye_video.mkv num loop de quadros JPEG para o Olho de Sauron.

Gera data/loop.bin: um blob unico com um cabecalho de offsets seguido dos
quadros JPEG concatenados.  O firmware carrega o blob na PSRAM, decodifica um
quadro por vez (JPEGDEC) e desenha 1:1 na tela 466x466.

Formato do blob (little-endian):
    char   magic[4]   = "SELP"
    uint16 versao     = 1
    uint16 nframes
    uint16 w
    uint16 h
    uint16 fps
    uint16 flags      (reservado)
    uint32 offsets[nframes + 1]   (offset relativo ao inicio do arquivo)
    uint8  data[]                 (os nframes JPEGs em sequencia)

Uso:
    python tools/video_to_loop.py sauron_eye_video.mkv -o data/loop.bin
"""
import argparse
import glob
import os
import struct
import subprocess
import sys
import tempfile


def main() -> int:
    ap = argparse.ArgumentParser(description="Video -> loop.bin (JPEG)")
    ap.add_argument("video", help="video de entrada (ex.: sauron_eye_video.mkv)")
    ap.add_argument("-o", "--out", default="data/loop.bin", help="blob de saida")
    ap.add_argument("--fps", type=int, default=24, help="quadros por segundo do loop")
    ap.add_argument("--size", type=int, default=466, help="lado do quadro (466 = tela cheia)")
    ap.add_argument("--crop", default=None,
                    help="recorte W:H:X:Y antes de escalar (evita esticar o video e "
                         "recentra o olho). Ex.: --crop 812:812:559:0")
    ap.add_argument("--q", type=int, default=4, help="qualidade JPEG (2=melhor .. 31=pior)")
    ap.add_argument("--ffmpeg", default="ffmpeg")
    args = ap.parse_args()

    if not os.path.isfile(args.video):
        print(f"erro: video nao encontrado: {args.video}", file=sys.stderr)
        return 1

    with tempfile.TemporaryDirectory() as td:
        pattern = os.path.join(td, "f_%05d.jpg")
        vf = []
        if args.crop:
            vf.append(f"crop={args.crop}")
        vf.append(f"scale={args.size}:{args.size}")
        vf.append(f"fps={args.fps}")
        cmd = [
            args.ffmpeg, "-hide_banner", "-loglevel", "error", "-y",
            "-i", args.video,
            "-vf", ",".join(vf),
            "-q:v", str(args.q),
            pattern,
        ]
        print("ffmpeg:", " ".join(cmd))
        subprocess.run(cmd, check=True)
        files = sorted(glob.glob(os.path.join(td, "f_*.jpg")))
        frames = [open(f, "rb").read() for f in files]

    n = len(frames)
    if n == 0:
        print("erro: nenhum quadro extraido", file=sys.stderr)
        return 1

    header = struct.pack("<4sHHHHHH", b"SELP", 1, n, args.size, args.size, args.fps, 0)
    base = len(header) + 4 * (n + 1)

    offsets = []
    off = base
    for blob in frames:
        offsets.append(off)
        off += len(blob)
    offsets.append(off)

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "wb") as fh:
        fh.write(header)
        fh.write(struct.pack("<%dI" % len(offsets), *offsets))
        for blob in frames:
            fh.write(blob)

    total = os.path.getsize(args.out)
    print(
        f"{n} quadros {args.size}x{args.size} @ {args.fps}fps -> {args.out} "
        f"({total / 1e6:.2f} MB, {total / n / 1024:.1f} KB/quadro, "
        f"duracao {n / args.fps:.2f}s)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
