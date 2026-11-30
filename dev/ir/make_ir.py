# Generates the built-in cabinet impulse responses (synthetic, not measured).
#
# Each IR is drawn as a smooth magnitude curve (speaker low resonance, low-mid dip or body, presence peaks, a little cone
# breakup ripple and a steep high cut), then turned into a minimum-phase IR, the way a close-miked speaker behaves.
# The first version summed resonators with no regard for their phase: they cancelled each other into deep notches between
# 150 and 250 Hz and around 1.5 kHz, which is what made those IRs sound hollow, like a cardboard box.
import wave, numpy as np, os

SR = 48000
N = 2048
FFT = 1 << 15
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "irs")
os.makedirs(OUT, exist_ok=True)

def bell(f, f0, db, width):
    # a peak or dip on a log frequency scale, width in octaves
    return db * np.exp(-0.5 * (np.log2(f / f0) / width) ** 2)

def highpass(f, fc, q):
    s = 1j * f / fc
    return 20 * np.log10(np.abs(s * s / (s * s + s / q + 1)))

def highcut(f, fc, order):
    return -10 * np.log10(1 + (f / fc) ** (2 * order))

def make(name, hp, hp_q, shape, cut, cut_order, ripple):
    f = np.maximum(np.fft.rfftfreq(FFT, 1 / SR), 1.0)
    db = highpass(f, hp, hp_q) + highcut(f, cut, cut_order)
    for f0, g, w in shape:
        db += bell(f, f0, g, w)
    # cone breakup: small, uneven ripple above 1.2 kHz
    lf = np.log2(f / 1200.0)
    db += np.where(f > 1200, ripple * (0.6 * np.sin(2 * np.pi * lf * 2.3 + 0.7) + 0.4 * np.sin(2 * np.pi * lf * 5.1 + 2.1)), 0)
    mag = 10 ** (db / 20)
    # minimum phase from the real cepstrum
    cep = np.fft.irfft(np.log(np.maximum(mag, 1e-6)), FFT)
    fold = np.zeros(FFT); fold[0] = cep[0]; fold[1:FFT // 2] = 2 * cep[1:FFT // 2]; fold[FFT // 2] = cep[FFT // 2]
    ir = np.fft.irfft(np.exp(np.fft.rfft(fold)), FFT)[:N]
    fade = 256
    ir[-fade:] *= 0.5 * (1 + np.cos(np.linspace(0, np.pi, fade)))
    ir = ir / np.max(np.abs(ir)) * 0.7079  # about -3 dBFS peak; the plugin sets the playing level itself
    ints = (np.clip(ir, -1, 1) * (2 ** 23 - 1)).astype(np.int32)
    raw = bytearray()
    for v in ints:
        raw += int(v & 0xFFFFFF).to_bytes(3, "little")
    path = os.path.join(OUT, name + ".wav")
    with wave.open(path, "wb") as w:
        w.setnchannels(1); w.setsampwidth(3); w.setframerate(SR)
        w.writeframes(bytes(raw))
    print("wrote", path)

# 1x12 open back: bright and airy, looser low end, open top
make("1x12-open-bright", 78, 1.1, [(110, 3.5, 0.45), (420, -2.0, 0.8), (2700, 4.0, 0.7), (4800, 2.0, 0.4)], 6800, 4, 1.0)
# 2x12 closed back: full and tight
make("2x12-closed-tight", 70, 1.3, [(100, 5.0, 0.4), (450, -2.0, 0.8), (2500, 3.0, 0.7), (3800, 1.5, 0.4)], 5400, 5, 1.0)
# 4x12 closed back: dark and heavy, big low end
make("4x12-closed-dark", 62, 1.4, [(92, 7.0, 0.4), (210, 1.5, 0.6), (520, -3.0, 0.8), (2200, 2.5, 0.5), (3400, 1.5, 0.35)], 4500, 6, 1.2)
# 1x12 combo: mid-forward
make("1x12-mid-forward", 82, 1.0, [(120, 3.5, 0.45), (1100, 3.0, 0.9), (2600, 2.0, 0.6)], 5600, 5, 0.8)
