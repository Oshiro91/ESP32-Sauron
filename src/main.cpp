/*
 * ---------------------------------------------------------------------------
 *  ESP32-S3-Touch-AMOLED-1.75  ::  Olho de Sauron (Sauron Eye)
 * ---------------------------------------------------------------------------
 *  Placa : Waveshare ESP32-S3-Touch-AMOLED-1.75
 *          ESP32-S3 (16MB flash QIO / 8MB PSRAM Octal)
 *          + CO5300 AMOLED 466x466 (QSPI) + PMU AXP2101 + touch CST9217
 *          + IMU QMI8658
 *
 *  Visual : o Olho de Sauron em chamas.  Para os movimentos ficarem fluidos, o
 *           fogo e a pupila vem de um VIDEO pre-renderizado em loop, guardado
 *           como quadros JPEG na flash (data/loop.bin).  Por quadro o firmware
 *           apenas decodifica o JPEG e amplia para a tela -- nao ha calculo de
 *           efeito por pixel -- e o decode roda escondido atras do envio do
 *           quadro anterior, entao sobra tempo para desenhar mais quadros/s.
 *           Gere o blob com: tools/video_to_loop.py (ver README do projeto).
 *
 *  Interacao (sobreposta ao loop, tudo barato):
 *    - IGNICAO ......... ao ligar, o olho cresce e acende a partir do centro
 *    - TOQUE ........... clarao + pulso de zoom + o olho "olha" o ponto tocado
 *    - IMU/INCLINACAO .. o olho segue a inclinacao do aparelho (com baseline)
 *    - CHACOALHADA ..... clarao + pulso de zoom
 *    - LABAREDAS ....... clarões aleatorios de tempo em tempo
 *    - AJUSTES ......... o botao BOOT (GPIO0) abre/fecha uma pagina com barras
 *                        de Volume e Brilho ajustaveis pelo toque ("-" / "+")
 *
 *  Todos os parametros de "feeling" ficam em include/eye_config.h.
 * ---------------------------------------------------------------------------
 */

#include <Arduino.h>
#include <Wire.h>
#include <LittleFS.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

#include "pin_config.h"
#include "XPowersLib.h"
#include "Arduino_GFX_Library.h"
#include "JPEGDEC.h"
#include "touch.h"
#include "imu.h"
#include "audio.h"
#include "menu.h"
#include "eye_config.h"

// ======================= HARDWARE ==========================================
static Arduino_DataBus *bus = new Arduino_ESP32QSPI(
    LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);

static Arduino_CO5300 *gfx = new Arduino_CO5300(
    bus, LCD_RESET, 0 /* rotation */, LCD_WIDTH, LCD_HEIGHT, 6, 0, 0, 0);

static Arduino_Canvas *canvasA = new Arduino_Canvas(LCD_WIDTH, LCD_HEIGHT, gfx);
static Arduino_Canvas *canvasB = new Arduino_Canvas(LCD_WIDTH, LCD_HEIGHT, gfx);

static XPowersPMU power;

static const int W = LCD_WIDTH;      // 466
static const int H = LCD_HEIGHT;     // 466

// Dimensoes do desenho (= painel).  O quadro de origem (LOOP_W x LOOP_H) pode
// ser MENOR que o painel: ele e desenhado 1:1 no centro e as bordas ficam
// preta -- sem ampliacao, portanto sem pixelacao.
static const int LRW = W / RENDER_SCALE;   // colunas desenhadas (466)
static const int RH  = H / RENDER_SCALE;   // linhas desenhadas (466)
static_assert(LOOP_W <= LRW && LOOP_H <= RH, "LOOP_W/LOOP_H nao podem passar do painel");

static uint16_t *fb = nullptr;       // framebuffer do quadro atual (ping-pong)

// Ping-pong de framebuffers: o quadro N e enviado ao painel enquanto o quadro
// N+1 e desenhado no outro buffer (o flush fica escondido atras do desenho).
static Arduino_Canvas *s_lastCanvas  = nullptr;   // quadro anterior (a enviar)
static Arduino_Canvas *s_flushCanvas = nullptr;   // enviado pelo nucleo 0

// ======================= LOOP DE QUADROS ==================================
static uint8_t  *s_blob    = nullptr;   // loop.bin (PSRAM)
static uint32_t *s_off     = nullptr;   // offset de cada quadro dentro do blob
static int       s_nFrames = 0;
static int       s_fps     = LOOP_FPS;
static bool      s_loopOk  = false;
static int       s_frameIdx = -1;       // ultimo quadro decodificado

// Dois quadros-fonte (LOOP_W x LOOP_H RGB565) em PSRAM: enquanto um e desenhado
// (s_srcDraw) o proximo e decodificado (s_srcDec) em paralelo, escondendo o
// decode atras do flush do quadro anterior.
static uint16_t *s_srcA    = nullptr;
static uint16_t *s_srcB    = nullptr;
static uint16_t *s_srcDraw = nullptr;   // lido pelo render
static uint16_t *s_srcDec  = nullptr;   // escrito pelo jpegDraw (decode)
static JPEGDEC   s_jpeg;

// Recebe o quadro decodificado em blocos e copia para s_srcDec.
static int jpegDraw(JPEGDRAW *pDraw) {
  uint16_t *dst = s_srcDec;
  if (!dst) return 0;
  const uint16_t *p = (uint16_t *)pDraw->pPixels;
  const int x = pDraw->x, y = pDraw->y;
  const int w = pDraw->iWidth, h = pDraw->iHeight;
  for (int j = 0; j < h; j++) {
    const int dy = y + j;
    if (dy < 0 || dy >= LOOP_H) continue;
    int n = w;
    if (x >= LOOP_W) continue;
    if (x + n > LOOP_W) n = LOOP_W - x;
    memcpy(dst + (size_t)dy * LOOP_W + x, p + (size_t)j * w, (size_t)n * 2);
  }
  return 1;
}

static bool decodeFrame(int idx) {
  const uint8_t *p = s_blob + s_off[idx];
  const int sz = (int)(s_off[idx + 1] - s_off[idx]);
  if (!s_jpeg.openRAM((uint8_t *)p, sz, jpegDraw)) return false;
  s_jpeg.setPixelType(RGB565_LITTLE_ENDIAN);
  const int rc = s_jpeg.decode(0, 0, 0);
  s_jpeg.close();
  return rc == 1;
}

static void loadLoop() {
  if (!LittleFS.begin(true)) {
    Serial.println("FALHA: LittleFS.begin()");
    return;
  }
  File f = LittleFS.open(EYE_LOOP_PATH, "r");
  if (!f) {
    Serial.printf("FALHA: %s ausente\n", EYE_LOOP_PATH);
    return;
  }
  const size_t sz = f.size();
  s_blob = (uint8_t *)ps_malloc(sz);
  if (!s_blob) {
    Serial.println("FALHA: sem PSRAM para o loop");
    f.close();
    return;
  }
  if (f.read(s_blob, sz) != sz || sz < 16 || memcmp(s_blob, "SELP", 4) != 0) {
    Serial.println("FALHA: loop.bin ilegivel/invalido");
    f.close();
    free(s_blob); s_blob = nullptr;
    return;
  }
  f.close();

  uint16_t ver, n, w, h, fps;
  memcpy(&ver, s_blob + 4,  2);
  memcpy(&n,   s_blob + 6,  2);
  memcpy(&w,   s_blob + 8,  2);
  memcpy(&h,   s_blob + 10, 2);
  memcpy(&fps, s_blob + 12, 2);

  const size_t offBytes = (size_t)(n + 1) * 4;
  if (ver != 1 || n == 0 || w != LOOP_W || h != LOOP_H || 16 + offBytes > sz) {
    Serial.printf("FALHA: loop.bin incompativel (v%u %ux%u n=%u)\n", ver, w, h, n);
    free(s_blob); s_blob = nullptr;
    return;
  }
  s_off = (uint32_t *)ps_malloc(offBytes);
  if (!s_off) {
    Serial.println("FALHA: sem PSRAM para os offsets");
    free(s_blob); s_blob = nullptr;
    return;
  }
  memcpy(s_off, s_blob + 16, offBytes);

  s_nFrames = n;
  s_fps     = fps ? fps : LOOP_FPS;
  s_loopOk  = true;
  Serial.printf("[loop] %d quadros %ux%u @ %d fps (%.1f s, %u KB)\n",
                s_nFrames, w, h, s_fps, (float)s_nFrames / s_fps, (unsigned)(sz / 1024));
}

// Reserva: se o loop nao puder ser lido, mostra o eye.bin parado.
static void loadFallbackTexture() {
  File f = LittleFS.open(EYE_TEX_PATH, "r");
  if (!f) {
    Serial.println("AVISO: sem loop.bin e sem eye.bin (tela ficara preta)");
    return;
  }
  const size_t need = (size_t)W * H * 2;
  uint16_t *tmp = (uint16_t *)ps_malloc(need);
  if (!tmp) { f.close(); return; }

  if (f.read((uint8_t *)tmp, need) == need) {
    const int x0 = (W - LOOP_W) / 2;   // centraliza o recorte na textura 466
    const int y0 = (H - LOOP_H) / 2;
    for (int y = 0; y < LOOP_H; y++)
      for (int x = 0; x < LOOP_W; x++) {
        const uint16_t v = tmp[(size_t)(y0 + y * RENDER_SCALE) * W + (x0 + x * RENDER_SCALE)];
        s_srcA[(size_t)y * LOOP_W + x] = v;
        s_srcB[(size_t)y * LOOP_W + x] = v;
      }
    Serial.printf("[fallback] %s carregado (estatico)\n", EYE_TEX_PATH);
  }
  free(tmp);
  f.close();
}

// ======================= ESTADO DA ANIMACAO ================================
static float s_flash  = 0.0f;        // clarao global (0..1+)
static float s_pulse  = 0.0f;        // pulso de zoom (0..1+)
static float s_ignite = 0.0f;        // progresso da "ignicao" inicial (0..1)

static float s_gazeX = 0.0f;         // deslocamento suavizado do olhar (px)
static float s_gazeY = 0.0f;
static float s_baseAx = 0.0f;        // inclinacao de repouso (baseline)
static float s_baseAy = 0.0f;
static float s_sumAx  = 0.0f;
static float s_sumAy  = 0.0f;
static int   s_baseN  = 0;
static bool  s_baseOk = false;
static unsigned long tBoot = 0;

static unsigned long tFrame = 0;
static unsigned long tBurst = 0;

static int   s_touchX = W / 2;       // ultimo ponto tocado
static int   s_touchY = H / 2;
static bool  s_touched = false;
static unsigned long tTouch = 0;

// ======================= RENDER ============================================
// Parametros de um quadro, calculados uma vez e lidos pelos dois nucleos
// (cada um desenha uma faixa de linhas).  O mapa e affine:
//     sx = ax * rx + bx      (indice fonte por coluna de RENDERIZACAO)
//     sy = ay * ry + by
// Com RENDER_SCALE == 1 o quadro de origem tem a resolucao do painel, entao o
// desenho e 1:1 (sem blocos) e a escala da ignicao/pulso ja vem embutida.
struct RenderCtx {
  float ax, bx;
  float ay, by;
  int   mul;               // brilho (256 = 1.0)
};

// Mapa horizontal (coluna de tela -> coluna da fonte) pre-calculado por quadro:
// nao depende da linha, entao evita uma multiplicacao float por pixel.
static int16_t s_sxcol[W];

static void prepareCtx(RenderCtx &c, float gx, float gy) {
  // ignicao + pulso de zoom (ao tocar/chacoalhar)
  const float scale = (IGNITE_SCALE0 + (1.0f - IGNITE_SCALE0) * s_ignite)
                    * (1.0f + 0.10f * s_pulse);
  const float invScale = 1.0f / scale;

  const float CX = W * 0.5f, CY = H * 0.5f;
  c.ax = invScale;
  c.ay = invScale;
  // indice da fonte = (pixel - g - centro) * invScale + centro da fonte.
  // O +0.5 (arredondamento) fica FORA do invScale, senao ele cresce junto com
  // a escala e desloca o centro do olho durante a ignicao.
  c.bx = (-gx - CX) * invScale + (LOOP_W * 0.5f) + 0.5f;
  c.by = (-gy - CY) * invScale + (LOOP_H * 0.5f) + 0.5f;

  for (int rx = 0; rx < W; rx++) {
    const int sx = (int)(c.ax * (float)rx + c.bx);
    s_sxcol[rx] = (sx < 0 || sx >= LOOP_W) ? -1 : (int16_t)sx;
  }

  float bright = (IGNITE_DIM0 + (1.0f - IGNITE_DIM0) * s_ignite) + s_flash;
  if (bright < 0.0f) bright = 0.0f;
  int mul = (int)(bright * 256.0f);
  if (mul > 512) mul = 512;
  c.mul = mul;
}

// Desenha as linhas [ry0, ry1) do painel (1:1 com o quadro s_srcDraw).
// Pode rodar em qualquer nucleo (so le o ctx e s_srcDraw).
static void renderRows(const RenderCtx &c, int ry0, int ry1) {
  const float ay = c.ay, by = c.by;
  const int   mul = c.mul;

  for (int ry = ry0; ry < ry1; ry++) {
    uint16_t *drow = fb + (size_t)ry * W;

    const int sy = (int)(ay * (float)ry + by);
    if (sy < 0 || sy >= LOOP_H) {          // fora do quadro: fundo preto
      memset(drow, 0, (size_t)W * 2);
      continue;
    }
    const uint16_t *srow = s_srcDraw + (size_t)sy * LOOP_W;

    if (mul == 256) {
      for (int rx = 0; rx < LRW; rx++) {
        const int sx = s_sxcol[rx];
        drow[rx] = (sx < 0) ? 0 : srow[sx];
      }
    } else {
      for (int rx = 0; rx < LRW; rx++) {
        const int sx = s_sxcol[rx];
        uint16_t v;
        if (sx < 0) {
          v = 0;
        } else {
          const uint16_t cpx = srow[sx];
          int r = (cpx >> 11) & 0x1F;
          int g = (cpx >> 5)  & 0x3F;
          int b =  cpx        & 0x1F;
          r = (r * mul) >> 8; if (r > 31) r = 31;
          g = (g * mul) >> 8; if (g > 63) g = 63;
          b = (b * mul) >> 8; if (b > 31) b = 31;
          v = (uint16_t)((r << 11) | (g << 5) | b);
        }
        drow[rx] = v;
      }
    }
  }
}

// Trabalhador do segundo nucleo: envia o quadro anterior ao painel e desenha
// as linhas de cima [0, RENDER_SPLIT_ROW).  O envio (flush) roda escondido
// atras do desenho das linhas de baixo, que acontecem no loop() (core 1).
static SemaphoreHandle_t s_go = nullptr, s_done = nullptr;
static RenderCtx s_ctx;

static void renderTask(void *) {
  for (;;) {
    xSemaphoreTake(s_go, portMAX_DELAY);
    if (s_flushCanvas) {                 // mostra o quadro anterior
      s_flushCanvas->flush();
      s_flushCanvas = nullptr;
    }
    renderRows(s_ctx, 0, RENDER_SPLIT_ROW);
    xSemaphoreGive(s_done);
  }
}

// ======================= SETUP =============================================
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n=== ESP32-S3-Touch-AMOLED-1.75 :: Olho de Sauron ===");
  Serial.printf("PSRAM livre: %u bytes\n", (unsigned)ESP.getFreePsram());

  Wire.begin(IIC_SDA, IIC_SCL);

  // PMU AXP2101: energiza as trilhas da placa.
  if (power.begin(Wire, AXP2101_SLAVE_ADDRESS, IIC_SDA, IIC_SCL)) {
    power.enableBattVoltageMeasure();
    power.enableVbusVoltageMeasure();
    power.enableSystemVoltageMeasure();
    Serial.println("PMU AXP2101: OK");
  } else {
    Serial.println("PMU AXP2101: nao encontrado (seguindo)");
  }

  if (touchBegin()) Serial.println("Touch CST9217: OK");
  else              Serial.println("Touch CST9217: nao encontrado (seguindo)");

  if (imuBegin()) Serial.println("IMU QMI8658: OK");
  else            Serial.println("IMU QMI8658: nao encontrado (seguindo)");

  // canvasA->begin() tambem inicializa o gfx (com o clock do QSPI) e aloca o
  // framebuffer em PSRAM.
  if (!canvasA->begin(LCD_QSPI_FREQ)) {
    Serial.println("FALHA: canvas->begin()");
    while (true) delay(100);
  }
  // canvasB: apenas aloca o segundo framebuffer (nao reinicializa o painel).
  if (!canvasB->begin(GFX_SKIP_OUTPUT_BEGIN)) {
    Serial.println("FALHA: canvasB->begin()");
    while (true) delay(100);
  }
  gfx->setBrightness(EYE_BRIGHTNESS);

  fb = canvasA->getFramebuffer();
  canvasA->fillScreen(0x0000);
  canvasA->flush();
  s_lastCanvas = canvasA;              // primeiro quadro: buffer A ja na tela

  // Dois quadros-fonte (LOOP_W x LOOP_H) para sobrepor o decode ao flush.
  const size_t srcBytes = (size_t)LOOP_W * LOOP_H * 2;
  s_srcA = (uint16_t *)ps_malloc(srcBytes);
  s_srcB = (uint16_t *)ps_malloc(srcBytes);
  if (!s_srcA || !s_srcB) {
    Serial.println("FALHA: sem PSRAM para os quadros");
    while (true) delay(100);
  }
  memset(s_srcA, 0, srcBytes);
  memset(s_srcB, 0, srcBytes);
  s_srcDraw = s_srcA;                  // quadro a desenhar no proximo giro
  s_srcDec  = s_srcB;                  // quadro a decodificar (jpegDraw)

  loadLoop();
  if (!s_loopOk) loadFallbackTexture();

  // Audio em loop pelo codec ES8311 (LittleFS ja iniciado em loadLoop).
  if (audioBegin()) Serial.println("Audio ES8311: OK");
  else              Serial.println("Audio ES8311: sem som (seguindo)");

  // Pagina de ajustes (volume/brilho) alternada pelo botao BOOT.
  menuBegin(gfx);

  // Segundo nucleo (core 0): desenha a metade de cima em paralelo com a de
  // baixo, que roda aqui no loop() (core 1).
  s_go   = xSemaphoreCreateBinary();
  s_done = xSemaphoreCreateBinary();
  xTaskCreatePinnedToCore(renderTask, "eyeRender", 4096, nullptr, 2, nullptr, 0);

  randomSeed(esp_random());
  tBoot  = millis();
  tFrame = tBoot;
  tBurst = tBoot + random(BURST_MIN_MS, BURST_MAX_MS);

  Serial.println("Olho de Sauron pronto.");
}

// ======================= LOOP ==============================================
static unsigned long tFpsCount = 0;
static unsigned int  nFpsCount = 0;

void loop() {
  const unsigned long now = millis();
  float dt = (now - tFrame) / 1000.0f;
  if (dt > 0.25f) dt = 0.25f;              // trava de seguranca apos pausas
  tFrame = now;

  // --- botao BOOT: abre/fecha a pagina de ajustes ---
  menuPoll();

  // --- ignicao: o olho cresce e acende nos primeiros IGNITE_MS -------------
  {
    float ip = (float)(now - tBoot) / (float)IGNITE_MS;
    if (ip < 0.0f) ip = 0.0f; else if (ip > 1.0f) ip = 1.0f;
    s_ignite = ip * ip * (3.0f - 2.0f * ip);
  }

  // --- IMU: le a inclinacao e faz o olho seguir a gravidade ---
  imuUpdate();
  float ax, ay, az;
  imuRawTilt(ax, ay, az);

  if (now - tBoot < GAZE_BASELINE_MS) {     // fixa a inclinacao de repouso
    s_sumAx += ax; s_sumAy += ay; s_baseN++;
    s_baseAx = s_sumAx / s_baseN;
    s_baseAy = s_sumAy / s_baseN;
    s_baseOk = true;
  }

  float gx = s_gazeX, gy = s_gazeY;
  if (s_baseOk) {
    const float rx = ax - s_baseAx;
    const float ry = ay - s_baseAy;
#if GAZE_SWAP_XY
    const float ux = ry, uy = rx;
#else
    const float ux = rx, uy = ry;
#endif
    float tx = GAZE_SIGN_X * ux * GAZE_GAIN;
    float ty = GAZE_SIGN_Y * uy * GAZE_GAIN;
    if (tx >  GAZE_MAX) tx =  GAZE_MAX;
    if (tx < -GAZE_MAX) tx = -GAZE_MAX;
    if (ty >  GAZE_MAX) ty =  GAZE_MAX;
    if (ty < -GAZE_MAX) ty = -GAZE_MAX;
    s_gazeX += (tx - s_gazeX) * GAZE_SMOOTH;
    s_gazeY += (ty - s_gazeY) * GAZE_SMOOTH;
    gx = s_gazeX;
    gy = s_gazeY;
  }

  // --- CHACOALHADA: clarao + pulso ---
  if (imuShake()) {
    if (s_flash < SHAKE_FLASH) s_flash = SHAKE_FLASH;
    if (s_pulse < SHAKE_DILATE) s_pulse = SHAKE_DILATE;
    Serial.println("[imu] chacoalhada");
  }

  // --- TOQUE: clarao + pulso + olhar para o ponto tocado ---
  // Com a pagina de ajustes aberta o toque vai para as barras do menu.
  int txp = 0, typ = 0;
  const bool hasTouch = touchRead(txp, typ);
  if (!menuHandleTouch(hasTouch, txp, typ)) {
    if (hasTouch) {
      if (!s_touched) {
        s_touched = true;
        tTouch = now;
        if (s_flash < TOUCH_FLASH) s_flash = TOUCH_FLASH;
        if (s_pulse < TOUCH_DILATE) s_pulse = TOUCH_DILATE;
        Serial.printf("[touch] %d,%d\n", txp, typ);
      }
      s_touchX = txp; s_touchY = typ;
    } else {
      s_touched = false;
    }
  }

  // o olho "olha" para onde foi tocado, desvanecendo depois de TOUCH_LOOK_MS
  if (now - tTouch < TOUCH_LOOK_MS) {
    const float w  = 1.0f - (float)(now - tTouch) / (float)TOUCH_LOOK_MS;
    float lx = (s_touchX - W * 0.5f) * 0.35f * w;
    float ly = (s_touchY - H * 0.5f) * 0.35f * w;
    if (lx >  GAZE_MAX) lx =  GAZE_MAX;
    if (lx < -GAZE_MAX) lx = -GAZE_MAX;
    if (ly >  GAZE_MAX) ly =  GAZE_MAX;
    if (ly < -GAZE_MAX) ly = -GAZE_MAX;
    gx += lx;
    gy += ly;
  }

  // --- LABAREDAS aleatorias: clarao ---
  if (now >= tBurst) {
    tBurst = now + random(BURST_MIN_MS, BURST_MAX_MS);
    if (s_flash < BURST_FLASH) s_flash = BURST_FLASH;
  }

  // --- desvanecimento dos impulsos ---
  s_flash -= dt * 3.0f;  if (s_flash < 0.0f) s_flash = 0.0f;   // ~0.35 s
  s_pulse -= dt * 0.8f;  if (s_pulse < 0.0f) s_pulse = 0.0f;   // ~1.25 s

  // --- desenha em dois nucleos; o nucleo 0 envia o quadro anterior ---
  Arduino_Canvas *target = (s_lastCanvas == canvasA) ? canvasB : canvasA;
  fb = target->getFramebuffer();
  s_flushCanvas = s_lastCanvas;        // nucleo 0 mostra o quadro anterior
  s_lastCanvas  = target;

  prepareCtx(s_ctx, gx, gy);
  xSemaphoreGive(s_go);                // nucleo 0: flush + linhas de cima

  // Enquanto o nucleo 0 faz o flush (~48 ms), decodificamos o PROXIMO quadro
  // no buffer que nao esta sendo desenhado -- o decode fica escondido atras
  // do flush.  Avanca um quadro por vez (sem descartar) para o movimento sair
  // fluido, mesmo a uma taxa menor que a do video.
  if (s_loopOk) {
    const int want = (s_frameIdx + 1) % s_nFrames;
    if (decodeFrame(want)) s_frameIdx = want;   // erro: mantem o quadro atual
  }

  renderRows(s_ctx, RENDER_SPLIT_ROW, RH);  // este nucleo: linhas de baixo
  xSemaphoreTake(s_done, portMAX_DELAY);

  // Sobrepoe a pagina de ajustes (se aberta) ao quadro recem-desenhado.
  if (menuVisible()) menuDraw(target);

  // O quadro recem-decodificado sera desenhado no proximo giro.
  uint16_t *swap = s_srcDraw; s_srcDraw = s_srcDec; s_srcDec = swap;

  nFpsCount++;
  if (now - tFpsCount >= 2000) {
    Serial.printf("[fps] %.1f\n", nFpsCount * 1000.0f / (now - tFpsCount));
    nFpsCount = 0;
    tFpsCount = now;
  }
}
