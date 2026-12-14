# Changelog — SOCOM: U.S. Navy SEALs Fireteam Bravo (PC)

Formato: [Keep a Changelog](https://keepachangelog.com/pt-BR/1.1.0/). Versões: [SemVer](https://semver.org/lang/pt-BR/).

## [Não lançado]

## [0.71.0] — 2026-12-14

Versão **experimental**, publicada em <https://github.com/felipeAguiarCode/rea-socom-fireteam-bravo> (tag `v0.71`, asset `sft-0.71.zip`). Traz distância de visão de PC e medição de desempenho dentro do jogo.

### Recursos de PC

- **Draw distance** (MODS > UI / DISPLAY > DRAW DISTANCE, `[Rendering] DrawDistance`): multiplica a distância de visão e o fog de cada fase. Valores no menu: ORIGINAL, 2X, 3X, 4X, 6X e 8X; no `settings.ini`, qualquer valor de 1 a 8.
  - O padrão é **8X**, o máximo. Torres, palmeiras, ilhas e o relevo que a névoa do PSP escondia passam a aparecer.
  - Os paredões de limite das fases, de textura simples, também ficam visíveis; ORIGINAL devolve o visual do PSP.
  - A mudança vale a partir do próximo início de missão. Na p323, todos os fatores de 1X a 8X ficaram em ~60 FPS ([05 §13.7](../05-graphics-and-widescreen.md)).
- **Contador de desempenho nativo:** `[Display] ShowFPS` passa a ser `Off`, `Fps` ou `Full`; `true` e `false` continuam valendo. **F9** alterna os modos. FULL mostra 1% low, tempo máximo de quadro, CPU e present por quadro, draws, triângulos, resolução 3D, MSAA e draw distance.
- **Benchmark:** **Shift+F9** grava cada quadro em `logs\benchmark-<data>-<hora>.csv` e mostra o resumo (média, 1% low, máximo) ao parar ([05 §13.6](../05-graphics-and-widescreen.md)).

### Código-fonte

- `mission_sweep.ps1`, a varredura das 14 missões:
  - só fecha a instância que ele mesmo abriu; uma cópia do jogo aberta em outra pasta fica intacta;
  - chega ao menu principal lendo o subtítulo do front end (0x08D88CD8), não por tempo. O roteiro por tempo às vezes apertava CROSS no menu principal, abria o aviso de INSTANT ACTION e perdia a sequência;
  - só dá PASS se a missão realmente começou (linha `[draw-distance] mission start`). Antes, um roteiro parado no briefing ainda passava;
  - o resumo mostra o draw distance com que cada missão começou.

## [0.70.0] — 2026-12-14

Primeira versão pública, **experimental**, publicada em <https://github.com/felipeAguiarCode/rea-socom-fireteam-bravo> (tag `v0.70`, asset `sft-0.70.zip`). Port não oficial para Windows x64 por **recompilação estática (AOT)** do executável original de SOCOM: U.S. Navy SEALs Fireteam Bravo (PSP, UCUS-98615 v1.01). Sem emulador, interpretador ou JIT. Exige a ISO do próprio jogador; nenhum dado do jogo acompanha o pacote.

Substitui o pacote local `1.0.0` (2026-10-07), que nunca saiu da máquina de desenvolvimento: o conteúdo dele está abaixo, junto com as mudanças feitas depois. A numeração 0.x marca o caráter experimental.

### Jogo

- Todo o código do jogo recompilado para x64: 0 palavras de código fora do corpus, 0 instruções sem suporte.
- Boot, menus, perfis, vídeos, save/load do jogo (Memory Stick emulado) e as 14 missões da campanha e o Instant Action.
- Áudio (SAS, ATRAC3plus, vídeos PMF) e renderização nativa em Direct3D 12.

### Recursos de PC

- **Primeira execução guiada:** escolha a ISO; os arquivos do jogo são importados uma vez para a pasta do usuário, com o `BOOT.BIN` validado por SHA-256. A ISO é só lida.
- **Teclado e mouse no padrão de shooters de PC:** mira direta pelo mouse nos dois eixos, botão direito para mirar (ADS), roda e teclas 1–5 para armas, remapeamento completo (duas teclas e dois botões por ação). Cursor do mouse nos menus.
- **Controle Xbox (XInput)** com remapeamento.
- **Save states:** salvar e carregar em qualquer ponto da missão, 12 slots + início da missão; opções após a falha da missão (carregar o último save, reiniciar na hora, voltar ao menu).
- **HUD configurável:** 7 elementos liga/desliga e presets (original, mínimo, sem HUD).
- **MODS no lugar do Ad Hoc**, em quatro entradas: GAMEPLAY, UI / DISPLAY, INSTALLED MODS e RESET ALL MODS.
  - **GAMEPLAY:** vida e dano por lado (jogador, companheiro, inimigos), Aim Assist e operador fantasma. Ao começar uma missão com algum valor fora do original, o topo da tela mostra um resumo por alguns segundos (por exemplo "MODS: PLAYER DMG 1%").
  - **UI / DISPLAY:**
    - **Resolution:** tamanho da imagem final (Auto, 854×480, 1280×720, 1920×1080, 2560×1440), independente da resolução interna. Em janela, a janela assume o tamanho; em tela cheia, a imagem é encaixada no monitor.
    - **Internal Resolution Scale:** 1x (o 480×272 original) a 4x no menu (até 8x pelo `settings.ini`), como supersampling. A imagem maior que a saída é reduzida com filtro de área. A HUD e o retículo mantêm o tamanho.
    - **Anti-Aliasing:** ON (MSAA 4x) ou OFF, combinável com qualquer escala.
    - **Apply:** no menu principal, a escala interna e o AA são aplicados sem reiniciar.
    - **Fullscreen:** ON/OFF também nesta tela.
    - **Crosshair:** ORIGINAL (o do jogo) ou um retículo do PC: DOT, CROSS, CROSS + DOT, CIRCLE, CIRCLE + DOT, T ou CHEVRON, com cor (7), tamanho (50–200%), opacidade (20–100%), abertura dinâmica (acompanha a do retículo do jogo ao correr e atirar) ou fixa, e contorno. Prévia ao lado do menu.
- **Mods de usuário:** pacotes de textura, presets de HUD e de configuração e substituição de vídeos, com ordem de carga, lista ativa e desfazer.
- **Substituição e dump de texturas** em PNG, identificadas por conteúdo.
- **Vídeo:** janela redimensionável ou tela cheia sem bordas (Alt+Enter/F11), VSync, filtragem anisotrópica, widescreen Hor+ para monitores 21:9 e 32:9, DPI por monitor, pausa ao perder o foco. As opções que só valem depois de reiniciar mostram "APPLIES AFTER A RESTART" quando selecionadas e "SAVED - RESTART THE GAME TO APPLY" ao gravar.
- **Configuração no jogo** (OPTIONS → VIDEO / AUDIO) gravada em `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\config\settings.ini`, com backup, gravação atômica, modo seguro (`--safe-mode` ou Shift ao iniciar) e `--reset-settings`.
- **Diagnóstico:** log por sessão e relatório de falha em `logs\`; mensagens de erro em caixa de diálogo.

### Corrigido em relação ao pacote local 1.0.0

- **MODS no menu principal:** em vez da tela MODS, o jogo podia mostrar "Your WLAN switch has been turned off" (o fluxo original do AD HOC). Agora a própria ação do botão abre a tela MODS, qualquer que seja a entrada (teclado, mouse ou controle), e a checagem de WLAN do AD HOC não roda.
- **INSTALLED MODS** aberto pelo menu principal fechava na hora e voltava ao menu.
- **Barras com o mouse (GAMEPLAY e MASTER VOLUME):** um clique dado só para escolher a linha podia mudar o valor sem querer (por exemplo, PLAYER DAMAGE em 1%, e os tiros pareciam não acertar). Agora o primeiro clique na barra só seleciona a linha e o segundo define o valor. Os painéis também não mudam mais de altura quando o aviso de status aparece ou some, então as linhas não andam sob o ponteiro.
- RENDER SCALE e ANTI-ALIASING saíram de OPTIONS > VIDEO / AUDIO e foram para MODS > UI / DISPLAY.

### Código-fonte

- O FFmpeg vendorizado passou a ficar no próprio perfil (`profiles/socom_ftb/third_party/ffmpeg`), e o perfil compila sem `profiles/vcs`.

### Limitações conhecidas

Ver a seção "Limitações" do `README.md` e o `validation-report.md`.
