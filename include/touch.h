#pragma once

#include <Arduino.h>

// ---------------------------------------------------------------------------
//  Toque capacitivo (CST9217) da Waveshare ESP32-S3-Touch-AMOLED-1.75.
//  O controlador compartilha o barramento I2C (SDA=15, SCL=14) com o codec
//  ES8311, o PMU AXP2101, a IMU QMI8658 e o RTC PCF85063.
// ---------------------------------------------------------------------------

// Inicializa o controlador de toque (reset + leitura de atributos).
// Chamar depois de Wire.begin() e da inicializacao do PMU.
// Retorna true se o CST9217 respondeu no barramento.
bool touchBegin();

// Le o ponto de toque atual, ja convertido para as coordenadas da tela
// (0..LCD_WIDTH x 0..LCD_HEIGHT).  Retorna true enquanto um dedo estiver
// encostado no painel.
bool touchRead(int &x, int &y);
