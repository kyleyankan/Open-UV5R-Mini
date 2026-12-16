#!/usr/bin/env python3
r"""Test src/radio/fsktx.c with the real src/radio/ax25.c on the PC (tests/fsktx_host.c): AX.25 frames out through a
stand-in BK4819 FSK transmitter (a 128-word FIFO taken at 1200 bits/s, each of the four byte/bit orders), decoded back
with the AX.25 receiver; the FIFO never overfilled nor dry, with long frames, a chip clock 1 % off and a slow loop.
    python tests/fsktx_host.py
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    out = os.path.join(ROOT, 'build', 'host')
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'fsktx_host' + ('.exe' if os.name == 'nt' else ''))
    src = [os.path.join(ROOT, 'tests', 'fsktx_host.c'),
           os.path.join(ROOT, 'src', 'radio', 'fsktx.c'),
           os.path.join(ROOT, 'src', 'radio', 'ax25.c')]
    subprocess.run(['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-I', os.path.join(ROOT, 'src')] +
                   src + ['-o', exe], check=True)
    return subprocess.run([exe]).returncode


if __name__ == '__main__':
    sys.exit(main())
