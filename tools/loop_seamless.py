#!/usr/bin/env python3
"""Torna um loop.bin existente em um loop SEM EMENDA (seamless).

O video de origem costuma "acender" (comeca apagado e vai ate o fogo pleno);
ao reiniciar do fim brilhante para o comeco preto aparece um corte visivel.
Este utilitario:

  1. descarta os quadros iniciais ainda apagados (rampa de ignicao) -- o
     firmware ja tem a sua propria ignicao;
  2. faz um cross-fade dos ultimos W quadros com os W primeiros, de modo que o
     fim vire suavemente o comeco.  O resultado da a volta sem salto, com o
     movimento do fogo preservado (sem inverter).

Uso:
    python tools/loop_seamless.py data/loop.bin -o data/loop.bin --crossfade 24
"""
import argparse
import io
import struct
import sys

from PIL import Image, ImageStat


def read_blob(path):
    data = open(path, "rb").read()
    magic, ver, n, w, h, fps, flags = struct.unpack_from("<4sHHHHHH", data, 0)
    if magic != b"SELP" or ver != 1:
        raise SystemExit("erro: %s nao e um loop.bin valido" % path)
    off = list(struct.unpack_from("<%dI" % (n + 1), data, 16))
    frames = []
    for i in range(n):
        frames.append(Image.open(io.BytesIO(data[off[i]:off[i + 1]])).convert("RGB"))
    return frames, w, h, fps


def write_blob(path, frames, w, h, fps, q):
    n = len(frames)
    header = struct.pack("<4sHHHHHH", b"SELP", 1, n, w, h, fps, 0)
    base = len(header) + 4 * (n + 1)
    blobs = []
    for im in frames:
        buf = io.BytesIO()
        im.save(buf, "JPEG", quality=q)
        blobs.append(buf.getvalue())
    offsets = []
    off = base
    for b in blobs:
        offsets.append(off)
        off += len(b)
    offsets.append(off)
    with open(path, "wb") as fh:
        fh.write(header)
        fh.write(struct.pack("<%dI" % len(offsets), *offsets))
        for b in blobs:
            fh.write(b)
    return off


def main() -> int:
    ap = argparse.ArgumentParser(description="loop.bin -> loop.bin sem emenda")
    ap.add_argument("src", help="loop.bin de entrada")
    ap.add_argument("-o", "--out", default="data/loop.bin", help="loop.bin de saida")
    ap.add_argument("--crossfade", type=int, default=24,
                    help="quadros do cross-fade no ponto de loop (0 = so corta)")
    ap.add_argument("--q", type=int, default=85,
                    help="qualidade JPEG da saida, escala do Pillow (1..95, maior = melhor)")
    ap.add_argument("--trim", type=int, default=-1,
                    help="quadros a descartar no inicio (-1 = detecta a ignicao)")
    ap.add_argument("--keep-fps", action="store_true", help="mantem o fps do cabecalho")
    args = ap.parse_args()

    frames, w, h, fps = read_blob(args.src)
    n = len(frames)

    # --- onde termina a rampa de ignicao (quadros ainda apagados) -------------
    lum = [ImageStat.Stat(f.convert("L")).mean[0] for f in frames]
    if args.trim >= 0:
        start = args.trim
    else:
        thr = max(lum) * 0.90
        start = 0
        for i in range(n):
            if lum[i] >= thr and all(l >= thr * 0.85 for l in lum[i:i + 20]):
                start = i
                break
    steady = frames[start:]
    L = len(steady)
    print("ignicao descartada: %d quadros (luminancia inicial %.2f -> %.2f)"
          % (start, lum[0], lum[-1]))

    W = args.crossfade
    if W < 0:
        W = 0
    if W > L - 2:
        W = max(0, L - 2)

    out = []
    for i in range(L - W):
        if i < W:
            a = i / float(W)                                  # 0 -> ~1
            out.append(Image.blend(steady[L - W + i], steady[i], a))
        else:
            out.append(steady[i])

    if len(out) == 0:
        print("erro: sobrou nenhum quadro", file=sys.stderr)
        return 1

    total = write_blob(args.out, out, w, h, fps, args.q)
    print("%s -> %s: %d quadros (de %d) %ux%u @ %dfps, cross-fade %d, (%.1f s, %.2f MB)"
          % (args.src, args.out, len(out), n, w, h, fps, W,
             len(out) / float(fps), total / 1e6))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
