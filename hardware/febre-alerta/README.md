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

![Esquema elétrico](circuito/esquema.png)

| Ref. | Peça | Uso | Obs. |
|---|---|---|---|
| — | Multikids HC268 | carcaça, pulseira, **RT1 (NTC)**, **SW1 (botão)** | descarta a placa e o LCD |
| U1 | XIAO nRF52840 Sense / Sense Plus | cérebro, BLE, IMU, carregador | core **Seeed nRF52 Boards** (não mbed) |
| R1 | Resistor 10 kΩ 1 % (igual ao NTC) | divisor do NTC | 0603/0805 ou PTH pequeno |
| C1 | Capacitor 100 nF cerâmico | filtra a leitura do NTC | junto do pino A0 |
| U2 | MAX30102 (módulo I²C) | pulso + SpO₂ | pull-ups de SDA/SCL em **3,3 V** (módulo roxo barato vem em 1,8 V) |
| BT1 | LiPo 3,7 V **com proteção** | bateria | 1100 mAh (~34×50 mm) não cabe no HC268: vai numa bolsinha na braçadeira; ~48 dias de autonomia, ~26 h para recarregar a 50 mA |
| — | OLED 0,42" SSD1306 72×40 I²C | display (opcional) | `USE_OLED 1` |

### Sobre o display original

O LCD do HC268 é de **segmentos** (vidro tipo calculadora), acionado
diretamente pelo chip original com sinais AC multiplexados. O XIAO não tem
pinos nem driver para isso, e sem saber o mapa de segmentos não vale o
esforço. Duas opções: **deixar a janela do LCD como “janela” para um OLED
0,42"** (cabe quase igual) ou só usar o LED RGB do XIAO e o celular.

### Sobre o sensor de pulso SP‑01

Funciona em 3,3 V, mas a placa é grande e foi feita para o dedo; no pulso de
bebê, com movimento, a leitura fica ruim. Serve para testar. Ele gasta ~4 mA com o LED sempre
aceso, por isso passa pelo Q1 e só liga 20 s a cada minuto. Para a versão final,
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

| XIAO | Rede | Vai para |
|---|---|---|
| D2 | NTC_VCC | R1 (o outro lado de R1 vai em A0) |
| D0/A0 | NTC_SENSE | junção R1 / NTC / C1 |
| GND | GND | outro lado do NTC, C1, MAX30102 GND, SW1, OLED GND |
| 3V3 | +3V3 | MAX30102 VIN, OLED VCC |
| D3 | PPG_INT | MAX30102 INT (opcional) |
| D1/A1 | — | livre |
| D6 | BOTAO | botão do HC268 (o outro lado no GND; pull-up interno) |
| D4 / D5 | SDA / SCL | MAX30102 e OLED (mesmo barramento) |
| BAT+ / BAT− | — | LiPo (pads no verso) |

O divisor do NTC é alimentado por D2 só durante a leitura, o que evita o autoaquecimento e
economiza bateria. O ADC usa VDD como referência, então a leitura não depende da carga da
bateria. O IMU já está **dentro** do XIAO Sense: não precisa ligar.

**Não use** os pinos `VBAT_ENABLE` (P0.14) e `PIN_CHARGING_CURRENT` (P0.13) para mais nada. O
firmware deixa VBAT_ENABLE sempre em LOW, e a carga fica em 50 mA, segura para 80–150 mAh.

## Montagem

1. **Bancada primeiro:** monte tudo em protoboard, sem bateria e alimentado pelo USB. Grave o
   firmware e abra o Monitor Serial.
2. **Teste do NTC:** segure o NTC entre os dedos e veja a temperatura subir no Serial. Solto no
   ar, ele deve mostrar a temperatura ambiente e o alerta "sem contato".
3. **Teste do MAX30102:** com o módulo ligado, SDA e SCL devem medir ~3,3 V (se ~1,8 V, troque
   o módulo ou os pull-ups). Dedo parado sobre o sensor por 30 s: bpm e SpO₂ devem bater com um
   oxímetro de dedo.
4. **Teste do movimento:** sacuda o XIAO com o pulso, ritmado (~3 vezes por segundo), por 15 s:
   deve aparecer CONVULSÃO no app. Mexa de forma irregular e confira que **não** aparece.
5. **Antes de soldar a bateria**, confira com o multímetro:
   - BAT+ e BAT− **sem curto**, e polaridade certa (o vermelho da LiPo no BAT+);
   - 3V3 para GND sem curto;
   - nenhum fio desencapado perto da pastilha do NTC.
6. **Montagem final:** XIAO e LiPo dentro da carcaça, com fita Kapton entre eles. Só a pastilha
   do NTC encosta na pele. Feche com cola ou silicone.
7. **Calibração:** com a pulseira na axila há 20 min, meça com termômetro clínico e mande
   `CAL <valor>`. A calibração é **obrigatória**: sem ela, o erro pode chegar a 1,9 °C (ver
   simulação).

## Simulação e verificação

O circuito e o firmware foram simulados: SPICE do divisor do NTC e o firmware real rodando no
PC com modelos de febre, de cobertor, de pulseira solta, de movimentos e de convulsão. A tabela
completa de requisitos está em [`simulacao/README.md`](simulacao/README.md).

| | Sensor na axila | Sensor no pulso |
|---|---|---|
| Aviso de subida rápida | 5 min **antes** de 38 °C | 42 min depois |
| Aviso de febre | 10 min depois de 38 °C | 60 min depois |
| Cobertor (sem febre) | sem alarme | **alarme falso** |

![Febre](simulacao/resultados/febre.png)
![Movimento](simulacao/resultados/movimento.png)

## Firmware

`firmware/febre_alerta/febre_alerta.ino`

1. Arduino IDE → Preferências → URLs adicionais:
   `https://files.seeedstudio.com/arduino/package_seeeduino_boards_index.json`
2. Gerenciador de placas → **Seeed nRF52 Boards** → placa
   **Seeed XIAO nRF52840 Sense**.
3. Bibliotecas: **Seeed Arduino LSM6DS3** (e **U8g2** se usar OLED).
4. Ajuste `NTC_R25`, `NTC_BETA`, `R_FIXO`, `USE_PULSE_SENSOR`, `USE_OLED`.
5. Grave e abra o Monitor Serial (115200) para ver as leituras.

> O código compila sem avisos no PC, com as bibliotecas simuladas (ver `simulacao/`), mas
> **ainda não foi compilado com o core da Seeed nem testado na placa**. Espere pequenos ajustes.

### Lógica dos alertas

| Alerta | Condição (padrão, ajustável) |
|---|---|
| (aquecimento) | sem alertas de febre nos primeiros 5 min de contato; sem subida nos primeiros 10 min |
| Febre | estimada ≥ 37,8 °C (desliga < 37,5 °C) |
| Subida rápida | ≥ 1,0 °C/h (regressão dos últimos 10 min) e estimada ≥ 37,2 °C (desliga < 0,7 °C/h) |
| Febre alta | estimada ≥ 39,0 °C (desliga < 38,8 °C) |
| Suspeita de convulsão | movimento ≥ 0,15 g RMS e periódico entre 1,5 e 5 Hz, por 4 s |
| **Convulsão** | o mesmo por **10 s** — nunca é silenciado |
| Sem contato | pele < 30 °C |
| Bateria baixa | ≤ 15 % |

Botão do HC268: toque curto acende a tela por 5 s; segurar 2 s silencia os avisos de febre
por 15 min (o alarme de convulsão nunca é silenciado).

### Comandos (Serial ou app)

| Comando | Efeito |
|---|---|
| `CAL 36.7` | calibra: diga a temperatura axilar medida agora |
| `OFF 0.3` | define o offset direto (padrão 0,3 = axila; no pulso fica ~2,5) |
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
