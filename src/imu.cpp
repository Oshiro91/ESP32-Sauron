#include "imu.h"
#include "pin_config.h"
#include <Wire.h>
#include <math.h>
#include <SensorQMI8658.hpp>

// --- Calibracao (depende de como o sensor esta montado na placa) -------------
// Se o rosto girar ao contrario, inverta o sinal. Se girar 90 graus errado,
// ajuste o offset abaixo (em graus, sentido horario na tela).
#define IMU_ROLL_SIGN   (-1.0f)
#define IMU_ROLL_OFFSET (+270.0f)  // deslocamento de montagem do sensor
#define IMU_DEBUG       1

static SensorQMI8658 imu;
static bool  s_ok   = false;

static float s_ax = 0.0f, s_ay = 0.0f, s_az = 0.0f;
static float s_roll = 0.0f;             // angulo suavizado (graus)
static bool  s_shake  = false;
static bool  s_upside = false;
static unsigned long tShake = 0;

bool imuBegin() {
  uint8_t addr = QMI8658_L_SLAVE_ADDRESS;                 // 0x6B
  if (!imu.begin(Wire, addr, IIC_SDA, IIC_SCL)) {
    addr = QMI8658_H_SLAVE_ADDRESS;                       // 0x6A (fallback)
    if (!imu.begin(Wire, addr, IIC_SDA, IIC_SCL)) {
      s_ok = false;
      return false;
    }
  }
  imu.configAccelerometer(SensorQMI8658::ACC_RANGE_4G,
                          SensorQMI8658::ACC_ODR_125Hz);
  imu.configGyroscope(SensorQMI8658::GYR_RANGE_1024DPS,
                      SensorQMI8658::GYR_ODR_112_1Hz);
  // config*() so re-habilita se ja estava ligado: ligamos explicitamente.
  if (!imu.enableAccelerometer() || !imu.enableGyroscope()) {
    s_ok = false;
    return false;
  }
  s_ok = true;
  return true;
}

void imuUpdate() {
  if (!s_ok) return;

  float ax, ay, az, gx, gy, gz;
  if (!imu.getAccelerometer(ax, ay, az)) return;
  bool hasG = imu.getGyroscope(gx, gy, gz);
  s_ax = ax; s_ay = ay; s_az = az;

  // Angulo da gravidade projetada no plano da tela (0 = aparelho em pe).
  // Eixos: se o rosto girar 90 graus errado, troque ax<->ay aqui.
  float target = s_roll;
  if (sqrtf(ax * ax + ay * ay) > 0.30f) {        // gravidade no plano: valido
    float ang = atan2f(ax, -ay) * 57.29578f;     // 0 em pe
    target = -ang * IMU_ROLL_SIGN;               // giro para nivelar o conteudo
  }                                              // deitado (gravidade no eixo Z): mantem

  // Suaviza o ruido e escolhe o caminho mais curto (evita girar "a longa").
  float d = target - s_roll;
  while (d >  180.0f) d -= 360.0f;
  while (d < -180.0f) d += 360.0f;
  s_roll += d * 0.20f;
  if (s_roll >  180.0f) s_roll -= 360.0f;
  if (s_roll < -180.0f) s_roll += 360.0f;

  unsigned long now = millis();

  // Agitacao: giroscopio rapido ou aceleracao linear forte.
  if (hasG) {
    float gm = sqrtf(gx * gx + gy * gy + gz * gz);     // graus/s
    float am = sqrtf(ax * ax + ay * ay + az * az);     // g
    if ((gm > 300.0f || fabsf(am - 1.0f) > 0.55f) && now - tShake > 1500) {
      s_shake = true;
      tShake = now;
    }
  }

  // De cabeca para baixo: inclinacao proxima de 180 graus.
  float up = fabsf(s_roll);
  s_upside = (up > 135.0f && up < 225.0f);

#if IMU_DEBUG
  static unsigned long tDbg = 0;
  if (now - tDbg > 1000) {
    tDbg = now;
    Serial.printf("[imu] ax=%.2f ay=%.2f az=%.2f roll=%.1f up=%d\n",
                  ax, ay, az, s_roll, s_upside);
  }
#endif
}

float imuRollDeg()  { return s_roll + IMU_ROLL_OFFSET; }
bool  imuUpsideDown() { return s_upside; }

bool imuShake() {
  if (!s_shake) return false;
  s_shake = false;
  return true;
}

void imuRawTilt(float &ax, float &ay, float &az) {
  ax = s_ax; ay = s_ay; az = s_az;
}
