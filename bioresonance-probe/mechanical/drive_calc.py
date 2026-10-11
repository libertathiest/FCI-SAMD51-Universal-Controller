# Moving mass vs resonance vs drive power for "felt" vibration at the probe tip.
# Edit the numbers in ASSUMED when you have measured the real speaker, then run:  python3 drive_calc.py
# Model: tip/shaft/hub mass m on the speaker's suspension spring k, driven by F = BL * I.
# The body is held in the hand and treated as fixed.  Fingertip load is a rough spring + damper.
import math

ASSUMED = dict(
    M0=3.0e-3,      # speaker's own moving mass, kg (GUESS - measure)
    F0=200.0,       # speaker's resonance with nothing attached, Hz (GUESS - measure)
    QM=4.0,         # mechanical Q (GUESS)
    BL=2.0,         # force factor, T*m (GUESS; power scales as 1/BL^2)
    RE=4.0,         # coil resistance, ohm (label: 4 ohm 8 W)
    EXTRA_G=3.0,    # tip overlay and hardware, g
    KS=1000.0,      # fingertip contact stiffness, N/m (rough)
    CS=2.0,         # fingertip contact damping, N*s/m (rough)
    A_FELT=10.0,    # "clearly felt" tip acceleration, m/s^2 peak (about 1 g; my choice, not a measured threshold)
    X_MAX=100e-6,   # at low frequency use this displacement instead, m
)
SHAFTS_G = {"carbon tube + aluminum plug": 1.9, "hollow aluminum": 4.0, "hollow stainless": 11.7,
            "solid stainless": 19.9}   # from build_probe.py
FREQS = (30, 50, 75, 100, 150, 200, 300, 400)


def run(a=ASSUMED, shafts=SHAFTS_G, freqs=FREQS):
    k = a["M0"] * (2 * math.pi * a["F0"]) ** 2
    for name, mg in shafts.items():
        m = a["M0"] + (mg + a["EXTRA_G"]) * 1e-3
        print(f"\n{name} ({mg} g shaft): resonance {math.sqrt(k / m) / (2 * math.pi):.0f} Hz")
        print("   f Hz    x um    F on finger    P")
        for f in freqs:
            w = 2 * math.pi * f
            x = min(a["X_MAX"], a["A_FELT"] / w ** 2)
            c = math.sqrt(k * m) / a["QM"]
            z = complex(k - w * w * m + a["KS"], w * (c + a["CS"]))
            force = abs(z) * x
            p = 0.5 * (force / a["BL"]) ** 2 * a["RE"]
            print(f"  {f:4d}  {x * 1e6:6.1f}    {force:6.3f} N    {p:6.3f} W")


if __name__ == "__main__":
    run()
