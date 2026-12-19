#pragma once

// ---------------------------------------------------------------------------
//  Ajustes do Olho de Sauron (Sauron Eye).  Edite e recompile.
//  Todos os parametros de "feeling" da animacao ficam aqui.
// ---------------------------------------------------------------------------

// --- Display ---------------------------------------------------------------
#define EYE_BRIGHTNESS     200          // brilho do painel (0..255)

// --- Loop pre-renderizado (video -> quadros JPEG) --------------------------
// O movimento (fogo + pupila) vem de um video 60fps pre-renderizado em loop e
// guardado como quadros JPEG na flash.  Em vez de calcular o efeito por pixel,
// o firmware so decodifica o quadro e desenha 1:1 na tela -- muito mais fluido.
// Gere com:  python tools/video_to_loop.py sauron_eye_video.mkv -o data/loop.bin
// O quadro pode ser MENOR que o painel (466): ele e desenhado 1:1 no centro e
// as bordas ficam pretas.  Menor = menos JPEG para decodificar por quadro
// (mais fps) e mais espaco na flash para usar qualidade JPEG alta (sem blocos).
#define EYE_LOOP_PATH      "/loop.bin"  // blob com os quadros (data/loop.bin)
#define LOOP_W             320          // lado do quadro (<= 466); 466 = tela cheia
#define LOOP_H             320          // lado do quadro (<= 466)
#define LOOP_FPS           24           // fps do loop (tambem gravado no blob)

// --- Textura estatica de reserva (se o loop nao puder ser lido) -------------
#define EYE_TEX_PATH       "/eye.bin"   // gerado por tools/png_to_eye.py

// --- Audio em loop (codec ES8311 + I2S) ------------------------------------
// Um blob PCM mono 16-bit (mesmo esquema do loop visual) tocado continuamente
// pelo codec da placa.  Gere com:
//   python tools/audio_to_loop.py "audio.m4a" -o data/audio.bin
#define AUDIO_PATH         "/audio.bin" // blob PCM (data/audio.bin)
#define AUDIO_VOLUME       90           // volume inicial do codec (0..100)

// --- Pagina de ajustes (botao BOOT + controles de toque) -------------------
// Um toque no botao BOOT (GPIO0) abre/fecha uma pagina sobreposta com barras
// de Volume e Brilho; sobre a pagina, os botoes "-" / "+" ajustam os valores.
#define SETTINGS_BTN_PIN   0            // botao BOOT da placa (ativo em nivel baixo)
#define VOLUME_STEP        10           // passo do volume por toque (+/-)
#define BRIGHT_STEP        25           // passo do brilho por toque (+/-)

// --- Pupila (geometria medida do eye.bin) ----------------------------------
#define PUPIL_CX           240.0f       // centro da fenda (px, na textura)
#define PUPIL_CY           233.0f
#define PUPIL_HALF_MIN     17.0f        // meia-largura com pupila contraida
#define PUPIL_HALF_MAX     44.0f        // meia-largura com pupila dilatada
#define PUPIL_HALF_H       70.0f        // meia-altura da fenda
#define PUPIL_OPEN_BASE    0.06f        // abertura minima da pupila (0..1)
#define PUPIL_BREATH_DEPTH 0.18f        // quanto a pupila dilata na respiracao
#define PUPIL_BREATH_FREQ  0.45f        // velocidade da dilatacao lenta (rad/s)
#define PUPIL_FEATHER      14.0f        // suavizacao das bordas (px)
#define PUPIL_OPACITY      0.95f        // quao preta fica a pupila (0..1)

// --- Fogo: fervura das chamas ----------------------------------------------
#define BOIL_AMP_BASE      5.0f         // amplitude vertical base (px)
#define BOIL_AMP_BURST     18.0f        // amplitude extra durante as labaredas
#define WOBBLE_AMP         2.0f         // tremido horizontal (px)

// --- Chamas irradiando do centro negro -------------------------------------
// A textura e deformada em ondas que viajam do centro (pupila) para fora,
// dando a sensacao de as chamas nascerem do centro escuro.
#define RADIAL_AMP         18.0f        // deslocamento radial maximo (px)
#define RADIAL_WAVELEN     84.0f        // distancia entre ondas (px)
#define RADIAL_SPEED       80.0f        // velocidade das ondas para fora (px/s)
#define RADIAL_TBL         512          // amostras da tabela de seno (pot. de 2)
#define RADIAL_INNER_A     22.0f        // rampa: inicio, partindo do centro (px)
#define RADIAL_INNER_B     96.0f        // rampa: atinge forca total (px)
#define RADIAL_FADE_A      150.0f       // inicio do desvanecimento (px)
#define RADIAL_FADE_B      215.0f       // fim do desvanecimento (px, na borda)
#define RADIAL_WISPS       16           // labaredas ao redor do circulo (pot. de 2)
#define RADIAL_WISP_AMP    0.5f         // intensidade da variacao angular (0..1)

// --- Recorte do fundo ------------------------------------------------------
// Pixels fora deste raio sao fundo preto: escritos direto, sem ler textura
// nem calcular o efeito (acelera o desenho). Medido do eye.bin (~248 px).
#define EYE_RADIUS         252.0f       // raio do conteudo do olho (px, na textura)

// --- Ignicao inicial (o olho cresce e acende ao ligar) ---------------------
#define IGNITE_MS          1400         // duracao da ignicao (ms)
#define IGNITE_SCALE0      0.18f        // escala inicial do olho (0..1)
#define IGNITE_DIM0        0.10f        // brilho inicial do olho (0..1)

// --- Brilho: respiracao + tremulacao aleatoria -----------------------------
#define BREATH_FREQ        1.5f         // velocidade da respiracao (rad/s)
#define BREATH_DEPTH       0.18f        // profundidade da respiracao
#define FLICKER_AMP        0.06f        // tremulacao aleatoria do brilho

// --- Labaredas / flashes aleatorios ----------------------------------------
#define BURST_MIN_MS       4000
#define BURST_MAX_MS       9000
#define BURST_FLASH        0.55f        // clarao inicial de cada labareda

// --- Olhar (IMU) -- calibra a inclinacao de repouso no boot ----------------
#define GAZE_MAX           26.0f        // deslocamento maximo do olho (px)
#define GAZE_GAIN          34.0f        // sensibilidade a inclinacao (px por g)
#define GAZE_SWAP_XY       1            // 1 = eixos X/Y do sensor trocados (montagem)
#define GAZE_SIGN_X        (+1.0f)      // inverta se o olhar for para o lado errado
#define GAZE_SIGN_Y        (-1.0f)
#define GAZE_SMOOTH        0.12f        // suavizacao do movimento do olhar
#define GAZE_BASELINE_MS   700          // tempo para fixar a inclinacao de repouso

// --- Desempenho: render em baixa resolucao + envio ao painel ----------------
// O efeito e calculado a cada RENDER_SCALE pixels e replicado num bloco
// RENDER_SCALE x RENDER_SCALE (upscale barato, sem custo por pixel de efeito).
// 1 = tela cheia (quadro de origem na resolucao do painel, sem blocos);
// 2 = metade (upscale 2x2 barato, porem visivelmente "pixelado").
#define RENDER_SCALE       1            // 1 = tela cheia (nitido)

// Divisao do trabalho entre os dois nucleos (linhas de RENDERIZACAO = H/RENDER_SCALE).
// O nucleo 0 desenha [0, RENDER_SPLIT_ROW) e, DEPOIS, envia o quadro ao painel
// (flush); como esse caminho e serial, damos poucas linhas a ele.  O nucleo 1
// fica com o resto das linhas e decodifica o proximo JPEG -- o decode roda
// escondido atras do flush do nucleo 0.
#define RENDER_SPLIT_ROW   150          // 0..(H/RENDER_SCALE-1): menor = mais carga no nucleo 1

// --- Barramento QSPI da tela (CO5300) --------------------------------------
// 80 MHz e o maximo aceito pelo SPI master do ESP32-S3 (100 MHz da erro
// "invalid sclk speed"). 40 MHz e o padrao da lib; 80 MHz acelera o flush.
// Se aparecerem artefatos/ruido na imagem, volte para 40000000.
#define LCD_QSPI_FREQ      80000000

// --- Toque (CST9217) -------------------------------------------------------
#define TOUCH_FLASH        0.70f        // clarao ao tocar
#define TOUCH_DILATE       1.00f        // dilatacao da pupila ao tocar
#define TOUCH_LOOK_MS      1800         // tempo que o olho "olha" o ponto tocado

// --- Chacoalhada (IMU) -----------------------------------------------------
#define SHAKE_FLASH        0.60f
#define SHAKE_DILATE       0.80f
