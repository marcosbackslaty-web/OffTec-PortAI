/*
 * Febre Alerta — pulseira de monitoramento de febre e detecção de convulsão
 * Placa: Seeed XIAO nRF52840 Sense / Sense Plus
 * Core: "Seeed nRF52 Boards" (NÃO o "mbed-enabled") — usa Adafruit Bluefruit
 *
 * Bibliotecas (Gerenciador de Bibliotecas):
 *   - Seeed Arduino LSM6DS3
 *   - U8g2 (somente se USE_OLED = 1)
 *
 * O que faz:
 *   1. Lê o NTC reaproveitado do termômetro Multikids HC268 (divisor resistivo).
 *   2. Calcula a temperatura estimada e a VELOCIDADE de subida (°C/hora).
 *   3. (Opcional) lê o sensor de pulso SP-01 e calcula BPM.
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

using namespace Adafruit_LittleFS_Namespace;

// ======================= CONFIGURAÇÃO DE HARDWARE ==========================
#define USE_PULSE_SENSOR 1   // 1 = SP-01 ligado em A1
#define USE_OLED         0   // 1 = OLED SSD1306 0.42" 72x40 em D4/D5

// NTC: D2 (alimentação chaveada) -> R_FIXO -> A0 -> NTC -> GND
const int   PIN_NTC_POWER = D2;
const int   PIN_NTC_ADC   = A0;
const float R_FIXO        = 10000.0f;  // use resistor 1% do MESMO valor do NTC
const float NTC_R25       = 10000.0f;  // MEÇA o NTC do HC268 (veja README)
const float NTC_BETA      = 3950.0f;   // típico; refine com calibração 2 pontos

const int   PIN_PULSE     = A1;        // sinal (fio roxo/amarelo) do SP-01

// ======================= PARÂMETROS DE ALERTA ==============================
struct Config {
  uint32_t magic;
  float offset;          // somado à temperatura da pele -> temperatura estimada
  float limiarFebre;     // °C
  float limiarFebreAlta; // °C
  float limiarSubida;    // °C/hora
  float minParaSubida;   // só avisa subida rápida acima disso (°C estimado)
};
const uint32_t CFG_MAGIC = 0xFEB2E003;
Config cfg = { CFG_MAGIC, 2.5f, 37.8f, 39.0f, 1.0f, 37.2f };

const float PELE_MIN_CONTATO = 30.0f; // abaixo disso: pulseira solta/fora

// Detecção de convulsão (IMU a 50 Hz, janelas de 1 s)
const int   IMU_HZ            = 50;
const float CONV_RMS_MIN_G    = 0.25f; // intensidade mínima do tremor (g)
const float CONV_FREQ_MIN     = 1.5f;  // Hz
const float CONV_FREQ_MAX     = 8.0f;  // Hz
const int   CONV_SEG_ALARME   = 10;    // segundos seguidos para alarmar
const int   CONV_SEG_PRE      = 4;     // segundos para "suspeita"

// ======================= BLE =================================================
// Serviço próprio (bytes em little-endian, como o Bluefruit exige):
//   serviço  b0fe0001-3e5b-26a1-9d4e-0b77521f8a3c
//   status   b0fe0002-3e5b-26a1-9d4e-0b77521f8a3c  (read/notify, 12 bytes)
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

// Pacote de estado (little-endian, 12 bytes) — o app decodifica isto
struct __attribute__((packed)) Status {
  int16_t  tempEst;   // °C x100 (estimada)
  int16_t  tempPele;  // °C x100 (bruta do sensor)
  int16_t  subida;    // °C/h x100
  uint8_t  bpm;       // 0 = sem leitura
  uint8_t  alertas;   // bits AL_*
  uint8_t  bateria;   // %
  uint8_t  convSeg;   // segundos de movimento rítmico contínuo
  uint16_t seq;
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
uint32_t    silenciadoAte = 0;
uint8_t     bpm = 0;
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
  pinMode(VBAT_ENABLE, OUTPUT);
  digitalWrite(VBAT_ENABLE, LOW);
  analogReference(AR_INTERNAL_3_0);
  delay(2);
  float mv = analogRead(PIN_VBAT) * 3000.0f / 4095.0f * (1510.0f / 510.0f);
  digitalWrite(VBAT_ENABLE, HIGH);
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

// --------- Pulso (SP-01): detecção de picos com limiar adaptativo ------------
#if USE_PULSE_SENSOR
float pMed = 2000, pAmp = 200;
bool  pAcima = false;
uint32_t pUltimo = 0;
float pIbiMed = 0;
uint32_t pUltimoValido = 0;
void processaPulso(uint32_t agora) {
  float v = analogRead(PIN_PULSE);
  pMed += (v - pMed) * 0.02f;                 // linha de base
  float d = v - pMed;
  pAmp += (fabsf(d) - pAmp) * 0.01f;          // amplitude média
  float lim = pAmp * 0.6f;
  if (!pAcima && d > lim && pAmp > 15) {
    pAcima = true;
    uint32_t ibi = agora - pUltimo;
    pUltimo = agora;
    if (ibi > 250 && ibi < 1500) {             // 40–240 bpm
      pIbiMed = pIbiMed == 0 ? ibi : pIbiMed * 0.8f + ibi * 0.2f;
      pUltimoValido = agora;
    }
  } else if (pAcima && d < 0) {
    pAcima = false;
  }
  bpm = (pIbiMed > 0 && agora - pUltimoValido < 5000) ? (uint8_t)(60000.0f / pIbiMed) : 0;
}
#endif

// --------- Convulsão: movimento rítmico forte e sustentado -------------------
float accHp = 0, accPrev = 0, accLp = 0;
float sumSq = 0; int nAmostras = 0; int cruzamentos = 0; bool sinalPos = false;
void processaImu() {
  float ax = imu.readFloatAccelX(), ay = imu.readFloatAccelY(), az = imu.readFloatAccelZ();
  float mag = sqrtf(ax * ax + ay * ay + az * az);
  // passa-altas ~0.5 Hz (remove gravidade) + passa-baixas ~10 Hz
  accHp = 0.94f * (accHp + mag - accPrev);
  accPrev = mag;
  accLp += (accHp - accLp) * 0.55f;
  sumSq += accLp * accLp;
  bool pos = accLp > 0.03f ? true : (accLp < -0.03f ? false : sinalPos);
  if (pos != sinalPos) { cruzamentos++; sinalPos = pos; }
  if (++nAmostras >= IMU_HZ) {                // fecha janela de 1 s
    float rms  = sqrtf(sumSq / nAmostras);
    float freq = cruzamentos / 2.0f;
    bool ritmico = rms >= CONV_RMS_MIN_G && freq >= CONV_FREQ_MIN && freq <= CONV_FREQ_MAX;
    convSeg = ritmico ? min(convSeg + 1, 255) : max(convSeg - 2, 0); // tolera pausas curtas
    sumSq = 0; nAmostras = 0; cruzamentos = 0;
  }
}

// ======================= ALERTAS ============================================
void avaliaAlertas() {
  uint8_t a = 0;
  bool contato = !isnan(tPele) && tPele >= PELE_MIN_CONTATO;
  if (!contato) a |= AL_SEM_CONTATO;
  if (contato && !isnan(tEst)) {
    bool febreAntes = alertas & AL_FEBRE;
    if (tEst >= cfg.limiarFebre || (febreAntes && tEst >= cfg.limiarFebre - 0.3f)) a |= AL_FEBRE;
    if (tEst >= cfg.limiarFebreAlta) a |= AL_FEBRE_ALTA;
    if (subida >= cfg.limiarSubida && tEst >= cfg.minParaSubida) a |= AL_SUBIDA;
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
  s.convSeg = (uint8_t)convSeg; s.seq = seq++;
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
  else if (c == "RESET")           { cfg = Config{ CFG_MAGIC, 2.5f, 37.8f, 39.0f, 1.0f, 37.2f }; salvaConfig(); }
  Serial.printf("cfg: offset=%.2f febre=%.1f alta=%.1f subida=%.2f\n",
                cfg.offset, cfg.limiarFebre, cfg.limiarFebreAlta, cfg.limiarSubida);
}

void onCmd(uint16_t, BLECharacteristic*, uint8_t* data, uint16_t len) {
  char buf[33]; len = min<uint16_t>(len, 32);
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
  analogReadResolution(12);
  analogReference(AR_VDD4);   // fundo de escala = VDD -> leitura radiométrica do divisor

  InternalFS.begin();
  carregaConfig();

#ifdef PIN_LSM6DS3TR_C_POWER
  pinMode(PIN_LSM6DS3TR_C_POWER, OUTPUT);
  digitalWrite(PIN_LSM6DS3TR_C_POWER, HIGH);
  delay(10);
#endif
  if (imu.begin() != 0) Serial.println("ERRO: IMU nao iniciou");

#if USE_OLED
  oled.begin();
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
#if USE_PULSE_SENSOR
    processaPulso(agora);
#endif
  }

  if (agora - tTemp >= 2000) {           // temperatura a cada 2 s, filtrada
    tTemp = agora;
    float t = lerNtcC();
    tPele = t;
    if (!isnan(t)) filtroPele = isnan(filtroPele) ? t : filtroPele + (t - filtroPele) * 0.2f;
    tEst = isnan(filtroPele) ? NAN : filtroPele + cfg.offset;
  }

  if (agora - tHist >= 10000) {          // histórico a cada 10 s para a tendência
    tHist = agora;
    if (!isnan(filtroPele) && filtroPele >= PELE_MIN_CONTATO) {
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
#if USE_OLED
    desenhaOled();
#endif
    Serial.printf("pele=%.2f est=%.2f subida=%+.2fC/h bpm=%u conv=%ds alertas=0x%02X bat=%u%%\n",
                  tPele, tEst, subida, bpm, convSeg, alertas, bateriaPct);
  }
  atualizaLed();

  if (Serial.available()) executaComando(Serial.readStringUntil('\n'));
  delay(2);
}
