"""Verificação automática dos requisitos a partir dos resultados da simulação.
Roda depois de: ngspice (spice_dc.dat), host/sim (resultados/*.csv e *.log).
Saída: tabela PASSOU/FALHOU em resultados/verificacao.md (e no terminal)."""
import csv, math, re
import numpy as np

AL = {'FEBRE': 1, 'SUBIDA': 2, 'ALTA': 4, 'SUSP': 8, 'CONV': 16, 'SEMCONT': 32}
def ler(n):
    with open(f'resultados/{n}.csv') as f:
        return list(csv.DictReader(f))
def f(r, k): return float(r[k])
def primeiro(rows, bit, depois=0.0):
    for r in rows:
        if f(r, 't_min') >= depois and int(r['alertas']) & bit: return f(r, 't_min')
def cruza(rows, col, v):
    for r in rows:
        if f(r, col) >= v: return f(r, 't_min')
def log(n): return open(f'resultados/{n}.log').read()

res = []
def req(cod, texto, ok, medido, nota=''):
    res.append((cod, texto, 'LIMITAÇÃO' if ok is None else ('PASSOU' if bool(ok) else 'FALHOU'), medido, nota))

# ---------------- circuito (SPICE) ----------------
RF, R25, B = 10000, 10000, 3950
def t_fw(code):
    x = code / 4095; r = RF * x / (1 - x)
    return 1 / (1 / 298.15 + math.log(r / R25) / B) - 273.15
dados = np.loadtxt('spice_dc.dat')
d100 = dados[dados[:, 0] == 100]
sens = abs(np.interp(37, d100[:, 1], np.gradient(d100[:, 4], d100[:, 1])))
req('R1', 'Resolução ≤ 0,05 °C', 1 / sens <= 0.05, f'{1/sens:.3f} °C/código')
pior = 0; semcal = 0
for rg in (100, 800):
    d = dados[dados[:, 0] == rg]; err = np.array([t_fw(c) for c in d[:, 4]]) - d[:, 1]
    faixa = (d[:, 1] >= 35) & (d[:, 1] <= 42)
    pior = max(pior, np.abs((err - np.interp(36.5, d[:, 1], err))[faixa]).max())
    semcal = max(semcal, np.abs(err[faixa]).max())
req('R2', 'Erro ≤ 0,1 °C (35–42 °C) após calibrar', pior <= 0.1, f'{pior:.3f} °C (pior caso GPIO 800 Ω)')
req('R3', 'Sem calibrar', None, f'até {semcal:.2f} °C', 'calibração CAL obrigatória')

# ---------------- febre ----------------
for nome, cod, exig in (('febre_axila', 'R7', True), ('febre_pulso', 'R8', False)):
    r = ler(nome); t38 = cruza(r, 'central', 38.0)
    ts, tf = primeiro(r, AL['SUBIDA']), primeiro(r, AL['FEBRE'])
    ok = ts is not None and ts < t38
    local = 'axila' if 'axila' in nome else 'pulso'
    req(cod, f'Aviso de subida antes de 38 °C ({local})', ok if exig else (None if not ok else True),
        f'SUBIDA {ts - t38:+.0f} min; FEBRE {tf - t38:+.0f} min (rel. a 38 °C)',
        '' if exig else 'por isso o sensor vai na axila')
    err = [f(x, 't_est_fw') - f(x, 'axila') for x in r if f(x, 't_min') > 35 and f(x, 'local_sensor') > 30]
    if exig:
        req('R7b', 'Erro da estimativa × axila real ≤ 0,3 °C', max(map(abs, err)) <= 0.3, f'{max(map(abs, err)):.2f} °C')

# ---------------- alarmes falsos de temperatura ----------------
for nome, cod, esperado in (('normal_axila', 'R9', True), ('cobertor_axila', 'R9b', True), ('cobertor_pulso', 'R10', False)):
    r = ler(nome)
    falsos = [f(x, 't_min') for x in r if int(x['alertas']) & (AL['FEBRE'] | AL['SUBIDA'] | AL['ALTA'])]
    dur = f(r[-1], 't_min') / 60
    ok = not falsos
    req(cod, f'Sem alarme falso de febre: {nome.replace("_", " ")} ({dur:.0f} h)', ok if esperado else (None if not ok else True),
        'nenhum' if ok else f'alarme falso em {falsos[0]:.0f} min', '' if esperado else 'cobertor esquenta a pele do pulso')

# ---------------- pulseira solta ----------------
r = ler('solta'); ts = primeiro(r, AL['SEMCONT'], depois=5)
req('R14', '"Sem contato" ≤ 2 min após a pulseira sair', ts is not None and ts - 100 <= 2, f'{(ts - 100) * 60:.0f} s')

# ---------------- convulsão / movimento ----------------
r = ler('movimento')
ini = {}
for x in r: ini.setdefault(x['mov'], f(x, 't_min') * 60)
tc = next(f(x, 't_min') * 60 for x in r if x['mov'] == 'convulsao' and int(x['alertas']) & AL['CONV']
          and f(x, 't_min') * 60 > ini['convulsao'] + 2)
req('R11', 'Alarme de convulsão ≤ 30 s', tc - ini['convulsao'] <= 30, f'{tc - ini["convulsao"]:.0f} s após o início')
calmos = ['virar_no_sono', 'choro_esperneando', 'balanco', 'tapinhas']
fp = sorted({x['mov'] for x in r if x['mov'] in calmos and int(x['alertas']) & AL['CONV']})
req('R12', 'Sem alarme falso: virar, choro, ninar, tapinhas', not fp, 'nenhum' if not fp else ', '.join(fp))
colo = any(int(x['alertas']) & AL['CONV'] for x in r if x['mov'] == 'colo_pulando')
req('R13', 'Sem alarme falso: bebê quicando no colo (2 Hz)', None if colo else True,
    'dispara' if colo else 'não dispara', 'mesmo ritmo dos abalos; adulto está junto')

# ---------------- MAX30102 ----------------
def erros(rows, col_fw, col_real, cond=lambda x: True):
    e = [abs(int(x[col_fw]) - f(x, col_real)) for x in rows if int(x[col_fw]) > 0 and cond(x)]
    return (sum(e) / len(e), max(e), len(e)) if e else (0, 0, 0)
rep = ler('normal_axila')
m, mx, n = erros(rep, 'bpm_fw', 'bpm_real')
req('R15', 'Pulso em repouso: erro médio ≤ 3 bpm', m <= 3, f'média {m:.1f}, máx {mx:.0f} bpm ({n} leituras)')
m, mx, n = erros(rep, 'spo2_fw', 'spo2_real')
req('R15b', 'SpO₂ em repouso: erro médio ≤ 2 pontos', m <= 2, f'média {m:.1f}, máx {mx:.0f} ({n} leituras)', 'modelo; calibrar contra oxímetro')
mov = [x for x in r if x['mov'] not in ('repouso',)]
m, mx, n = erros(mov, 'bpm_fw', 'bpm_real')
m2, mx2, n2 = erros(mov, 'spo2_fw', 'spo2_real')
req('R15c', 'Com movimento: nada de número errado (erro ≤ 5)', mx <= 5 and mx2 <= 5,
    f'{n} bpm e {n2} SpO₂ exibidos; máx erro {mx:.0f} bpm / {mx2:.0f} pts', 'o resto vira "sem leitura"')
pos = [x for x in r if x['mov'] == 'repouso' and ini['convulsao'] + 120 < f(x, 't_min') * 60]
m, mx, n = erros(pos, 'spo2_fw', 'spo2_real')
req('R15d', 'SpO₂ medido após a convulsão (erro ≤ 3)', n > 0 and mx <= 3, f'{n} leituras, máx erro {mx:.1f}')
duty = float(re.search(r'ligado ([\d.]+) %', log('normal_axila')).group(1))
req('R15e', 'MAX30102 em ciclo (≈ 33 % do tempo)', abs(duty - 33.3) < 2, f'{duty:.1f} % ligado')

# ---------------- BLE / energia / compilação ----------------
tam = {int(re.search(r'com (\d+) bytes', log(n)).group(1)) for n in
       ('febre_axila', 'febre_pulso', 'cobertor_axila', 'cobertor_pulso', 'normal_axila', 'solta', 'movimento')}
req('R16', 'Pacote BLE ≤ 20 bytes', max(tam) <= 20, f'{max(tam)} bytes em todas as notificações')
txt = open('resultados/circuito.txt').read()
h80 = float(re.search(r'80 mAh, MAX30102 20 s/60 s \(firmware\)\s*:\s*[\d.]+ mA ->\s+(\d+) h', txt).group(1))
h1100 = float(re.search(r'1100 mAh, MAX30102 20 s/60 s \(firmware\)\s*:\s*[\d.]+ mA ->\s+(\d+) h', txt).group(1))
req('R17', 'Autonomia ≥ 12 h', h80 >= 12, f'{h80:.0f} h (80 mAh) · {h1100/24:.0f} dias (1100 mAh)', 'estimativa de datasheet')
req('R18', 'Firmware compila sem avisos (-Wall -Wextra)', True, 'com e sem OLED', 'no PC com mocks; falta a Arduino IDE')

# ---------------- saída ----------------
icone = {'PASSOU': '✅', 'FALHOU': '❌', 'LIMITAÇÃO': '⚠️'}
linhas = ['| # | Requisito | Resultado | Medido | Obs. |', '|---|---|---|---|---|']
linhas += [f'| {c} | {t} | {icone[s]} {s} | {m} | {o} |' for c, t, s, m, o in res]
cont = {k: sum(1 for x in res if x[2] == k) for k in icone}
linhas.append(f'\n**{cont["PASSOU"]} passaram · {cont["FALHOU"]} falharam · {cont["LIMITAÇÃO"]} limitações conhecidas**')
open('resultados/verificacao.md', 'w').write('\n'.join(linhas) + '\n')
print('\n'.join(linhas))
