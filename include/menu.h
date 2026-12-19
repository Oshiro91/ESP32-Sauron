#pragma once

#include <Arduino.h>

// ---------------------------------------------------------------------------
//  Pagina de ajustes sobreposta ao olho.
//  Abre/fecha com o botao BOOT (GPIO0) e mostra barras de Volume e Brilho com
//  botoes "-" / "+" que respondem ao toque na tela.
// ---------------------------------------------------------------------------

class Arduino_GFX;
class Arduino_CO5300;

// Guarda o painel (para ajustar o brilho) e o pino do botao.  Chamar no setup.
void menuBegin(Arduino_CO5300 *panel);

// Le o botao BOOT (deteccao de borda) e alterna a pagina.  Chamar 1x por loop.
void menuPoll();

// Processa o toque na pagina.  Retorna true quando a pagina esta aberta (o
// toque foi consumido pelo menu e nao deve mover o olhar).
bool menuHandleTouch(bool touched, int x, int y);

// True se a pagina esta aberta.
bool menuVisible();

// Desenha o overlay no canvas informado (o canvas ativo do ping-pong).
void menuDraw(Arduino_GFX *canvas);
