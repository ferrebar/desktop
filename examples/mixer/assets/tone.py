"""Synthesize the original A4 mallet strike used by the point sources."""
from math import exp, pi, sin
from pathlib import Path
from struct import pack
import wave

with wave.open(str(Path(__file__).with_name("key.wav")), "wb") as out:
    out.setparams((1, 2, 48000, 0, 'NONE', ''))
    pcm = bytearray()
    for frame in range(36000):
        t = frame / 48000
        partials = [(1, .54, 7.5), (2, .14, 14), (4.04, .125, 24), (6.13, .04, 42)]
        tone = sum(g * exp(-fall*t) * sin(2*pi*440*freq*t) for freq, g, fall in partials)
        pcm.extend(pack('<h', round(tone * 32767 * min(1, t*420, (0.75-t)*160))))
    out.writeframes(pcm)
