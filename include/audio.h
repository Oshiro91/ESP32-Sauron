#pragma once

#include <Arduino.h>

// Reproduz um audio em loop pelo codec ES8311 (I2S) da placa
// Waveshare ESP32-S3-Touch-AMOLED-1.75.
//
// Le o blob PCM gerado por tools/audio_to_loop.py (data/audio.bin) da flash,
// inicializa o codec e sobe uma tarefa (core 1) que reenvia as amostras
// continuamente.  Retorna true se o audio foi carregado e a reproducao iniciou.
bool audioBegin();

// Ajusta o volume do codec em tempo de execucao (0..100).  Usado pela pagina
// de ajustes; pode ser chamado a qualquer momento (inclusive antes do inicio).
void audioSetVolume(int v);

// Volume atual (0..100).
int audioGetVolume();
