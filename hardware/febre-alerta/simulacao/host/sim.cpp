// Simulação "firmware no circuito": compila o .ino REAL no PC e alimenta os
// pinos com modelos do circuito (divisor NTC, ADC, bateria), do corpo
// (temperatura central/axila/pulso, batimento) e do movimento (acelerômetro).
//
//   g++ -std=gnu++17 -O2 -Imock -include Arduino.h sim.cpp -o sim
//   ./sim <cenario> > saida.csv
//
// Cenários: febre_pulso febre_axila cobertor_pulso cobertor_axila normal_axila
//           movimento   (ver main)
#include "Arduino.h"
#include <random>
#include <vector>
#include <map>
#include "bluefruit.h"
#include "InternalFileSystem.h"
#include "MAX30105.h"

namespace sim {
uint64_t us = 0;
int pinMode_[64], pinLevel[64];
int aref = 0;
std::function<int(int)> analog;
std::function<void(float*)> accel;
std::function<int(int)> digitalIn;
std::function<void(const char*, const uint8_t*, uint16_t)> bleTx;
std::function<void(double, uint32_t&, uint32_t&)> ppg;
double ppgOnSeg = 0;
bool echo = false;
std::deque<std::string> serialIn;
}
SerialMock Serial;
TwoWire Wire;
BluefruitMock Bluefruit;
Adafruit_LittleFS_Namespace::FS InternalFS;

#include "../../firmware/febre_alerta/febre_alerta.ino"

// ============================ MODELOS ========================================
static std::mt19937 rng(42);
static double gauss(double s) { std::normal_distribution<double> d(0, s); return d(rng); }
static double uni() { std::uniform_real_distribution<double> d(0, 1); return d(rng); }
static double tmin() { return sim::us / 60e6; }
static double tseg() { return sim::us / 1e6; }

// ---- Circuito do NTC (valores "reais" de uma peça com tolerância) ----
struct Circuito {
  double vdd = 3.3, rGpio = 100;            // resistência de saída do GPIO (SPICE)
  double rFixo = 10000 * 1.005;             // resistor 1% (aqui +0,5%)
  double r25 = 10000 * 0.99, beta = 3970;   // NTC real difere do nominal (1%/0,5%)
  double ruidoLsb = 1.5;                    // ruído do SAADC
  double vbat = 3.90;
} C;

double tSensor = 25;                         // temperatura da pastilha do NTC
int adcNtc() {
  if (sim::pinLevel[D2] != HIGH) return (int)std::max(0.0, gauss(1));
  double r = C.r25 * exp(C.beta * (1 / (tSensor + 273.15) - 1 / 298.15));
  double v = C.vdd * r / (C.rGpio + C.rFixo + r);
  int code = (int)lround(v / C.vdd * 4095 + gauss(C.ruidoLsb));
  return std::clamp(code, 0, 4095);
}

// ---- Corpo: temperatura central, axila e pele do pulso ----
struct Corpo {
  bool febre = false; double inicioFebre = 60, amplitude = 2.8, tauMin = 15; // subida máx ≈ 2,8 °C/h
  bool cobertor = false; double inicioCobertor = 120;
  bool noAxila = false;                       // onde o sensor está
  double axila = 36.4, pele = 34.0, central = 36.8, dCentral = 0;
  double contatoAte = 1e9;                    // minuto em que a pulseira sai
  void passo(double dtMin) {
    double t = tmin();
    double nova = 36.8 + (febre ? amplitude / (1 + exp(-(t - inicioFebre - 30) / tauMin)) : 0);
    dCentral = (nova - central) / dtMin * 60; central = nova;          // °C/h
    double cob = (cobertor && t > inicioCobertor) ? 1 : 0;
    // axila: segue a central com atraso de ~6 min (cobertor quase não afeta)
    axila += ((central - 0.4 + 0.2 * cob) - axila) * dtMin / 6;
    // pulso: vasoconstrição na subida (calafrio) puxa a pele para BAIXO
    double vaso = 1.2 * std::clamp(dCentral / 2.0, 0.0, 1.0);
    double alvoPele = 34.0 + 0.6 * (central - 36.8) - vaso + 1.5 * cob;
    pele += (alvoPele - pele) * dtMin / 10;
  }
  double localSensor() {
    if (tmin() > contatoAte) return 24.0;     // ar do quarto
    return noAxila ? axila : pele;
  }
  double bpm() { return 115 + 10 * (central - 36.8); }  // ~10 bpm por °C
} B;

// ---- MAX30102: sinais IR e vermelho (PPG) ----
// DC ~80 000 contagens (18 bits) com pele; o IR CAI ~1 % a cada batimento.
// Vermelho: índice de perfusão = R·PI_ir, com R = (110 − SpO₂)/25 (mesma curva do firmware).
double fasePulso = 0, ultimoTp = 0; bool artefato = false;
double spo2Real = 98;
void amostraPpg(double t, uint32_t& ir, uint32_t& red) {
  double dt = t - ultimoTp; ultimoTp = t;
  if (dt < 0 || dt > 1) dt = 0.02;
  fasePulso += dt * B.bpm() / 60.0 * (1 + gauss(0.02));
  double f = fasePulso - floor(fasePulso);
  double onda = exp(-pow((f - 0.15) / 0.06, 2)) + 0.35 * exp(-pow((f - 0.45) / 0.08, 2));
  bool pele = tmin() <= B.contatoAte;
  double dcIr = pele ? 80000 : 1500, dcRed = pele ? 60000 : 1200;
  double pi = 0.01, r = (110 - spo2Real) / 25.0;
  double vIr = dcIr * (1 - pi * onda) + gauss(30);
  double vRed = dcRed * (1 - r * pi * onda) + gauss(30);
  if (artefato) { double m = 2500 * sin(t * 2 * M_PI * 1.3) + gauss(1200); vIr += m; vRed += 0.8 * m; }
  ir = (uint32_t)std::clamp(vIr, 0.0, 262143.0); red = (uint32_t)std::clamp(vRed, 0.0, 262143.0);
}

int adcBateria() {
  double v = C.vbat / (1510.0 / 510.0);
  return std::clamp((int)lround(v / 3.0 * 4095 + gauss(2)), 0, 4095);
}

// ---- Acelerômetro: movimentos do dia a dia e convulsão ----
struct Mov { double ini, fim; std::string tipo; };
std::vector<Mov> roteiro;
double ultimoA = 0;
struct Pulso { double t0, amp; double dir[3]; };
std::vector<Pulso> pulsos;
double proxEvento = 0;
std::string tipoAtual() {
  double t = tseg();
  for (auto& m : roteiro) if (t >= m.ini && t < m.fim) return m.tipo;
  return "repouso";
}
void dirAleatoria(double d[3]) {
  double x = gauss(1), y = gauss(1), z = gauss(1), n = sqrt(x * x + y * y + z * z);
  d[0] = x / n; d[1] = y / n; d[2] = z / n;
}
double dirConv[3] = {1, 0, 0};
void modeloAcel(float* a) {
  double t = tseg();
  std::string tipo = tipoAtual();
  double g[3] = {0, 0, 1}, m[3] = {gauss(0.005), gauss(0.005), gauss(0.005)};
  auto add = [&](double s, const double d[3]) { for (int i = 0; i < 3; i++) m[i] += s * d[i]; };
  static double ini = -1; static std::string ultimoTipo;
  if (tipo != ultimoTipo) { ini = t; ultimoTipo = tipo; proxEvento = t; if (tipo == "convulsao") dirAleatoria(dirConv); }
  double el = t - ini;
  double X[3] = {1, 0, 0}, Y[3] = {0, 1, 0};
  if (tipo == "virar_no_sono") {             // vira a cada 20 s, 1,5 s de movimento
    double c = fmod(el, 20);
    if (c < 1.5) add(0.3 * sin(M_PI * c / 1.5), X);
  } else if (tipo == "balanco") {            // ninar no colo, 0,7 Hz
    add(0.15 * sin(2 * M_PI * 0.7 * el), X);
  } else if (tipo == "colo_pulando") {       // adulto quicando o bebê, ~2 Hz, forte
    add(0.4 * sin(2 * M_PI * 2.0 * el), Y);
  } else if (tipo == "tapinhas") {           // tapinhas nas costas, 2 Hz, fraco no pulso
    add(0.12 * sin(2 * M_PI * 2.0 * el), X);
  } else if (tipo == "choro_esperneando") {  // golpes irregulares em direções aleatórias
    if (t >= proxEvento) { Pulso p{t, 0.2 + 0.5 * uni(), {}}; dirAleatoria(p.dir); pulsos.push_back(p);
                           proxEvento = t - log(1 - uni()) / 3.0; }        // ~3 golpes/s, Poisson
  } else if (tipo == "convulsao") {          // fase tônica 10 s (tremor fino) + clônica 4→1,5 Hz
    if (el < 10) add(0.08 * sin(2 * M_PI * 9 * el), dirConv);
    else if (t >= proxEvento) {
      double f = 4.0 - 2.5 * std::min(1.0, (el - 10) / 90);
      Pulso p{t, 0.6 + 0.4 * uni(), {dirConv[0], dirConv[1], dirConv[2]}}; pulsos.push_back(p);
      proxEvento = t + 1.0 / f;
    }
  }
  // golpes: impulso amortecido (~80 ms) com rebote
  for (auto& p : pulsos) {
    double d = t - p.t0; if (d < 0 || d > 0.5) continue;
    double s = p.amp * exp(-d / 0.08) * cos(2 * M_PI * 6 * d);
    add(s, p.dir);
  }
  if (pulsos.size() > 50) pulsos.erase(pulsos.begin(), pulsos.begin() + 25);
  // rotação do punho durante movimento muda a direção da gravidade
  double rot = (tipo == "convulsao" && el >= 10) ? 0.3 * sin(2 * M_PI * 0.2 * el) : 0;
  g[0] = sin(rot); g[2] = cos(rot);
  for (int i = 0; i < 3; i++) a[i] = (float)(g[i] + m[i]);
  artefato = tipo == "choro_esperneando" || tipo == "convulsao" || tipo == "colo_pulando";
}

// ============================ EXECUÇÃO =======================================
struct Ev { double tMin; std::string cmd; };

int main(int argc, char** argv) {
  std::string cen = argc > 1 ? argv[1] : "febre_pulso";
  double duracaoMin = 300;
  std::vector<Ev> eventos;
  bool calibrar = true; double tCal = 30;

  if (cen == "febre_pulso" || cen == "febre_axila") {
    B.febre = true; B.noAxila = cen == "febre_axila"; duracaoMin = 240;
  } else if (cen == "cobertor_pulso" || cen == "cobertor_axila") {
    B.cobertor = true; B.noAxila = cen == "cobertor_axila"; duracaoMin = 240;
  } else if (cen == "normal_axila") {
    B.noAxila = true; duracaoMin = 480;
  } else if (cen == "solta") {
    B.noAxila = true; B.febre = true; B.contatoAte = 100; duracaoMin = 160;
  } else if (cen == "movimento") {
    B.noAxila = true; duracaoMin = 16; calibrar = false;
    roteiro = { {60, 120, "virar_no_sono"}, {120, 240, "choro_esperneando"}, {240, 360, "balanco"},
                {360, 480, "tapinhas"}, {480, 600, "colo_pulando"}, {660, 780, "convulsao"} };
  } else { fprintf(stderr, "cenario desconhecido\n"); return 1; }

  sim::analog = [](int p) -> int {
    if (p == A0) return adcNtc();
    if (p == PIN_VBAT) return adcBateria();
    return 0;
  };
  sim::accel = modeloAcel;
  sim::ppg = amostraPpg;
  sim::digitalIn = [](int p) { return p == PIN_BOTAO ? HIGH : sim::pinLevel[p]; };

  // notificações BLE: decodifica o pacote como o app faz
  struct Nt { double t; uint8_t al; uint8_t conv; };
  std::vector<Nt> notifs;
  sim::bleTx = [&](const char* nome, const uint8_t* b, uint16_t n) {
    if (strcmp(nome, "status") != 0) return;
    if (n != sizeof(Status)) { fprintf(stderr, "pacote com %u bytes\n", n); abort(); }
    notifs.push_back({tseg(), b[7], b[9]});
  };

  B.central = 36.8; B.axila = 36.4; B.pele = 34.0; tSensor = 25;
  setup();
  printf("t_min,central,axila,pele_pulso,local_sensor,t_pele_fw,t_est_fw,subida_fw,bpm_fw,bpm_real,spo2_fw,spo2_real,alertas,conv_seg,mov\n");
  double proxLog = 0, ultimoPasso = 0;
  bool calFeito = false;
  while (tmin() < duracaoMin) {
    double t = tmin();
    if (t - ultimoPasso >= 1.0 / 60) {        // modelos térmicos a cada 1 s
      double dt = t - ultimoPasso; ultimoPasso = t;
      B.passo(dt);
      tSensor += (B.localSensor() - tSensor) * std::min(1.0, dt * 60 / 60.0); // pastilha: τ ≈ 60 s
    }
    {   // SpO₂ real: 98 %; na convulsão cai até ~86 %; depois recupera (τ ≈ 40 s)
      static double ultimoS = 0; double ts = tseg(), dts = ts - ultimoS; ultimoS = ts;
      double alvo = tipoAtual() == "convulsao" ? 86 : 98, tau = tipoAtual() == "convulsao" ? 30 : 40;
      spo2Real += (alvo - spo2Real) * std::min(1.0, dts / tau);
    }
    if (calibrar && !calFeito && t >= tCal) {   // pais medem axila com termômetro clínico
      char c[32]; snprintf(c, sizeof c, "CAL %.1f", B.axila + gauss(0.1));
      sim::serialIn.push_back(c); calFeito = true;
    }
    loop();
    if (tseg() >= proxLog) {
      proxLog += cen == "movimento" ? 1 : 10;
      printf("%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%u,%.0f,%u,%.1f,%u,%d,%s\n", t, B.central, B.axila, B.pele,
             B.localSensor(), tPele, tEst, subida, bpm, B.bpm(), spo2, spo2Real, alertas, convSeg, tipoAtual().c_str());
    }
  }
  // latência da 1ª notificação BLE com CONVULSAO
  for (auto& n : notifs) if (n.al & AL_CONVULSAO) { fprintf(stderr, "BLE: 1a notificacao CONVULSAO em t=%.2f s\n", n.t); break; }
  fprintf(stderr, "BLE: %zu notificacoes de status, todas com %zu bytes\n", notifs.size(), sizeof(Status));
  fprintf(stderr, "MAX30102 ligado %.1f %% do tempo\n", 100 * sim::ppgOnSeg / tseg());
  fprintf(stderr, "offset calibrado = %.2f\n", cfg.offset);
  return 0;
}
