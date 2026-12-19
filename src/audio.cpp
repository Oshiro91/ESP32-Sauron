/*
 * ---------------------------------------------------------------------------
 *  Audio em loop pelo codec ES8311 (I2S).
 * ---------------------------------------------------------------------------
 *  Le o blob PCM (mono 16-bit, gerado por tools/audio_to_loop.py) da flash e o
 *  envia continuamente ao codec ES8311 da placa, tambem em loop.
 *
 *  A inicializacao do codec (I2C) e do I2S acontece no setup(), de forma
 *  serializada com o resto -- so a reproducao roda na tarefa dedicada (core 1),
 *  para nao competir com o desenho do olho.
 *
 *  O barramento I2S da placa e configurado em modo STEREO (igual ao exemplo
 *  oficial da Waveshare), entao cada amostra mono e duplicada para os dois
 *  canais antes de ir para o codec.
 * ---------------------------------------------------------------------------
 */
#include <Arduino.h>
#include <LittleFS.h>
#include <string.h>
#include <stdlib.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "ESP_I2S.h"
#include "es8311.h"

#include "pin_config.h"
#include "audio.h"
#include "eye_config.h"

// Cabecalho do blob (mesmo layout de tools/audio_to_loop.py), 24 bytes.
struct AudioHdr {
  char     magic[4];    // "SELA"
  uint16_t versao;
  uint16_t canais;
  uint32_t taxa;        // Hz
  uint16_t bits;        // bits por amostra
  uint16_t flags;
  uint32_t nAmostras;
  uint32_t nBytes;
} __attribute__((packed));

static I2SClass s_i2s;
static uint8_t *s_pcm    = nullptr;   // PCM mono s16le (PSRAM)
static size_t   s_frames = 0;         // numero de amostras mono
static uint32_t s_rate   = 16000;     // Hz

static es8311_handle_t s_es = nullptr;      // codec (para ajuste de volume em tempo real)
static int             s_volume = AUDIO_VOLUME;  // volume atual (0..100)

// Bloco de amostras mono que vira dois canais antes de ir para o I2S.
#define AUDIO_CHUNK 1024
static int16_t s_stereo[AUDIO_CHUNK * 2];

static void audioTask(void *) {
  const int16_t *mono = (const int16_t *)s_pcm;
  size_t pos = 0;
  for (;;) {
    size_t n = s_frames - pos;
    if (n > AUDIO_CHUNK) n = AUDIO_CHUNK;
    for (size_t i = 0; i < n; i++) {
      const int16_t v = mono[pos + i];
      s_stereo[i * 2]     = v;
      s_stereo[i * 2 + 1] = v;
    }
    s_i2s.write((uint8_t *)s_stereo, n * 4);
    pos += n;
    if (pos >= s_frames) pos = 0;      // volta ao inicio: loop
  }
}

bool audioBegin() {
  pinMode(PA, OUTPUT);
  digitalWrite(PA, HIGH);              // habilita o amplificador de audio

  File f = LittleFS.open(AUDIO_PATH, "r");
  if (!f) {
    Serial.printf("[audio] %s ausente (sem som)\n", AUDIO_PATH);
    return false;
  }

  AudioHdr h;
  if (f.read((uint8_t *)&h, sizeof(h)) != sizeof(h) || memcmp(h.magic, "SELA", 4) != 0) {
    Serial.println("[audio] cabecalho invalido");
    f.close();
    return false;
  }
  if (h.bits != 16 || h.canais != 1 || h.nBytes == 0) {
    Serial.printf("[audio] formato nao suportado (%u canais, %u bits)\n", h.canais, h.bits);
    f.close();
    return false;
  }

  s_pcm = (uint8_t *)ps_malloc(h.nBytes);
  if (!s_pcm) {
    Serial.println("[audio] sem PSRAM");
    f.close();
    return false;
  }
  if (f.read(s_pcm, h.nBytes) != h.nBytes) {
    Serial.println("[audio] leitura incompleta");
    free(s_pcm); s_pcm = nullptr;
    f.close();
    return false;
  }
  f.close();
  s_frames = h.nBytes / 2;
  s_rate   = h.taxa ? h.taxa : 16000;
  Serial.printf("[audio] %u amostras %u Hz mono (%.1f s, %u KB)\n",
                (unsigned)s_frames, (unsigned)s_rate,
                (float)s_frames / s_rate, (unsigned)(h.nBytes / 1024));

  // I2S: mesmo pinout do exemplo oficial (setPins(bclk, ws, dout, din, mclk)).
  s_i2s.setPins(BCLKPIN, WSPIN, DIPIN, DOPIN, MCLKPIN);
  if (!s_i2s.begin(I2S_MODE_STD, s_rate, I2S_DATA_BIT_WIDTH_16BIT,
                   I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) {
    Serial.println("[audio] I2S init falhou");
    return false;
  }

  // Codec ES8311 no mesmo barramento I2C da placa (Wire ja iniciado no setup).
  es8311_handle_t es = es8311_create(0, ES8311_ADDRESS_0);
  es8311_clock_config_t clk = {};
  clk.mclk_inverted    = false;
  clk.sclk_inverted    = false;
  clk.mclk_from_mclk_pin = true;
  clk.mclk_frequency   = (int)s_rate * 256;
  clk.sample_frequency = (int)s_rate;
  if (es8311_init(es, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) != ESP_OK) {
    Serial.println("[audio] ES8311 init falhou");
    return false;
  }
  es8311_sample_frequency_config(es, clk.mclk_frequency, clk.sample_frequency);
  s_es = es;
  es8311_voice_volume_set(s_es, s_volume, NULL);

  xTaskCreatePinnedToCore(audioTask, "eyeAudio", 4096, nullptr, 1, nullptr, 1);
  return true;
}

void audioSetVolume(int v) {
  if (v < 0) v = 0; else if (v > 100) v = 100;
  s_volume = v;
  if (s_es) es8311_voice_volume_set(s_es, v, NULL);
}

int audioGetVolume() {
  return s_volume;
}
