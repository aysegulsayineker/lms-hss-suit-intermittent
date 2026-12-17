"""
Asama 3: LMS/HSS imza boyutunun kayipli bag uzerinden aktarim maliyeti
ve cihazda dogrulama maliyeti ile birlikte degerlendirilmesi.

Senaryolar
  A  : IEEE 802.15.4 + 6LoWPAN + CoAP Block2 (CON istek, piggyback yanit),
       blok 32 B (tek cerceve) ve 64 B (iki 6LoWPAN parcasi). MAC ACK kapali.
  B1 : LoRaWAN TS004 benzeri multicast + ideal FEC (N+k parcadan herhangi N'i).
       Class C cihaz, M kaynak parcayi alana kadar dinler.
  B2 : LoRaWAN + SCHC ACK-Always tekli yayin; her parca icin bir uplink
       (ACK/istek) ve bir downlink. Class A ve Class C.

Isaretler: [K] kaynak, [H] kaynaktan hesap, [S] secim (Asama3_Varsayimlar_Tablosu.md)
"""
import math
import numpy as np

# ------------------------------------------------------------------ sabitler
V_SUPPLY = 3.0                       # [S] Nordic olcum kosulu DCDC 3 V
F_CPU = 64e6                         # [K] nRF52840
I_CPU = 52e-6 * 64                   # [K] 52 uA/MHz -> 3.33 mA
I_154_TX, I_154_RX = 6.40e-3, 6.53e-3  # [K] IRADIO_TX5 / IRADIO_RX2 (HFXO, DC/DC)
I_SX_TX, I_SX_RX = 28e-3, 10.3e-3    # [K] SX1276: RFO 13 dBm / LoRa RX band1 BW125
R_ATTEMPTS = 5                       # [H] 1 + MAX_RETRANSMIT (RFC 7252)
ACK_TIMEOUT, ACK_RF = 2.0, 1.5       # [K] RFC 7252

# 802.15.4
BITRATE_154 = 250e3                  # [K]
PHY_HDR = 6                          # [S] preamble 4 + SFD 1 + PHR 1 (IEEE 802.15.4 O-QPSK)
MAC_OVH = 127 - 81                   # [K] RFC 4944: 81 B kalir -> 46 B MAC+guvenlik
REQ_UPPER = 3 + 7 + 4 + 2 + 3 + 4    # [H/S] IPHC+CID, UDP NHC(5683), CoAP hdr, token 2,
                                     #       Uri-Path "fw" (3 B, [S]), Block2 (4 B)
RESP_HDR = 21                        # [H] tablo 1a
T_TURN = 0.005                       # [S] sunucu yanit gecikmesi
T_GUARD = 0.001                      # [S] A2 RX penceresi koruma payi
I_SLEEP = 3.16e-6                    # [K] ION_RAMON_RTC: System ON, 256 kB RAM, RTC ile uyanma
T_RAMP_TX = 130e-6                   # [K] t_TXEN, IEEE 802.15.4 (varsayilan ramp-up)
T_TURN_TXRX = 40e-6                  # [K] en fazla TX->RX gecisi, IEEE 802.15.4
T_HFXO = 400e-6                      # [S] HFXO baslama; errata 68'deki 400 us esigi ust sinir olarak

def t154(upper):
    return (PHY_HDR + MAC_OVH + upper) * 8 / BITRATE_154

def frames_resp(block):
    """802.15.4 cerceve ust-katman boyutlari (her biri <= 81 B)."""
    dg = RESP_HDR + block
    if dg <= 81:
        return [dg]
    first = 4 + ((81 - 4) // 8) * 8          # [K] FRAG1 4 B, 8 B katlari
    rest = dg - (first - 4)
    out = [first]
    while rest > 0:
        take = min(rest, ((81 - 5) // 8) * 8)
        out.append(5 + take); rest -= take   # [K] FRAGN 5 B
    return out

# LoRa
DR = {"DR0": dict(sf=12, N=51), "DR5": dict(sf=7, N=222)}   # N: RP002 [K], PDF ile teyit edilecek
LORA_HDR = 13                         # [H] MHDR1 + FHDR7 + FPort1 + MIC4
TS004_HDR = 3                         # [S] DataFragment CID 1 + index 2 (TS004 okunmadi)
SCHC_HDR = 2                          # [S] RuleID 8 bit + W/FCN, bayta yuvarlandi
SCHC_ACK_FRM = 2                      # [S] uplink ACK FRMPayload
DC_DEV, DC_GW = 0.01, 0.10            # [K] varsayilan kanallar %1, RX2 P bandi %10
RX_WIN_SYM = 8                        # [S] bos RX penceresi: 8 sembol, iki pencere

def toa(pl, sf, bw=125e3, cr=1, crc=True, npre=8):
    de = 1 if (sf >= 11 and bw == 125e3) else 0
    tsym = 2 ** sf / bw
    n = 8 + max(math.ceil((8 * pl - 4 * sf + 28 + 16 * crc) / (4 * (sf - 2 * de))) * (cr + 4), 0)
    return (npre + 4.25) * tsym + n * tsym, tsym

# ------------------------------------------------------------------ kayip
class Loss:
    """Paylasilan kanal durumu (rep basina). model: 'bern' veya 'ge'.
    GE: Bad durumda kayip olasiligi 1, Good'da 0; ortalama burst = BURST."""
    BURST = 3.0                                          # [S] onayli
    def __init__(self, model, p, reps, rng):
        self.m, self.p, self.rng = model, p, rng
        if model == "ge" and p > 0:
            self.r = 1.0 / self.BURST
            self.q = p * self.r / (1 - p)
            self.bad = rng.random(reps) < p              # duragan dagilimdan basla
    def draw(self, mask):
        """mask'li rep'ler icin bir cerceve gonderir; kayip mi? (bool dizisi)"""
        n = mask.size
        if self.p == 0:
            return np.zeros(n, bool)
        if self.m == "bern":
            return (self.rng.random(n) < self.p) & mask
        u = self.rng.random(n)
        nb = np.where(self.bad, u >= self.r, u < self.q)  # gecis
        self.bad = np.where(mask, nb, self.bad)
        return self.bad & mask
    def mix(self, mask):
        """Uzun bir bekleme (CoAP zaman asimi, saniyeler) sonrasinda kanal durumunu
        duragan dagilimdan yeniden ceker: bekleme, ortalama burst suresinden cok uzun [S]."""
        if self.m == "ge" and self.p > 0:
            self.bad = np.where(mask, self.rng.random(mask.size) < self.p, self.bad)

# ------------------------------------------------------------------ senaryo A
def sim_A(nbytes, block, model, p, reps, rng, t_turn=None):
    """A1 (always-on) ve A2 (sleepy) ayni kayip dizisinden hesaplanir.
    A1: zaman asimi boyunca RX acik.  A2: istekten sonra T_TURN + yanit yayini + T_GUARD
    suren tek bir RX penceresi; yanit gelmezse radyo uyur, CoAP zamanlayicisi isler."""
    nblk = math.ceil(nbytes / block)
    resp = frames_resp(block)
    t_req = t154(REQ_UPPER); t_resp = [t154(u) for u in resp]
    t_turn = T_TURN if t_turn is None else t_turn
    succ_t = t_turn + sum(t_resp)
    win_a2 = succ_t + T_GUARD
    L = Loss(model, p, reps, rng)
    blk = np.zeros(reps, int); att = np.zeros(reps, int)
    alive = np.ones(reps, bool); done = np.zeros(reps, bool)
    n_tx = np.zeros(reps); n_ok = np.zeros(reps); n_fail = np.zeros(reps)
    t_to = np.zeros(reps); t_tot = np.zeros(reps)
    while True:
        act = alive & ~done
        if not act.any():
            break
        lost = L.draw(act)                     # istek
        ok = act & ~lost
        n_tx += act
        for tr in t_resp:                      # yanit cerceveleri yalnizca istek ulastiysa gider
            lr = L.draw(ok)
            ok = ok & ~lr
        fail = act & ~ok
        to = ACK_TIMEOUT * (1 + (ACK_RF - 1) * rng.random(reps)) * (2.0 ** att)
        n_ok += ok; n_fail += fail
        t_to += np.where(fail, to, 0)
        t_tot += np.where(ok, t_req + succ_t, np.where(act, t_req + to, 0))
        L.mix(fail)                            # zaman asimindan sonra kanal karisir
        blk += ok; att = np.where(ok, 0, att + act)
        done |= blk >= nblk
        alive &= ~(fail & (att >= R_ATTEMPTS))
    e_tx = n_tx * t_req * I_154_TX
    e_a1 = (e_tx + (n_ok * succ_t + t_to) * I_154_RX) * V_SUPPLY
    e_a2 = (e_tx + (n_ok * succ_t + n_fail * win_a2) * I_154_RX) * V_SUPPLY
    # A2 + uyanma ve uyku: her denemede HFXO baslar (CPU akimi), TX ramp-up, TX->RX gecisi;
    # aradaki surede uyku akimi.  [K] akim/sure degerleri, [S] HFXO suresi ve rampa akimlari
    n_att = n_ok + n_fail
    e_wake = n_att * (T_HFXO * I_CPU + T_RAMP_TX * I_154_TX + T_TURN_TXRX * I_154_RX)
    t_active = n_att * (T_HFXO + T_RAMP_TX + t_req + T_TURN_TXRX) + n_ok * succ_t + n_fail * win_a2
    e_sleep = np.clip(t_tot - t_active, 0, None) * I_SLEEP
    e_a2w = e_a2 + (e_wake + e_sleep) * V_SUPPLY
    m = lambda x: x[done].mean() if done.any() else np.nan
    return dict(units=nblk, frames_per_unit=1 + len(resp), complete=done.mean(),
                tx_frames=m(n_tx), time_s=m(t_tot),
                radio_mJ=m(e_a1) * 1e3, radio_mJ_A2=m(e_a2) * 1e3, radio_mJ_A2w=m(e_a2w) * 1e3,
                wake_mJ=m(e_wake * V_SUPPLY) * 1e3, sleep_mJ=m(e_sleep * V_SUPPLY) * 1e3,
                radio_mJ_all=e_a1.mean() * 1e3, rx_window_A2_ms=win_a2 * 1e3)

# ------------------------------------------------------------------ senaryo B1
def sim_B1(nbytes, dr, model, p, reps, rng, target=0.99):
    sf, N = DR[dr]["sf"], DR[dr]["N"]
    F = N - TS004_HDR
    M = math.ceil(nbytes / F)
    t_dn, _ = toa(N + LORA_HDR, sf, crc=False)          # [S] downlink CRC yok
    period = t_dn / DC_GW
    L = Loss(model, p, reps, rng)
    got = np.zeros(reps, int); sent = np.zeros(reps, int)
    need = np.full(reps, -1)
    cap = int(M * 20 + 50)
    k = 0
    while (need < 0).any() and k < cap:
        act = need < 0
        lost = L.draw(act)
        got += act & ~lost; sent += act
        newly = act & (got >= M)
        need[newly] = sent[newly]
        k += 1
    finished = need > 0
    need_q = np.quantile(np.where(finished, need, cap), target)
    kred = int(max(need_q - M, 0))
    listen_t = np.where(finished, need, cap) * period         # Class C: M'yi alana kadar dinler
    return dict(units=M, redundancy_k=kred, redundancy_pct=100 * kred / M,
                gw_airtime_s=(M + kred) * t_dn, session_s=(M + kred) * period,
                complete=np.mean(np.where(finished, need, cap) <= M + kred),
                radio_mJ=(listen_t.mean() * I_SX_RX * V_SUPPLY) * 1e3,
                time_s=listen_t.mean())

# ------------------------------------------------------------------ senaryo B2
def sim_B2(nbytes, dr, cls, model, p, reps, rng):
    sf, N = DR[dr]["sf"], DR[dr]["N"]
    F = N - SCHC_HDR
    nfr = math.ceil(nbytes / F)
    t_dn, tsym = toa(N + LORA_HDR, sf, crc=False)
    t_up, _ = toa(LORA_HDR + SCHC_ACK_FRM, sf, crc=True)
    cycle = max(t_up / DC_DEV, t_dn / DC_GW)           # gorev cevrimi siniri
    L = Loss(model, p, reps, rng)
    fr = np.zeros(reps, int); att = np.zeros(reps, int)
    alive = np.ones(reps, bool); done = np.zeros(reps, bool)
    n_up = np.zeros(reps); t_rx = np.zeros(reps); t_tot = np.zeros(reps)
    while True:
        act = alive & ~done
        if not act.any():
            break
        lu = L.draw(act); ld = L.draw(act & ~lu)   # downlink yalnizca uplink ulastiysa
        ok = act & ~lu & ~ld
        n_up += act
        t_rx += np.where(ok, t_dn, np.where(act, 2 * RX_WIN_SYM * tsym, 0))
        t_tot += np.where(act, cycle, 0)
        L.mix(act & ~ok)                      # denemeler arasi >= 28 s: kanal karisir [S]
        fr += ok; att = np.where(ok, 0, att + act)
        done |= fr >= nfr
        alive &= ~(act & ~ok & (att >= R_ATTEMPTS))
    if cls == "C":                                     # surekli dinleme
        t_rx = t_tot.copy()
    e = (n_up * t_up * I_SX_TX + t_rx * I_SX_RX) * V_SUPPLY
    return dict(units=nfr, complete=done.mean(),
                tx_frames=n_up[done].mean() if done.any() else np.nan,
                time_s=t_tot[done].mean() if done.any() else np.nan,
                radio_mJ=e[done].mean() * 1e3 if done.any() else np.nan,
                radio_mJ_all=e.mean() * 1e3)

# ------------------------------------------------------------------ analitik kontrol (A, Bernoulli)
def analytic_A(nbytes, block, p):
    nblk = math.ceil(nbytes / block)
    k = 1 + len(frames_resp(block))
    q = 1 - (1 - p) ** k                     # degis-tokus basarisizligi
    if q == 0:
        return dict(complete=1.0, tx_frames=float(nblk))
    comp = (1 - q ** R_ATTEMPTS) ** nblk
    # tamamlanan transferlerde blok basina beklenen deneme (kosullu)
    j = np.arange(1, R_ATTEMPTS + 1)
    pj = (q ** (j - 1)) * (1 - q)
    e_att = (j * pj).sum() / pj.sum()
    return dict(complete=comp, tx_frames=nblk * e_att)

# ------------------------------------------------------------------ dogrulama maliyeti
def verify_table(summary_csv, per_sig_csv, param_csv, tags):
    """Olculen ortalama, 30 imzada gozlenen maksimum ve analitik %99,9 kuyrugu (komut)."""
    import pandas as pd
    G = pd.read_csv(summary_csv); D = pd.read_csv(per_sig_csv)
    rows = []
    for tag in tags:
        g = G[G.tag == tag].iloc[0]; d = D[D.tag == tag]
        fam = d.family.iloc[0]; dd = D[D.family == fam]
        b1, b0 = np.polyfit(dd.model_compr, dd.insns, 1)
        n = 32 if fam == "SHA256/256" else 24; w = int(g.W); h = int(g.H)
        q999 = _compr_quantile(n, w, h, 0.999)
        rows.append(dict(tag=tag, family=fam, W=w, H=h, sig_B=int(g.sig_B),
                         insns_mean=g.insns_mean, insns_obs_max=g.insns_max,
                         insns_q999=b0 + b1 * q999))
    return pd.DataFrame(rows)

def _compr_quantile(n, w, h, q, msglen=128):
    M = 2 ** w - 1; u = math.ceil(8 * n / w)
    v = math.ceil((math.floor(math.log2(u * M)) + 1) / w); ls = 16 - v * w; p = u + v
    d = np.zeros(1); d[0] = 1.0; unit = np.full(M + 1, 1.0 / (M + 1))
    for _ in range(u):
        d = np.convolve(d, unit)
    def ck(s):
        c = (s << ls) & 0xFFFF
        return sum(M - ((c >> (16 - w * (j + 1))) & M) for j in range(v))
    S = np.arange(len(d)); f = np.array([s + ck(s) for s in S])
    order = np.argsort(f); cdf = np.cumsum(d[order])
    chains = f[order][np.searchsorted(cdf, q)]
    blk = lambda b: math.ceil((b + 9) / 64)
    return (blk(22 + n + msglen) + chains * blk(23 + n) + blk(22 + p * n)
            + blk(22 + n) + h * blk(22 + 2 * n))
