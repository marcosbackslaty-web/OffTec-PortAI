/*
 * Febre Alerta — pulseira de monitoramento de febre e detecção de convulsão
 * Placa: Seeed XIAO nRF52840 Sense / Sense Plus
 * Core: "Seeed nRF52 Boards" (NÃO o "mbed-enabled") — usa Adafruit Bluefruit
 *
 * Bibliotecas (Gerenciador de Bibliotecas):
 *   - Seeed Arduino LSM6DS3
 *   - SparkFun MAX3010x Pulse and Proximity Sensor Library (se USE_MAX30102 = 1)
 *   - U8g2 (somente se USE_OLED = 1)
 *
 * O que faz:
 *   1. Lê o NTC reaproveitado do termômetro Multikids HC268 (divisor resistivo).
 *   2. Calcula a temperatura estimada e a VELOCIDADE de subida (°C/hora).
 *   3. (Opcional) lê o MAX30102 (I²C) e calcula pulso (bpm) e SpO₂.
 *   4. Usa o acelerômetro (IMU) para detectar movimentos rítmicos típicos de
 *      convulsão tônico-clônica e dispara alarme imediato.
 *   5. Envia tudo por BLE: serviço padrão Health Thermometer (0x1809),
 *      Battery (0x180F) e um serviço próprio com estado/alertas para o app.
 *
 * AVISO: protótipo experimental, NÃO é dispositivo médico. Não substitui
 * termômetro clínico, supervisão de um adulto nem orientação do pediatra.
 */

#include <bluefruit.h>
#include <Adafruit_LittleFS.h>
#include <InternalFileSystem.h>
#include <LSM6DS3.h>
#include <Wire.h>
#include <MAX30105.h>   // SparkFun MAX3010x (serve para o MAX30102)

using namespace Adafruit_LittleFS_Namespace;

// ======================= CONFIGURAÇÃO DE HARDWARE ==========================
#define USE_MAX30102     1   // 1 = MAX30102 no I²C (D4/D5), pulso + SpO₂
#define USE_OLED         0   // 1 = OLED SSD1306 0.42" 72x40 em D4/D5

// NTC: D2 (alimentação chaveada) -> R_FIXO -> A0 -> NTC -> GND
const int   PIN_NTC_POWER = D2;
const int   PIN_NTC_ADC   = A0;
const float R_FIXO        = 10000.0f;  // use resistor 1% do MESMO valor do NTC
const float NTC_R25       = 10000.0f;  // MEÇA o NTC do HC268 (veja README)
const float NTC_BETA      = 3950.0f;   // típico; refine com calibração 2 pontos

const int   PIN_PPG_INT   = D3;        // INT do MAX30102 (opcional; o firmware lê por polling)
const int   PIN_BOTAO     = D6;        // botão reaproveitado do HC268 (para GND)

// O MAX30102 gasta ~1,1 mA medindo e <1 µA desligado: mede 20 s a cada 60 s.
// Depois de suspeita de convulsão, mede sem parar por 5 min (SpO₂ após a crise).
const uint32_t PULSO_CICLO_MS   = 60000;
const uint32_t PULSO_LIGADO_MS  = 20000;
const uint32_t PULSO_ESTAB_MS   = 3000;  // descarta o começo (linha de base estabilizando)
const uint32_t PULSO_FORCA_MS   = 5UL * 60000;
const uint32_t PPG_IR_CONTATO   = 30000;  // IR abaixo disso: sensor sem pele na frente
const float    SPO2_MOV_MAX_G   = 0.05f;  // com movimento acima disso, SpO₂ não é confiável

// ======================= PARÂMETROS DE ALERTA ==============================
struct Config {
  uint32_t magic;
  float offset;          // somado à leitura do sensor -> temperatura estimada
  float limiarFebre;     // °C
  float limiarFebreAlta; // °C
  float limiarSubida;    // °C/hora
  float minParaSubida;   // só avisa subida rápida acima disso (°C estimado)
};
const uint32_t CFG_MAGIC = 0xFEB2E004;
// offset padrão 0,3 °C = sensor na AXILA (recomendado). No pulso use CAL (≈ +2,5 °C).
const Config CFG_PADRAO = { CFG_MAGIC, 0.3f, 37.8f, 39.0f, 1.0f, 37.2f };
Config cfg = CFG_PADRAO;

const float    PELE_MIN_CONTATO = 30.0f;          // abaixo disso: pulseira solta/fora
const uint32_t AQUEC_FEBRE_MS   = 5UL * 60000;    // sensor+carcaça esquentando: sem alerta de febre
const uint32_t AQUEC_SUBIDA_MS  = 10UL * 60000;   // e sem tendência (evita "subida" falsa ao vestir)

// Detecção de convulsão (IMU a 50 Hz; análise a cada 1 s sobre janela de 4 s)
const int   IMU_HZ            = 50;
const int   CONV_JANELA       = 4 * IMU_HZ;   // 200 amostras
const float CONV_RMS_MIN_G    = 0.15f; // intensidade mínima do movimento dinâmico (g)
const float CONV_FREQ_MIN     = 1.5f;  // Hz (abalos clônicos)
const float CONV_FREQ_MAX     = 5.0f;  // Hz
const float CONV_RITMO_MIN    = 0.45f; // autocorrelação mínima (0–1) = quão periódico
const int   CONV_SEG_ALARME   = 10;    // segundos para alarmar
const int   CONV_SEG_PRE      = 4;     // segundos para "suspeita"

// ======================= BLE =================================================
// Serviço próprio (bytes em little-endian, como o Bluefruit exige):
//   serviço  b0fe0001-3e5b-26a1-9d4e-0b77521f8a3c
//   status   b0fe0002-3e5b-26a1-9d4e-0b77521f8a3c  (read/notify, 13 bytes)
//   comando  b0fe0003-3e5b-26a1-9d4e-0b77521f8a3c  (write, texto)
const uint8_t UUID_SVC[]    = {0x3c,0x8a,0x1f,0x52,0x77,0x0b,0x4e,0x9d,0xa1,0x26,0x5b,0x3e,0x01,0x00,0xfe,0xb0};
const uint8_t UUID_STATUS[] = {0x3c,0x8a,0x1f,0x52,0x77,0x0b,0x4e,0x9d,0xa1,0x26,0x5b,0x3e,0x02,0x00,0xfe,0xb0};
const uint8_t UUID_CMD[]    = {0x3c,0x8a,0x1f,0x52,0x77,0x0b,0x4e,0x9d,0xa1,0x26,0x5b,0x3e,0x03,0x00,0xfe,0xb0};

BLEService        svcHts(UUID16_SVC_HEALTH_THERMOMETER);
BLECharacteristic chrTemp(UUID16_CHR_TEMPERATURE_MEASUREMENT);
BLEBas            blebas;
BLEService        svcFebre(UUID_SVC);
BLECharacteristic chrStatus(UUID_STATUS);
BLECharacteristic chrCmd(UUID_CMD);

// Bits de alerta
enum : uint8_t {
  AL_FEBRE        = 1 << 0,
  AL_SUBIDA       = 1 << 1,
  AL_FEBRE_ALTA   = 1 << 2,
  AL_CONV_SUSP    = 1 << 3,
  AL_CONVULSAO    = 1 << 4,
  AL_SEM_CONTATO  = 1 << 5,
  AL_BATERIA      = 1 << 6,
  AL_SILENCIADO   = 1 << 7,
};

// Pacote de estado (little-endian, 13 bytes) — o app decodifica isto
struct __attribute__((packed)) Status {
  int16_t  tempEst;   // °C x100 (estimada)
  int16_t  tempPele;  // °C x100 (bruta do sensor)
  int16_t  subida;    // °C/h x100
  uint8_t  bpm;       // 0 = sem leitura
  uint8_t  alertas;   // bits AL_*
  uint8_t  bateria;   // %
  uint8_t  convSeg;   // segundos de movimento rítmico contínuo
  uint16_t seq;
  uint8_t  spo2;      // % (0 = sem leitura válida)
};

// ======================= ESTADO ==============================================
LSM6DS3 imu(I2C_MODE, 0x6A);

const int   N_HIST = 60;           // 60 amostras x 10 s = 10 min
float       hist[N_HIST];
uint32_t    histT[N_HIST];
int         histN = 0, histI = 0;
float       tPele = NAN, tEst = NAN, subida = 0;
float       filtroPele = NAN;
uint8_t     alertas = 0;
uint32_t    contatoDesde = 0;            // início do contato atual com a pele
uint32_t    silenciadoAte = 0;
uint8_t     bpm = 0;
uint8_t     spo2 = 0;
float       convRms = 0;                 // intensidade do movimento (calculada no detector de convulsão)
float       movRapido = 0;               // intensidade do movimento com resposta rápida (τ ≈ 0,2 s)
uint32_t    movAte = 0;                  // até quando considerar "em movimento" (segura 2 s)
bool emMovimento() { return millis() < movAte || convRms > SPO2_MOV_MAX_G; }
int         convSeg = 0;
uint8_t     bateriaPct = 100;
uint16_t    seq = 0;

#if USE_OLED
#include <U8g2lib.h>
U8G2_SSD1306_72X40_ER_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
#endif

// ======================= CONFIG PERSISTENTE ==================================
void salvaConfig() {
  InternalFS.remove("/cfg.bin");
  File f(InternalFS);
  if (f.open("/cfg.bin", FILE_O_WRITE)) { f.write((uint8_t*)&cfg, sizeof cfg); f.close(); }
}
void carregaConfig() {
  File f(InternalFS);
  Config c;
  if (f.open("/cfg.bin", FILE_O_READ)) {
    if (f.read((uint8_t*)&c, sizeof c) == sizeof c && c.magic == CFG_MAGIC) cfg = c;
    f.close();
  }
}

// ======================= SENSORES ============================================
float lerNtcC() {
  digitalWrite(PIN_NTC_POWER, HIGH);   // liga o divisor só na hora (evita autoaquecimento)
  delay(3);
  uint32_t soma = 0;
  for (int i = 0; i < 16; i++) soma += analogRead(PIN_NTC_ADC);
  digitalWrite(PIN_NTC_POWER, LOW);
  float x = (soma / 16.0f) / 4095.0f;  // razão Vadc/VDD (referência = VDD)
  if (x <= 0.001f || x >= 0.999f) return NAN; // aberto/curto
  float rNtc = R_FIXO * x / (1.0f - x);
  float invT = 1.0f / 298.15f + logf(rNtc / NTC_R25) / NTC_BETA;
  return 1.0f / invT - 273.15f;
}

uint8_t lerBateria() {
#ifdef VBAT_ENABLE
  // VBAT_ENABLE fica SEMPRE em LOW (configurado no setup). Em HIGH, o pino
  // P0.31 recebe a tensão cheia da bateria pelo resistor de 1 MΩ e pode passar
  // do limite do chip. O divisor em LOW consome só ~3 µA.
  analogReference(AR_INTERNAL_3_0);
  delay(2);
  float mv = analogRead(PIN_VBAT) * 3000.0f / 4095.0f * (1510.0f / 510.0f);
  analogReference(AR_VDD4);
  int pct = (int)((mv - 3300.0f) / (4150.0f - 3300.0f) * 100.0f);
  return (uint8_t)constrain(pct, 0, 100);
#else
  return 100;
#endif
}

// Regressão linear das últimas amostras -> °C/hora
float calculaSubida() {
  if (histN < 12) return 0;            // precisa de ~2 min de dados
  double sx = 0, sy = 0, sxx = 0, sxy = 0;
  int n = histN;
  uint32_t t0 = histT[(histI - n + N_HIST) % N_HIST];
  for (int k = 0; k < n; k++) {
    int i = (histI - n + k + N_HIST) % N_HIST;
    double x = (histT[i] - t0) / 3600000.0; // horas
    double y = hist[i];
    sx += x; sy += y; sxx += x * x; sxy += x * y;
  }
  double den = n * sxx - sx * sx;
  if (den <= 0) return 0;
  return (float)((n * sxy - sx * sy) / den);
}

// --------- Pulso e SpO₂ (MAX30102) -----------------------------------------
#if USE_MAX30102
MAX30105 ppg;
bool ppgOk = false;
// Batimento: o IR CAI quando o sangue chega (mais absorção), então usamos -IR.
// Limiar = 55 % do pico recente + período refratário (ignora a onda dicrótica).
float pMed = 0, pPico = 0;
uint32_t bpmHora = 0, spo2Hora = 0;
bool  pAcima = false;
uint32_t pUltimo = 0;
float pIbiMed = 0;
uint32_t pUltimoValido = 0;
int   pRuins = 0;
// SpO₂ pela "razão das razões": R = (AC_red/DC_red)/(AC_ir/DC_ir), janela de 4 s
float irBase = 0, redBase = 0; double irAc2 = 0, redAc2 = 0; int nSpo2 = 0; bool movJanela = false;
uint32_t ppgT = 0, ppgForcaAte = 0;

void resetaPpg(uint32_t agora) {
  pMed = 0; pPico = 0; pIbiMed = 0; pUltimo = agora; pRuins = 0; pAcima = false;
  irBase = redBase = 0; irAc2 = redAc2 = 0; nSpo2 = 0; movJanela = false; ppgT = agora;
}

void processaBatimento(uint32_t agora, float v) {
  if (pMed == 0) pMed = v;
  pMed += (v - pMed) * 0.02f;                 // linha de base (τ ≈ 1 s)
  float d = v - pMed;
  pPico = max(d, pPico * 0.99f);              // envelope de pico (τ ≈ 2 s)
  float lim = pPico * 0.55f;
  uint32_t refrat = pIbiMed > 0 ? (uint32_t)(pIbiMed * 0.6f) : 250;
  if (!pAcima && d > lim && pPico > 25 && agora - pUltimo > refrat) {
    pAcima = true;
    uint32_t ibi = agora - pUltimo;
    pUltimo = agora;
    bool plausivel = ibi > 250 && ibi < 1500;                 // 40–240 bpm
    bool coerente  = pIbiMed == 0 || fabsf(ibi - pIbiMed) < 0.3f * pIbiMed;
    if (plausivel && coerente) {
      pIbiMed = pIbiMed == 0 ? ibi : pIbiMed * 0.8f + ibi * 0.2f;
      pUltimoValido = agora; pRuins = 0;
    } else if (plausivel && ++pRuins >= 4) {  // ritmo mudou mesmo: recomeça
      pIbiMed = ibi; pRuins = 0;
    }
  } else if (pAcima && d < lim * 0.5f) {
    pAcima = false;
  }
  if (pIbiMed > 0 && agora - pUltimoValido < 5000 && !emMovimento()) {
    bpm = (uint8_t)(60000.0f / pIbiMed); bpmHora = agora;
  }
}

void processaSpo2(uint32_t agora, float ir, float red) {
  if (irBase == 0) { irBase = ir; redBase = red; }
  irBase += (ir - irBase) * 0.02f; redBase += (red - redBase) * 0.02f;
  float ai = ir - irBase, ar = red - redBase;
  irAc2 += ai * ai; redAc2 += ar * ar;
  if (emMovimento()) movJanela = true;
  if (++nSpo2 >= 4 * 50) {                    // 4 s a 50 amostras/s
    float acIr = sqrtf(irAc2 / nSpo2), acRed = sqrtf(redAc2 / nSpo2);
    bool pulsoOk = agora - pUltimoValido < 3000;
    if (!movJanela && pulsoOk && acIr > 1 && irBase > 0 && redBase > 0) {
      float r = (acRed / redBase) / (acIr / irBase);
      float s = 110.0f - 25.0f * r;           // curva empírica típica; calibrar contra oxímetro
      if (s >= 70 && s <= 100) { spo2 = (uint8_t)lroundf(s); spo2Hora = agora; }
    } else if (movJanela) {
      spo2 = 0;                               // com movimento, melhor "sem leitura" que número errado
    }
    irAc2 = redAc2 = 0; nSpo2 = 0; movJanela = false;
  }
}

// Liga/desliga o MAX30102 em ciclos e consome as amostras da FIFO
void cicloPulso(uint32_t agora) {
  if (!ppgOk) return;
  if (alertas & (AL_CONV_SUSP | AL_CONVULSAO)) ppgForcaAte = agora + PULSO_FORCA_MS;
  uint32_t fase = agora % PULSO_CICLO_MS;
  bool ligado = fase < PULSO_LIGADO_MS || agora < ppgForcaAte;
  static bool estava = false;
  static uint32_t desde = 0;
  if (ligado && !estava) { ppg.wakeUp(); resetaPpg(agora); desde = agora; }
  if (!ligado && estava) ppg.shutDown();
  estava = ligado;
  if (ligado) {
    ppg.check();
    while (ppg.available()) {
      float ir = ppg.getFIFOIR(), red = ppg.getFIFORed();
      ppg.nextSample();
      ppgT += 20;                              // 50 amostras/s
      if (ir < PPG_IR_CONTATO) { resetaPpg(ppgT); continue; }  // sem pele na frente
      if (ppgT - desde < PULSO_ESTAB_MS) { pMed = 0; irBase = 0; continue; }
      processaBatimento(ppgT, -ir);
      processaSpo2(ppgT, ir, red);
    }
  }
  if (emMovimento()) { bpm = 0; spo2 = 0; }             // movimento: leituras não confiáveis
  if (agora - bpmHora > 2 * PULSO_CICLO_MS) bpm = 0;    // leitura velha demais
  if (agora - spo2Hora > 2 * PULSO_CICLO_MS) spo2 = 0;
}
#endif

// --------- Convulsão: movimento rítmico forte e sustentado -------------------
// 1) Passa-altas em CADA eixo (tira a gravidade sem perder movimentos laterais;
//    a versão antiga usava o módulo |a| e não via abalos perpendiculares à gravidade).
// 2) e = intensidade do movimento dinâmico.
// 3) A cada 1 s, na janela de 4 s: intensidade RMS e autocorrelação de e nos
//    atrasos de 1,5–5 Hz. Abalos clônicos são periódicos (pico de autocorrelação);
//    choro/esperneio é irregular; virar no sono é lento e liso (sem pico).
float hpX = 0, hpY = 0, hpZ = 0, pvX = 0, pvY = 0, pvZ = 1;
float convBuf[CONV_JANELA]; int convI = 0, convCheio = 0, convConta = 0;
float convRitmo = 0;                        // último valor (diagnóstico)
float ritmoJanela() {
  float m = 0;
  for (int i = 0; i < CONV_JANELA; i++) m += convBuf[i];
  m /= CONV_JANELA;
  float r0 = 0;
  for (int i = 0; i < CONV_JANELA; i++) { float d = convBuf[i] - m; r0 += d * d; }
  if (r0 <= 1e-9f) return 0;
  const int lagMin = (int)(IMU_HZ / CONV_FREQ_MAX), lagMax = (int)(IMU_HZ / CONV_FREQ_MIN);
  float melhor = 0, menorAteAqui = 1;
  float rAnt = 1;
  for (int L = 1; L <= lagMax + 1; L++) {
    float r = 0;
    for (int i = 0; i + L < CONV_JANELA; i++) {
      int a = (convI + i) % CONV_JANELA, b = (convI + i + L) % CONV_JANELA;
      r += (convBuf[a] - m) * (convBuf[b] - m);
    }
    r /= r0;
    if (L >= lagMin && L <= lagMax && r > rAnt) {
      // candidato: subida depois de um vale — exige vale bem abaixo (periodicidade real)
      if (r - menorAteAqui > 0.3f && r > melhor) melhor = r;
    }
    if (r < menorAteAqui) menorAteAqui = r;
    rAnt = r;
  }
  return melhor;
}
void processaImu() {
  float ax = imu.readFloatAccelX(), ay = imu.readFloatAccelY(), az = imu.readFloatAccelZ();
  const float k = 0.94f;                      // passa-altas ~0,5 Hz a 50 Hz
  hpX = k * (hpX + ax - pvX); pvX = ax;
  hpY = k * (hpY + ay - pvY); pvY = ay;
  hpZ = k * (hpZ + az - pvZ); pvZ = az;
  float e = sqrtf(hpX * hpX + hpY * hpY + hpZ * hpZ);
  convBuf[convI] = e;
  movRapido = sqrtf(movRapido * movRapido * 0.9f + e * e * 0.1f);   // RMS rápido (τ ≈ 0,2 s)
  if (movRapido > SPO2_MOV_MAX_G) movAte = millis() + 2000;
  convI = (convI + 1) % CONV_JANELA;
  if (convCheio < CONV_JANELA) convCheio++;
  if (++convConta >= IMU_HZ && convCheio == CONV_JANELA) {   // a cada 1 s
    convConta = 0;
    float q = 0;
    for (int i = 0; i < CONV_JANELA; i++) q += convBuf[i] * convBuf[i];
    convRms = sqrtf(q / CONV_JANELA);
    convRitmo = convRms >= CONV_RMS_MIN_G ? ritmoJanela() : 0;
    bool ritmico = convRitmo >= CONV_RITMO_MIN;
    convSeg = ritmico ? min(convSeg + 1, 255) : max(convSeg - 2, 0); // tolera pausas curtas
  }
}

// ======================= ALERTAS ============================================
void avaliaAlertas() {
  uint8_t a = 0;
  bool contato = !isnan(tPele) && tPele >= PELE_MIN_CONTATO;
  if (!contato) a |= AL_SEM_CONTATO;
  uint32_t emContato = contato ? millis() - contatoDesde : 0;
  if (contato && !isnan(tEst) && emContato >= AQUEC_FEBRE_MS) {
    // histerese: liga no limiar, desliga um pouco abaixo (evita pisca-pisca)
    bool f = alertas & AL_FEBRE, fa = alertas & AL_FEBRE_ALTA, su = alertas & AL_SUBIDA;
    if (tEst >= cfg.limiarFebre     - (f  ? 0.3f : 0)) a |= AL_FEBRE;
    if (tEst >= cfg.limiarFebreAlta - (fa ? 0.2f : 0)) a |= AL_FEBRE_ALTA;
    if (emContato >= AQUEC_SUBIDA_MS && tEst >= cfg.minParaSubida &&
        subida >= cfg.limiarSubida * (su ? 0.7f : 1.0f)) a |= AL_SUBIDA;
  }
  if (convSeg >= CONV_SEG_PRE)    a |= AL_CONV_SUSP;
  if (convSeg >= CONV_SEG_ALARME) a |= AL_CONVULSAO;
  if (bateriaPct <= 15)           a |= AL_BATERIA;
  if (millis() < silenciadoAte && !(a & AL_CONVULSAO)) a |= AL_SILENCIADO; // convulsão nunca é silenciada
  alertas = a;
}

void atualizaLed() {
  // LEDs RGB do XIAO são ativos em nível baixo. Pisca curto para economizar.
  static uint32_t t = 0;
  uint32_t agora = millis();
  bool grave = alertas & (AL_CONVULSAO | AL_FEBRE_ALTA | AL_SUBIDA);
  uint32_t periodo = grave ? 500 : 5000;
  bool on = (agora - t) % periodo < 40;
  digitalWrite(LED_RED,   !(on && grave));
  digitalWrite(LED_GREEN, !(on && !grave && !(alertas & AL_FEBRE)));
  digitalWrite(LED_BLUE,  !(on && (alertas & AL_FEBRE) && !grave));
}

// ======================= BLE ================================================
void ieee11073(float v, uint8_t out[4]) {
  int32_t m = (int32_t)lroundf(v * 100.0f);  // expoente -2
  out[0] = m & 0xFF; out[1] = (m >> 8) & 0xFF; out[2] = (m >> 16) & 0xFF; out[3] = 0xFE;
}

void publica() {
  Status s;
  s.tempEst  = isnan(tEst)  ? INT16_MIN : (int16_t)lroundf(tEst * 100);
  s.tempPele = isnan(tPele) ? INT16_MIN : (int16_t)lroundf(tPele * 100);
  s.subida   = (int16_t)constrain(lroundf(subida * 100), -32000, 32000);
  s.bpm = bpm; s.alertas = alertas; s.bateria = bateriaPct;
  s.convSeg = (uint8_t)convSeg; s.seq = seq++; s.spo2 = spo2;
  chrStatus.write((uint8_t*)&s, sizeof s);
  if (Bluefruit.connected()) chrStatus.notify((uint8_t*)&s, sizeof s);
}

void publicaHts() {
  if (isnan(tEst) || !Bluefruit.connected()) return;
  uint8_t m[5] = {0x00};                      // flags: Celsius, sem timestamp
  ieee11073(tEst, m + 1);
  chrTemp.indicate(m, sizeof m);
}

void executaComando(String c) {
  c.trim(); c.toUpperCase();
  if (c.startsWith("CAL ")) {                 // CAL 36.7 = temperatura axilar de referência agora
    float ref = c.substring(4).toFloat();
    if (!isnan(filtroPele) && ref > 34 && ref < 42) { cfg.offset = ref - filtroPele; salvaConfig(); }
  } else if (c.startsWith("OFF "))  { cfg.offset = c.substring(4).toFloat(); salvaConfig(); }
  else if (c.startsWith("FEBRE ")) { cfg.limiarFebre = c.substring(6).toFloat(); salvaConfig(); }
  else if (c.startsWith("ALTA "))  { cfg.limiarFebreAlta = c.substring(5).toFloat(); salvaConfig(); }
  else if (c.startsWith("SUBIDA ")){ cfg.limiarSubida = c.substring(7).toFloat(); salvaConfig(); }
  else if (c == "ACK")             { silenciadoAte = millis() + 15UL * 60 * 1000; } // 15 min
  else if (c == "RESET")           { cfg = CFG_PADRAO; salvaConfig(); }
  Serial.printf("cfg: offset=%.2f febre=%.1f alta=%.1f subida=%.2f\n",
                cfg.offset, cfg.limiarFebre, cfg.limiarFebreAlta, cfg.limiarSubida);
}

void onCmd(uint16_t, BLECharacteristic*, uint8_t* data, uint16_t len) {
  char buf[33]; if (len > 32) len = 32;
  memcpy(buf, data, len); buf[len] = 0;
  executaComando(String(buf));
}

void iniciaBle() {
  Bluefruit.configPrphBandwidth(BANDWIDTH_MAX);
  Bluefruit.begin();
  Bluefruit.setTxPower(0);
  Bluefruit.setName("FebreAlerta");

  svcHts.begin();
  chrTemp.setProperties(CHR_PROPS_INDICATE);
  chrTemp.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
  chrTemp.setFixedLen(5);
  chrTemp.begin();

  blebas.begin();
  blebas.write(bateriaPct);

  svcFebre.begin();
  chrStatus.setProperties(CHR_PROPS_READ | CHR_PROPS_NOTIFY);
  chrStatus.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
  chrStatus.setFixedLen(sizeof(Status));
  chrStatus.begin();
  chrCmd.setProperties(CHR_PROPS_WRITE | CHR_PROPS_WRITE_WO_RESP);
  chrCmd.setPermission(SECMODE_NO_ACCESS, SECMODE_OPEN);
  chrCmd.setMaxLen(32);
  chrCmd.setWriteCallback(onCmd);
  chrCmd.begin();

  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addTxPower();
  Bluefruit.Advertising.addService(svcFebre);
  Bluefruit.ScanResponse.addName();
  Bluefruit.Advertising.restartOnDisconnect(true);
  Bluefruit.Advertising.setInterval(160, 1600);  // 100 ms rápido, depois 1 s
  Bluefruit.Advertising.setFastTimeout(30);
  Bluefruit.Advertising.start(0);
}

#if USE_OLED
void desenhaOled();
#endif

// Botão do HC268: toque curto = mostra a tela 5 s; segurar 2 s = silencia febre 15 min
uint32_t telaAte = 0;
void trataBotao(uint32_t agora) {
  static uint32_t desde = 0; static bool preso = false, feito = false;
  bool p = digitalRead(PIN_BOTAO) == LOW;
  if (p && !preso) { desde = agora; feito = false; }
  if (p && !feito && agora - desde >= 2000) { executaComando("ACK"); feito = true; }
  if (!p && preso && agora - desde >= 30 && agora - desde < 2000) telaAte = agora + 5000;
  preso = p;
#if USE_OLED
  static bool acesa = false;
  bool deveAcender = agora < telaAte || (alertas & AL_CONVULSAO);
  if (deveAcender != acesa) { oled.setPowerSave(deveAcender ? 0 : 1); acesa = deveAcender; }
  static uint32_t tDes = 0;
  if (acesa && agora - tDes >= 500) { tDes = agora; desenhaOled(); }
#endif
}

#if USE_OLED
void desenhaOled() {
  oled.clearBuffer();
  oled.setFont(u8g2_font_logisoso16_tf);
  char b[12];
  if (alertas & AL_SEM_CONTATO) strcpy(b, "--.-");
  else snprintf(b, sizeof b, "%.1f", tEst);
  oled.drawStr(0, 18, b);
  oled.setFont(u8g2_font_5x7_tf);
  if (alertas & AL_CONVULSAO)      oled.drawStr(0, 30, "CONVULSAO!");
  else if (alertas & AL_SUBIDA)    { snprintf(b, sizeof b, "+%.1fC/h", subida); oled.drawStr(0, 30, b); }
  else if (alertas & AL_FEBRE)     oled.drawStr(0, 30, "FEBRE");
  if (bpm) { snprintf(b, sizeof b, "%u bpm", bpm); oled.drawStr(0, 39, b); }
  snprintf(b, sizeof b, "%u%%", bateriaPct); oled.drawStr(50, 39, b);
  oled.sendBuffer();
}
#endif

// ======================= SETUP / LOOP =======================================
void setup() {
  Serial.begin(115200);
  pinMode(LED_RED, OUTPUT); pinMode(LED_GREEN, OUTPUT); pinMode(LED_BLUE, OUTPUT);
  digitalWrite(LED_RED, HIGH); digitalWrite(LED_GREEN, HIGH); digitalWrite(LED_BLUE, HIGH);

  pinMode(PIN_NTC_POWER, OUTPUT); digitalWrite(PIN_NTC_POWER, LOW);
  pinMode(PIN_PPG_INT, INPUT_PULLUP);
  pinMode(PIN_BOTAO, INPUT_PULLUP);
#ifdef VBAT_ENABLE
  pinMode(VBAT_ENABLE, OUTPUT); digitalWrite(VBAT_ENABLE, LOW);    // nunca HIGH (ver lerBateria)
#endif
  // PIN_CHARGING_CURRENT não é tocado: carga padrão de 50 mA, segura para LiPo de 80–150 mAh
  analogReadResolution(12);
  analogReference(AR_VDD4);   // fundo de escala = VDD -> leitura radiométrica do divisor

  InternalFS.begin();
  carregaConfig();

#ifdef PIN_LSM6DS3TR_C_POWER
  pinMode(PIN_LSM6DS3TR_C_POWER, OUTPUT);
  digitalWrite(PIN_LSM6DS3TR_C_POWER, HIGH);
  delay(10);
#endif
  // Só acelerômetro, 104 Hz, ±4 g: menos consumo e mais resolução que o padrão (gyro ligado, 416 Hz, ±16 g)
  imu.settings.gyroEnabled     = 0;
  imu.settings.accelRange      = 4;
  imu.settings.accelSampleRate = 104;
  imu.settings.accelBandWidth  = 50;
  if (imu.begin() != 0) Serial.println("ERRO: IMU nao iniciou");

#if USE_MAX30102
  Wire.begin();
  ppgOk = ppg.begin(Wire, I2C_SPEED_FAST);
  if (ppgOk) {
    // LED 6,4 mA, média de 2, modo Red+IR, 100 Hz (-> 50 amostras/s), pulso 411 µs, 18 bits
    ppg.setup(0x1F, 2, 2, 100, 411, 16384);
    ppg.shutDown();
  } else {
    Serial.println("ERRO: MAX30102 nao respondeu (fios SDA/SCL? pull-ups em 1,8 V?)");
  }
#endif
#if USE_OLED
  oled.begin();
  oled.setPowerSave(1);       // OLED gasta 5–10 mA aceso: só liga pelo botão
#endif

  bateriaPct = lerBateria();
  iniciaBle();
  Serial.println("Febre Alerta pronto. Comandos: CAL 36.7 | OFF 2.5 | FEBRE 37.8 | ALTA 39 | SUBIDA 1.0 | ACK | RESET");
}

void loop() {
  static uint32_t tImu = 0, tTemp = 0, tHist = 0, tPub = 0, tBat = 0;
  uint32_t agora = millis();

  if (agora - tImu >= 1000 / IMU_HZ) {   // 50 Hz: IMU + pulso
    tImu = agora;
    processaImu();
#if USE_MAX30102
    cicloPulso(agora);
#endif
  }

  if (agora - tTemp >= 2000) {           // temperatura a cada 2 s, filtrada
    tTemp = agora;
    float t = lerNtcC();
    tPele = t;
    if (!isnan(t)) filtroPele = isnan(filtroPele) ? t : filtroPele + (t - filtroPele) * 0.2f;
    tEst = isnan(filtroPele) ? NAN : filtroPele + cfg.offset;
    bool contato = !isnan(t) && t >= PELE_MIN_CONTATO;
    if (contato && !contatoDesde) contatoDesde = agora ? agora : 1;
    if (!contato) contatoDesde = 0;
  }

  if (agora - tHist >= 10000) {          // histórico a cada 10 s para a tendência
    tHist = agora;
    bool aquecido = !isnan(filtroPele) && filtroPele >= PELE_MIN_CONTATO &&
                    contatoDesde && agora - contatoDesde >= AQUEC_FEBRE_MS;
    if (aquecido) {                      // só entra no histórico depois do aquecimento
      hist[histI] = filtroPele; histT[histI] = agora;
      histI = (histI + 1) % N_HIST; if (histN < N_HIST) histN++;
      subida = calculaSubida();
    } else {
      histN = 0; subida = 0;             // perdeu contato: recomeça a tendência
    }
  }

  if (agora - tBat >= 60000) { tBat = agora; bateriaPct = lerBateria(); blebas.notify(bateriaPct); }

  // Convulsão publica imediatamente; o resto a cada 5 s
  uint8_t antes = alertas;
  avaliaAlertas();
  bool urgente = (alertas & (AL_CONVULSAO | AL_CONV_SUSP)) && alertas != antes;
  if (urgente || agora - tPub >= 5000) {
    tPub = agora;
    publica();
    publicaHts();
    Serial.printf("pele=%.2f est=%.2f subida=%+.2fC/h bpm=%u spo2=%u conv=%ds alertas=0x%02X bat=%u%%\n",
                  tPele, tEst, subida, bpm, spo2, convSeg, alertas, bateriaPct);
  }
  atualizaLed();
  trataBotao(agora);

  if (Serial.available()) executaComando(Serial.readStringUntil('\n'));
  delay(2);
}
