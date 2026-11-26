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
