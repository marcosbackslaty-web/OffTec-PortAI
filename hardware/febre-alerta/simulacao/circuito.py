"""Confere o circuito: erro do NTC (a partir do SPICE), resolução, autoaquecimento,
limites dos pinos e orçamento de energia/bateria. Gera resultados/circuito.png."""
import math, numpy as np, matplotlib
matplotlib.use('Agg'); import matplotlib.pyplot as plt

# ---------- 1) NTC: SPICE -> fórmula do firmware ----------
RF, R25, B = 10000, 10000, 3950           # valores NOMINAIS usados no firmware
def t_fw(code):                           # mesma conta do firmware (16 médias)
    x = code / 4095; r = RF * x / (1 - x)
    return 1 / (1 / 298.15 + math.log(r / R25) / B) - 273.15
dados = np.loadtxt('spice_dc.dat')
print('== NTC (SPICE: GPIO 100 Ω típico / 800 Ω pior caso) ==')
for rg in (100, 800):
    d = dados[dados[:, 0] == rg]
    T, code = d[:, 1], d[:, 4]
    tf = np.array([t_fw(c) for c in code]); err = tf - T
    i365 = np.interp(36.5, T, err)        # calibração de 1 ponto em 36,5 °C
    faixa = (T >= 35) & (T <= 42)
    print(f'  RGPIO={rg:4d} Ω: erro sem calibrar {err[faixa].min():+.2f}…{err[faixa].max():+.2f} °C;'
          f' após CAL em 36,5: {(err-i365)[faixa].min():+.3f}…{(err-i365)[faixa].max():+.3f} °C')
d = dados[dados[:, 0] == 100]
sens = -np.gradient(d[:, 4], d[:, 1])     # códigos por °C
s37 = np.interp(37, d[:, 1], sens)
print(f'  sensibilidade em 37 °C: {s37:.1f} códigos/°C -> {1/s37:.3f} °C por código;'
      f' com 16 médias e ruído de 1,5 LSB: ~{1.5/math.sqrt(16)/s37:.3f} °C')
# tolerância das peças (sem calibrar) — Monte Carlo
rng = np.random.default_rng(1)
def t_real_para_fw(T, rf, r25, b, rg=100):
    r = r25 * math.exp(b * (1 / (T + 273.15) - 1 / 298.15)); v = r / (rg + rf + r)
    return t_fw(v * 4095)
errs = []
for _ in range(2000):
    rf = RF * (1 + rng.uniform(-.01, .01)); r25 = R25 * (1 + rng.uniform(-.01, .01)); b = B * (1 + rng.uniform(-.01, .01))
    e36 = t_real_para_fw(36.5, rf, r25, b); e40 = t_real_para_fw(40, rf, r25, b)
    errs.append((e36 - 36.5, (e40 - 40) - (e36 - 36.5)))
errs = np.array(errs)
print(f'  tolerância 1 % (R_FIXO, R25, β), sem CAL: erro até ±{np.abs(errs[:,0]).max():.2f} °C;'
      f' após CAL em 36,5, erro em 40 °C até ±{np.abs(errs[:,1]).max():.3f} °C')
# autoaquecimento
I = 3.3 / (100 + RF + 5930); P = I**2 * 5930
dc = 3e-3 / 2.0
print(f'  autoaquecimento: {P*1e3:.3f} mW com divisor ligado; duty {dc*100:.2f} % -> '
      f'{P*dc/1.5e-3*1000:.4f} m°C (ligado direto seria {P/1.5e-3:.3f} °C, δ≈1,5 mW/°C)')
print(f'  corrente de pico no D2: {I*1e6:.0f} µA (limite do pino ~2 mA em drive padrão) OK')

# ---------- 2) energia ----------
# Valores TÍPICOS de datasheet / medições publicadas — estimativa, não medida.
cargas = [  # nome, mA, fração do tempo
    ('nRF52840 BLE conectado (intervalo ~45 ms)', 0.10, 1),
    ('CPU acordando (laço 2 ms + I²C do IMU 50 Hz)', 3.3, 0.035),
    ('IMU LSM6DS3TR-C só acel. 104 Hz', 0.16, 1),
    ('Divisor NTC (3 ms a cada 2 s)', 0.12, 3e-3 / 2),
    ('Divisor de bateria (VBAT_ENABLE LOW)', 0.0026, 1),
    ('LED (piscada 40 ms / 5 s)', 1.5, 0.008),
    ('Regulador + quiescente da placa', 0.005, 1),
]
# MAX30102 (datasheet): ~0,6 mA do chip + LEDs 6,4 mA × (100 Hz × 411 µs) × 2 LEDs ≈ 1,1 mA medindo;
# 0,7 µA em shutdown. O firmware mede 20 s a cada 60 s (33 %, confirmado na simulação).
MAX_ON = 0.6 + 2 * 6.4 * 100 * 411e-6
base = sum(ma * f for _, ma, f in cargas)
print('\n== Energia (estimativa) ==')
for n, ma, f in cargas: print(f'  {n:48s} {ma*f*1000:7.1f} µA')
print(f'  {"MAX30102 medindo (contínuo)":48s} {MAX_ON*1000:7.1f} µA')
cen = {'sem sensor de pulso': base,
       'MAX30102 20 s/60 s (firmware)': base + MAX_ON / 3,
       'MAX30102 sempre ligado': base + MAX_ON,
       'SP-01 20 s/60 s (comparação)': base + 4.0 / 3}
CAPS = (80, 150, 1100)
for cap in CAPS:
    for n, i in cen.items():
        h = cap * 0.8 / i                  # 80 % da capacidade útil
        print(f'  {cap:4d} mAh, {n:31s}: {i:5.2f} mA -> {h:7.0f} h ({h/24:5.1f} dias)')
print('\n== Recarga pelo XIAO (carregador interno) ==')
for cap in CAPS:
    print(f'  {cap:4d} mAh: {cap/50*1.2:5.1f} h a 50 mA (padrão) | {cap/100*1.2:5.1f} h a 100 mA')

# ---------- figura ----------
fig, ax = plt.subplots(1, 2, figsize=(13, 4.6))
for rg, cor in ((100, '#2563eb'), (800, '#d97706')):
    d = dados[dados[:, 0] == rg]; tf = np.array([t_fw(c) for c in d[:, 4]])
    err = tf - d[:, 1]; ax[0].plot(d[:, 1], err - np.interp(36.5, d[:, 1], err), 'o-', color=cor,
                                   label=f'GPIO {rg} Ω (após CAL em 36,5 °C)')
ax[0].axhspan(-0.1, 0.1, color='#1f9d55', alpha=.12, label='±0,1 °C')
ax[0].set(xlabel='temperatura real (°C)', ylabel='erro do firmware (°C)', title='NTC: erro após calibração (SPICE)')
ax[0].legend(fontsize=8); ax[0].grid(alpha=.3)
nomes = list(cen); y = np.arange(len(nomes)); larg = 0.26
cores = {80: '#bfdbfe', 150: '#60a5fa', 1100: '#1d4ed8'}
for k, cap in enumerate(CAPS):
    hs = [cap * 0.8 / cen[n] for n in nomes]
    ax[1].barh(y + (k - 1) * larg, hs, larg, color=cores[cap], label=f'LiPo {cap} mAh')
    for yy, h in zip(y + (k - 1) * larg, hs):
        ax[1].text(h * 1.05, yy, f'{h:.0f} h' if h < 72 else f'{h/24:.0f} dias', va='center', fontsize=7)
ax[1].set_xscale('log'); ax[1].set_xlim(5, 6000)
ax[1].axvline(12, color='#dc2626', ls='--', lw=1); ax[1].text(12.5, len(nomes) - .45, '1 noite', color='#dc2626', fontsize=8)
ax[1].set_yticks(y, nomes, fontsize=8); ax[1].set(xlabel='horas de autonomia (escala log, estimativa)', title='Bateria com MAX30102')
ax[1].legend(fontsize=8, loc='lower right'); ax[1].grid(alpha=.3, axis='x')
plt.tight_layout(); plt.savefig('resultados/circuito.png', dpi=130)
