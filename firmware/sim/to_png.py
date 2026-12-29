"""Convierte los PBM del simulador en PNG con aspecto de OLED y crea una hoja de contacto."""
import glob, os, sys
from PIL import Image, ImageDraw

SCALE = 4
ON = (170, 220, 255)
OFF = (8, 10, 16)

def load(path):
    with open(path) as f:
        f.readline(); w, h = map(int, f.readline().split())
        rows = [l.strip() for l in f if l.strip()]
    img = Image.new("RGB", (w * SCALE, h * SCALE), OFF)
    d = ImageDraw.Draw(img)
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch == '1':
                d.rectangle([x*SCALE, y*SCALE, x*SCALE+SCALE-2, y*SCALE+SCALE-2], fill=ON)
    return img

def main(folder, prefix, out):
    files = sorted(glob.glob(os.path.join(folder, prefix + "*.pbm")))
    imgs = [(os.path.basename(p)[:-4], load(p)) for p in files]
    cols = 3
    w, h = imgs[0][1].size
    rows = (len(imgs) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * (w + 10) + 10, rows * (h + 30) + 10), (40, 40, 48))
    d = ImageDraw.Draw(sheet)
    for i, (name, im) in enumerate(imgs):
        x = 10 + (i % cols) * (w + 10); y = 10 + (i // cols) * (h + 30)
        sheet.paste(im, (x, y + 18)); d.text((x, y + 2), name, fill=(230, 230, 230))
    sheet.save(out)
    print("ok", out, len(imgs))

if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3])
