# Simulação e verificação do circuito

Tudo aqui roda no PC, sem a placa. O firmware **real** (`firmware/febre_alerta/febre_alerta.ino`)
é compilado com versões falsas ("mocks") das bibliotecas do Arduino, do Bluetooth e do
acelerômetro, e recebe sinais vindos de modelos do circuito, do corpo e do movimento.

> Os modelos do corpo (como a pele do pulso esfria no início da febre, o efeito do cobertor,
> o formato dos abalos de uma convulsão) são **simplificações** feitas para testar a lógica.
> Eles não substituem testes reais com a pulseira.

## Como rodar

```bash
# 1) circuito elétrico do NTC (precisa do ngspice)
ngspice -b ntc_divisor.cir            # transitório + varredura 25–42 °C
python3 circuito.py                   # erro do NTC, tolerâncias, autoaquecimento, bateria

# 2) firmware no PC (g++)
cd host
g++ -std=gnu++17 -O2 -Wall -Wextra -Imock -include Arduino.h sim.cpp -o sim
for c in febre_axila febre_pulso cobertor_axila cobertor_pulso normal_axila solta movimento; do
  ./sim $c > ../resultados/$c.csv 2> ../resultados/$c.log
done
cd .. && python3 circuito.py > resultados/circuito.txt
python3 analisa.py && python3 graficos.py && python3 verifica.py
```

## Requisitos e resultado

Gerado automaticamente por `python3 verifica.py` (depois de rodar o SPICE, o `sim` e o
`circuito.py`). PASSOU/FALHOU é calculado a partir dos CSVs; LIMITAÇÃO é um comportamento
esperado e documentado.

| # | Requisito | Resultado | Medido | Obs. |
|---|---|---|---|---|
| R1 | Resolução ≤ 0,05 °C | ✅ PASSOU | 0.025 °C/código |  |
| R2 | Erro ≤ 0,1 °C (35–42 °C) após calibrar | ✅ PASSOU | 0.067 °C (pior caso GPIO 800 Ω) |  |
| R3 | Sem calibrar | ⚠️ LIMITAÇÃO | até 1.95 °C | calibração CAL obrigatória |
| R7 | Aviso de subida antes de 38 °C (axila) | ✅ PASSOU | SUBIDA -8 min; FEBRE +7 min (rel. a 38 °C) |  |
| R7b | Erro da estimativa × axila real ≤ 0,3 °C | ✅ PASSOU | 0.21 °C |  |
| R8 | Aviso de subida antes de 38 °C (pulso) | ⚠️ LIMITAÇÃO | SUBIDA +40 min; FEBRE +56 min (rel. a 38 °C) | por isso o sensor vai na axila |
| R9 | Sem alarme falso de febre: normal axila (8 h) | ✅ PASSOU | nenhum |  |
| R9b | Sem alarme falso de febre: cobertor axila (4 h) | ✅ PASSOU | nenhum |  |
| R10 | Sem alarme falso de febre: cobertor pulso (4 h) | ⚠️ LIMITAÇÃO | alarme falso em 126 min | cobertor esquenta a pele do pulso |
| R14 | "Sem contato" ≤ 2 min após a pulseira sair | ✅ PASSOU | 60 s |  |
| R11 | Alarme de convulsão ≤ 30 s | ✅ PASSOU | 21 s após o início |  |
| R12 | Sem alarme falso: virar, choro, ninar, tapinhas | ✅ PASSOU | nenhum |  |
| R13 | Sem alarme falso: bebê quicando no colo (2 Hz) | ⚠️ LIMITAÇÃO | dispara | mesmo ritmo dos abalos; adulto está junto |
| R15 | Pulso em repouso: erro médio ≤ 3 bpm | ✅ PASSOU | média 0.6, máx 5 bpm (2880 leituras) |  |
| R15b | SpO₂ em repouso: erro médio ≤ 2 pontos | ✅ PASSOU | média 0.8, máx 3 (2880 leituras) | modelo; calibrar contra oxímetro |
| R15c | Com movimento: nada de número errado (erro ≤ 5) | ✅ PASSOU | 17 bpm e 12 SpO₂ exibidos; máx erro 2 bpm / 1 pts | o resto vira "sem leitura" |
| R15d | SpO₂ medido após a convulsão (erro ≤ 3) | ✅ PASSOU | 169 leituras, máx erro 1.9 |  |
| R15e | MAX30102 em ciclo (≈ 33 % do tempo) | ✅ PASSOU | 33.3 % ligado |  |
| R16 | Pacote BLE ≤ 20 bytes | ✅ PASSOU | 13 bytes em todas as notificações |  |
| R17 | Autonomia ≥ 12 h | ✅ PASSOU | 83 h (80 mAh) · 48 dias (1100 mAh) | estimativa de datasheet |
| R18 | Firmware compila sem avisos (-Wall -Wextra) | ✅ PASSOU | com e sem OLED | no PC com mocks; falta a Arduino IDE |

**17 passaram · 0 falharam · 4 limitações conhecidas**

## O que a simulação achou (e já foi corrigido no firmware)

1. **Risco ao hardware:** o firmware colocava `VBAT_ENABLE` em HIGH depois de ler a bateria.
   A Seeed manda deixar esse pino em LOW; em HIGH, o pino de leitura recebe a tensão cheia da
   bateria. Agora ele fica sempre em LOW.
2. **Alarme falso ao vestir:** enquanto o sensor esquentava, a pulseira acusava "febre alta" e
   "subida de 160 °C/h". Agora há 5 min de aquecimento sem alerta de febre e 10 min sem
   alerta de subida.
3. **Pulso errado (174 bpm em vez de 115):** o detector contava também a onda dicrótica, o
   segundo "morro" de cada batimento. Agora usa o limiar pelo pico e um período refratário.
4. **Convulsão não detectada:** o detector usava só o módulo da aceleração, e abalos laterais
   quase não mudam o módulo. Agora filtra cada eixo e mede o ritmo pela autocorrelação numa
   janela de 4 s.
5. **Alertas piscando** perto de 39 °C: agora há histerese também em FEBRE ALTA e SUBIDA.
6. **Consumo:** o SP-01 gastava ~4 mA. Ele foi trocado pelo MAX30102 (~1,1 mA medindo, < 1 µA
   desligado), que mede 20 s a cada 60 s, e sem parar por 5 min depois de suspeita de convulsão.
   O IMU roda só com o acelerômetro, a 104 Hz.
7. **Leituras com movimento:** pulso e SpO₂ distorcidos por movimento apareciam como números
   errados (até 38 bpm de erro). Agora o firmware manda "sem leitura" enquanto houver movimento.
8. **Começo da convulsão:** a verificação automática pegou leituras erradas (10 bpm) nos 2
   primeiros segundos da crise, porque o filtro de movimento (RMS de 4 s) demorava a reagir.
   Agora há um detector rápido (τ ≈ 0,2 s) que segura "sem leitura" por mais 2 s.

## Arquivos

- `ntc_divisor.cir` — netlist SPICE; `spice_dc.dat` e `transitorio.dat`, saídas
- `circuito.py` — erro do NTC, Monte Carlo de tolerâncias, autoaquecimento, energia → `resultados/circuito.png`
- `host/` — mocks e `sim.cpp` (modelos + cenários)
- `analisa.py`, `graficos.py` → `resultados/febre.png`, `resultados/movimento.png`
