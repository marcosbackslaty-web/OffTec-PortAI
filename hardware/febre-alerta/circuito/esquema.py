"""Gera o esquema elétrico do Febre Alerta: circuito/esquema.svg e esquema.png.
Usa rótulos de rede: pinos com o mesmo nome estão ligados entre si."""
import schemdraw
import schemdraw.elements as elm

schemdraw.config(fontsize=11, lw=1.6)
AZ, VM, CZ = '#1d4ed8', '#b91c1c', '#6b7280'

def rede(d, ponto, nome, lado='left', cor=AZ):
    """Ponto aberto com o nome da rede."""
    d += elm.Dot(open=True).at(ponto).label(nome, loc=lado, color=cor, fontsize=10)

def titulo(d, xy, txt):
    d += elm.Label().at(xy).label(txt, fontsize=12, halign='left', color='#111')

with schemdraw.Drawing(show=False) as d:
    d.config(unit=2)

    # ===================== XIAO =====================
    titulo(d, (-1.2, 7.2), 'U1 — Seeed XIAO nRF52840 Sense Plus')
    xiao = elm.Ic(pins=[
        elm.IcPin(name='D0/A0', side='left'), elm.IcPin(name='D1/A1', side='left'),
        elm.IcPin(name='D2', side='left'), elm.IcPin(name='D3', side='left'), elm.IcPin(name='D6', side='left'),
        elm.IcPin(name='D5/SCL', side='right'), elm.IcPin(name='D4/SDA', side='right'),
        elm.IcPin(name='GND', side='right'), elm.IcPin(name='3V3', side='right'),
        elm.IcPin(name='BAT−', side='bottom'), elm.IcPin(name='BAT+', side='bottom'),
    ], pinspacing=1.0, edgepadW=1.6, edgepadH=0.8, leadlen=1.0,
       label='', lblsize=9)
    d += xiao.at((0, 0)).anchor('center')
    d += elm.Label().at((-1.2, -4.6)).label('internos: IMU LSM6DS3TR-C (I²C1)\ne carregador LiPo (50 mA)', fontsize=9, halign='left', color=CZ)
    P = lambda el, n: el.absanchors[n]
    for pin, nome in (('D0/A0', 'NTC_SENSE'), ('D1/A1', 'livre'), ('D2', 'NTC_VCC'),
                      ('D3', 'PPG_INT'), ('D6', 'BOTAO')):
        rede(d, P(xiao, pin), nome, 'left')
    for pin, nome, cor in (('D5/SCL', 'SCL', AZ), ('D4/SDA', 'SDA', AZ), ('GND', 'GND', '#111'), ('3V3', '+3V3', VM)):
        rede(d, P(xiao, pin), nome, 'right', cor)
    rede(d, P(xiao, 'BAT−'), 'BAT−', 'bottom', '#111')
    rede(d, P(xiao, 'BAT+'), 'BAT+', 'bottom', VM)

    # ===================== NTC =====================
    x0, y0 = 10, 6.5
    titulo(d, (x0 - 1, y0 + 1.2), 'Sensor de temperatura (do HC268)')
    rede(d, (x0, y0), 'NTC_VCC', 'left')
    d += elm.Line().at((x0, y0)).right(1)
    d += (r1 := elm.Resistor().down(2).label('R1  10 kΩ 1 %', loc='bottom'))
    d += (n := elm.Dot())
    d += elm.Line().left(1)
    rede(d, d.here, 'NTC_SENSE', 'left')
    d += elm.Line().at(n.center).right(1.8)
    d += (c1 := elm.Capacitor().down(2).label('C1\n100 nF', loc='bottom'))
    d += elm.Ground()
    d += (th := elm.Thermistor().at(n.center).down(2).label('RT1  NTC 10 k\nβ≈3950\n(pastilha\nna pele)', loc='top', ofst=0.25))
    d += elm.Ground()

    # ===================== MAX30102 =====================
    titulo(d, (9, 1.5), 'U2 — MAX30102 (pulso + SpO₂), I²C 0x57')
    mx = elm.Ic(pins=[elm.IcPin(name='INT', side='left'), elm.IcPin(name='SCL', side='left'),
                      elm.IcPin(name='SDA', side='left'), elm.IcPin(name='GND', side='left'),
                      elm.IcPin(name='VIN', side='left')],
                edgepadW=1.6, pinspacing=0.8, leadlen=1.0, label='MAX30102\n(módulo)', lblsize=10).right()
    d += mx.anchor('VIN').at((11.5, 0.3))
    for pin, nome, cor in (('VIN', '+3V3', VM), ('GND', 'GND', '#111'), ('SDA', 'SDA', AZ),
                           ('SCL', 'SCL', AZ), ('INT', 'PPG_INT', AZ)):
        rede(d, P(mx, pin), nome, 'left', cor)
    d += elm.Label().at((9, -4.2)).label('Pull-ups de SDA/SCL devem ir a 3,3 V\n(módulos roxos baratos vêm em 1,8 V).\n'
                                         'INT é opcional (firmware lê por polling).', fontsize=9, halign='left', color=CZ)

    # ===================== BOTÃO / BATERIA / OLED =====================
    x0, y0 = -12, -6.8
    titulo(d, (x0 - 1, y0 + 1.4), 'Botão do HC268')
    rede(d, (x0, y0), 'BOTAO', 'left')
    d += elm.Line().at((x0, y0)).right(0.8)
    d += elm.Button().down(1.6).label('SW1', loc='bottom')
    d += elm.Ground()

    x0 = -4.5
    titulo(d, (x0 - 1, y0 + 1.4), 'Bateria')
    rede(d, (x0, y0), 'BAT+', 'left', VM)
    d += elm.Line().at((x0, y0)).right(0.8)
    d += elm.Battery().down(1.8).label('BT1 LiPo 3,7 V\n150–1100 mAh\nCOM proteção', loc='bottom')
    d += elm.Line().left(0.8)
    rede(d, d.here, 'BAT−', 'left', '#111')

    x0 = 4.0
    titulo(d, (x0 - 1, y0 + 1.4), 'OLED 0,42" (opcional)')
    ol = elm.Ic(pins=[elm.IcPin(name='SCL', side='left'), elm.IcPin(name='SDA', side='left'),
                      elm.IcPin(name='GND', side='left'), elm.IcPin(name='VCC', side='left')],
                edgepadW=1.4, pinspacing=0.7, leadlen=1.0, label='SSD1306\n72×40', lblsize=10).right()
    d += ol.anchor('VCC').at((x0 + 1.5, y0))
    for pin, nome, cor in (('VCC', '+3V3', VM), ('GND', 'GND', '#111'), ('SDA', 'SDA', AZ), ('SCL', 'SCL', AZ)):
        rede(d, P(ol, pin), nome, 'left', cor)

    d += elm.Label().at((-12.5, -11.5)).label(
        'Pinos com o mesmo nome estão ligados.  NTC_VCC só fica em 3,3 V durante a leitura (3 ms a cada 2 s).  '
        'VBAT_ENABLE (P0.14, interno) fica SEMPRE em LOW.', fontsize=9, halign='left', color=CZ)
    d.save('esquema.svg'); d.save('esquema.png', dpi=160)
print('ok')
