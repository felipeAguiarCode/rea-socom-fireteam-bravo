# socom_ftb — perfil PSPRecomp para SOCOM: U.S. Navy SEALs Fireteam Bravo (PSP, 2005)

> **Estado: v0.71.0, experimental** (`dists/v0.71.0`; no GitHub: [rea-socom-fireteam-bravo](https://github.com/felipeAguiarCode/rea-socom-fireteam-bravo), release `v0.71`, asset `sft-0.71.zip`), com draw distance e contador de desempenho. A v0.70.0 (`dists/v0.70.0`, release `v0.70`) foi a primeira distribuição pública e substituiu o pacote local `v1.0.0`, que nunca foi publicado. Todo o código do executável está recompilado estaticamente ([03 §6.5.1](docs/03-reverse-engineering.md): 0 palavras de código fora do corpus, 0 instruções sem suporte). Comprovado por execução ([10 §7](docs/10-testing.md)):
> - boot, menus, criação de perfil, save/load e vídeos;
> - as **14 missões da campanha** carregam, rodam com 3D, HUD, áudio e controles e foram **concluídas em sequência** pelo caminho de sucesso do próprio jogo (com os objetivos dados como cumpridos por um gancho de teste), até o fim da campanha;
> - **60 FPS nativos**: o jogo faz um quadro novo por vblank ([06 §5.1](docs/06-timing-and-60fps.md));
> - **widescreen Hor+** (21:9 e 32:9), janela/tela cheia, VSync, DPI, menu VIDEO / AUDIO;
> - **draw distance** de 1X (o do PSP) a 8X, padrão 8X, e **contador de desempenho nativo** (F9) com benchmark em CSV (Shift+F9) ([05 §13.6 e §13.7](docs/05-graphics-and-widescreen.md));
> - **save states**, **MODS** de gameplay, **toggles e presets da HUD**;
> - **mods de usuário** (texturas, presets de HUD e de configuração, vídeos) e **substituição/dump de texturas**;
> - primeira execução com importação da ISO do jogador, config em `%LOCALAPPDATA%`, modo seguro.
>
> Fora do alcance da automação: jogar cada objetivo à mão e um controle Xbox físico (validado por injeção XInput). Multiplayer fica fora de escopo.

Port não oficial para Windows 11 x64 por **recompilação estática (AOT)** do executável original. A ferramenta é o [PSPRecomp](../../README.md). O projeto não usa emulador, interpretador nem JIT de CPU, e não é um remake.

| Item | Valor |
|---|---|
| Variante alvo | `ucus98615_v101`: UCUS-98615, DISC_VERSION 1.01 (EUA) |
| Executável de entrada | `PSP_GAME/SYSDIR/BOOT.BIN` (ELF PRX em claro; SHA-256 `e0c59264362281904bd5149325f985a96d1b15269da4ba4fefa9afd66dea961b`) |
| Base do kit | `f6e7d41` (branch `main`) |
| Versões | `v0.71.0` (release `v0.71`) e `v0.70.0` (release `v0.70`), em `dists/` e no GitHub (pacote, licenças e relatório de validação: [11 §6](docs/11-packaging.md)) |

## Como jogar (build local)

Você precisa da sua própria ISO de SOCOM FTB (UCUS-98615 v1.01). Nada do jogo vem com este repositório.

1. **Preparar o jogo.** A ISO é aberta somente para leitura e tem o hash conferido antes e depois:
   ```bat
   python sdk\profiles\socom_ftb\tools\prepare_game.py "<sua ISO>"
   ```
2. **Gerar o corpus AOT.** É local e ignorado pelo Git:
   ```bat
   sdk\out\framework\psp_recomp.exe sdk\profiles\socom_ftb\game\ucus98615_v101\PSP_GAME\SYSDIR\BOOT.BIN --auto sdk\profiles\socom_ftb\generated 0x08804000 0x1000
   ```
   O span de unidade `0x1000` é obrigatório. Com `0x4000`, cada unidade vira uma função grande demais e o MSVC a compila **sem otimização** (aviso C4883).
3. **Compilar.** Em um shell com `VsDevCmd.bat -arch=x64 -host_arch=x64`:
   ```bat
   cmake -S sdk -B sdk\out\socom -G Ninja -DCMAKE_BUILD_TYPE=Release -DPSPRECOMP_PROFILE=socom_ftb -DPSPRECOMP_BUILD_TESTS=OFF -DPSPRECOMP_BUILD_PROFILE_TESTS=OFF -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
   cmake --build sdk\out\socom --target socom_ftb
   ```
   O corpus é compilado com `/O2 /Ob1 /w14883`. Com `/Ob0`, o MSVC ignora `__forceinline`, e cada registrador ou acesso à memória vira uma chamada.
4. **Jogar:** `sdk\profiles\socom_ftb\scripts\play.cmd`.
5. **Publicar uma versão:** `powershell -ExecutionPolicy Bypass -File sdk\profiles\socom_ftb\scripts\publish_dist.ps1 -Version <semver> -GameRoot <pasta do jogo>` (build com runtime estático, staging, validação, checksums e promoção para `dists\v<semver>`; [11 §6.4](docs/11-packaging.md)).

O executável publicado não precisa dos passos 1–4: na primeira execução ele pede a ISO e importa o jogo para `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\game`.

Todos os dados do jogador ficam em `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\`: `saves`, `savestates`, `config` (`settings.ini`, `controls.ini`, `hud.ini`, `gameplay_mods.ini`, `mods.ini`), `mods`, `textures`, `logs` e o jogo importado. O `SocomFTB.ini` ao lado do executável de desenvolvimento é só uma camada de desenvolvimento ([11 §6.1](docs/11-packaging.md)).

### Controles: padrão Call of Duty: Modern Warfare (detalhes em [07-input §2.4](docs/07-input.md))

O mouse mira **diretamente**, na horizontal e na vertical: hooks nativos escrevem a orientação e o *pitch* do jogador, sem emulação de analógico. **Segurar o botão direito entra na mira** (scope da arma, como nos CoD modernos) e soltar volta à visão normal; através do scope a sensibilidade cai na proporção do zoom. Nos menus (menu principal, pausa e os painéis do PC) o cursor do mouse aparece: passar o mouse destaca, clique esquerdo seleciona, clique direito volta e a roda rola as listas. Na missão o cursor some e fica preso à janela.

| Ação | Teclado/mouse | Controle Xbox 360 |
|---|---|---|
| Mover / strafe | W S / A D (Alt = andar) | Analógico esquerdo |
| Mirar (girar e olhar para cima/baixo) | Mouse | Analógico direito |
| Disparar | Botão esquerdo | RT ou A |
| Mirar pelo scope (segurar) | Botão direito | LT |
| Travar alvo (segurar) | Q | LB |
| Ciclar alvos | Botão do meio ou T | RS |
| Recarregar / interagir | R / F | X |
| Postura (agachar/deitar) | C ou Ctrl | Y |
| Comando de esquadrão (TCM) | E | B |
| Próxima / arma anterior | Roda do mouse | RB |
| Arma do slot 1–5 | Teclas 1–5 | — |
| Câmera digital (foto de objetivos) | 0 | — |
| Menu de armas do jogo | X | D-pad ← |
| Visão noturna + / − | N / B | D-pad ↑ / ↓ |
| *Freelook* | Z | D-pad → |
| Mapa tático | Tab ou M | Back |
| Pausa | Esc | Start |
| Menus (principal e pausa) | Setas, Enter, Backspace, Esc ou mouse (passar e clicar) | D-pad / analógico, A, B, Start (fixos, mesmo após remapear) |
| Tela cheia | Alt+Enter ou F11 | — |
| Contador de FPS (desligado, FPS, completo) / gravar benchmark | F9 / Shift+F9 | — |

**Remapear:** Esc → **OPTIONS** → **CONTROLS**, ou no menu principal SETTINGS → aba **CONTROLLER LAYOUT** (a primeira), onde a tabela de controles substitui o desenho do PSP; Enter ou um clique entra nela.
- Cada ação tem duas teclas e dois botões do controle.
- ←/→ escolhem a coluna; Enter espera a nova tecla ou botão; DEL limpa; RESET TO DEFAULTS volta ao padrão.
- Fica salvo em `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\config\controls.ini`.

Alt+F4 fecha a janela. A sensibilidade do mouse fica em OPTIONS → VIDEO / AUDIO (ou `MouseSensitivity` em `[Controls]` do `settings.ini`).

### MODS: modificadores de gameplay (detalhes em [09 §14](docs/09-modding.md))

No menu principal, **MODS** ocupa o lugar de AD HOC (multiplayer local, sem uso offline):

| Seção | Opções | Faixa / padrão |
|---|---|---|
| PLAYER | Health, Damage, Aim Assist | 1–200% / 100%; ON |
| TEAMMATE | Health, Damage, Second Operator | 1–200% / 100%; ON |
| ENEMIES | Health, Damage | 1–200% / 100% |
| — | RESET TO DEFAULTS, BACK | — |

- **Valores padrão** = jogo original, sem nenhuma alteração. Os percentuais são proporcionais e mantêm as diferenças entre armas e inimigos.
- **Aim Assist OFF:** sem lock de alvo nem auto-aim; o analógico direito do controle também mira na vertical.
- **Second Operator OFF:** LONESTAR fica invisível, no ponto de inserção (ordem nativa HOLD POSITION), fora da HUD e do minimapa, sem causar nem sofrer dano. Ele ainda obedece às suas ordens para os objetivos que só ele cumpre, então a campanha não trava. Vale a partir da próxima missão.
- **Navegação:** ←/→ ajustam (segurar repete), DEL volta a linha ao padrão, e o mouse clica na barra.
- **Arquivo:** `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\config\gameplay_mods.ini`.

### HUD: ligar e desligar elementos (detalhes em [08 §B2.1](docs/08-hud-and-textures.md))

Sete elementos podem ser ligados ou desligados um a um: **minimapa, mira, barras de vida, nomes, objetivos, arma** (arma, munição e carregadores) **e avisos de interação** (o popup que aparece perto de portas, itens e afins; a interação em si continua funcionando com F / □, só o aviso some). Os dois menus abaixo leem e gravam o mesmo arquivo, `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\config\hud.ini`:

- **Na missão:** Esc → **OPTIONS** → **HUD ELEMENTS**.
- **No menu principal:** SETTINGS → aba de opções → C (△) ou clique em `^ PC OPTIONS` → HUD ELEMENTS.

O painel também traz os presets ORIGINAL, MINIMAL e NO HUD.

Em ambos, Enter (✕) alterna `ON/OFF` e Backspace (○) volta. Um elemento desligado continua oculto até ser religado, inclusive depois de reiniciar o jogo.

### Salvar e carregar em qualquer ponto (save states; detalhes em [04 §7.1](docs/04-runtime-and-hle.md))

O jogo original só salva entre missões. No PC, o menu de pausa (Esc) virou:

| Item | O que faz |
|---|---|
| RESUME | Volta ao jogo |
| **SAVE GAME** | Lista os slots 1–12 com missão e data/hora. Salva o estado completo da missão naquele instante; sobrescrever um slot ocupado pede confirmação |
| **LOAD GAME** | Lista os slots e o **START** (início da missão atual). Pede confirmação, carrega e volta direto ao jogo |
| RESTART MISSION / ABORT MISSION | Os do próprio jogo |
| **OPTIONS** | HUD ELEMENTS, CONTROLS e LOOK (PAD) (inversão vertical do analógico, que antes ficava na pausa) |

- **Ao morrer** (ou falhar a missão), o relatório MISSION FAILURE do jogo continua aparecendo. Confirmar nele (✕/A, Enter ou clique) abre **MISSION FAILED**:
  - **LOAD LAST SAVE**: carrega o slot mais recente;
  - **RESTART MISSION**: recomeça na hora, do início da missão, sem passar pelo briefing;
  - **RETURN TO MAIN MENU**: volta ao menu principal.

  ○ volta ao relatório, onde os botões do jogo (○ MAIN MENU, △ REPLAY MISSION) continuam valendo.
- **START** é gravado sozinho cerca de 2 s depois que cada missão fica jogável, e também serve de alvo para LOAD LAST SAVE quando não há outro save.
- **Sem limites do PSP:**
  - cada slot é uma foto da máquina inteira (RAM, VRAM, threads, áudio, vídeo, arquivos abertos), com cerca de 34 MiB comprimidos para cerca de 9 MB;
  - salvar custa uma cópia de memória: a compressão roda em outra thread (cerca de 0,13 s);
  - carregar é instantâneo, sem tela de loading.
- Os slots ficam em `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\savestates\slotN.sst` e valem entre sessões. O save normal do jogo (perfil e progresso da campanha) continua no Memory Stick emulado (`saves`).
- Um slot gravado por outro build, com estruturas internas diferentes, é recusado com aviso; não é carregado pela metade.

Em todos os menus, passar o mouse destaca, as setas navegam, e clique, Enter ou A do controle confirmam. Clique direito, Backspace ou B voltam.

## Documentação

| Doc | Conteúdo |
|---|---|
| [00-feasibility](docs/00-feasibility.md) | Diagnóstico, caminhos, ambiente, variante, viabilidade |
| [01-prd](docs/01-prd.md) | Objetivos e requisitos `REQ-*` |
| [02-architecture](docs/02-architecture.md) | Arquitetura, árvore, matriz de capacidades, reuso do VCS |
| [03-reverse-engineering](docs/03-reverse-engineering.md) | Pipeline AOT, manifesto de variante, registro de hooks |
| [04-runtime-and-hle](docs/04-runtime-and-hle.md) | HLE dos 258 imports, threads, arquivos, áudio, saves |
| [05-graphics-and-widescreen](docs/05-graphics-and-widescreen.md) | GE/D3D12, resoluções, widescreen/ultrawide |
| [06-timing-and-60fps](docs/06-timing-and-60fps.md) | Cadência original e estratégia de 60 FPS |
| [07-input](docs/07-input.md) | Camada de ações, teclado/mouse, XInput |
| [08-hud-and-textures](docs/08-hud-and-textures.md) | Substituição de texturas e toggles da HUD |
| [09-modding](docs/09-modding.md) | Loader de mods declarativos |
| [10-testing](docs/10-testing.md) | Estratégia e matriz de testes |
| [11-packaging](docs/11-packaging.md) | Configuração, diagnóstico e distribuições versionadas |
| [12-backlog-and-gates](docs/12-backlog-and-gates.md) | Backlog, marcos G0–G7 e primeiro experimento |
| [adr/](docs/adr/) | ADR-0001 a ADR-0012 |

## Regras deste perfil

- Endereços, hooks e HLE específicos do jogo ficam **aqui**, nunca em `src/` ou `include/` do core ([ADR-0001](docs/adr/ADR-0001-limite-core-perfil.md)).
- **Nunca editar à mão** arquivos de `generated/`. Toda mudança passa pelo gerador, por configuração ou pela camada de patches.
- `game/`, `generated/`, `analysis/`, `captures/` e `progress/` são **locais**. Não entram em Git, CI pública nem pacotes; todos estão no `.gitignore` do kit.
- Nenhum arquivo do jogo, ISO, executável comercial, save ou dump entra neste repositório.
- Os dados do jogador ficam em `%LOCALAPPDATA%\SOCOM-FTB\` ([ADR-0011](docs/adr/ADR-0011-persistencia-dados-jogador.md)).
