# Febre Alerta — pulseira de febre e convulsão (protótipo)

Reaproveita a **carcaça, a pulseira e o sensor de temperatura** do termômetro
pulseira **Multikids HC268 (Saúde Baby)** e troca a eletrônica por um
**Seeed XIAO nRF52840 Sense (Plus)**, com o sensor de pulso **SP‑01** opcional.

> ⚠️ **Não é dispositivo médico.** É um projeto experimental. Não substitui
> termômetro clínico, a supervisão de um adulto nem a orientação do pediatra.

## O que dá e o que não dá para fazer (leia antes)

**Ninguém consegue prever uma convulsão febril com segurança.** A ideia de que
“a temperatura subindo rápido causa a convulsão” é antiga e os estudos não a
confirmam bem: muitas crises acontecem nas primeiras horas da febre, às vezes
antes de alguém perceber que a criança está quente. Antitérmico também **não**
previne a convulsão febril (só dá conforto).

Por isso o projeto faz duas coisas, e a segunda é a mais útil:

1. **Aviso de febre cedo** — temperatura estimada e **velocidade de subida**
   (°C/hora). Você fica sabendo da febre no início, e não horas depois.
2. **Alarme de convulsão** — o acelerômetro do XIAO Sense detecta movimento
   rítmico forte (1,5–8 Hz) por 10 s seguidos e dispara o alarme no celular na
   hora. Você chega rápido, deita a criança de lado e cronometra a crise.

### Limites do sensor no pulso

- A pele do pulso fica em ~33–35 °C, não 36–37 °C. O valor mostrado é
  **pele + offset de calibração**, uma estimativa.
- **No começo da febre** (fase dos calafrios, mãos e pés frios) os vasos da pele
  se fecham: a temperatura **central sobe e a do pulso pode até cair**. Ou
  seja, o pulso atrasa justamente na fase que você quer pegar.
  - Melhor: use a carcaça **no braço, com o sensor encostado na axila**
    (pulseira mais longa ou faixa elástica). A axila acompanha muito melhor.
  - O **pulso cardíaco** sobe cerca de 10 bpm por °C, mesmo com a pele fria —
    por isso o SP‑01 ajuda como segundo sinal.
- Cobertor, mão embaixo do corpo ou pulseira frouxa mudam a leitura. Abaixo de
  30 °C na pele o firmware considera “sem contato” e não dá alerta de febre.
- O alarme de convulsão pode disparar com a criança acordada se sacudindo
  (choro forte, brincadeira). Prefira-o com ela dormindo; confirme sempre.

## Peças

| Peça | Uso | Obs. |
|---|---|---|
| Multikids HC268 | carcaça, pulseira, **NTC** | descarta a placa original |
| XIAO nRF52840 Sense / Sense Plus | cérebro, BLE, IMU, carregador de LiPo | core **Seeed nRF52 Boards** (não mbed) |
| Resistor 10 kΩ 1 % (ou igual ao NTC) | divisor do NTC | |
| LiPo 3,7 V 80–150 mAh **com proteção** | bateria | ex.: 401230, 501515 — veja o espaço interno |
| SP‑01 (Pulsesensor) | pulso (opcional) | grande para a carcaça; ver abaixo |
| OLED 0,42" SSD1306 72×40 I²C | display (opcional) | `USE_OLED 1` no firmware |

### Sobre o display original

O LCD do HC268 é de **segmentos** (vidro tipo calculadora), acionado
diretamente pelo chip original com sinais AC multiplexados. O XIAO não tem
pinos nem driver para isso, e sem saber o mapa de segmentos não vale o
esforço. Duas opções: **deixar a janela do LCD como “janela” para um OLED
0,42"** (cabe quase igual) ou só usar o LED RGB do XIAO e o celular.

### Sobre o sensor de pulso SP‑01

Funciona em 3,3 V, mas a placa é grande e foi feita para o dedo; no pulso de
bebê, com movimento, a leitura fica ruim. Serve para testar. Para a versão final,
troque por um **MAX30102** (I²C, pequeno, feito para pulso) — fica como
melhoria futura no firmware.

## Desmontagem e identificação do NTC

1. Abra a carcaça (geralmente presilhas; às vezes um parafuso sob a pulseira).
2. Ache o sensor: um ponto/placa metálica na **face que encosta na pele**
   ligado por dois fios ou duas trilhas a um componente pequeno (NTC).
3. Dessolde os 2 fios do NTC da placa original. Retire a placa e a bateria.
4. **Meça o NTC** com multímetro a ~25 °C (ambiente): ~10 kΩ ⇒ NTC 10k;
   ~100 kΩ ⇒ NTC 100k. Coloque o valor em `NTC_R25` e use `R_FIXO` igual.
5. (Recomendado) **β em 2 pontos**: meça a resistência em água a ~25 °C e
   ~40 °C com um termômetro de referência (NTC dentro de um saquinho):
   `β = ln(R1/R2) / (1/T1 − 1/T2)` com T em Kelvin. Coloque em `NTC_BETA`.

> Se o sensor original for um chip digital (ex.: 4 ou mais terminais, I²C),
> não é NTC — me avise o código impresso que adapto o firmware. Uma alternativa
> excelente é o **MAX30205** (±0,1 °C, I²C, feito para temperatura corporal).

## Ligações

```
 XIAO D2 ──[R_FIXO 10k]──┬── XIAO A0
                         │
                       [NTC]
                         │
 XIAO GND ───────────────┘

 SP-01 (opcional): vermelho → 3V3 | preto/marrom → GND | sinal → A1
 OLED (opcional):  SDA → D4 | SCL → D5 | VCC → 3V3 | GND → GND
 LiPo:             BAT+ / BAT− (pads no verso do XIAO)
```

O divisor é alimentado por D2 só durante a leitura (sem autoaquecimento, menos
consumo) e o ADC usa VDD como referência, então a leitura independe da bateria.

Isole tudo com fita Kapton; nada de metal do circuito encostando na pele, a não
ser a placa do sensor. O IMU já está **dentro** do XIAO Sense — não precisa ligar.

## Firmware

`firmware/febre_alerta/febre_alerta.ino`

1. Arduino IDE → Preferências → URLs adicionais:
   `https://files.seeedstudio.com/arduino/package_seeeduino_boards_index.json`
2. Gerenciador de placas → **Seeed nRF52 Boards** → placa
   **Seeed XIAO nRF52840 Sense**.
3. Bibliotecas: **Seeed Arduino LSM6DS3** (e **U8g2** se usar OLED).
4. Ajuste `NTC_R25`, `NTC_BETA`, `R_FIXO`, `USE_PULSE_SENSOR`, `USE_OLED`.
5. Grave e abra o Monitor Serial (115200) para ver as leituras.

> O código ainda **não foi compilado nem testado em hardware**; espere
> pequenos ajustes na primeira compilação.

### Lógica dos alertas

| Alerta | Condição (padrão, ajustável) |
|---|---|
| Febre | estimada ≥ 37,8 °C (desliga < 37,5 °C) |
| Subida rápida | ≥ 1,0 °C/h (regressão dos últimos 10 min) e estimada ≥ 37,2 °C |
| Febre alta | estimada ≥ 39,0 °C |
| Suspeita de convulsão | movimento rítmico 1,5–8 Hz, ≥ 0,25 g, por 4 s |
| **Convulsão** | o mesmo por **10 s** — nunca é silenciado |
| Sem contato | pele < 30 °C |
| Bateria baixa | ≤ 15 % |

### Comandos (Serial ou app)

| Comando | Efeito |
|---|---|
| `CAL 36.7` | calibra: diga a temperatura axilar medida agora |
| `OFF 2.5` | define o offset direto |
| `FEBRE 37.8` / `ALTA 39` / `SUBIDA 1.0` | muda limites |
| `ACK` | silencia avisos de febre por 15 min (convulsão continua) |
| `RESET` | volta ao padrão |

Os ajustes ficam salvos na flash.

### Calibração

Com a criança bem, em repouso, pulseira no lugar há **20 min**, meça a axila
com termômetro clínico e mande `CAL <valor>`. Repita de vez em quando: o
offset muda com a posição da pulseira e a temperatura do quarto. **Confie mais
na tendência (°C/h) do que no número absoluto**, e confirme febre sempre com o
termômetro clínico.

## App no celular

`app/index.html` — página única com Web Bluetooth (Chrome no Android).

- Mostra temperatura, subida (°C/h), pulso, bateria e gráfico de 2 h.
- Alarme sonoro + vibração + notificação; alarme também se a pulseira
  desconectar.
- Botões de calibrar e silenciar.

Precisa ser aberta por **HTTPS** (ex.: GitHub Pages) ou `localhost`. O Chrome
pausa o Bluetooth com a página em segundo plano: deixe o celular carregando,
**tela ligada** (a página pede *wake lock*) e o app aberto. Para monitorar com a
tela apagada seria preciso um app nativo Android — próximo passo possível.

Também dá para testar sem o app: o nRF Connect mostra o serviço padrão
**Health Thermometer** (0x1809) e o de **Bateria**.

## Segurança

- Use LiPo **com circuito de proteção** e não carregue a pulseira no braço da
  criança.
- Feche bem a carcaça (cola/silicone): bateria e peças pequenas são risco de
  engasgo.
- Pulseira justa mas sem apertar; confira a pele (vermelhidão) todo dia.
- Em convulsão: criança **de lado**, nada na boca, afaste objetos, cronometre.
  **Ligue 192 (SAMU)** se durar mais de 5 min, se for a primeira crise, se a
  criança tiver dificuldade para respirar ou não acordar depois.
