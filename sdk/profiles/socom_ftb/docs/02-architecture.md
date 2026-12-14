# 🏗️ 02 — Arquitetura e matriz de capacidades

Status: proposto (planejamento) · Data: 2026-10-05 · Base: PSPRecomp `f6e7d41` · Variante: `ucus98615_v101` (UCUS-98615 v1.01)

Relacionados: [00-feasibility](00-feasibility.md) · [01-prd](01-prd.md) · [03-reverse-engineering](03-reverse-engineering.md) · [04-runtime-and-hle](04-runtime-and-hle.md) · [ADR-0001](adr/ADR-0001-limite-core-perfil.md) · [ADR-0002](adr/ADR-0002-backend-grafico.md) · [ADR-0012](adr/ADR-0012-modulos-prx-e-stubs.md)

---

## 1. Princípios

1. **Recompilação estática pura.** Todo código do jogo executado vem do corpus AOT gerado a partir do `BOOT.BIN` ou de substituições nativas registradas e testadas. Não há interpretador nem JIT de CPU. Código não coberto resulta em `stop()` com diagnóstico, que é o comportamento atual do core (`src/runtime.cpp:659-661`).
2. **Core genérico, perfil específico.** Endereços, hooks, HLE e comportamento do SOCOM ficam em `profiles/socom_ftb`. Mudanças no core só são feitas quando são genéricas, têm teste isolado e passam por verificação de regressão ([ADR-0001](adr/ADR-0001-limite-core-perfil.md)).
3. **Nenhuma edição manual do corpus gerado.** O VCS editou à mão as unidades `generated_unit_0076/0092/0098/0102`, e essas edições se perdem ao regenerar. No SOCOM, todo desvio de comportamento passa por:
   - configuração do gerador;
   - `Runtime::register_function` (substituição);
   - `Runtime::register_native_fast_path` (com validação A/B);
   - hooks de dispatch.
   
   Tudo isso é registrado no manifesto de patches da variante ([03](03-reverse-engineering.md)).
4. **Dados originais intactos.** A ISO é só lida; os derivados ficam em `GAME_WORK_ROOT`; os dados do jogador ficam em `%LOCALAPPDATA%` ([ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md)).
5. **Uma variante validada por vez.** O bootstrap recusa executáveis cujo SHA-256 não corresponda ao manifesto `ucus98615_v101`.

## 2. Camadas

```text
┌────────────────────────────── socom-ftb.exe (proposto) ──────────────────────────────┐
│  host/bootstrap   → resolve caminhos (ADR-0009), valida variante, carrega BOOT.BIN    │
│  host/settings    → config versionada em %LOCALAPPDATA% (ADR-0011)                    │
│  host/diagnostics → log, crash handler, histograma HLE, contadores de stubs           │
│  host/hle         → serviços PSP por NID (fork do VCS + novos) — 04                   │
│  host/graphics    → GE list processor, rasterização, backend D3D12, presenter — 05    │
│  host/timing      → relógio virtual, vblank, pacer, estratégia 60 FPS — 06            │
│  host/input       → camada de ações, KB/M, XInput → sceCtrl / hooks — 07              │
│  host/audio       → saída, SAS, Atrac3+, PMF/FFmpeg — 04                              │
│  host/hud, host/mods → HUD semântica, texturas, VFS de mods — 08, 09                  │
│  host/patches     → hooks registrados por variante (sem editar o corpus) — 03         │
├────────────────────────────── generated/ (AOT, local) ───────────────────────────────┤
│  recomp_unit_NNNN … + generated_registry.cpp (import wrappers nos stubs)              │
├────────────────────────────── psprecomp_core (MIT, upstream) ─────────────────────────┤
│  Elf32Image · decoder · program_analysis · GuestMemory · Runtime (dispatch/chain/HLE) │
└───────────────────────────────────────────────────────────────────────────────────────┘
```

Integração com o build (documentado no kit): `cmake … -DPSPRECOMP_PROFILE=socom_ftb` executa `add_subdirectory(profiles/socom_ftb)` (`CMakeLists.txt:125-131`). O nome do alvo e o executável `socom-ftb.exe` são **propostos**; ainda não existem.

## 3. Árvore revisada

Só o que a auditoria justifica. Os diretórios são criados quando o marco correspondente começar, nunca vazios.

```text
PSPRecomp/profiles/socom_ftb/
├── README.md                              # existe (esta etapa)
├── docs/                                  # existe (esta etapa): 00–12 + adr/
├── CMakeLists.txt                         # G2 — derivado do template VCS sem hot/AVX lists, P2DFX, CloudWorks
├── THIRD_PARTY.md                         # G2/G3 — FFmpeg (LGPL-2.1+), origem MIT do código copiado do kit
├── config/
│   ├── variants/ucus98615_v101.toml       # G1 — consumido pelo bootstrap (diferente do TOML do VCS, que é só doc)
│   ├── defaults/                          # G4 — vídeo, input, HUD
│   └── schemas/                           # G4/G6 — settings, bindings, HUD, mod manifest
├── host/
│   ├── bootstrap/ hle/ graphics/ timing/ input/ audio/
│   └── hud/ mods/ settings/ diagnostics/ patches/
├── tools/prepare_game.py                  # G1 — leitor ISO9660 (stdlib), ISO aberta 'rb', hash antes/depois
├── scripts/                               # G2 build/play · G7 publish_dist.ps1
├── tests/                                 # G1+ — públicos (sintéticos) e locais (com jogo, fora da CI)
├── generated/                             # local; ignorar ANTES de gerar (TASK-G0-02)
├── game/ucus98615_v101/                   # local; já ignorado
├── analysis/ captures/ progress/          # locais; já ignorados
└── (sem data/ até haver dado com distribuição autorizada)
```

## 4. Matriz de capacidades

Legenda de estado: documentado · inspecionado · testado · proposto · desconhecido · bloqueado por insumo. Nada foi testado nesta sessão.

| # | Capacidade | Evidência (arquivo:símbolo/linha) | Estado | Lacuna para SOCOM | Experimento | Critério de aprovação |
|---|---|---|---|---|---|---|
| 1 | Parse ELF32 | `src/elf32.cpp:100-158` `Elf32Image::parse` | **Testado (EXP-001)** | Nenhuma | EXP-001 ✅ | BOOT.BIN carrega sem exceção ✅ |
| 2 | PRX `0xFFA0` + relocações 2/4/5/6 | `src/elf32.cpp:206-296` `apply_relocations` | **Testado (EXP-001)** | Nenhuma: 128.086 aplicadas | EXP-001 ✅ | 0 não suportadas e 0 inválidas ✅ |
| 3 | `~PSP`/PBP | `src/elf32.cpp:101-106` (recusa com mensagem) | Inspecionado | Não necessário se BOOT.BIN ≡ EBOOT | SPIKE-RE-001 | Equivalência confirmada ou validação comportamental em G2 |
| 4 | Module info e imports | `src/elf32.cpp:325-369` `find_module_info`/`scan_imports` | **Testado (EXP-001)** | Depende do nome de seção (presente) | EXP-001 ✅ | 258 imports em 32 bibliotecas ✅ |
| 5 | Descoberta de funções | `src/program_analysis.cpp:15-27, 289-314` `collect_initial_seeds` | **Testado (EXP-001)** | 24.739 seeds, dos quais cerca de 6.800 falsos em `.rodata`/`.data`/`.lib.*` (o segmento RX inclui dados; CORE-06) | EXP-001 ✅, TASK-G1-09, SPIKE-RE-002 | Seeds só em seções executáveis; 0 PCs não registrados no boot e na missão 1 |
| 6 | CFG por função | `src/program_analysis.cpp:316-398` | **Testado (EXP-001)** | Nenhuma | EXP-001 ✅ | `truncated` = 0 ✅ |
| 7 | Decoder inteiro/FPU | `src/decoder.cpp:50-213` | **Testado (EXP-001)** | `break 7` (2 alcançáveis; trap de divisão por zero) | EXP-001 ✅ → TASK-G1-04 | `break` diagnosticado com código |
| 8 | Decoder VFPU | `src/decoder.cpp:214-404` | **Testado (EXP-001)** | `vsgn.s` (25), `vi2uc.q` (1) no `.text` | EXP-001 ✅ → TASK-G1-04 | Testes unitários das novas instruções |
| 9 | Prefixos VFPU | `include/psprecomp/allegrex_context.hpp:134-150, 1410-1414` | Inspecionado | Valor inicial `vfpu_ctrl` = 0 (≠ `0xE4`?) | TEST-RT (04) | Teste sintético de prefixo inicial |
| 10 | Codegen AOT | `tools/codegen_main.cpp:1435-1611` `generate_auto` | Inspecionado | Corpus de cerca de 1 M palavras: tempo e memória de build | EXP-002 | Compila em Release; tempo registrado |
| 11 | Delay slots / likely | `tools/codegen_main.cpp:1003-1039` | Inspecionado | Controle de fluxo em delay slot → `unsupported` | EXP-002 | 0 ocorrências alcançadas |
| 12 | Dispatch/chaining | `src/runtime.cpp:398-449, 512-1091` | Inspecionado | Capacidade de 512 unidades rápidas (`hpp:299`) × número de unidades do SOCOM | EXP-002 | Número de unidades ≤ capacidade, ou fallback medido |
| 13 | Memória guest | `include/psprecomp/guest_memory.hpp:25-53` | Inspecionado | Scratchpad `0x00010000` e MMIO não mapeados | G2 (diagnóstico) | Nenhum acesso fora do mapa no boot |
| 14 | HLE por NID | `src/runtime.cpp:488-490, 1149-1190` | Inspecionado | Core sem serviços. Dos 258 NIDs: 149 com HLE no VCS, 2 só com nome no core, 107 ausentes (Anexo A de [04](04-runtime-and-hle.md)) | G2 | 0 imports faltantes executados até o menu |
| 15 | Threads/sync/callbacks/timers | `profiles/vcs/host/vcs_profile.cpp` (ThreadMan 48 NIDs) | Inspecionado (VCS) | 6 NIDs ThreadMan ausentes; semântica a validar | G2/G3 | Testes do agendador (04) |
| 16 | Arquivos/UMD | `vcs_profile.cpp` (IoFileMgr 11, UmdUser 6); `src/runtime.cpp:498-510` `translate_path` | Inspecionado | 5 IoFileMgr e 2 UmdUser ausentes | G2 | Leitura de ZDB/BNK no boot |
| 17 | Módulos dinâmicos | `vcs_profile.cpp` ModuleMgr (carga falsa) | Inspecionado (VCS) | 4 NIDs ModuleMgr ausentes; 7 PRX Sony | SPIKE-RE-004 | Todos os `LoadModule` resolvidos por HLE |
| 18 | Savedata/sceUtility | `vcs_profile.cpp:2203-2290` | Inspecionado (VCS) | sysparam/netconf ausentes; destino na pasta do exe | G3 | Save/load após reinício |
| 19 | GE/gráficos | `ge_renderer.*`, `ge_gpu_backend_dx12.cpp`, `vcs_profile.cpp:3222-4852` | Inspecionado (VCS) | Bezier/spline/stencil sem suporte; 2 NIDs sceGe ausentes | SPIKE-GFX-001 | Menu e missão sem artefatos versus referência |
| 20 | Display/vblank | `vcs_profile.cpp:6895-7160` | Inspecionado (VCS) | 1 NID sceDisplay ausente | G2 | Cadência registrada |
| 21 | Áudio | `audio_output.*`, `vcs_profile.cpp:1452-2150, 7261-7809` | Inspecionado (VCS) | 3 sceAudio e 3 Atrac3plus ausentes; BNK/ZAR desconhecidos | SPIKE-AUD-001 | Áudio contínuo e sincronizado |
| 22 | Vídeo PMF | `vcs_media_decoder.*`, `vcs_profile.cpp:8180-8714` | Inspecionado (VCS) | 2 sceMpeg ausentes | G3 | 5 PMF reproduzidos com áudio sincronizado |
| 23 | Controles | `display_window.cpp:166-215, 280-290`; `vcs_profile.cpp:1414-1450, 6414-6495` | Inspecionado (VCS) | Mira e câmera exigem hooks do SOCOM | SPIKE-INP-001 | Coerência mira/retículo/disparo |
| 24 | Widescreen 3D | VCS: edições manuais em unidades geradas | VCS-específico | Projeção do SOCOM desconhecida | SPIKE-GFX-002 | Hor+ sem esticar |
| 25 | 60 FPS | VCS: patch por endereço (`vcs_profile.cpp:960-987`) | VCS-específico | Cadência original desconhecida | SPIKE-TIM-001 | Testes temporais (06) |
| 26 | Rede/USB | Nenhuma implementação | Desconhecido | 52 NIDs de rede e 4 de USB | G2 | Fluxo offline sem travar; stubs contados |
| 27 | Config/persistência | `vcs_config.cpp:702-797` (INI somente leitura) | Inspecionado (VCS) | Sem escrita, schema ou AppData | G4 | Migração e restauração testadas |
| 28 | Texturas/HUD/mods | — | Proposto | Tudo | G6 | Critérios de 08/09 |

## 5. Reuso do perfil VCS

A estratégia é um **fork com proveniência** ([ADR-0001](adr/ADR-0001-limite-core-perfil.md)):

- cada arquivo copiado recebe um cabeçalho com origem (`profiles/vcs/...` @ `f6e7d41`, linhas) e a lista do que foi removido;
- o perfil VCS **não é alterado**.

| Componente | Origem | Classe | Ação no SOCOM | Marco |
|---|---|---|---|---|
| Bootstrap e crash handler | `host/main.cpp:34-301`, `vcs_bootstrap_paths.*` | Parametrizável | Remover `validate_vcs_game_root`, P2DFX e HDR; adicionar validação SHA da variante; caminhos por ADR-0009/0011 | G2 |
| Preparação | `tools/prepare_game.ps1` | Parametrizável | Substituir por `prepare_game.py`, que lê a ISO diretamente | G1 |
| HLE de SO (threads, IO, UMD, RTC, interrupções, savedata) | `host/vcs_profile.cpp` | Genérico misturado com VCS | Extrair; remover hooks `0x08xxxxxx` do VCS (sprintf, path hash, codec loader, deflate, IO handoff) | G2 |
| GE list processor + async | `vcs_profile.cpp:991-1172, 3222-4852` | Genérico | Extrair | G2 |
| Rasterizador | `host/ge_renderer.*` | Genérico, com 2 hooks VCS | Remover `kVcsCameraPosition`, observação P2DFX e HUD-shrink | G2 |
| Backend D3D12 | `host/ge_gpu_backend*.{hpp,cpp}` | Genérico + extras VCS | Remover nuvens e `kVcsWorldFramebuffer` | G2 |
| Presenter/janela | `dx12_presenter.*`, `display_window.*` | Genérico/param. | Título e classe; teclas de shooter | G2/G4 |
| Captura de framebuffer | `framebuffer_capture.*` | Genérico | Reusar | G2 |
| Vblank/relógio/pacer | `vcs_profile.cpp:958-978, 4192-4244, 6895-7160` | Genérico | Reusar; unlock de FPS **não** (é VCS) | G2/G5 |
| Overlay de FPS | `vcs_fps_overlay.*` | Quase genérico | Reusar | G5 |
| Áudio, SAS, Atrac, Mpeg | `audio_output.*`, `audio_resampler.hpp`, `vcs_media_decoder.*`, `vcs_profile.cpp` | Genérico | Reusar; verificar streaming Atrac em memória | G3 |
| FFmpeg 7.1 | `third_party/ffmpeg` | LGPL-2.1+ | DLLs dinâmicas + aviso + oferta de fonte; avaliar ATRAC3 não-plus | G3 |
| sceCtrl/XInput/Raw Input | `display_window.cpp`, `vcs_profile.cpp:1414, 6414` | Genérico | Reusar sob a camada de ações | G4 |
| Config | `vcs_config.*` | Parametrizável | Novo schema versionado com escrita atômica; desacoplar de câmera/veículo | G4 |
| Log | `vcs_runtime_log.*` | Genérico | Renomear; destino `%LOCALAPPDATA%` | G2 |
| Mecanismo de fast path + validação A/B | `core: runtime.hpp:83-113`; `vcs_native_fast_paths.cpp:30-95` | Genérico | Reusar o padrão | G2+ |
| Otimizadores pós-geração | `tools/optimize_generated_*.py` | Genérico | Só depois de G3, com medição | G5 |
| Probes DX12 | `tools/dx12_*probe_main.cpp` | Genérico | Reusar em testes | G2 |
| Testes GE/resampler | `tests/vcs_profile_tests.cpp:65-681`, `audio_resampler_tests.cpp` | Genérico | Portar | G2 |
| Câmera/veículo, draw distance, colisão, P2DFX, CloudWorks, HDR, SMAA | vários | VCS | **Não copiar** (CloudWorks é CC BY-NC-SA) | — |

## 6. Problemas do core a reportar upstream (sem editar agora)

| ID | Problema | Evidência | Impacto no SOCOM | Ação |
|---|---|---|---|---|
| CORE-01 | Endereços do VCS em diagnósticos | `src/runtime.cpp:546-550, 737-925, 992-1025` | Só sob variáveis de ambiente VCS; não ativar | Issue upstream; não usar essas variáveis |
| CORE-02 | Hook pós-import fora do header | `src/runtime.cpp:112`; redeclarado em `vcs_profile.cpp:49` | O perfil precisa repetir a declaração | Issue upstream |
| CORE-03 | `vfpu_ctrl` inicia prefixos em 0 | `allegrex_context.hpp:20-31, 1410-1414` | Possível broadcast incorreto antes do primeiro reset | Teste sintético; corrigir no core se confirmado |
| CORE-04 | Module info só por nome de seção | `src/elf32.cpp:325-343` | Nenhum (seção presente) | Registrar |
| CORE-05 | Decoder sem `vsgn`/`vi2uc`/`break` | `src/decoder.cpp` | Necessário (confirmado no EXP-001) | TASK-G1-04 (core, com testes) |
| CORE-06 | Faixas "executáveis" vêm de PT_LOAD com flag X; em PRX, o segmento 0 inclui `.rodata`/`.data` | `src/program_analysis.cpp:15-27` | Cerca de 6.800 funções falsas e 33.269 `unsupported` espúrios; corpus mais que dobrado | TASK-G1-09: preferir seções `SHF_EXECINSTR` quando houver section headers (genérico, com teste) |

## 7. Fluxos principais

- **Boot (G2):**
  1. Resolver caminhos (ADR-0009).
  2. Carregar a config (ADR-0011).
  3. Validar o SHA do `BOOT.BIN` contra o manifesto.
  4. `Elf32Image::load_and_relocate(0x08804000)`.
  5. Registrar funções geradas e wrappers de import.
  6. Registrar HLE e patches da variante.
  7. Iniciar o backend gráfico e a janela.
  8. `Runtime::run(entry)`.
- **Leitura de dados:** caminho guest (`disc0:/PSP_GAME/USRDIR/...`) → `translate_path` (core) → **VFS do perfil**, com overlays de mods em ordem determinística ([09](09-modding.md)) → `GAME_WORK_ROOT`, somente leitura.
- **Escrita:** savedata, config, logs e cache vão só para `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\…`.
