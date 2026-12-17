#!/usr/bin/env python3
r"""Test src/radio/fskrx.c with the real src/radio/ax25.c and afsk.c on the PC (tests/fskrx_host.c): a Bell 202 packet
as BK4819 FIFO words, read 7 per almost-full flag, with the tail drained on RX-done and on the carrier timeout, then
packets as the receive-audio wire's samples through the software demodulator (FSKRX_MODE_WIRE); built once as release
and once with DEBUGGING (the profile edits, re-arm timer, events and !fsk wire behind the monitor's !fsk).
    python tests/fskrx_host.py
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    out = os.path.join(ROOT, 'build', 'host')
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'fskrx_host' + ('.exe' if os.name == 'nt' else ''))
    src = [os.path.join(ROOT, 'tests', 'fskrx_host.c'),
           os.path.join(ROOT, 'src', 'radio', 'fskrx.c'),
           os.path.join(ROOT, 'src', 'radio', 'ax25.c'),
           os.path.join(ROOT, 'src', 'radio', 'afsk.c')]
    rc = 0
    for debug in ('0', '1'):             # the release build, then the debug build's !fsk extras
        subprocess.run(['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-DDEBUGGING=' + debug,
                        '-I', os.path.join(ROOT, 'src')] + src + ['-o', exe, '-lm'], check=True)
        rc = rc or subprocess.run([exe]).returncode
    return rc


if __name__ == '__main__':
    sys.exit(main())
