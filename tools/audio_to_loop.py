#!/usr/bin/env python3
"""Converte um audio (m4a, mp3, wav, ...) num blob PCM para o Olho de Sauron.

Gera data/audio.bin: um cabecalho seguido de PCM MONO 16-bit pouco-endian, que
o firmware reproduz em loop pelo codec ES8311 (I2S).  O audio e decodificado
pelo ffmpeg; mono + taxa baixa deixam o arquivo pequeno o bastante para caber na
flash junto com o loop de video.

Formato do blob (little-endian):
    char   magic[4]   = "SELA"
    uint16 versao     = 1
    uint16 canais     = 1
    uint32 taxa       (Hz)
    uint16 bits       = 16
    uint16 flags      (reservado)
    uint32 n_amostras
    uint32 n_bytes
    int16  pcm[]          (PCM mono, s16le)

Uso:
    python tools/audio_to_loop.py "The One Ring.m4a" -o data/audio.bin
"""
import argparse
import os
import struct
import subprocess
import sys


def main() -> int:
    ap = argparse.ArgumentParser(description="Audio -> audio.bin (PCM mono)")
    ap.add_argument("audio", help="arquivo de audio (m4a, mp3, wav, ...)")
    ap.add_argument("-o", "--out", default="data/audio.bin", help="blob de saida")
    ap.add_argument("--rate", type=int, default=16000,
                    help="taxa de amostragem de saida (Hz)")
    ap.add_argument("--gain", type=float, default=1.0,
                    help="ganho linear aplicado (ex.: 1.5 = +3.5 dB)")
    ap.add_argument("--ffmpeg", default="ffmpeg")
    args = ap.parse_args()

    if not os.path.isfile(args.audio):
        print("erro: %s nao encontrado" % args.audio)
        return 1

    cmd = [args.ffmpeg, "-hide_banner", "-loglevel", "error", "-y",
           "-i", args.audio]
    if args.gain != 1.0:
        cmd += ["-af", "volume=%g" % args.gain]
    # Decodifica direto para PCM s16le mono na saida padrao.
    cmd += ["-ac", "1", "-ar", str(args.rate), "-f", "s16le", "-"]

    try:
        proc = subprocess.run(cmd, stdout=subprocess.PIPE)
    except FileNotFoundError:
        print("erro: ffmpeg nao encontrado (use --ffmpeg para apontar o caminho)")
        return 1
    if proc.returncode != 0:
        print("erro: ffmpeg falhou ao decodificar o audio")
        return 1

    pcm = proc.stdout
    n = len(pcm) // 2
    pcm = pcm[:n * 2]                       # garante amostras de 16 bits completas

    header = struct.pack("<4sHHIHHII", b"SELA", 1, 1, args.rate, 16, 0, n, len(pcm))
    with open(args.out, "wb") as fh:
        fh.write(header)
        fh.write(pcm)

    total = len(header) + len(pcm)
    print("%s -> %s: %.1f s, %d amostras, %d Hz mono 16-bit, %.2f MB"
          % (args.audio, args.out, n / float(args.rate), n, args.rate, total / 1e6))
    return 0


if __name__ == "__main__":
    sys.exit(main())
