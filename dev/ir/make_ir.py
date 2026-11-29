# Generates starting cabinet impulse responses (synthetic, not measured).
# Model: speaker resonance, cone-breakup peaks, high-cut, short decay.
import wave, numpy as np, os
SR = 48000
N = 2048
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "irs")
os.makedirs(OUT, exist_ok=True)

def resonator(f, f0, q, gain):
    return gain / (1 - (f / f0) ** 2 + 1j * (f / (f0 * q)))

def make(name, res_hz, res_q, breakups, hi_cut, low_cut, decay_ms, edge_bright):
    f = np.fft.rfftfreq(N, 1 / SR)
    f = np.maximum(f, 1e-3)
    h = resonator(f, res_hz, res_q, 1.0)
    for bf, bq, bg in breakups:
        h = h + resonator(f, bf, bq, bg)
    h = h * (1 / (1 + (f / hi_cut) ** 4))            # high cut
    h = h * ((f / low_cut) ** 2 / (1 + (f / low_cut) ** 2))  # low cut
    h = h * (1 + edge_bright * np.exp(-((f - 3500) / 1500) ** 2))  # presence
    ir = np.fft.irfft(h, N)
    ir = np.roll(ir, 64)
    t = np.arange(N) / SR
    win = np.exp(-t * 1000 / decay_ms)
    ir = ir * win
    ir = ir / np.max(np.abs(ir)) * 0.7079  # about -3 dBFS peak
    data = np.clip(ir, -1, 1)
    ints = (data * (2 ** 23 - 1)).astype(np.int32)
    raw = bytearray()
    for v in ints:
        raw += int(v & 0xFFFFFF).to_bytes(3, "little")
    path = os.path.join(OUT, name + ".wav")
    with wave.open(path, "wb") as w:
        w.setnchannels(1); w.setsampwidth(3); w.setframerate(SR)
        w.writeframes(bytes(raw))
    print("wrote", path)

# 1x12 open back, bright, airy, scooped low-mid
make("1x12-open-bright", 110, 1.2, [(2300, 6, 0.35), (4800, 8, 0.25)], 7000, 70, 40, 0.25)
# 2x12 closed back, full, tight
make("2x12-closed-tight", 95, 1.4, [(2600, 7, 0.30), (3900, 9, 0.20)], 5200, 60, 55, 0.10)
# 4x12 closed back, dark and heavy
make("4x12-closed-dark", 85, 1.6, [(1900, 5, 0.25), (3300, 8, 0.30)], 4200, 55, 70, 0.05)
# 1x12 combo, mid-forward
make("1x12-mid-forward", 120, 1.1, [(1200, 4, 0.30), (3000, 6, 0.30)], 6000, 75, 35, 0.15)
