"""Resume os CSVs da simulação: quando cada alerta disparou e erros de medida."""
import csv, sys, glob, os
BITS = {1:'FEBRE',2:'SUBIDA',4:'FEBRE_ALTA',8:'CONV_SUSP',16:'CONVULSAO',32:'SEM_CONTATO',64:'BATERIA'}
def ler(n):
    with open(n) as f: return list(csv.DictReader(f))
def eventos(rows):
    ev=[]; prev=0
    for r in rows:
        a=int(r['alertas'])
        for b,nome in BITS.items():
            if a&b and not prev&b: ev.append((float(r['t_min']),'+'+nome,r))
            if prev&b and not a&b: ev.append((float(r['t_min']),'-'+nome,r))
        prev=a
    return ev
def cruza(rows,col,v):
    for r in rows:
        if float(r[col])>=v: return float(r['t_min'])
def resumo(nome):
    rows=ler(f'resultados/{nome}.csv')
    print(f'\n### {nome}')
    if nome=='movimento':
        for t,e,r in eventos(rows): print(f'  {t*60:7.0f} s  {e:12s} durante "{r["mov"]}"')
        mx={}
        for r in rows: mx[r['mov']]=max(mx.get(r['mov'],0),int(r['conv_seg']))
        print('  maior conv_seg por movimento:',mx); return
    t38=cruza(rows,'central',38.0); tmax=max(float(r['central']) for r in rows)
    print(f'  central máx {tmax:.1f} °C; central cruza 38,0 °C em', f'{t38:.0f} min' if t38 else '—')
    for t,e,r in eventos(rows):
        rel=f' ({t-t38:+.0f} min vs central 38)' if t38 else ''
        print(f'  {t:6.1f} min {e:13s} est={float(r["t_est_fw"]):.2f} central={float(r["central"]):.2f} subida={float(r["subida_fw"]):+.2f}°C/h{rel}')
    # erro da estimativa vs axila real (após calibração, com contato)
    err=[float(r['t_est_fw'])-float(r['axila']) for r in rows if float(r['t_min'])>35 and float(r['local_sensor'])>30]
    if err: print(f'  erro est−axila real: min {min(err):+.2f}  máx {max(err):+.2f} °C')
    bp=[(int(r['bpm_fw']),float(r['bpm_real'])) for r in rows if int(r['bpm_fw'])>0]
    if bp: print(f'  pulso: {len(bp)} leituras, erro médio {sum(abs(a-b) for a,b in bp)/len(bp):.1f} bpm, máx {max(abs(a-b) for a,b in bp):.0f}')
for n in sys.argv[1:] or ['febre_pulso','febre_axila','cobertor_pulso','cobertor_axila','normal_axila','solta','movimento']: resumo(n)
