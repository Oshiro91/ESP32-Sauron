/*
 * ---------------------------------------------------------------------------
 *  touch.cpp  ::  toque capacitivo CST9217 (I2C) via SensorLib
 * ---------------------------------------------------------------------------
 *  Controlador: Hynitron CST9217, endereco I2C 0x5A, no barramento I2C
 *  compartilhado da placa (SDA=15, SCL=14).  Sinais auxiliares:
 *  TP_RESET=40 e TP_INT=11.
 *
 *  O CST9217 reporta as coordenadas na orientacao nativa do painel.  Se o
 *  toque aparecer espelhado ou girado em relacao ao desenho na tela, inverta
 *  os ajustes abaixo (swap / mirror) - sem recompilar a placa, apenas
 *  reflashando.
 * ---------------------------------------------------------------------------
 */

#include "touch.h"
#include "pin_config.h"
#include <Wire.h>
#include <TouchDrv.hpp>

// --- transformacao tela x toque -------------------------------------------
// O CST9217 desta placa reporta as coordenadas 180 graus em relacao ao
// desenho do CO5300 (X e Y espelhados). Sem isto o slider de volume fica
// invertido e a linha do brilho nem e encontrada pelo toque.
#define TOUCH_SWAP_XY  false
#define TOUCH_MIRROR_X true
#define TOUCH_MIRROR_Y true

static TouchDrvCST92xx s_touch;
static bool s_ok = false;

bool touchBegin() {
  s_touch.setPins(TP_RESET, TP_INT);

  if (!s_touch.begin(Wire, CST92XX_SLAVE_ADDRESS, IIC_SDA, IIC_SCL)) {
    s_ok = false;
    return false;
  }

  // Converte as coordenadas do painel para a resolucao / orientacao da tela.
  s_touch.setMaxCoordinates(LCD_WIDTH, LCD_HEIGHT);
  s_touch.setSwapXY(TOUCH_SWAP_XY);
  s_touch.setMirrorXY(TOUCH_MIRROR_X, TOUCH_MIRROR_Y);

  s_ok = true;
  return true;
}

bool touchRead(int &x, int &y) {
  if (!s_ok) return false;

  int16_t px[1], py[1];
  uint8_t n = s_touch.getPoint(px, py, 1);
  if (n == 0) return false;

  x = px[0];
  y = py[0];
  return true;
}
