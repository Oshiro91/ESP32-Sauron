/*
 * ---------------------------------------------------------------------------
 *  menu.cpp  ::  pagina de ajustes (volume + brilho)
 * ---------------------------------------------------------------------------
 *  Uma pagina sobreposta ao olho, alternada pelo botao BOOT (GPIO0).  Sobre ela
 *  ha duas linhas (Volume e Brilho); em cada linha, os botoes "-" / "+" na tela
 *  ajustam o valor com os passos VOLUME_STEP / BRIGHT_STEP (eye_config.h).
 *
 *  O brilho e aplicado direto no painel (gfx->setBrightness) e o volume no
 *  codec ES8311 (audioSetVolume) -- em tempo real, sem reiniciar.
 * ---------------------------------------------------------------------------
 */
#include "menu.h"

#include <Arduino_GFX.h>
#include <display/Arduino_CO5300.h>
#include <string.h>

#include "pin_config.h"
#include "audio.h"
#include "eye_config.h"

// --- geometria da pagina (painel 466x466) ----------------------------------
static const int PANEL_X = 26,  PANEL_Y = 118;
static const int PANEL_W = 414, PANEL_H = 232;
static const int BTN_W   = 64,  BTN_H   = 64;
static const int MINUS_X = PANEL_X + 16;                        // botao "-"
static const int PLUS_X  = PANEL_X + PANEL_W - 16 - BTN_W;      // botao "+"
static const int BAR_X   = MINUS_X + BTN_W + 14;                // barra
static const int BAR_W   = PLUS_X - 14 - BAR_X;
static const int BAR_H   = 20;
static const int ROW1_CY = PANEL_Y + 84;    // centro da linha "Volume"
static const int ROW2_CY = PANEL_Y + 176;   // centro da linha "Brilho"

// --- cores (RGB565) --------------------------------------------------------
static const uint16_t C_BG     = 0x0862;    // fundo do painel (quase preto)
static const uint16_t C_BORDER = 0xFD20;    // laranja (tema Sauron)
static const uint16_t C_TEXT   = 0xFD20;
static const uint16_t C_TRACK  = 0x39E7;    // trilho da barra
static const uint16_t C_FILL   = 0xFB60;    // preenchimento da barra
static const uint16_t C_BTNF   = 0x18C3;    // fundo do botao
static const uint16_t C_BTNB   = 0xFD20;    // borda/icone do botao

static Arduino_CO5300 *s_panel = nullptr;
static bool           s_visible = false;
static int            s_vol     = AUDIO_VOLUME;
static int            s_bright  = EYE_BRIGHTNESS;

// Botao BOOT (GPIO0): estado + instante da ultima mudanca (debounce).
static bool     s_btnLevel  = true;
static uint32_t s_btnChange = 0;
static bool     s_touchPrev = false;

void menuBegin(Arduino_CO5300 *panel) {
  s_panel = panel;
  pinMode(SETTINGS_BTN_PIN, INPUT_PULLUP);
  s_btnLevel = digitalRead(SETTINGS_BTN_PIN);
  s_vol      = audioGetVolume();
  if (s_panel) s_panel->setBrightness(s_bright);
}

void menuPoll() {
  const bool now = digitalRead(SETTINGS_BTN_PIN);
  const uint32_t t = millis();
  if (now != s_btnLevel && (t - s_btnChange) > 30) {   // debounce 30 ms
    s_btnLevel  = now;
    s_btnChange = t;
    if (!now) s_visible = !s_visible;                  // pressionado = nivel baixo
  }
}

bool menuVisible() { return s_visible; }

static bool inRect(int x, int y, int rx, int ry, int rw, int rh) {
  return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static int stepInt(int v, int d, int lo, int hi) {
  v += d;
  if (v < lo) v = lo; else if (v > hi) v = hi;
  return v;
}

bool menuHandleTouch(bool touched, int x, int y) {
  const bool press = touched && !s_touchPrev;
  s_touchPrev = touched;
  if (!s_visible) return false;

  if (press) {
    const int r1y = ROW1_CY - BTN_H / 2;
    const int r2y = ROW2_CY - BTN_H / 2;
    if (inRect(x, y, MINUS_X, r1y, BTN_W, BTN_H)) {
      s_vol = stepInt(s_vol, -VOLUME_STEP, 0, 100);
      audioSetVolume(s_vol);
    } else if (inRect(x, y, PLUS_X, r1y, BTN_W, BTN_H)) {
      s_vol = stepInt(s_vol, +VOLUME_STEP, 0, 100);
      audioSetVolume(s_vol);
    } else if (inRect(x, y, MINUS_X, r2y, BTN_W, BTN_H)) {
      s_bright = stepInt(s_bright, -BRIGHT_STEP, 0, 255);
      if (s_panel) s_panel->setBrightness(s_bright);
    } else if (inRect(x, y, PLUS_X, r2y, BTN_W, BTN_H)) {
      s_bright = stepInt(s_bright, +BRIGHT_STEP, 0, 255);
      if (s_panel) s_panel->setBrightness(s_bright);
    }
  }
  return true;   // pagina aberta: consome o toque
}

// --- desenho ---------------------------------------------------------------
static void drawBtn(Arduino_GFX *c, int x, int y, bool plus) {
  c->fillRect(x, y, BTN_W, BTN_H, C_BTNF);
  c->drawRect(x, y, BTN_W, BTN_H, C_BTNB);
  const int cx = x + BTN_W / 2, cy = y + BTN_H / 2, half = 18;
  c->fillRect(cx - half, cy - 3, half * 2, 6, C_BTNB);          // traco horizontal
  if (plus) c->fillRect(cx - 3, cy - half, 6, half * 2, C_BTNB); // traco vertical
}

static void drawBar(Arduino_GFX *c, int x, int y, int val, int maxVal) {
  c->fillRect(x, y, BAR_W, BAR_H, C_TRACK);
  const int fw = (int)((int32_t)BAR_W * val / maxVal);
  if (fw > 0) c->fillRect(x, y, fw, BAR_H, C_FILL);
  c->drawRect(x, y, BAR_W, BAR_H, C_BTNB);
}

void menuDraw(Arduino_GFX *c) {
  if (!s_visible || !c) return;

  c->fillRect(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, C_BG);
  c->drawRect(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, C_BORDER);

  c->setTextColor(C_TEXT);

  // titulo centralizado (fonte padrao 6x8, escala 2)
  const char *title = "AJUSTES";
  const int tw = (int)strlen(title) * 6 * 2;
  c->setTextSize(2);
  c->setCursor(PANEL_X + (PANEL_W - tw) / 2, PANEL_Y + 12);
  c->print(title);

  char buf[24];

  // linha 1: Volume
  const int r1y = ROW1_CY - BTN_H / 2;
  drawBtn(c, MINUS_X, r1y, false);
  drawBtn(c, PLUS_X,  r1y, true);
  drawBar(c, BAR_X, ROW1_CY - BAR_H / 2, s_vol, 100);
  c->setTextSize(1);
  c->setCursor(PANEL_X + 18, PANEL_Y + 42);
  snprintf(buf, sizeof(buf), "Volume %d%%", s_vol);
  c->print(buf);

  // linha 2: Brilho
  const int r2y = ROW2_CY - BTN_H / 2;
  drawBtn(c, MINUS_X, r2y, false);
  drawBtn(c, PLUS_X,  r2y, true);
  drawBar(c, BAR_X, ROW2_CY - BAR_H / 2, s_bright, 255);
  c->setCursor(PANEL_X + 18, PANEL_Y + 134);
  snprintf(buf, sizeof(buf), "Brilho %d/%d", s_bright, 255);
  c->print(buf);
}
