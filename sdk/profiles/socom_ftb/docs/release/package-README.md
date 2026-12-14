# SOCOM: U.S. Navy SEALs Fireteam Bravo — PC (v0.71.0)

Port **não oficial** de SOCOM: U.S. Navy SEALs Fireteam Bravo (PSP, 2005) para Windows, feito por **recompilação estática**: o código do jogo original foi traduzido para código nativo x64. Não há emulador, interpretador nem JIT; não é um remake. Esta é uma versão **experimental**.

Código-fonte, versões e relatos de problemas: <https://github.com/felipeAguiarCode/rea-socom-fireteam-bravo>.

> **Nenhum dado do jogo vem neste pacote.** Você precisa da sua própria cópia do jogo em ISO: versão americana **UCUS-98615, versão 1.01**. Outras regiões ou versões são recusadas.
>
> English version: [README_EN.md](README_EN.md).

## Requisitos

- Windows 10 (1903 ou mais novo) ou Windows 11, 64 bits.
- Placa de vídeo com Direct3D 12 e driver atualizado.
- Cerca de 500 MB livres para os arquivos importados do jogo (mais 10 MB por save state).
- A ISO do jogo (UCUS-98615 v1.01).

## Instalação e primeira execução

1. Extraia esta pasta em qualquer lugar (ex.: `C:\Jogos\SOCOM-FTB`). Ela não precisa de permissão de escrita.
2. Execute `app\socom-ftb.exe`.
3. Na primeira vez, o programa pede a ISO. Os arquivos do jogo são copiados **uma vez** para a sua pasta de usuário (segundos a um minuto, conforme o disco), com o executável do jogo conferido por SHA-256. A ISO é só lida, nunca alterada.
4. Pronto. Nas próximas vezes o jogo abre direto.

Também dá para arrastar a ISO sobre o `socom-ftb.exe`, ou passar uma pasta já extraída (a que contém `PSP_GAME`) na linha de comando.

## Controles (teclado e mouse, padrão de shooters de PC)

| Ação | Teclado/mouse | Controle Xbox |
|---|---|---|
| Mover / andar de lado | W S / A D (Alt = andar devagar) | Analógico esquerdo |
| Mirar (girar e olhar para cima/baixo) | Mouse | Analógico direito |
| Atirar | Botão esquerdo | RT ou A |
| Mirar pelo scope (segurar) | Botão direito | LT |
| Travar alvo (segurar) | Q | LB |
| Trocar de alvo | Botão do meio ou T | RS |
| Recarregar / interagir | R / F | X |
| Postura (agachar/deitar) | C ou Ctrl | Y |
| Comandos de equipe | E | B |
| Próxima / arma anterior | Roda do mouse | RB |
| Arma do slot 1–5 | 1–5 | — |
| Câmera digital | 0 | — |
| Menu de armas do jogo | X | D-pad ← |
| Visão noturna + / − | N / B | D-pad ↑ / ↓ |
| Olhar livre | Z | D-pad → |
| Mapa tático | Tab ou M | Back |
| Pausa | Esc | Start |
| Menus | Setas, Enter, Backspace ou mouse | D-pad, A, B |
| Tela cheia | Alt+Enter ou F11 | — |
| Contador de desempenho (desligado, FPS, completo) / gravar benchmark | F9 / Shift+F9 | — |

Para remapear: **Esc → OPTIONS → CONTROLS**, ou no menu principal **SETTINGS → CONTROLLER LAYOUT**. Cada ação aceita duas teclas e dois botões do controle.

## Recursos de PC

- **Salvar e carregar em qualquer ponto** (Esc → SAVE GAME / LOAD GAME): 12 slots e o início da missão. Ao morrer, o menu MISSION FAILED oferece carregar o último save, reiniciar na hora ou voltar ao menu.
- **Opções de vídeo e áudio** (Esc → OPTIONS → VIDEO / AUDIO, ou no menu principal SETTINGS → △/C → PC OPTIONS): tela cheia, VSync, widescreen Hor+ (para monitores 21:9 e 32:9), filtragem de texturas, contador de FPS, pausa ao trocar de janela, volume e sensibilidade do mouse. As opções que só valem depois de reiniciar o jogo mostram "APPLIES AFTER A RESTART".
- **UI / DISPLAY** (menu principal → MODS → UI / DISPLAY): resolução da imagem final (Auto ou 854×480 a 2560×1440), escala interna de renderização 1x a 4x (1x é o original do PSP), anti-aliasing ON/OFF, draw distance, tela cheia e retículo: o original ou um do PC (ponto, cruz, círculo, T, chevron) com cor, tamanho, opacidade, abertura dinâmica e contorno. APPLY aplica na hora.
- **Draw distance** (UI / DISPLAY → DRAW DISTANCE): até onde as missões são desenhadas, de ORIGINAL (a distância de visão e a névoa do PSP) a 8X, o padrão. A névoa curta do PSP escondia boa parte do cenário. Em 8X aparecem as torres, árvores e o relevo distantes, e também os paredões de limite de algumas fases. A mudança vale a partir do próximo início de missão.
- **Contador de desempenho:** F9 alterna desligado, FPS e FULL (1% low, pior quadro, tempo de CPU e de present, draws, triângulos, tamanho 3D). Shift+F9 inicia e para um benchmark, que grava cada quadro em `logs\benchmark-<data>-<hora>.csv` e mostra um resumo.
- **HUD** (OPTIONS → HUD ELEMENTS): liga/desliga minimapa, mira, barras de vida, nomes, objetivos, arma e avisos de interação; presets ORIGINAL, MINIMAL e NO HUD.
- **MODS** (no lugar de AD HOC, no menu principal): GAMEPLAY (vida e dano do jogador, do companheiro e dos inimigos; Aim Assist; operador fantasma), UI / DISPLAY e INSTALLED MODS (liga, desliga e ordena os mods de usuário).

## Mods de usuário

Coloque cada mod numa pasta própria em `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\mods\<id>\`, com um `mod.ini`:

```ini
[Mod]
Id=autor.meu_pacote
Name=Meu pacote de texturas
Version=1.0.0
Author=Você
License=CC-BY-4.0
ApiVersion=1
Variant=ucus98615_v101
Permissions=textures
```

Um mod pode trazer: `textures\` (PNGs de substituição, permissão `textures`), `hud.ini` (preset de HUD, `hud`), `settings.ini` (preset de configuração, `config`) e `data\` (substituição dos vídeos `PSP_GAME\USRDIR\RUN\MOVIES\COMMON\*.pmf`, `data`). Mods não executam código: um mod com programa ou script é recusado. A ordem e o estado ficam em `config\mods.ini`; as mudanças valem no próximo início.

**Texturas:** com `Dump=true` na seção `[Textures]` do `settings.ini`, cada textura nova é gravada em `textures\dump\` com um nome como `256x128_0123456789abcdef.png`. Um PNG com o mesmo nome em `textures\replacements\` (ou no `textures\` de um mod) substitui a textura. Pode ter qualquer resolução, desde que com a mesma proporção.

## Onde ficam seus dados

Tudo em `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\`, nunca na pasta do programa:

| Pasta | Conteúdo |
|---|---|
| `game\` | Arquivos importados da sua ISO |
| `saves\` | Saves do jogo (Memory Stick emulado) |
| `savestates\` | Save states de PC |
| `config\` | `settings.ini`, `controls.ini`, `hud.ini`, `gameplay_mods.ini`, `mods.ini` |
| `mods\`, `textures\` | Mods e texturas |
| `logs\` | Log da sessão e relatórios de falha |

**Atualizar:** extraia a versão nova em outra pasta e use-a. Saves, configurações e mods continuam onde estão. **Desinstalar:** apague a pasta do programa e, se quiser, a pasta acima.

## Problemas

- **Modo seguro:** segure **Shift** ao abrir o jogo, ou use `socom-ftb.exe --safe-mode`. Inicia com as configurações padrão, sem mods e com a HUD original.
- **Voltar aos padrões:** `socom-ftb.exe --reset-settings` (os arquivos atuais vão para `config\backup-<data>`).
- **Erros:** o jogo mostra a mensagem e o caminho do log. Anexe `logs\socom-ftb.log` (e `crash-*.txt`, se houver) ao relatar um problema. Os logs não contêm dados do jogo.
- **Outras opções:** `socom-ftb.exe --help`.

## Limitações

- Estado da versão: todos os gates do projeto (G0 a G7) aprovados, G3, G4 e G7 com as ressalvas abaixo; o detalhe está em `validation-report.md` e em `build-manifest.json`.
- Multiplayer (Ad Hoc e Infrastructure) não funciona: a rede é desativada.
- Nos testes, as 14 missões foram carregadas em sequência, jogadas por trechos e concluídas por um gancho de teste que segue o caminho de sucesso do próprio jogo; os objetivos de cada missão não foram cumpridos à mão (ver `validation-report.md`).
- O controle Xbox foi validado por injeção de estados XInput, não com um controle físico.
- O jogo roda na cadência original (o PSP mostra até 60 quadros por segundo; ver `validation-report.md`).
- O widescreen Hor+ alarga a visão em monitores mais largos que o PSP; em 16:9 a diferença é mínima (o PSP já é 480×272) e em 16:10 a imagem ganha barras.

## Avisos legais

Projeto de fãs, sem fins lucrativos, sem afiliação com a Sony Interactive Entertainment ou a Zipper Interactive. SOCOM e PSP são marcas de seus donos. O pacote não contém a ISO, arquivos nem arte do jogo; o `socom-ftb.exe` contém o código do jogo traduzido para x64 e só funciona com a sua cópia do jogo. Licenças de terceiros em `app\licenses\` (PSPRecomp: MIT; FFmpeg: LGPL 2.1+, com instruções de código-fonte em `FFmpeg-SOURCE.txt`).
