"""Gráficos dos cenários simulados (resultados/*.csv -> resultados/*.png)."""
import csv, matplotlib
matplotlib.use('Agg'); import matplotlib.pyplot as plt
def ler(n):
    with open(f'resultados/{n}.csv') as f:
        r = list(csv.DictReader(f))
    return {k: [x[k] if k == 'mov' else float(x[k]) for x in r] for k in r[0]}
def marca(ax, d, bit, cor, nome, y, esc=1):
    on = False
    for t, a in zip([x * esc for x in d['t_min']], d['alertas']):
        if int(a) & bit and not on: ax.axvline(t, color=cor, ls=':', lw=1.5); ax.text(t + 1, y, nome, color=cor, fontsize=8, rotation=90, va='bottom')
        on = bool(int(a) & bit)

fig, axs = plt.subplots(2, 3, figsize=(17, 8), gridspec_kw={'height_ratios': [3, 1.6]}, sharex='col')
for k, (n, tit) in enumerate((('febre_axila', 'Febre — sensor na AXILA'), ('febre_pulso', 'Febre — sensor no PULSO'),
                   ('cobertor_pulso', 'Sem febre, cobertor no pulso (t=120 min)'))):
    ax = axs[0][k]; d = ler(n); m = [i for i, t in enumerate(d['t_min']) if t > 6]
    sel = lambda c: [d[c][i] for i in m]
    ax.plot(sel('t_min'), sel('central'), color='#dc2626', lw=2, label='temperatura central (real)')
    ax.plot(sel('t_min'), sel('axila'), color='#f59e0b', lw=1.2, label='axila (real)')
    ax.plot(sel('t_min'), sel('t_est_fw'), color='#2563eb', lw=2, label='estimada pela pulseira')
    ax.axhline(38, color='#999', lw=.8, ls='--')
    marca(ax, d, 2, '#d97706', 'SUBIDA', 40.3); marca(ax, d, 1, '#7c3aed', 'FEBRE', 40.3); marca(ax, d, 4, '#b91c1c', 'ALTA', 40.3)
    ax.set(title=tit, ylim=(35.5, 40.5)); ax.grid(alpha=.3)
    bx = axs[1][k]
    bx.plot(d['t_min'], d['bpm_real'], color='#9ca3af', lw=2, label='pulso real')
    t2 = [t for t, b in zip(d['t_min'], d['bpm_fw']) if b > 0]; b2 = [b for b in d['bpm_fw'] if b > 0]
    bx.plot(t2, b2, '.', color='#7c3aed', ms=3, label='MAX30102 (bpm)')
    bx.set(xlabel='minutos', ylim=(100, 145)); bx.grid(alpha=.3)
axs[0][0].set_ylabel('°C'); axs[0][0].legend(fontsize=8, loc='lower right')
axs[1][0].set_ylabel('bpm'); axs[1][0].legend(fontsize=8, loc='upper left')
axs[1][1].text(3, 103, 'o pulso sobe ~10 bpm/°C mesmo com a pele do pulso fria', fontsize=8, color='#5d6672', va='bottom')
plt.tight_layout(); plt.savefig('resultados/febre.png', dpi=120)

d = ler('movimento')
fig, (ax, sx) = plt.subplots(2, 1, figsize=(14, 7), sharex=True, gridspec_kw={'height_ratios': [2, 1.3]})
cores = {'virar_no_sono': '#93c5fd', 'choro_esperneando': '#fcd34d', 'balanco': '#a7f3d0', 'tapinhas': '#c4b5fd',
         'colo_pulando': '#fdba74', 'convulsao': '#fca5a5'}
t = [x * 60 for x in d['t_min']]
ini = None
for i, mv in enumerate(d['mov'] + ['fim']):
    if i == 0 or mv != d['mov'][i - 1]:
        if ini is not None and d['mov'][ini] in cores:
            ax.axvspan(t[ini], t[i - 1], color=cores[d['mov'][ini]], alpha=.6)
            ax.text((t[ini] + t[i - 1]) / 2, 112, d['mov'][ini].replace('_', ' '), ha='center', fontsize=9)
        ini = i
ax.plot(t, d['conv_seg'], color='#1b1f24', lw=2, label='contador de ritmo (s)')
ax.axhline(10, color='#dc2626', ls='--', lw=1); ax.text(5, 12, 'alarme CONVULSÃO (10)', color='#dc2626', fontsize=8)
marca(ax, d, 16, '#dc2626', 'ALARME', 95, esc=60)
sx.plot(t, d['spo2_real'], color='#9ca3af', lw=2, label='SpO₂ real (modelo)')
ts = [x for x, v in zip(t, d['spo2_fw']) if v > 0]; vs = [v for v in d['spo2_fw'] if v > 0]
sx.plot(ts, vs, '.', color='#dc2626', ms=4, label='MAX30102 (SpO₂)')
for x, v in zip(t, d['spo2_fw']):
    if v == 0: sx.plot([x], [83.5], '|', color='#d1d5db', ms=6)
sx.text(5, 84.3, 'traços cinza = sem leitura (movimento ou sensor desligado no ciclo)', fontsize=8, color='#6b7280')
sx.set(ylabel='SpO₂ (%)', xlabel='segundos', ylim=(83, 100)); sx.grid(alpha=.3); sx.legend(fontsize=8, loc='lower right')
ax.set(ylabel='segundos de movimento rítmico', ylim=(0, 125), title='Detector de convulsão (acelerômetro) — alarme quando passa da linha vermelha')
ax.grid(alpha=.3); plt.tight_layout(); plt.savefig('resultados/movimento.png', dpi=120)
print('ok')
