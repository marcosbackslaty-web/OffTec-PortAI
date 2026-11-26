"""Gera circuito/ligacoes.svg: diagrama de ligações ilustrado do Febre Alerta.
Fios são polilinhas ortogonais; onde um fio horizontal cruza um vertical de
outro fio sem ligação, o horizontal ganha um "pulinho" (meia-volta)."""

W, H = 2000, 1340

# ----------------------------------------------------------------- fios
# (nome, cor, pontos, largura)
FIOS = [
    ('ntc_a',  '#9ca3af', [(330, 300), (700, 300)]),
    ('ntc_b',  '#111827', [(330, 270), (400, 270), (400, 190)]),
    ('a0',     '#2563eb', [(1150, 300), (700, 300)]),
    ('d2',     '#eab308', [(1150, 440), (700, 440)]),
    ('c1',     '#111827', [(860, 300), (860, 190)]),
    ('mx_vin', '#dc2626', [(500, 470), (500, 150)]),
    ('mx_gnd', '#111827', [(560, 470), (560, 190)]),
    ('mx_int', '#16a34a', [(660, 530), (900, 530), (900, 510), (1150, 510)]),
    ('mx_sda', '#0891b2', [(660, 580), (1080, 580)]),
    ('mx_scl', '#db2777', [(660, 630), (1000, 630), (1000, 650), (1060, 650)]),
    ('bt_gnd', '#111827', [(330, 750), (420, 750), (420, 190)]),
    ('d6',     '#92400e', [(1150, 720), (1110, 720), (1110, 830), (360, 830), (360, 780), (330, 780)]),
    ('v33',    '#dc2626', [(1450, 440), (1510, 440), (1510, 150), (1000, 150)]),
    ('gnd',    '#111827', [(1450, 370), (1480, 370), (1480, 190), (1000, 190)]),
    ('ol_vcc', '#dc2626', [(1510, 440), (1580, 440), (1580, 410), (1660, 410)]),
    ('ol_gnd', '#111827', [(1480, 370), (1600, 370), (1600, 445), (1660, 445)]),
    ('sda',    '#0891b2', [(1150, 580), (1080, 580), (1080, 870), (1620, 870), (1620, 480), (1660, 480)]),
    ('scl',    '#db2777', [(1150, 650), (1060, 650), (1060, 890), (1640, 890), (1640, 515), (1660, 515)]),
    ('bat_p',  '#dc2626', [(1260, 770), (1260, 960)]),
    ('bat_n',  '#111827', [(1340, 770), (1340, 960)]),
]
PONTOS = [(700, 300), (700, 440), (860, 300), (1080, 580), (1060, 650),
          (400, 190), (420, 190), (500, 150), (560, 190), (860, 190), (1510, 440), (1480, 370)]


def segs(pts):
    return list(zip(pts, pts[1:]))


def caminho(nome, pts):
    """Path SVG com pulinhos onde segmentos horizontais cruzam verticais de outros fios."""
    verticais = []
    for n, _, p in FIOS:
        if n == nome:
            continue
        for (x1, y1), (x2, y2) in segs(p):
            if x1 == x2:
                verticais.append((x1, min(y1, y2), max(y1, y2)))
    d = f'M{pts[0][0]} {pts[0][1]}'
    for (x1, y1), (x2, y2) in segs(pts):
        if y1 == y2:
            xs = sorted({vx for vx, a, b in verticais if min(x1, x2) < vx < max(x1, x2) and a < y1 < b},
                        reverse=x2 < x1)
            s = 1 if x2 > x1 else -1
            for vx in xs:
                d += f' L{vx - 9 * s} {y1} a9 9 0 0 {1 if s > 0 else 0} {18 * s} 0'
        d += f' L{x2} {y2}'
    return d


def svg_fios():
    out = []
    for nome, cor, pts in FIOS:
        d = caminho(nome, pts)
        if cor == '#9ca3af':   # fio branco do NTC: contorno cinza
            out.append(f'<path d="{d}" fill="none" stroke="#6b7280" stroke-width="7" stroke-linejoin="round"/>')
            out.append(f'<path d="{d}" fill="none" stroke="#f3f4f6" stroke-width="4" stroke-linejoin="round"/>')
        else:
            out.append(f'<path d="{d}" fill="none" stroke="{cor}" stroke-width="5" stroke-linejoin="round" stroke-linecap="round"/>')
    out += [f'<circle cx="{x}" cy="{y}" r="7" fill="#111"/>' for x, y in PONTOS]
    return '\n'.join(out)


def resistor_v(x, y1, y2, rot, faixas):
    h = y2 - y1
    s = f'<rect x="{x-13}" y="{y1}" width="26" height="{h}" rx="11" fill="#e7cf9d" stroke="#a8895a" stroke-width="2"/>'
    for i, c in enumerate(faixas):
        s += f'<rect x="{x-13}" y="{y1 + 10 + i * 12}" width="26" height="6" fill="{c}"/>'
    return s + rot


def resistor_h(x1, x2, y, faixas):
    s = f'<rect x="{x1}" y="{y-12}" width="{x2-x1}" height="24" rx="10" fill="#e7cf9d" stroke="#a8895a" stroke-width="2"/>'
    for i, c in enumerate(faixas):
        s += f'<rect x="{x1 + 8 + i * 10}" y="{y-12}" width="5" height="24" fill="{c}"/>'
    return s


F10K = ['#8b4513', '#111', '#f97316', '#d4a017']        # marrom preto laranja ouro
F100K = ['#8b4513', '#111', '#eab308', '#d4a017']       # marrom preto amarelo ouro

PIN_E = ['D0 / A0', 'D1 / A1', 'D2', 'D3', 'D4 / SDA', 'D5 / SCL', 'D6']
PIN_D = ['5V', 'GND', '3V3', 'D10', 'D9', 'D8', 'D7']
USADOS = {'D0 / A0', 'D2', 'D3', 'D4 / SDA', 'D5 / SCL', 'D6', 'GND', '3V3'}

partes = []
add = partes.append

add(f'''<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}"
 font-family="Segoe UI, Roboto, Arial, sans-serif">
<defs><filter id="sh" x="-5%" y="-5%" width="110%" height="115%"><feDropShadow dx="0" dy="3" stdDeviation="5" flood-opacity=".18"/></filter></defs>
<rect width="{W}" height="{H}" fill="#fff"/>
<text x="{W/2}" y="52" text-anchor="middle" font-size="36" font-weight="800" fill="#1b1f24">Febre Alerta · ligações (XIAO nRF52840 Sense Plus)</text>
<text x="{W/2}" y="88" text-anchor="middle" font-size="19" fill="#5d6672">Sensor de temperatura e botão reaproveitados do HC268 · sensor de pulso MAX30102 e OLED no mesmo I²C · fios cruzados com “pulinho” NÃO estão ligados</text>''')

# ---- protoboard (trilhos)
add('''<rect x="370" y="122" width="645" height="96" rx="10" fill="#f8f5ec" stroke="#d6cfbd" stroke-width="2"/>
<line x1="380" y1="150" x2="1000" y2="150" stroke="#fca5a5" stroke-width="12" stroke-linecap="round"/>
<line x1="380" y1="190" x2="1000" y2="190" stroke="#93c5fd" stroke-width="12" stroke-linecap="round"/>
<text x="378" y="115" font-size="15" fill="#6b7280">protoboard: trilho + (3V3) e trilho − (GND)</text>
<text x="1008" y="145" font-size="15" font-weight="700" fill="#dc2626">+3V3</text>
<text x="1008" y="207" font-size="15" font-weight="700" fill="#1d4ed8">GND</text>''')

# ---- HC268 aberto
add('''<g filter="url(#sh)"><rect x="40" y="230" width="290" height="580" rx="40" fill="#fff" stroke="#cfd4da" stroke-width="3"/></g>
<rect x="70" y="262" width="230" height="110" rx="14" fill="#eef0f3" stroke="#cfd4da"/>
<rect x="105" y="285" width="150" height="60" rx="6" fill="#b9c4b4" opacity=".5"/>
<line x1="105" y1="285" x2="255" y2="345" stroke="#dc2626" stroke-width="4"/>
<line x1="255" y1="285" x2="105" y2="345" stroke="#dc2626" stroke-width="4"/>
<text x="185" y="395" text-anchor="middle" font-size="14" fill="#9aa4b1">LCD e placa original: retirar</text>
<circle cx="300" cy="285" r="22" fill="#c0c7cf" stroke="#1f9d55" stroke-width="4"/>
<text x="300" y="290" text-anchor="middle" font-size="12" font-weight="700" fill="#1f2937">NTC</text>
<line x1="320" y1="280" x2="330" y2="270" stroke="#111" stroke-width="3"/>
<line x1="318" y1="295" x2="330" y2="300" stroke="#6b7280" stroke-width="3"/>
<text x="70" y="440" font-size="17" font-weight="700" fill="#1f9d55">RT1 · NTC</text>
<text x="70" y="463" font-size="14" fill="#5d6672">pastilha na face da pele</text>
<text x="70" y="483" font-size="14" fill="#5d6672">2 fios, sem polaridade</text>
<circle cx="270" cy="765" r="30" fill="#f4f5f7" stroke="#9aa4b1" stroke-width="3"/>
<line x1="296" y1="752" x2="330" y2="750" stroke="#111" stroke-width="3"/>
<line x1="296" y1="778" x2="330" y2="780" stroke="#92400e" stroke-width="3"/>
<text x="70" y="740" font-size="17" font-weight="700" fill="#1f9d55">SW1 · botão</text>
<text x="70" y="763" font-size="14" fill="#5d6672">do HC268</text>
<text x="185" y="855" text-anchor="middle" font-size="22" font-weight="800" fill="#1b1f24">HC268 aberto</text>
<text x="185" y="880" text-anchor="middle" font-size="15" fill="#5d6672">carcaça · pulseira · NTC · botão</text>''')

# ---- componentes da protoboard
add('<line x1="700" y1="300" x2="700" y2="440" stroke="#9ca3af" stroke-width="4"/>')
add(resistor_v(700, 330, 410, '<text x="682" y="365" text-anchor="end" font-size="16" font-weight="700" fill="#1b1f24">R1</text>'
               '<text x="682" y="386" text-anchor="end" font-size="14" fill="#5d6672">10 kΩ 1 %</text>', F10K))
add('''<ellipse cx="860" cy="245" rx="20" ry="16" fill="#3b82f6" stroke="#1e3a8a" stroke-width="2"/>
<text x="888" y="241" font-size="16" font-weight="700" fill="#1b1f24">C1</text>
<text x="888" y="261" font-size="14" fill="#5d6672">100 nF (104)</text>''')
add('''<g filter="url(#sh)"><rect x="440" y="470" width="220" height="190" rx="12" fill="#5b21b6"/></g>
<rect x="525" y="535" width="54" height="40" rx="6" fill="#0b0d10" stroke="#a78bfa" stroke-width="2"/>
<circle cx="541" cy="555" r="6" fill="#ef4444"/><circle cx="563" cy="555" r="5" fill="#9ca3af"/>
<g font-size="13" font-weight="700" fill="#ede9fe">
<text x="500" y="492" text-anchor="middle">VIN</text><text x="560" y="492" text-anchor="middle">GND</text>
<text x="650" y="535" text-anchor="end">INT</text><text x="650" y="585" text-anchor="end">SDA</text><text x="650" y="635" text-anchor="end">SCL</text></g>
<text x="552" y="610" text-anchor="middle" font-size="12" fill="#ddd6fe">janela óptica</text>
<text x="552" y="626" text-anchor="middle" font-size="12" fill="#ddd6fe">virada p/ a pele</text>
<text x="550" y="690" text-anchor="middle" font-size="19" font-weight="800" fill="#1b1f24">MAX30102 (pulso + SpO₂)</text>
<text x="550" y="713" text-anchor="middle" font-size="14" fill="#5d6672">I²C 0x57 · pull-up em 3,3 V!</text>
''')

# ---- XIAO
add('''<text x="1300" y="222" text-anchor="middle" font-size="22" font-weight="800" fill="#1b1f24">U1 · XIAO nRF52840 Sense Plus</text>
<rect x="1150" y="240" width="300" height="545" rx="26" fill="#1f2328"/>
<rect x="1262" y="228" width="76" height="44" rx="10" fill="#b5bac2" stroke="#8c939c"/>
<text x="1300" y="292" text-anchor="middle" font-size="12" fill="#9aa4b1">USB-C (gravar / carregar)</text>
<rect x="1218" y="420" width="164" height="160" rx="8" fill="#d9dde3"/>
<text x="1300" y="470" text-anchor="middle" font-size="15" font-weight="700" fill="#333">seeed studio</text>
<text x="1300" y="495" text-anchor="middle" font-size="12" fill="#555">nRF52840 · BLE</text>
<text x="1300" y="515" text-anchor="middle" font-size="12" fill="#555">IMU interno</text>''')
for i, (e, d) in enumerate(zip(PIN_E, PIN_D)):
    y = 300 + 70 * i
    for x, nome, anc, dx in ((1150, e, 'start', 18), (1450, d, 'end', -18)):
        cor = '#facc15' if nome in USADOS else '#6b7280'
        peso = '700' if nome in USADOS else '400'
        add(f'<circle cx="{x}" cy="{y}" r="11" fill="{cor}" stroke="#1f2328" stroke-width="2"/>'
            f'<text x="{x+dx}" y="{y+5}" text-anchor="{anc}" font-size="15" font-weight="{peso}" fill="#f3f4f6">{nome}</text>')
add('''<rect x="1225" y="745" width="150" height="34" rx="6" fill="#2b3036" stroke="#4b5563" stroke-dasharray="4 3"/>
<circle cx="1260" cy="770" r="9" fill="#facc15"/><circle cx="1340" cy="770" r="9" fill="#facc15"/>
<text x="1260" y="757" text-anchor="middle" font-size="11" font-weight="700" fill="#f3f4f6">BAT+</text>
<text x="1340" y="757" text-anchor="middle" font-size="11" font-weight="700" fill="#f3f4f6">BAT−</text>
<text x="1300" y="808" text-anchor="middle" font-size="12" fill="#6b7280">verso</text>''')

# ---- OLED
add('''<text x="1765" y="370" text-anchor="middle" font-size="18" font-weight="800" fill="#1b1f24">OLED 0,42" (opcional)</text>
<g filter="url(#sh)"><rect x="1660" y="385" width="210" height="150" rx="10" fill="#1b4fa0"/></g>
<rect x="1715" y="410" width="135" height="82" rx="4" fill="#0b0d10"/>
<text x="1782" y="460" text-anchor="middle" font-size="26" font-family="monospace" fill="#7dd3fc">38.4°</text>
<g font-size="12" font-weight="700" fill="#e5e7eb"><text x="1670" y="415">VCC</text><text x="1670" y="450">GND</text><text x="1670" y="485">SDA</text><text x="1670" y="520">SCL</text></g>''')

# ---- bateria
add('''<rect x="1200" y="960" width="200" height="80" rx="10" fill="#d9dde3" stroke="#8c939c" stroke-width="2"/>
<rect x="1240" y="950" width="120" height="14" rx="3" fill="#f59e0b"/>
<text x="1300" y="998" text-anchor="middle" font-size="18" font-weight="800" fill="#333">LiPo 3,7 V</text>
<text x="1300" y="1022" text-anchor="middle" font-size="14" fill="#555">1100 mAh · fora da carcaça</text>
<text x="1248" y="940" text-anchor="end" font-size="13" font-weight="700" fill="#dc2626">+ vermelho</text>
<text x="1352" y="940" font-size="13" font-weight="700" fill="#111">− preto</text>''')

add(svg_fios())

# ---- legenda de cores
leg = [('#dc2626', '3V3'), ('#111827', 'GND'), ('#2563eb', 'A0 ← NTC/R1'), ('#eab308', 'D2 → R1'),
       ('#16a34a', 'D3 ← INT MAX30102'), ('#92400e', 'D6 ← botão'),
       ('#0891b2', 'D4 SDA (MAX + OLED)'), ('#db2777', 'D5 SCL (MAX + OLED)')]
for i, (c, t) in enumerate(leg):
    x = 1480 + (i % 2) * 250; y = 930 + (i // 2) * 30
    add(f'<rect x="{x}" y="{y-10}" width="26" height="8" fill="{c}"/><text x="{x+34}" y="{y}" font-size="15" fill="#1b1f24">{t}</text>')

# ---- caixas de informação
def caixa(x, w, cor, fundo, titulo, linhas, extra=''):
    s = f'<rect x="{x}" y="1080" width="{w}" height="235" rx="14" fill="{fundo}" stroke="{cor}" stroke-width="3"/>'
    s += f'<text x="{x+24}" y="1118" font-size="22" font-weight="800" fill="{cor}">{titulo}</text>'
    for i, l in enumerate(linhas):
        s += f'<text x="{x+24}" y="{1153 + i * 30}" font-size="16" fill="#1b1f24">• {l}</text>'
    return s + extra

add(caixa(40, 760, '#b45309', '#fffbeb', '1 · Antes de ligar a bateria (multímetro)', [
    'NTC solto: ~10 kΩ a 25 °C (se der ~100 kΩ, use R1 = 100 kΩ)',
    'BAT+ ↔ BAT−  e  3V3 ↔ GND: sem curto',
    'MAX30102 parado: SDA e SCL ≈ 3,3 V (se ≈ 1,8 V, ver quadro 2)',
    'Teste em protoboard pelo USB antes de fechar a carcaça',
    'Só a pastilha do NTC encosta na pele; resto isolado (Kapton)']))
add(caixa(830, 480, '#1d4ed8', '#eff6ff', '2 · MAX30102: atenção ao módulo', [
    'Módulo roxo barato: pull-up I²C em 1,8 V',
    '→ nRF52840 pode não ler (precisa ≥ 2,3 V)',
    'Prefira módulo c/ jumper 3,3 V, ou ligue',
    'os pull-ups ao 3V3 (ver foto do módulo)',
    'INT (D3) é opcional; VIN aceita 3,3 V']))
add(caixa(1340, 620, '#b91c1c', '#fef2f2', '3 · Cuidados', [
    'LiPo COM proteção; vermelho no BAT+ (confira!)',
    'Não deixe carregando no braço da criança',
    'VBAT_ENABLE fica sempre LOW (o firmware cuida)',
    'Sensor na AXILA; calibre com CAL antes de usar',
    'Não é dispositivo médico: confirme com termômetro']))
add('</svg>')

open('ligacoes.svg', 'w').write('\n'.join(partes))
print('ok')
