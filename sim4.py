"""
Asama 4 ekleri (yeni simulasyon asamasi degil; Asama 3 modeli ile hesaplar):
  (1) CryptoCell-310 platform duyarliligi: yazilim / iyimser ust sinir / ihtiyatli kisa-girdi modeli
  (2) ML-DSA-44/65 referans satirlari: yalnizca aktarim (imza boyutu); dogrulama yalnizca
      Qiu 2026'nin nRF52840 olcumu (ML-DSA-65) ile, ML-DSA-44 icin dogrulama degeri verilmez
  (3) Gilbert-Elliott ortalama patlama uzunlugu 3 / 4 / 8 duyarliligi
  (4) Kesintili guc penceresi modeli: sabit D ve rastgele (ustel) D; yeniden baslatma

Isaretler: [K] kaynak, [H] kaynaktan hesap, [S] secim / varsayim
"""
import math
import numpy as np
import pandas as pd
import sim3

import os
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out") + os.sep
CPI = 1.3                                  # [S] Asama 3 ana CPI
F = sim3.F_CPU
I_CPU, V = sim3.I_CPU, sim3.V_SUPPLY

# ------------------------------------------------------------ LMS yapisi (RFC 8554 / 9858)
def lms_struct(n, w, h, msglen=128):
    """Bir L1 LMS dogrulamasinin hash cagri / blok yapisi ve zincir toplami dagilimi."""
    M = 2 ** w - 1; u = math.ceil(8 * n / w)
    v = math.ceil((math.floor(math.log2(u * M)) + 1) / w); ls = 16 - v * w; p = u + v
    d = np.zeros(1); d[0] = 1.0; unit = np.full(M + 1, 1.0 / (M + 1))
    for _ in range(u):
        d = np.convolve(d, unit)
    def ck(s):
        c = (s << ls) & 0xFFFF
        return sum(M - ((c >> (16 - w * (j + 1))) & M) for j in range(v))
    S = np.arange(len(d)); chains = np.array([s + ck(s) for s in S])
    # dogrulamada zincir adimi = p*(2^w-1) - imzadaki basamak toplami: ck() zaten tamamlayici verir
    blk = lambda b: math.ceil((b + 9) / 64)
    fixed_blocks = blk(22 + n + msglen) + blk(22 + p * n) + blk(22 + n) + h * blk(22 + 2 * n)
    fixed_calls = 1 + 1 + 1 + h                 # Q, K, yaprak, h ic dugum
    return dict(chain_pmf=(chains, d), step_blocks=blk(23 + n),
                fixed_blocks=fixed_blocks, fixed_calls=fixed_calls, p=p)

FIT = {}                                       # aile basina insns = b0 + b1 * compr  (Asama 2)
def load_fit():
    D = pd.read_csv(OUT + "lms_sweep_per_signature.csv")
    for fam, dd in D.groupby("family"):
        b1, b0 = np.polyfit(dd.model_compr, dd.insns, 1)
        FIT[fam] = (b0, b1)
    return D

# ------------------------------------------------------------ (1) CryptoCell-310 senaryolari
# DevZone: 4123 B mesaj, yazilim 4.7413 ms, CC310 0.1596 ms [K, kullanici]; 65 SHA-256 blogu [H]
CC_T_BLOCK = 0.1596e-3 / math.ceil((4123 + 9) / 64)        # ~2.46 us / blok, iyimser ust sinir
CC_C0 = [5e-6, 20e-6, 50e-6]                               # [S] cagri basina sabit maliyet (API, DMA, init/final)

def verify_time(fam, n, w, h, chains, scen, c0=0.0, cpi=CPI):
    """chains: zincir adimi sayisi (dizi). Donus: saniye."""
    st = lms_struct(n, w, h)
    b0, b1 = FIT[fam]
    blocks = st["fixed_blocks"] + chains * st["step_blocks"]
    calls = st["fixed_calls"] + chains
    if scen == "sw":
        return (b0 + b1 * blocks) * cpi / F
    # hizlandirici: hash disi is = sabit terim b0 (eldeki en iyi tahmin) [S];
    # sha sikistirmasinin tamami donanima gider; ihtiyatli senaryoda cagri basina c0 eklenir
    return b0 * cpi / F + blocks * CC_T_BLOCK + calls * c0

def chain_quantile(n, w, h, q):
    ch, pm = lms_struct(n, w, h)["chain_pmf"]
    o = np.argsort(ch); c = np.cumsum(pm[o])
    return ch[o][np.searchsorted(c, q)]

L1SETS = [("s192_l1h10w1", "SHA256/192", 24, 1, 10), ("s192_l1h10w2", "SHA256/192", 24, 2, 10),
          ("s192_l1h10w4", "SHA256/192", 24, 4, 10), ("s192_l1h10w8", "SHA256/192", 24, 8, 10),
          ("s192_l1h15w8", "SHA256/192", 24, 8, 15),
          ("s256_l1h10w1", "SHA256/256", 32, 1, 10), ("s256_l1h10w2", "SHA256/256", 32, 2, 10),
          ("s256_l1h10w4", "SHA256/256", 32, 4, 10), ("s256_l1h10w8", "SHA256/256", 32, 8, 10),
          ("s256_l1h15w8", "SHA256/256", 32, 8, 15)]

def cryptocell_table():
    G = pd.read_csv(OUT + "lms_sweep_summary.csv").set_index("tag")
    rows = []
    for tag, fam, n, w, h in L1SETS:
        ch_m = (lms_struct(n, w, h)["chain_pmf"][0] * lms_struct(n, w, h)["chain_pmf"][1]).sum()
        ch_q = chain_quantile(n, w, h, 0.999)
        r = dict(tag=tag, family=fam, W=w, H=h, sig_B=int(G.loc[tag, "sig_B"]))
        for scen, c0 in [("sw", 0)] + [("cc_opt", 0.0)] + [(f"cc_c0_{int(c*1e6)}us", c) for c in CC_C0]:
            s = "sw" if scen == "sw" else "cc"
            tm = verify_time(fam, n, w, h, np.array(ch_m), s, c0)
            tq = verify_time(fam, n, w, h, np.array(ch_q), s, c0)
            r[f"{scen}_ms_mean"] = float(tm) * 1e3; r[f"{scen}_ms_q999"] = float(tq) * 1e3
            r[f"{scen}_mJ_q999"] = float(tq) * I_CPU * V * 1e3      # [S] CC310 ek akimi dahil degil
        rows.append(r)
    return pd.DataFrame(rows)

# ------------------------------------------------------------ (2)+(3) aktarim
MLDSA = [("mldsa44", 2420), ("mldsa65", 3309)]               # [K] FIPS 204 imza boyutlari
QIU_MLDSA65 = dict(ms_mean=37.765, mJ_mean=0.910)           # [K] Qiu 2026, nRF52840 64 MHz, ortalama

def transfer_runs(reps=10000, seed=2026):
    G = pd.read_csv(OUT + "lms_sweep_summary.csv").set_index("tag")
    items = [(t, int(G.loc[t, "sig_B"])) for t, *_ in L1SETS] + MLDSA
    rows = []
    for burst in [3.0, 4.0, 8.0]:
        sim3.Loss.BURST = burst
        for p in [0.01, 0.02, 0.05, 0.1, 0.2]:
            for model in (["bern", "ge"] if burst == 3.0 else ["ge"]):
                for blk in [32, 64]:
                    for item, nb in items:
                        rng = np.random.default_rng([seed, int(burst), int(p * 1000), blk, nb, model == "ge"])
                        r = sim3.sim_A(nb, blk, model, p, reps, rng)
                        rows.append(dict(scenario=f"A_{blk}B", item=item, bytes=nb, model=model,
                                         burst=burst if model == "ge" else np.nan, p=p,
                                         complete=r["complete"], units=r["units"],
                                         tx_frames=r["tx_frames"], retx=r["tx_frames"] - r["units"],
                                         radio_mJ_A1=r["radio_mJ"], radio_mJ_A2w=r["radio_mJ_A2w"],
                                         time_s=r["time_s"]))
                if p in (0.05, 0.1):
                    for item, nb in items:
                        rng = np.random.default_rng([seed, int(burst), int(p * 1000), 7, nb, model == "ge"])
                        r = sim3.sim_B2(nb, "DR5", "A", "ge", p, reps, rng)
                        rows.append(dict(scenario="B2_DR5_classA", item=item, bytes=nb, model="ge",
                                         burst=burst, p=p, complete=r["complete"], units=r["units"],
                                         tx_frames=r["tx_frames"], retx=r["tx_frames"] - r["units"],
                                         radio_mJ_A1=r["radio_mJ"], radio_mJ_A2w=np.nan,
                                         time_s=r["time_s"]))
    sim3.Loss.BURST = 3.0
    return pd.DataFrame(rows)

# ------------------------------------------------------------ (4) kesintili pencere
def window_model(cc=None, mus_ms=(10, 20, 50, 100, 200, 500, 1000, 2000), fixed_ms=(10, 25, 50, 100, 200, 300)):
    """Tv dagilimi: analitik zincir dagilimindan (L1 setler), yazilim SHA (veya cc senaryosu).
    Sabit D: bir imza ya her zaman sigar ya hic sigmaz (ayni imza, ayni Tv) -> P = F_Tv(D).
    Ustel D (her acilista bagimsiz, ortalama mu) [S]: P = E[exp(-Tv/mu)],
    E[N] = E[exp(Tv/mu)] (imzaya kosullu ortalama), beklenen CPU suresi = mu*(exp(Tv/mu)-1)."""
    rows = []
    for tag, fam, n, w, h in L1SETS:
        ch, pm = lms_struct(n, w, h)["chain_pmf"]
        tv = verify_time(fam, n, w, h, ch.astype(float), "sw")
        for D in fixed_ms:
            rows.append(dict(tag=tag, W=w, n=n, H=h, D_model="fixed", D_ms=D,
                             P_success=float(pm[tv <= D / 1e3].sum()), EN=np.nan, E_cpu_mJ=np.nan))
        for mu in mus_ms:
            m = mu / 1e3
            with np.errstate(over="ignore"):
                ps = float((pm * np.exp(-tv / m)).sum())
                en = float((pm * np.exp(tv / m)).sum())
                tcpu = float((pm * m * np.expm1(tv / m)).sum())
            rows.append(dict(tag=tag, W=w, n=n, H=h, D_model="exp", D_ms=mu,
                             P_success=ps, EN=en, E_cpu_mJ=tcpu * I_CPU * V * 1e3))
    return pd.DataFrame(rows)
