#!/usr/bin/env python3
# ---------------------------------------------------------------------------
#  png_to_eye.py  ::  converte um quadro do Olho de Sauron em textura RGB565
# ---------------------------------------------------------------------------
#  Gera  data/eye.bin  com 466x466 pixels RGB565 (little-endian), que o
#  firmware carrega na PSRAM como textura base da animacao.
#
#  O quadro de origem (por padrao tools/../sauron_eye_frame.png, extraido do
#  video de referencia) e recortado num quadrado em torno do olho detectado,
#  escalado para caber na area redonda do display e centralizado (fundo preto).
#
#  Uso:
#      python tools/png_to_eye.py [imagem_de_origem.png]
#
#  Requisitos: Pillow + numpy (pip install pillow numpy)
# ---------------------------------------------------------------------------

import os
import sys

import numpy as np
from PIL import Image

W = H = 466                       # resolucao do display
MARGIN = 24                       # margem (px) alem das chamas no recorte

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SRC = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "sauron_eye_frame.png")
OUT = os.path.join(ROOT, "data", "eye.bin")


def main() -> int:
    if not os.path.exists(SRC):
        print(f"ERRO: imagem nao encontrada: {SRC}")
        return 1

    # Composicao sobre fundo preto (a imagem pode ter alfa).
    im = Image.open(SRC).convert("RGBA")
    bg = Image.new("RGBA", im.size, (0, 0, 0, 255))
    im = Image.alpha_composite(bg, im).convert("RGB")

    # Detecta o olho (pixels de chama) e seu centro/raio.
    a = np.asarray(im).astype(np.float32)
    lum = 0.299 * a[:, :, 0] + 0.587 * a[:, :, 1] + 0.114 * a[:, :, 2]
    ys, xs = np.where(lum > 60)
    if not xs.size:
        print("ERRO: chamas nao detectadas no quadro")
        return 1
    cx = (xs.min() + xs.max()) / 2.0
    cy = (ys.min() + ys.max()) / 2.0
    r = np.sqrt((xs - cx) ** 2 + (ys - cy) ** 2)
    rmax = float(r.max())

    # Recorte quadrado em torno do centro do olho.
    half = int(rmax) + MARGIN
    left = int(round(cx)) - half
    top = int(round(cy)) - half
    side = 2 * half
    im = im.crop((left, top, left + side, top + side))

    # Escala para o display e centraliza.
    s = W / side
    nw = nh = W
    im = im.resize((nw, nh), Image.LANCZOS)

    arr = np.asarray(im).astype(np.uint16)
    r5 = (arr[:, :, 0] >> 3)
    g6 = (arr[:, :, 1] >> 2)
    b5 = (arr[:, :, 2] >> 3)
    v = ((r5 << 11) | (g6 << 5) | b5).astype("<u2")

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    v.tofile(OUT)
    print(f"OK: {OUT}  ({v.size * 2} bytes, {W}x{H})")
    print(f"origem: {os.path.basename(SRC)}  recorte centro ({cx:.0f},{cy:.0f}) "
          f"raio {rmax:.0f}  escala {s:.3f}")

    # ---- medicoes para calibrar o firmware -------------------------------
    lum2 = (0.299 * arr[:, :, 0] + 0.587 * arr[:, :, 1] + 0.114 * arr[:, :, 2])
    ys, xs = np.where(lum2 > 60)
    if xs.size:
        print(f"chama  : x {xs.min()}..{xs.max()}  y {ys.min()}..{ys.max()}  "
              f"centro ({xs.mean():.0f},{ys.mean():.0f})  r~{(xs.max()-xs.min())/2:.0f}")

    x0, x1 = int(0.32 * W), int(0.68 * W)
    y0, y1 = int(0.12 * H), int(0.88 * H)
    win = lum2[y0:y1, x0:x1]
    dys, dxs = np.where(win < 10)
    if dxs.size:
        print(f"pupila : x {dxs.min()+x0}..{dxs.max()+x0} (larg {dxs.max()-dxs.min()}) "
              f"y {dys.min()+y0}..{dys.max()+y0} (alt {dys.max()-dys.min()}) "
              f"centro ({(dxs.min()+dxs.max())/2+x0:.0f},{(dys.min()+dys.max())/2+y0:.0f})")
    else:
        print("pupila : nao detectada (ajuste o limiar)")

    return 0


if __name__ == "__main__":
    sys.exit(main())
