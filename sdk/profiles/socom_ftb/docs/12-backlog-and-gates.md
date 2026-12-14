# 🚦 12 — Backlog, marcos e primeiro experimento

Status: **v1.0.0 fechada**, publicada como **v0.70.0** · Data: 2026-10-05, revisões 2026-10-07 e 2026-12-14 · Base: PSPRecomp `f6e7d41` · Variante: `ucus98615_v101` (UCUS-98615 v1.01)

> **2026-12-14:** o pacote local `v1.0.0` nunca foi publicado. Ele foi rebatizado como **v0.70.0**, a primeira versão pública e experimental, gerada do código atual e publicada no GitHub ([11 §6.5](11-packaging.md)); `dists/v1.0.0` foi removida a pedido do usuário. As referências a "v1.0.0" abaixo descrevem o estado dos gates naquela data.

Relacionados: [00-feasibility](00-feasibility.md) · [01-prd](01-prd.md) · [10-testing](10-testing.md) · [02-architecture](02-architecture.md)

Este documento define a ordem de execução. Ela segue as dependências; pesquisas podem rodar em paralelo, mas nenhuma dependência é escondida. Um gate só é aprovado quando todos os seus critérios têm **evidência executada**. Itens que dependem do jogo ficam **bloqueados**, não aprovados no papel.

## Convenções

- **IDs:**
  - `TASK-G<n>-NN` para tarefas;
  - `SPIKE-<área>-NNN` para pesquisas;
  - `TEST-<área>-NNN` para testes ([10](10-testing.md));
  - `REQ-<área>-NNN` para requisitos ([01](01-prd.md)).
- **Prioridade:**
  - P0 = fidelidade básica, execução nativa e campanha;
  - P1 = melhorias obrigatórias de PC;
  - P2 = extensões.
  
  Prioridade menor significa implementação posterior, não dispensa do requisito.
- **Confiança** na estimativa e no caminho técnico:
  - alta: caminho conhecido e evidência direta;
  - média: depende de algo inspecionado mas não testado;
  - baixa: depende de engenharia reversa ainda não feita.
- **Autorização:** tarefas marcadas com 🔐 alteram algo além da documentação (build, cópia de derivados, `.gitignore`, core). Exigem autorização explícita na sessão em que forem executadas.

## Estado dos marcos (2026-10-07, v1.0.0)

| Gate | Objetivo | Estado |
|---|---|---|
| GATE-G0 | Workspace, auditoria do kit e especificação dos insumos | **Aprovado** |
| GATE-G1 | Variante identificada, framework testado, análise reproduzível | **Aprovado**: manifesto `config/variants/ucus98615_v101.toml` consumido pelo build (G1-02), NIDs verificados (G1-07), decoder e seções (G1-04/09), corpus reproduzível |
| GATE-G2 | Boot e menu nativos com diagnóstico, sem fallback de CPU | **Aprovado**: 0 imports faltantes e 0 PCs não registrados em todas as execuções; testes GE portados (G2-09) |
| GATE-G3 | Primeira missão no comportamento original, com áudio e save/load | **Aprovado com ressalva**: fluxo de TASK-G3-06 executado (perfil, briefing, missão, combate, morte e reinício, conclusão pelo caminho de sucesso do jogo, save, reabrir, carregar). Ressalva: os objetivos não foram jogados à mão e não há referência externa (TASK-G3-05, insumo do usuário) |
| GATE-G4 | Controles modernos e widescreen | **Aprovado com ressalva**: teclado e mouse, remapeamento, widescreen Hor+ 21:9/32:9, janela, VSync, DPI, perda de dispositivo, config com schema. Ressalva: controle Xbox validado por injeção XInput, não com hardware |
| GATE-G5 | 60 FPS | **Aprovado**: o jogo faz um quadro novo por vblank (SPIKE-TIM-001, [06 §5.1](06-timing-and-60fps.md)); ADR-0003 aceito sem interpolação |
| GATE-G6 | Texturas, HUD e mods | **Aprovado**: dump e substituição de texturas, toggles e presets da HUD, loader de mods com overlay de VFS, testes públicos e de ponta a ponta |
| GATE-G7 | Campanha, empacotamento e distribuições | **Aprovado com ressalva**: cadeia das 14 missões até o fim da campanha, estabilidade prolongada, publicador com testes, licenças e `dists/v1.0.0`. Ressalva igual à do G3 (objetivos não jogados à mão) |

### Tarefas fechadas para a v1.0.0

| Tarefa | Estado | Onde |
|---|---|---|
| TASK-G0-02 | ✅ Regras de ignore do kit cobrem `generated/`, `game/`, `analysis/`, `captures/` | `PSPRecomp/.gitignore` |
| TASK-G1-02 | ✅ Manifesto de variante lido pelo CMake e compilado nas constantes de validação | `config/variants/ucus98615_v101.toml` |
| TASK-G1-05 | ✅ CORE-03 confirmado e corrigido no perfil (prefixos VFPU na identidade ao criar threads) | [04 §7.1](04-runtime-and-hle.md) |
| TASK-G1-07 | ✅ 258/258 NIDs com SHA-1 verificado, cobertura exata dos imports | `config/nids/socom_ftb_nids.csv`, `tools/export_nids.py` |
| TASK-G2-09 | ✅ 18 testes GE e o teste do resampler portados do VCS | `tests/socom_ge_tests.cpp`, `tests/audio_resampler_tests.cpp` |
| TASK-G3-06 | ✅ com ressalva (objetivos pelo gancho `MISSIONEND`) | [10 §7](10-testing.md) |
| TASK-G4-01/02 | ✅ Camada de ações, mouse direto, mira, XInput (injeção) | [07](07-input.md) |
| TASK-G4-03 | ✅ Janela, tela cheia sem bordas, VSync, DPI per-monitor v2, foco, perda de dispositivo | [05 §13.3](05-graphics-and-widescreen.md) |
| TASK-G4-04/05 | ✅ Hor+ por hook de projeção + alvo anamórfico + HUD/ponteiro com o mesmo fator; 16:10 com letterbox | [05 §13](05-graphics-and-widescreen.md), ADR-0002 |
| TASK-G4-06 | ✅ `settings.ini` com schema, backup, gravação atômica, recuperação, modo seguro, restauração | [11 §6.1](11-packaging.md) |
| TASK-G5-01…04 | ✅ Cadência medida; nenhuma estratégia necessária | [06 §5.1](06-timing-and-60fps.md), ADR-0003 |
| TASK-G6-01/02 | ✅ Texturas por conteúdo, dump, substituição em qualquer escala | [08 §A12](08-hud-and-textures.md) |
| TASK-G6-04 | ✅ Presets da HUD | [08 §B6.1](08-hud-and-textures.md) |
| TASK-G6-05 | ✅ Loader de mods declarativos | [09 §15](09-modding.md) |
| TASK-G7-01 | ✅ com ressalva: 14/14 missões carregadas, jogadas por ~20 s e concluídas em cadeia até o fim da campanha | [10 §7](10-testing.md) |
| TASK-G7-02 | ✅ 60 min de jogo roteirizado com recargas de save state e amostragem de memória | [10 §7](10-testing.md) |
| TASK-G7-03 | ✅ `scripts/publish_dist.ps1` + `scripts/test_publish_dist.ps1` (20/20) | [11 §6.4](11-packaging.md) |
| TASK-G7-04 | ✅ Revisão de licenças e proveniência | `THIRD_PARTY.md`, ADR-0008 |
| TASK-G7-05 | ✅ Dados de um build anterior usados pelo novo (config, save, save states) | [10 §7](10-testing.md) |

### Itens que ficam para depois da v1.0.0

| Item | Motivo |
|---|---|
| Jogar os objetivos de cada missão à mão | Exige um jogador; a automação conclui pelo caminho de sucesso do jogo |
| Controle Xbox físico (vibração, hot-plug real) | Exige hardware |
| Referência externa de fidelidade (TASK-G3-05) | Escolha do usuário (emulador ou PSP) |
| TASK-G0-05 (reportar CORE-01…06 upstream) | Ação externa, só com autorização |
| Hot reload de texturas, sub-retângulos de atlas, mods compactados | P2 |
| HUD STYLE Tactical e Minimalist (MODS > UI / DISPLAY) | Etapa própria (decisão de 2026-10-07): reposicionar módulos `HMOD` e arte nova exigem mapear a posição de cada módulo e as imagens de referência; o jogo não tem bússola (`HMOD Compass` é o minimapa) |
| Alpha-to-coverage com MSAA (vegetação) | Opcional, depois das medições de UI / DISPLAY; muda o alpha gravado e precisa filtrar HUD e blends |
| Ancorar elementos da HUD às bordas em ultrawide (REQ-GFX-006, REQ-HUD-009) | Na v1 a HUD fica inteira no quadro central 480:272; ancoragem por elemento exige mapear a posição de cada módulo `HMOD` |
| Prompts de botão conforme o dispositivo ativo (REQ-INP-013) | Os ícones são texturas do jogo (botões do PSP); trocá-los é trabalho de pack de texturas ou de hook por tela |
| Zona morta e curva do analógico configuráveis (REQ-INP-009, parcial) | Na v1 a zona morta é a recomendada pelo XInput (7849) e o limiar dos gatilhos é fixo |
| Multiplayer | Fora de escopo |

## Grafo de dependências

```text
G0 ──► G1 ──► G2 ──► G3 ──┬──► G4 ──┐
                    │     ├──► G5 ──┼──► G7
                    │     └──► G6 ──┘
                    └─ (pesquisas SPIKE-GFX-001/002, SPIKE-INP-001, SPIKE-TIM-001, SPIKE-HUD-* começam com o boot de G2)
```

---

## GATE-G0 — Workspace e auditoria

| ID | Prio | Depende de | Componentes | Experimento/implementação | Teste | Critério de conclusão | Confiança |
|---|---|---|---|---|---|---|---|
| TASK-G0-01 🔐 | P0 | — | `CMakeLists.txt`, `tests/test_main.cpp`, `out/framework` | Build do framework sem perfil, com `VsDevCmd` + Ninja | TEST-QA-001 | **Concluído em 2026-10-05:** `ctest` 1/1 aprovado, cerca de 31 s de build ([00 §1.3](00-feasibility.md#13-ambiente)) | Alta |
| TASK-G0-02 🔐 | P0 | — | `PSPRecomp/.gitignore` | Acrescentar `/profiles/socom_ftb/generated/`, sem alterar regras existentes | TEST-QA-004 | `git check-ignore` confirma; nenhum arquivo rastreado removido | Alta |
| TASK-G0-03 | P0 | — | `WORKSPACE_ROOT/CLAUDE.md` | Diretrizes do workspace | Revisão | **Concluído** (2026-10-05) | Alta |
| TASK-G0-04 | P0 | — | `profiles/socom_ftb/docs/` | Documentos 00–12 e ADRs | TEST-QA-005 | **Concluído** (2026-10-05) | Alta |
| TASK-G0-05 | P2 | — | Upstream | Reportar CORE-01..05 ([02 §6](02-architecture.md#6-problemas-do-core-a-reportar-upstream-sem-editar-agora)) | — | Issues registradas, se o usuário autorizar a ação externa | Alta |

**Critérios do GATE-G0:**
- três pastas confirmadas e ambiguidades registradas ✅;
- kit auditado ✅;
- insumos especificados ✅;
- framework compilado e testado ✅ (TASK-G0-01, 2026-10-05);
- regra de ignore para `generated/` ✅ (TASK-G0-02).

## GATE-G1 — Variante e análise reproduzível

| ID | Prio | Depende de | Componentes | Experimento/implementação | Teste | Critério de conclusão | Confiança |
|---|---|---|---|---|---|---|---|
| TASK-G1-01 🔐 | P0 | — | `profiles/socom_ftb/tools/prepare_game.py` | Leitor ISO9660 com stdlib: abre a ISO em `rb`, copia `PSP_GAME/` (exceto `SYSDIR/UPDATE`) para `GAME_WORK_ROOT` e confere o SHA do BOOT.BIN | TEST-WS-004, TEST-WS-005 | ISO com SHA idêntico antes e depois; BOOT.BIN `e0c59264…961b` | Alta |
| TASK-G1-02 | P0 | G1-01 | `config/variants/ucus98615_v101.toml` | Manifesto de variante ([03](03-reverse-engineering.md)) | TEST-RT (validação de variante) | Valores medidos; nenhum campo inventado | Alta |
| TASK-G1-03 🔐 | P0 | G0-01, G1-01 | `psp_analyze`, `profiles/socom_ftb/analysis/` | **EXP-001** (abaixo) | TEST-QA-006 | **Concluído em 2026-10-05:** métricas em [00 §2.6](00-feasibility.md#26-resultados-do-exp-001-executado-em-2026-10-05); CSVs idênticos nas duas execuções. O BOOT.BIN foi copiado com leitor inline (o `prepare_game.py` de TASK-G1-01 continua pendente) | Alta |
| TASK-G1-04 🔐 | P0 | G1-03 | `src/decoder.cpp`, `tools/codegen_main.cpp`, `tests/test_main.cpp` (core) | Suporte a `vsgn` (25 × `vsgn.s`), `vi2uc` (1 × `vi2uc.q`) e `break` (2 × `break 7`, parada diagnosticada com código), **confirmados pelo EXP-001** | Novos testes unitários no core | `psprecomp_tests` verde; 0 regressões; `unsupported` = 0 no `.text` | Alta |
| TASK-G1-05 🔐 | P1 | G0-01 | `allegrex_context.hpp` (core), teste | Teste do valor inicial de `vfpu_ctrl` (CORE-03); corrigir se necessário | Teste sintético | Decisão registrada | Média |
| TASK-G1-09 🔐 | P0 | G1-03 | `src/program_analysis.cpp:15-27` (core) + teste | Restringir faixas de código às seções `SHF_EXECINSTR` (`.text`, `.sceStub.text`) quando houver section headers; manter o comportamento atual sem eles (CORE-06) | Teste sintético: PRX com dados no segmento RX; repetir EXP-001 | Seeds e funções só em seções executáveis; `unsupported` no total = só o do `.text` | Média |
| TASK-G1-06 🔐 | P0 | G0-02, G1-03 (recomendado: G1-04, G1-09) | `psp_recomp --auto`, `profiles/socom_ftb/generated/` | **EXP-002**: gerar o corpus e compilar só o corpus (alvo temporário do perfil) | TEST-QA-007 | Compila em Release; tempo, memória e número de unidades registrados | Média |
| SPIKE-RE-001 | P0 | G1-01 | Ver [03](03-reverse-engineering.md) | BOOT.BIN ≡ EBOOT decriptado | — | Equivalência ou validação comportamental planejada em G2 | Média |
| SPIKE-RE-002 | P0 | G1-03 | Ver [03](03-reverse-engineering.md) | Jump tables e chamadas indiretas cobertas pelos seeds | — | Lista de alvos não cobertos = vazia ou plano | Média |
| SPIKE-RE-003 | P0 | G1-03 | Ver [03](03-reverse-engineering.md), [04](04-runtime-and-hle.md) | Nomes dos 258 NIDs, aceitos só com verificação NID = SHA-1(nome) | — | Tabela de 04 completa | Alta |
| TASK-G1-07 | P0 | SPIKE-RE-003 | `config/nids/socom_ftb_nids.csv` | Tabela de NIDs verificados do perfil (formato do `configs/nids.csv` do core) | TEST-RT-003 | 258 linhas; nomes só com SHA-1 verificado | Alta |
| TASK-G1-08 | P0 | G1-06 | `tools/` do perfil ou configuração do gerador | Decidir como o gerador intercepta hooks registrados ([ADR-0007](adr/ADR-0007-extensoes-aot-mods.md), [03](03-reverse-engineering.md)) sem editar o corpus | TEST-RT-006 | Decisão registrada no ADR-0007 | Média |

**Critérios do GATE-G1:**
- manifesto de variante validado;
- framework testado;
- análise reproduzível;
- corpus compila;
- `unsupported` = 0, ou cada ocorrência justificada e fora do caminho de boot.

## GATE-G2 — Boot e menu nativos

| ID | Prio | Depende de | Componentes | Experimento/implementação | Teste | Critério | Confiança |
|---|---|---|---|---|---|---|---|
| TASK-G2-01 | P0 | G1-06 | `profiles/socom_ftb/CMakeLists.txt` | Alvo executável (nome proposto `socom-ftb`) a partir do template do VCS, sem listas hot/AVX, P2DFX ou CloudWorks | TEST-QA-001 | Build Release | Alta |
| TASK-G2-02 | P0 | G2-01 | `host/bootstrap/` | Caminhos (ADR-0009), validação SHA da variante, log e crash handler | TEST-WS-001..003, TEST-RT (variante) | Recusa de variante errada; execução a partir de outro diretório corrente | Alta |
| TASK-G2-03 | P0 | G2-01 | `host/hle/` (fork de `vcs_profile.cpp`) | Fork de threads/IO/UMD/SysMem/Utils/Suspend/interrupções/RTC/Power com proveniência | TEST-RT-* ([04](04-runtime-and-hle.md)) | Sem endereços do VCS (TEST-QA-003) | Média |
| TASK-G2-04 | P0 | G2-03, SPIKE-RE-003 | `host/hle/` | Novos NIDs do caminho de boot: StdioForUser, Kernel_Library, ThreadMan, IoFileMgr, UtilsForUser, LoadExec, sceDmac, sceImpose, sceOpenPSID, sceAudioRouting, sceUmdUser, sceGe, sceDisplay | TEST-RT-* | 0 `Missing HLE import` até o menu | Média |
| TASK-G2-05 | P0 | G2-03 | `host/hle/` | ModuleMgr para os 7 PRX Sony ([ADR-0012](adr/ADR-0012-modulos-prx-e-stubs.md)) + SPIKE-RE-004 | TEST-RT-* | Todos os `LoadModule` observados resolvidos | Média |
| TASK-G2-06 | P0 | G2-03 | `host/hle/` | Rede e USB "sem adaptador", com stubs identificáveis e contados | TEST-RT-* | Fluxo offline sem travar; histograma limpo | Média |
| TASK-G2-07 | P0 | G2-01 | `host/graphics/` | Fork de GE + rasterizador + D3D12 + presenter + janela ([ADR-0002](adr/ADR-0002-backend-grafico.md)) + SPIKE-GFX-001 | TEST-GFX-* ([05](05-graphics-and-widescreen.md)) | Menu renderizado sem artefatos versus referência | Média |
| TASK-G2-08 | P0 | G2-02 | `host/diagnostics/` | Histograma HLE, contadores de stubs, dump de contexto em `stop()` | TEST-RT-* | Relatórios gerados sem dados proprietários | Alta |
| TASK-G2-09 | P1 | G2-07 | `tests/` | Portar os testes GE e de resampler do VCS e os probes DX12 | TEST-GFX-* | Verdes | Alta |

**Critérios do GATE-G2:**
- chega ao menu principal;
- 0 imports faltantes executados e 0 PCs não registrados;
- nenhum interpretador ou JIT;
- histograma HLE e lista de stubs registrados;
- execução reproduzível a partir de build limpo.

## GATE-G3 — Primeira missão no comportamento original

| ID | Prio | Depende de | Componentes | Experimento/implementação | Teste | Critério | Confiança |
|---|---|---|---|---|---|---|---|
| TASK-G3-01 | P0 | G2 | `host/audio/` | sceAudio + SasCore + Atrac3plus + saída de áudio + SPIKE-AUD-001 | TEST-AUD-* ([04](04-runtime-and-hle.md)) | Áudio contínuo, pitch e duração corretos | Média |
| TASK-G3-02 | P0 | G3-01 | `host/audio/`, FFmpeg | sceMpeg/PMF (5 vídeos) com sincronia AV | TEST-AUD-* | Vídeos com barras e sem deformação; AV sincronizado | Média |
| TASK-G3-03 | P0 | G2 | `host/hle/`, `host/settings/` | Savedata em `%LOCALAPPDATA%` com gravação atômica e backup ([ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md)) | TEST-RT-* , TEST-CFG-* | Save/load após reiniciar o app | Média |
| TASK-G3-04 | P0 | G2 | `host/hle/` | sceUtility: sysparam e diálogos necessários; netconf como indisponível | TEST-RT-* | Sem bloqueio no fluxo | Média |
| TASK-G3-05 | P0 | — | Documentação | Fixar a referência comportamental (emulador e versão, ou hardware), registrada e usada só como referência externa | — | Registro em 10 | Alta |
| TASK-G3-06 | P0 | G3-01..05 | Testes locais | Perfil → briefing → missão 1 → ordens → combate → morte/reinício → conclusão → salvar → fechar → carregar | TEST-QA-010 | Fluxo completo sem divergência relevante da referência | Baixa |

**Critérios do GATE-G3:** fluxo de TASK-G3-06 aprovado, com áudio, vídeos e saves.

## GATE-G4 — Controles modernos e widescreen

| ID | Prio | Depende de | Componentes | Experimento/implementação | Teste | Critério | Confiança |
|---|---|---|---|---|---|---|---|
| TASK-G4-01 | P1 | G2 | `host/input/` | Camada de ações; teclado/mouse e XInput no adaptador provisório (sceCtrl) | TEST-INP-* ([07](07-input.md)) | Menus e gameplay jogáveis por teclado e controle | Média |
| TASK-G4-02 | P1 | G3, SPIKE-INP-001 | `host/input/`, `host/patches/` | Hooks de câmera e mira ([ADR-0004](adr/ADR-0004-camera-mira.md)) | TEST-INP-* | Coerência mira/retículo/disparo | Baixa |
| TASK-G4-03 | P1 | G2-07 | `host/graphics/` | Janela redimensionável, borderless, resolução interna, VSync, DPI, Alt+Tab, perda de dispositivo | TEST-GFX-* | Sem falhas nas transições | Média |
| TASK-G4-04 | P1 | G3, SPIKE-GFX-002 | `host/graphics/`, `host/patches/` | Hor+ para 16:9 e 16:10 | TEST-GFX-* | Sem esticar; culling e marcadores corretos | Baixa |
| TASK-G4-05 | P1 | G4-04 | Idem | 21:9 e 32:9, com HUD ancorada | TEST-GFX-*, TEST-HUD-* | Critérios explícitos de 05 | Baixa |
| TASK-G4-06 | P1 | G2-02 | `host/settings/` | Config versionada, restauração e modo seguro ([11](11-packaging.md)) | TEST-CFG-* | Migração e restauração testadas | Alta |

## GATE-G5 — 60 FPS

| ID | Prio | Depende de | Componentes | Experimento/implementação | Teste | Critério | Confiança |
|---|---|---|---|---|---|---|---|
| TASK-G5-01 | P1 | G3 | `host/timing/`, `host/diagnostics/` | SPIKE-TIM-001: medir cadências | — | Relatório de cadência anexado ao ADR-0003 | Média |
| TASK-G5-02 | P1 | G5-01 | ADR-0003 | Decidir entre a estratégia A e a B | — | ADR "aceito" com evidência | Média |
| TASK-G5-03 | P1 | G5-02 | `host/timing/`, `host/patches/` | Implementar a estratégia escolhida, mantendo o modo original | TEST-TIM-* ([06](06-timing-and-60fps.md)) | Testes temporais dentro das tolerâncias | Baixa |
| TASK-G5-04 | P1 | G5-03 | Diagnóstico | Frametimes p95/p99, quadros novos, hardware de referência definido | TEST-TIM-* | Relatório no `validation-report` | Média |

## GATE-G6 — Texturas, HUD e mods

| ID | Prio | Depende de | Componentes | Experimento/implementação | Teste | Critério | Confiança |
|---|---|---|---|---|---|---|---|
| TASK-G6-01 | P1 | G2-07 | `host/graphics/` | Dump e identidade estável de texturas ([ADR-0006](adr/ADR-0006-pipeline-texturas.md)) | TEST-TEX-* ([08](08-hud-and-textures.md)) | IDs estáveis entre sessões | Média |
| TASK-G6-02 | P1 | G6-01 | `host/graphics/`, `host/mods/` | Substituição PNG/WIC, packs, cache, fallback, hot reload opcional | TEST-TEX-* | Pack inválido não derruba o jogo | Média |
| TASK-G6-03 | P1 | G3 | Engenharia reversa | Inventário da HUD (SPIKE-HUD-*) | — | Tabela de elementos com IDs | ✅ **Feito (2026-10-06):** módulos `HMOD` com Show/Hide medidos ([08 §B2.1](08-hud-and-textures.md)) |
| TASK-G6-04 | P1 | G6-03 | `host/socom_hud_options.inc` | Toggles por elemento ([ADR-0005](adr/ADR-0005-identificacao-hud.md)): minimapa, mira, barras de vida, nomes e objetivos, no menu de pausa e em Settings | TEST-HUD-001/002 | Cada toggle isolado e todos juntos corretos | ✅ **Toggles feitos e testados** (menu de pausa e Settings, `hud.ini`). Presets e os demais módulos continuam pendentes |
| TASK-G6-05 | P1 | G2-03 | `host/mods/` | Loader, manifesto, ordem, conflitos, modo seguro, VFS ([ADR-0007](adr/ADR-0007-extensoes-aot-mods.md)) | TEST-MOD-* ([09](09-modding.md)) | Conflitos diagnosticados; dados originais intactos | Média |

## GATE-G7 — Campanha, empacotamento e distribuições

| ID | Prio | Depende de | Componentes | Experimento/implementação | Teste | Critério | Confiança |
|---|---|---|---|---|---|---|---|
| TASK-G7-01 | P0 | G3–G6 | Testes locais | Regressão das 14 missões da campanha ([03 §6.6](03-reverse-engineering.md)) | TEST-QA-011 | Todas concluídas, com save/load | ⚠️ **Parcial (2026-10-06):** as 14 carregam e rodam com input, sem parada, via `PSPRECOMP_TEST_MISSION`. Falta concluir cada missão, o que exige jogar |
| TASK-G7-02 | P0 | G7-01 | Testes locais | Estabilidade prolongada (duração a fixar) | TEST-QA-012 | Sem crash nem vazamento acima do limite | Média |
| TASK-G7-03 | P1 | G2-01 | `scripts/publish_dist.ps1` | Staging, allowlist, denylist, manifesto, checksums e promoção ([11](11-packaging.md)) | TEST-PKG-001..010 | Todos verdes | Alta |
| TASK-G7-04 | P0 | G7-03 | `THIRD_PARTY.md`, `app/licenses/` | Revisão de licenças e proveniência ([ADR-0008](adr/ADR-0008-distribuicao-proveniencia.md)) | TEST-PKG-008 | Revisão registrada | Média |
| TASK-G7-05 | P1 | G7-03, G4-06 | Testes | Preservação de dados do jogador entre duas versões publicadas | TEST-CFG-005..008, TEST-PKG-004 | Verde | Alta |

## Catálogo de pesquisas (SPIKE)

As pesquisas rodam em paralelo às tarefas, mas **não aprovam gates sozinhas**: o resultado vira tarefa, ADR ou atualização de documento.

| ID | Pergunta | Doc | Prio | Começa em | Alimenta |
|---|---|---|---|---|---|
| SPIKE-RE-001 | BOOT.BIN ≡ EBOOT decriptado? | 03 | P0 | G1 | Variante (G1); validação comportamental (G2/G3) |
| SPIKE-RE-002 | Jump tables e chamadas indiretas estão cobertas pelos seeds? | 03 | P0 | G1 | TASK-G1-06, G2 |
| SPIKE-RE-003 | Nomes verificados dos 258 NIDs | 03/04 | P0 | G1 | TASK-G1-07, TASK-G2-04 |
| SPIKE-RE-004 | Que módulos são carregados em runtime (boot até a campanha)? | 03 | P0 | G2 | TASK-G2-05, G7 |
| SPIKE-RE-005 | O jogo escreve em regiões de código? | 03 | P0 | G2 | REQ-RT-004 |
| SPIKE-RE-006 | Contêineres ZDB, BNK e ZAR (o que contêm, como são lidos) | 03 | P1 | G3 | Áudio, HUD, mods (REQ-MOD-005) |
| SPIKE-RE-007 | Modelo de threads do jogo (prioridades, waits, callbacks) | 04 | P0 | G2 | TASK-G2-03, SPIKE-TIM-001 |
| SPIKE-RE-008 | Dependências de rede e USB no fluxo offline | 04 | P0 | G2 | TASK-G2-06 |
| SPIKE-RE-009 | Parâmetros de sistema e diálogos do sceUtility usados | 04 | P0 | G2 | TASK-G3-04 |
| SPIKE-AUD-001 | Formatos de áudio (AT3, BNK, ZAR, PMF) e caminhos de decodificação | 04 | P0 | G3 | TASK-G3-01/02 |
| SPIKE-AUD-002 | Decodificação por arquivo × por stream em memória (limitação do decoder do VCS) | 04 | P0 | G3 | TASK-G3-01 |
| SPIKE-GFX-001 | Comandos e estados GE usados (bezier/spline, stencil, RTs, CLUT/swizzle, 2D/3D) | 05 | P0 | G2 | TASK-G2-07 |
| SPIKE-GFX-002 | Projeção, viewport, câmera e culling de CPU (para Hor+) | 05 | P1 | G2 | TASK-G4-04 |
| SPIKE-GFX-003 | Inventário de PMF e cutscenes in-engine | 05 | P1 | G1 | REQ-GFX-007, REQ-AUD-004 |
| SPIKE-TIM-001 | Cadência original (simulação, render, apresentação, animação, câmera, áudio) | 06 | P1 | G2/G3 | ADR-0003, TASK-G5-01 |
| SPIKE-TIM-002 | Limitador de quadros e passo de simulação do guest | 06 | P1 | G1/G2 | ADR-0003 |
| SPIKE-TIM-003 | Estados visuais e ponto de snapshot para interpolação | 06 | P1 | G3 | ADR-0003 (opção A) |
| SPIKE-INP-001 | Inventário real de controles; estados de câmera, mira, retículo e disparo | 07 | P1 | G2 | ADR-0004, TASK-G4-02 |
| SPIKE-INP-002 | Cadência e modo de amostragem do sceCtrl | 07 | P0 | G2 | TASK-G4-01, SPIKE-TIM-001 |
| SPIKE-INP-003 | Uso real de sceImpose pelo jogo (1 NID importado) | 07 | P1 | G2 | TASK-G2-04 |
| SPIKE-TEX-001 | Estabilidade da chave de textura | 08 | P1 | G3 | TASK-G6-01 |
| SPIKE-TEX-002 | Custo do hash por draw | 08 | P1 | G3 | TASK-G6-01 |
| SPIKE-TEX-003 | Render-to-texture e CLUT animada | 08 | P1 | G3 | TASK-G6-02 |
| SPIKE-HUD-001 | Inventário dos elementos da HUD | 08 | P1 | G3 | TASK-G6-03 |
| SPIKE-HUD-002 | Funções de desenho de cada elemento | 08 | P1 | G3 | TASK-G6-04 |
| SPIKE-HUD-003 | Dependências de depth/stencil entre passes | 08 | P1 | G3 | TASK-G6-04 |
| SPIKE-MOD-001 | Leitura por caminho × por setor (`sce_lbn`) | 09 | P1 | G2 | REQ-MOD-005 |
| SPIKE-MOD-002 | Allowlist de arquivos substituíveis | 09 | P1 | G6 | TASK-G6-05 |
| SPIKE-MOD-003 | O que exige recarga × reinício × rebuild | 09 | P1 | G6 | REQ-MOD-006 |

## P2 — depois da primeira entrega

Itens fora do escopo da primeira entrega:
- plugins executáveis (ADR futura de API, ABI e segurança);
- outras plataformas;
- biblioteca comum upstream com o VCS;
- formatos de textura comprimidos;
- otimizações pós-geração (`optimize_generated_*.py`), só com medição.

Também fora da primeira entrega: multiplayer, servidores, cross-play, conteúdo novo, troca de engine e upscale por IA.

---

## Insumos ausentes e bloqueios

| Insumo | Estado | Bloqueia | Como obter |
|---|---|---|---|
| Autorização para compilar em `out/` | Resolvido: builds em `out/` desde 2026-10-05 (TASK-G0-01) | — | — |
| Autorização para copiar derivados da ISO para `GAME_WORK_ROOT` | Resolvido: `prepare_game.py` em uso desde 2026-10-05, ISO só lida (TASK-G1-01) | — | — |
| Autorização para editar o `.gitignore` do kit | Resolvido: regra aplicada (TASK-G0-02) | — | — |
| Autorização para alterar o core (decoder) | Resolvido: mudanças genéricas no core feitas em 2026-10-05/06 (TASK-G1-04), com testes do core; não commitadas, identificadas no `build-manifest.json` por `local_changes_id` | — | — |
| EBOOT decriptado pelo próprio usuário (opcional) | Ausente | SPIKE-RE-001 (sem ele, a validação é comportamental) | Ferramenta do usuário; o projeto não fornece decriptador |
| Hardware de referência de desempenho | Provisório (Core 7 150U + MX570 A) | Metas de G5 | Decisão do usuário |
| Referência comportamental (emulador e versão, ou hardware PSP) | Ausente | Comparações de fidelidade de G3+ | Decisão do usuário (TASK-G3-05) |
| Save real do PSP (opcional) | Ausente | Teste de compatibilidade de saves | Cópia do usuário |
| Lista oficial de missões da campanha | **Resolvida (2026-10-06):** a tabela de missões do `GLOBAL.ZDB` tem 14 missões de campanha, na ordem Chile p331–p334, Marrocos p311–p314, Sul da Ásia p321–p323 e Polônia p341–p343. Além delas, há 70 variantes de Instant Action e 60 modos online nos 13 mapas `MP_*` | Escopo de TASK-G7-01 | [03 §6.6](03-reverse-engineering.md) |

---

<a id="exp-001"></a>
## 🧪 EXP-001 — Framework + análise estática do BOOT.BIN (primeiro experimento recomendado)

**Por que primeiro.** Este experimento valida, com o menor custo, as três hipóteses que sustentam todo o plano:
1. o BOOT.BIN em claro é aceito pelo loader;
2. as relocações são cobertas;
3. o decoder cobre quase todo o código.

Ele não precisa de HLE, gráficos nem execução do jogo.

**Pré-requisitos (🔐):** autorização para compilar em `PSPRecomp/out/` e para copiar o BOOT.BIN para `GAME_WORK_ROOT`.

**Passos** (Windows, PowerShell ou cmd com o ambiente do VS):

1. Ativar o ambiente: `"C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64`.
2. Compilar e testar o framework:
   - `cmake -S PSPRecomp -B PSPRecomp/out/framework -G Ninja -DCMAKE_BUILD_TYPE=Release -DPSPRECOMP_PROFILE=""`
   - `cmake --build PSPRecomp/out/framework`
   - `ctest --test-dir PSPRecomp/out/framework --output-on-failure`
3. Registrar o SHA-256 da ISO (deve ser `1bd7374c…99c9`).
4. Copiar `PSP_GAME/SYSDIR/BOOT.BIN` da ISO, aberta só para leitura, para `PSPRecomp/profiles/socom_ftb/game/ucus98615_v101/PSP_GAME/SYSDIR/BOOT.BIN`, com `prepare_game.py` ou um leitor equivalente.
5. Conferir que o SHA-256 do BOOT.BIN é `e0c59264…961b` e que o SHA-256 da ISO não mudou.
6. Rodar a análise (com Ninja, o executável fica em `PSPRecomp/out/framework/psp_analyze.exe`):
   `psp_analyze "<GAME_WORK_ROOT>/PSP_GAME/SYSDIR/BOOT.BIN" "PSPRecomp/profiles/socom_ftb/analysis/run1/socom_report.json" 0x08804000`
7. Repetir o passo 6 e comparar os hashes das saídas (reprodutibilidade).

**Saídas esperadas** (formatos confirmados em `tools/analyzer_main.cpp`):
- `socom_report.json`;
- `socom_report_imports.csv` (`library,nid,name,stub_address`);
- `socom_report_function_seeds.csv`;
- `socom_report_functions_auto.csv` (`…,unsupported,truncated,seed_source`).

**Condição de sucesso:**
- `ctest` 100% aprovado;
- o analisador termina sem exceção;
- `_imports.csv` com **258 linhas em 32 bibliotecas**, iguais ao inventário de [00 §2.3](00-feasibility.md#23-estrutura-do-bootbin);
- soma de `unsupported` explicada pelas instruções `vsgn`, `vi2uc` e `break`, ou nova lacuna registrada como tarefa;
- `truncated` = 0 em todas as funções;
- saídas idênticas entre as duas execuções;
- ISO com hash inalterado;
- seeds, funções e unsupported registrados em [00](00-feasibility.md).

**Condição de falha e reação:**
- exceção no loader ou relocação não suportada → investigação no core antes de G1 (abrir TASK);
- divergência de imports → revisar `scan_imports` contra o inventário;
- `truncated` > 0 → avaliar o limite de instruções (`program_analysis.hpp:44`).

### Resultado (executado em 2026-10-05)

| Critério | Resultado |
|---|---|
| `ctest` 100% | ✅ 1/1 |
| Analisador sem exceção | ✅ exit 0, cerca de 2 s |
| 258 imports em 32 bibliotecas, iguais ao inventário | ✅ |
| `unsupported` explicado | ✅ No `.text`: 25 `vsgn.s`, 1 `vi2uc.q` e 2 `break 7` (28). Os outros 33.269 vêm de dados decodificados como código (CORE-06 → TASK-G1-09) |
| `truncated` = 0 | ✅ |
| Saídas idênticas entre execuções | ✅ CSVs byte a byte; o JSON só difere no caminho dos artefatos |
| ISO inalterada | ✅ SHA-256, tamanho e mtime |

Detalhes em [00 §2.6](00-feasibility.md#26-resultados-do-exp-001-executado-em-2026-10-05). **Nova tarefa:** TASK-G1-09.

**Seguinte:** EXP-002 (TASK-G1-06), depois de TASK-G0-02. Recomenda-se aplicar antes TASK-G1-04 e TASK-G1-09.

## Plano de pesquisas paralelas (com responsáveis separados)

Se forem usados subagentes na implementação, as responsabilidades ficam assim:
- auditoria e engenharia reversa: 03;
- runtime, HLE e áudio: 04;
- gráficos e timing: 05/06;
- input: 07;
- HUD e mods: 08/09;
- QA: 10.

Há **um integrador único**. Ninguém edita o corpus AOT em paralelo, e o corpus é regenerado só pelo gerador, numa única etapa serializada.
