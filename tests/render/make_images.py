#!/usr/bin/env python3
"""Generates solid-colour test images for render_test (no dependencies).

    python3 tests/render/make_images.py <pasta> [--grande]

Default set (small, 4:1): 01 red, 02 green, 02b broken file, 10 blue square (tests fit).
--grande: four 6144x1536 images, to measure the per-frame upload cost.
"""
import os
import struct
import sys


def tga(path, width, height, rgb):
    header = struct.pack('<BBBHHBHHHHBB', 0, 0, 2, 0, 0, 0, 0, 0, width, height, 32, 0x28)
    pixel = bytes([rgb[2], rgb[1], rgb[0], 255])
    with open(path, 'wb') as f:
        f.write(header + pixel * (width * height))


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    folder = sys.argv[1]
    os.makedirs(folder, exist_ok=True)
    if '--grande' in sys.argv:
        colours = [(255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 0)]
        for i, colour in enumerate(colours):
            tga(os.path.join(folder, f'{i + 1:02d}.tga'), 6144, 1536, colour)
    else:
        tga(os.path.join(folder, '01_vermelho.tga'), 64, 16, (255, 0, 0))
        tga(os.path.join(folder, '02_verde.tga'), 64, 16, (0, 255, 0))
        with open(os.path.join(folder, '02b_quebrada.png'), 'wb') as f:
            f.write(b'isto nao e um png')
        tga(os.path.join(folder, '10_azul.tga'), 32, 32, (0, 0, 255))
    print(f'imagens criadas em {folder}')


if __name__ == '__main__':
    main()
