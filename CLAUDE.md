# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

# Workspace SOCOM FTB (PSPRecomp)

Port de SOCOM: U.S. Navy SEALs Fireteam Bravo (PSP, UCUS-98615 v1.01) para Windows por **recompilação estática (AOT)** com o kit PSPRecomp.
- Especificação original: `PROMPT-PLANEJAMENTO.md`.
- Contrato de pastas: `ESTRUTURA-LOCAL.md`.
- Documentos do port: `sdk/profiles/socom_ftb/docs/` (00–12 + `adr/`).
- Visão do usuário (controles, MODS, save states): `sdk/profiles/socom_ftb/README.md`.

## Pastas e regras invioláveis

| Nome lógico | Caminho | Regra |
|---|---|---|
| `KIT_ROOT` | `sdk/` | Checkout existente do PSPRecomp (`main`, base `f6e7d41`; antes a pasta se chamava `PSPRecomp/` e depois `engine/`). Sem clone, pull, reset, clean ou troca de branch. Preservar as mudanças locais (há mudanças no core não commitadas). |
| `ISO_ROOT` | `iso/` | **Somente leitura.** ISO `SOCOM - U.S. Navy SEALs - Fireteam Bravo (USA).iso` (SHA-256 `1bd7374c…99c9`). Nunca alterar, renomear, extrair para dentro nem apagar. |
| `DIST_ROOT` | `dists/` | Só pacotes versionados `v<semver>/`. Nunca sobrescrever. Não criar `dist/`, `DIST/` nem `sdk/dists/`. |
| `PROFILE_ROOT` | `sdk/profiles/socom_ftb/` | Código, config e docs do jogo. |
| `BUILD_ROOT` | `sdk/out/` | Builds (ignorado pelo Git). |
| `GAME_WORK_ROOT` | `sdk/profiles/socom_ftb/game/ucus98615_v101/` | Derivados locais da ISO (ignorado). |

- **Ambiente e dados:**
  - o workspace **não** é repositório Git (só `sdk/` é, apontando para o PSPRecomp de origem). O código público vai para o GitHub por **snapshot**: `sdk/profiles/socom_ftb/scripts/export_source.ps1 -Destination "C:\Apps\socom\rea-socom-fireteam-bravo"`, que espelha e valida, e depois commit e push nessa pasta. O snapshot leva a raiz (`README.md` em inglês, `LICENSE`, `.gitignore`, `.github/` e `.preview/`, com os prints e o vídeo do README) e `sdk/`, sem `profiles/vcs`, `out/` e os derivados locais;
  - Windows nativo, sem caminhos WSL; caminhos sempre entre aspas;
  - `generated/`, `game/`, `analysis/` e `captures/` do perfil são locais e nunca são versionados nem distribuídos.
- **Recompilação:**
  - estática pura: **sem interpretador nem JIT**; código não coberto para com diagnóstico;
  - **nunca editar o corpus gerado à mão**; mudar o comportamento por `register_function`, `register_native_fast_path`, hooks ou o gerador.
- **Limite core/perfil:** o core (`src/`, `include/`) é genérico. Endereços, hooks e HLE do SOCOM ficam só no perfil. Mudança no core só se for genérica, com teste e autorização.
- **Evidência:**
  - não inventar endereços, NIDs, offsets, métricas ou resultados de teste; o que não foi medido fica marcado como "pendente";
  - não declarar gate aprovado sem evidência executada.
- **Proibido:** baixar ROMs, ISOs ou executáveis, e enviar arquivos do jogo para serviços externos.
- **Dados do jogador:** ficam em `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\`, em `saves`, `config` (settings.ini, hud.ini, controls.ini, gameplay_mods.ini, mods.ini), `savestates`, `logs`, `mods`, `textures` e `game` (jogo importado da ISO). Nunca ficam no pacote.
- **Idioma:** documentação em português; identificadores em inglês. Commit só a pedido do usuário.

## Toolchain e comandos

- VS 2026 Build Tools (MSVC 14.51). CMake (4.4.4 pelo winget, medido em 2026-12-14) e Ninja ficam **fora do PATH**. Antes de compilar:
  `"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64`
- Sempre `-G Ninja` (não há VS 2022). Python 3.14, só stdlib. Sem 7z e sem Ghidra.

| Tarefa | Comando |
|---|---|
| Framework e testes do core | `cmake -S sdk -B sdk/out/framework -G Ninja -DCMAKE_BUILD_TYPE=Release -DPSPRECOMP_PROFILE=""` → `cmake --build sdk/out/framework` → `ctest --test-dir sdk/out/framework --output-on-failure` |
| Testes do core sem ctest | `sdk/out/framework/psprecomp_tests.exe` (um único executável, `tests/test_main.cpp`, sem filtro por caso) |
| Preparar o jogo (ISO só leitura, confere hashes) | `python sdk/profiles/socom_ftb/tools/prepare_game.py "iso/SOCOM - U.S. Navy SEALs - Fireteam Bravo (USA).iso"` |
| Análise | `psp_analyze <ELF> [report.json] [load_base_hex]` |
| Gerar o corpus | `psp_recomp <BOOT.BIN> --auto sdk/profiles/socom_ftb/generated 0x08804000 0x1000` (o span **0x1000** é obrigatório, ver abaixo) |
| Disassembly | `dump_function <BOOT.BIN> <addr_hex sem 0x> <count_hex>` |
| Build do jogo | `cmake -S sdk -B sdk/out/socom -G Ninja -DCMAKE_BUILD_TYPE=Release -DPSPRECOMP_PROFILE=socom_ftb -DPSPRECOMP_BUILD_TESTS=OFF -DPSPRECOMP_BUILD_PROFILE_TESTS=OFF -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` → `cmake --build sdk/out/socom --target socom_ftb` → `sdk/out/socom/bin/Release/socom-ftb.exe` (o `out/socom` já está configurado assim; mudar flags do alvo recompila as 1.007 unidades, ~55 min) |
| Testes do perfil | `cmake --build sdk/out/socom --target socom_profile_tests socom_ge_tests socom_audio_resampler_tests` e executar os três em `bin/Release` |
| Jogar | `sdk/profiles/socom_ftb/scripts/play.cmd` (= `socom-ftb.exe "<GAME_WORK_ROOT>"`; também aceita `socom-ftb.exe <BOOT.BIN> [game_root]`) |
| Regressão das 14 missões | `sdk/profiles/socom_ftb/scripts/mission_sweep.ps1` |
| Estabilidade | `sdk/profiles/socom_ftb/scripts/stability_test.ps1 -Minutes 60 -SaveSource <saves> [-StateFixture <slot.sst>]` |
| Publicar | `sdk/profiles/socom_ftb/scripts/publish_dist.ps1 -Version <semver> -GameRoot <pasta do jogo>` (testes do publicador: `scripts/test_publish_dist.ps1`) |
| NIDs | `python sdk/profiles/socom_ftb/tools/export_nids.py --imports <imports.csv>` |
| Profiler | `PSPRECOMP_HOST_PROFILE=<arquivo>` + `python sdk/profiles/socom_ftb/tools/host_profile.py <arquivo> socom-ftb.map` |

- Executáveis do framework: `sdk/out/framework/{psp_analyze,psp_recomp,dump_function,psprecomp_tests}.exe`.

**Armadilhas do build (medidas):**
- **Desempenho do corpus no MSVC:**
  - `/Ob0` ignora `__forceinline`, por isso o corpus usa `/Ob1`;
  - funções grandes demais saem **sem otimização** (C4883), daí o span 0x1000 e o `/w14883`;
  - o core usa `RegisterBank` com `__forceinline` em vez de `std::array::operator[]`.
- **Exe aberto bloqueia o link** (LNK1104):
  - fechar só a instância de teste (`bin\Release\socom-ftb.exe`) antes de linkar;
  - o usuário joga uma **cópia em `sdk/out/socom/user_play/`**, que builds e testes nunca fecham; atualizar essa cópia só com o jogo dele fechado.
- **Mudança em `.inc`:** dê `touch` em `host/socom_profile.cpp` para forçar a recompilação; já houve exe antigo após mudar um `.inc`.

## Arquitetura (visão geral)

**Pipeline AOT (core):**
- `src/elf32.cpp` carrega o PRX com relocações.
- O decoder Allegrex, FPU e VFPU decodifica as instruções.
- A análise por seeds encontra as funções.
- O codegen (`tools/codegen_main.cpp` → `psp_recomp`) emite uma função C++ por 0x1000 bytes guest (`generated_unit_NNNN.cpp`, labels `L_<pc>`). `generated_registry.cpp` registra as entradas.
- O runtime (`src/runtime.cpp`, `include/psprecomp/`) despacha por PC, com chamadas encadeadas entre unidades. `GuestMemory` (RAM de 32 MiB em 0x08000000 e VRAM de 2 MiB) dá os acessos rápidos.
- O core **não tem HLE**: só registra e despacha por NID.

**Chamadas de import:**
- O código gerado grava `$ra`, aponta `pc` para o stub e **retorna ao dispatcher**.
- Assim, todo HLE roda com a pilha nativa rasa. Esse é o ponto seguro para trocar contexto ou estado da máquina: trocas de thread, save states e chamadas guest aninhadas.
- O wrapper do import só restaura `pc` se a geração de contexto não mudou. `set_runtime_thread_identity(-1,…)` seguido de `(uid,…)` força a invalidação.

**Perfil `profiles/socom_ftb/host/`** (fork do perfil VCS, com proveniência):
- **`socom_profile.cpp` (~10 mil linhas)** contém todo o HLE (`runtime.register_hle(lib, nid, lambda)`): threads, semáforos, callbacks, arquivos e UMD virtual, GE, áudio (SAS, Atrac, waveOut), Mpeg (FFmpeg), savedata e relógio virtual (`virtual_time_us`).
- **Módulos `.inc`** são incluídos no mesmo namespace anônimo, **nesta ordem**, antes de `install_profile`: `socom_gameplay_mods` → `socom_hle_missing` → `socom_savestate` → `socom_hud_options` (inclui `socom_frontend_pointer`) → `socom_test_mission` → `socom_weapon_select` → `socom_mouse_pitch` → `socom_aim_down_sights` → `socom_gameplay_hooks` → `socom_widescreen` → `socom_draw_distance`. Um módulo só enxerga o que foi definido antes dele.
- **Padrão de hook de função do jogo:**
  - `keep_original(addr)` guarda o registrado em `hud_original_functions`;
  - em seguida, `runtime.register_function(addr, lambda, "nome")`;
  - dentro do hook, `run_original(rt, ctx, addr)` chama o original; para retornar direto, `ctx.pc = ctx.gpr[31]`.
  - Para chamar uma função do jogo a partir do host, `call_guest_function(rt, ctx, alvo, {args})`, só dentro de um HLE (com o despacho suspenso).
- **Dois pontos por quadro concentram a lógica de PC:**
  - **`write_controller_samples`** (HLE de `sceCtrlReadBuffer*`, thread principal do jogo):
    - carga e gravação de save states;
    - opções da pausa que exigem chamada guest;
    - troca de arma e câmera;
    - `update_gameplay_hooks` (MODS);
    - mouse look e mira.
  - **`update_host_panels`** (vblank): menus do host (`HostPanel`: HUD, CONTROLS, OPTIONS, SAVE/LOAD, MISSION FAILED, MODS), ponteiro do mouse, detecção de tela pelo subtítulo 0x08D88CD8 e máscara de input.
- **Input:**
  - `display_window.cpp` (janela, teclado, mouse, XInput) monta os botões PSP a partir de `socom_controls.cpp` (ações e bindings, `controls.ini`);
  - os menus do host leem `host_menu_buttons()`;
  - o jogo recebe `effective_controller_buttons()` (filtrado por `host_menu_captures_input`, `host_menu_masked_buttons`, `gameplay_masked_buttons` e `host_forced_pulses`).
- **UI do host:** `socom_fps_overlay.cpp` desenha `OverlayPanel` (lista, tabela, slider, toast) sobre o quadro apresentado e faz o hit test do mouse.
- **Resolução:** a imagem de saída (`[Display] OutputResolution`, MODS > UI / DISPLAY) é independente da resolução interna (`[Rendering] InternalScale` × 480x272 × k do widescreen). O APPLY reconstrói os render targets no lugar (mesmos slots de descritor) depois do present, fora de missão (`ge_gpu_backend_request_reconfigure` / `serve_display_reconfigure`). Detalhes em `docs/05` §13.5.
- **Camada de PC fora do HLE** (arquivos `.cpp` próprios): `socom_player_paths` (raiz dos dados do jogador), `socom_config` (camadas de `settings.ini`, gravação atômica), `socom_game_import` (primeira execução, ISO → `game`), `socom_bootstrap_paths`, `socom_mods` (loader e overlay de VFS), `socom_texture_packs` (dump e substituição, WIC). A fonte do overlay só tem os glifos `0-9`, `A-Z`, espaço e `: - / . > < ^ ( ) ! + = \ , ? %` (sem `*`, `_`, `~`).
- **Vídeo:** listas GE → `ge_renderer.cpp` → `ge_gpu_backend_dx12.cpp` → `dx12_presenter.cpp`.
- **Dados do jogo sem tocar o disco:** `data_overlay_apply` (`socom_gameplay_mods.inc`) troca bytes do `UISP.ZDB` no buffer de leitura; é o rótulo AD HOC → MODS.

**Endereços do jogo mais usados** (todos medidos; detalhes nos docs e nos comentários dos `.inc`):

| Item | Endereço |
|---|---|
| Ator do jogador local | `*0x08D1A9B8` |
| Lado do ator | `ator+0xD8`: 0x8 SEAL, 0x4 inimigo, 0xD civil |
| Componente de armas | `ator+0x79C`: armas em +0x50, equipamento em +0x60, atual em +0x8C |
| HUD root | 0x08D58290 (+0x1B94: estado da tela) |
| Menu de pausa | 0x08D58D00 |
| ApplyDamage | 0x08A0831C |
| SetAimPitch | 0x089FFD04 |
| Equip | 0x08A115E8 |
| Seleção do WEAPON SELECT | 0x08A11A18 |
| Título do front end | 0x08D8A72C ("MISSION FAILURE" / "MAIN MENU") |
| Subtítulo do front end | 0x08D88CD8 |
| Comandos nativos dos scripts de UI | tabela 0x08C315DC (`tools/list_ui_commands.py`); `PopUpDialog` 0x0890F7B4, `PSPGetWLANState` 0x08918C0C (`docs/03` SPIKE-RE-008) |

## Testes e automação

- **Sessão de teste:** as sessões automatizadas usam o canal de controle.
  - `PSPRECOMP_CONTROL_FILE=<arquivo>` aceita os comandos `PRESS <botões> [n]`, `KEY <nome> [ms]`, `WHEEL UP|DOWN`, `MOUSE dx dy`, `POINT x y`, `CLICK L|R`, `SNAP`/`GSNAP <ppm>`, `MARK`, `PEEKF`, `POKEF`, `RAMDUMP <arquivo>`, `XPAD <botões> [LT= RT= LX= LY= RX= RY=] [ms]` (controle Xbox sintético), `SAVESTATE n`/`LOADSTATE n` (0 = START), `MISSIONEND <código>` (1 = conclui a missão pelo caminho de sucesso do jogo), `OSNAP <ppm>` (imagem final apresentada: a imagem de saída ou a janela; não exige readback), `DISPLAYCFG [output=Auto|LxA] [scale=N] [aa=on|off] [fullscreen=on|off] [drawdistance=N] [fpscounter=off|fps|full] [crosshair…=valor]` (chaves `crosshair*` como no `[Interface]` do `settings.ini`) (o mesmo APPLY de MODS > UI / DISPLAY; a reconfiguração só ocorre fora de missão; o draw distance vale do próximo início de missão), `FULLSCREEN on|off` e `BENCH START|STOP` (benchmark: CSV em `logs\benchmark-*.csv` e linha `[bench]` no stderr).
  - O `GSNAP` exige `PSPRECOMP_DX12_GE_READBACK=1`.
  - O `SNAP` do framebuffer guest exige `PSPRECOMP_GE_GPU_SKIP_{SOFTWARE,OWNED,DISPLAYED}_RASTER=0`.
- **Isolamento:**
  - `PSPRECOMP_TEST_INPUT_ONLY=1`: a janela ignora teclado, mouse e controle físicos e mostra o título "[AUTOMATED TEST - …]";
  - `PSPRECOMP_SAVEDATA_DIR=<dir>`: isola saves, config e save states (são derivados do diretório pai).
- **Atalhos:** `PSPRECOMP_TEST_MISSION=pNNN` carrega qualquer missão pela New Campaign. As 14 da campanha vão de p311 a p343; P331 é a missão 1. Mais rápido e determinístico: copiar um START (`savestates/slot0.sst`) para a sessão e mandar `LOADSTATE 0` depois do boot.
- **Outros ganchos de teste:** `PSPRECOMP_SIMULATE_DEVICE_LOST=<vblank>`, `PSPRECOMP_WIDESCREEN_DIAG`, `PSPRECOMP_TEXTURE_DUMP=1`, `PSPRECOMP_NO_SETUP_DIALOG` (sem jogo, falha em vez de pedir a ISO).
- **Diagnósticos:**
  - `PSPRECOMP_MODS_DIAG` (dano, lados, menu de comandos);
  - `PSPRECOMP_WEAPON_DIAG` e `PSPRECOMP_TRACE_EQUIP`;
  - `PSPRECOMP_PITCH_DIAG`;
  - `PSPRECOMP_POINTER_DIAG`;
  - `PSPRECOMP_IO_DIAG` e `PSPRECOMP_FILE_OBJECT_DIAG`;
  - `PSPRECOMP_AUDIO_WAV=<arquivo>` (grava o áudio; reabre a cada reinício do dispositivo);
  - `PSPRECOMP_FRAME_TIME_DIAG` e `PSPRECOMP_REALTIME_SPEED_DIAG`;
  - `PSPRECOMP_WATCH_WRITE=<addr>` (+`_SIZE`).
- **Registro:** cada validação em execução vira uma linha em `docs/10-testing.md` §7, com a evidência (snaps e logs em `captures/`).

## Estado e onde está cada coisa

- **v0.71.0 publicada** em `dists/v0.71.0` e no GitHub (release `v0.71`, asset `sft-0.71.zip`): draw distance e contador de desempenho; validação em `docs/release/v0.71.0-validation-report.md`.
- **v0.70.0 publicada** em `dists/v0.70.0` e no GitHub: repositório público `felipeAguiarCode/rea-socom-fireteam-bravo`, release `v0.70`, asset `sft-0.70.zip`. Ela substitui o pacote local v1.0.0, que nunca foi publicado e foi removido (`docs/11` §6.5). Gates em `docs/12-backlog-and-gates.md`; validação em `docs/release/v0.70.0-validation-report.md`.
- **Jogo:** cobertura AOT completa (0 palavras fora do corpus, 0 `unsupported`); 60 FPS nativos (um quadro por vblank, `docs/06` §5.1); as 14 missões concluídas em cadeia pelo caminho de sucesso do jogo (gancho `MISSIONEND`).
- **Recursos de PC:**
  - primeira execução com importação da ISO, `settings.ini` com schema, modo seguro e `--reset-settings` (`docs/11` §6);
  - controles padrão CoD com mouse direto, remapeamento e XInput (`docs/07`);
  - MODS > UI / DISPLAY: resolução de saída, tela cheia, escala interna 1–4x ao vivo, anti-aliasing, 8 estilos de retículo com cor, tamanho, opacidade, abertura dinâmica e contorno (`docs/05` §13.5, `docs/08` §B6.2);
  - widescreen Hor+, janela, VSync, DPI, perda de dispositivo e menu VIDEO / AUDIO (`docs/05` §13);
  - draw distance 1–8x (padrão 8x a pedido do usuário; gancho na cópia de início de missão 0x0880A254, `docs/05` §13.7) e contador de desempenho F9 / benchmark Shift+F9 (`docs/05` §13.6), na v0.71.0;
  - HUD com toggles e presets (`docs/08` §B2.1, §B6.1); texturas por conteúdo (`docs/08` §A12);
  - save states (`docs/04` §7.1); MODS de gameplay (`docs/09` §14); mods de usuário (`docs/09` §15).
- **Pendente** (detalhes em `docs/12-backlog-and-gates.md`): jogar os objetivos à mão, objetivo solo que depende do LONESTAR, controle Xbox físico, referência externa de fidelidade; multiplayer fora de escopo.
