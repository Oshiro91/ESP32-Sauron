#pragma once
#include <Arduino.h>

// IMU QMI8658 (acelerometro + giroscopio) da Waveshare ESP32-S3-Touch-AMOLED-1.75.
// Compartilha o mesmo barramento I2C do touch/codec/PMU (SDA=15, SCL=14).

bool imuBegin();
void imuUpdate();          // le os sensores e atualiza o estado (chamar no loop)

// Inclinacao no plano da tela, em graus (-180..180).
// Valor ja no sentido em que o conteudo deve ser girado para ficar nivelado
// com a gravidade (0 = aparelho em pe).
float imuRollDeg();

bool imuShake();           // true uma vez por agitacao (consome o evento)
bool imuUpsideDown();      // true enquanto o aparelho esta de cabeca para baixo

// Aceleracao da gravidade medida no referencial do SENSOR, em g (-1..1 por eixo).
// Serve para mapear a inclinacao do aparelho em direcao do olhar (o firmware
// calibra um valor de repouso e usa a diferenca). Se os eixos parecerem
// trocados, ajuste GAZE_SWAP_XY/GAZE_SIGN_* em eye_config.h.
void imuRawTilt(float &ax, float &ay, float &az);
