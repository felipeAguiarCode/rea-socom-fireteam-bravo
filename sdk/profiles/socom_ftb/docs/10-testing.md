# ✅ 10 — Estratégia de testes e matriz de rastreabilidade

Status: proposto (planejamento) · Data: 2026-10-05 · Base: PSPRecomp `f6e7d41` · Variante: `ucus98615_v101` (UCUS-98615 v1.01)

Relacionados: [01-prd](01-prd.md) · [12-backlog-and-gates](12-backlog-and-gates.md) · [11-packaging](11-packaging.md) · [04](04-runtime-and-hle.md) · [05](05-graphics-and-widescreen.md) · [06](06-timing-and-60fps.md) · [07](07-input.md) · [08](08-hud-and-textures.md) · [09](09-modding.md)

> Constar no planejamento não significa estar executado: a §7 lista só o que foi executado. O `validation-report.md` de cada pacote lista só os testes efetivamente rodados, com data, commit, hardware e resultado.

---

## 1. Classes de teste

| Classe | Onde roda | Insumos | Pode ir para CI pública? |
|---|---|---|---|
| **Público** | `ctest`: `psprecomp_tests` do core e testes do perfil | Fixtures **sintéticas** (ELFs, listas GE, áudio e configs gerados nos testes) | Sim |
| **Local** | Máquina do desenvolvedor | `GAME_WORK_ROOT`, corpus gerado, saves | **Não.** Sem assets, saves, capturas ou dumps na CI |
| **Manual guiado** | Máquina local, roteiro escrito | Jogo + referência | Não; o resultado é registrado em texto e métricas |

Regras:
- Capturas de referência ficam em `profiles/socom_ftb/captures/` (já ignorado) e nunca saem da máquina.
- Os testes locais leem o caminho do jogo de uma configuração local, nunca de um caminho fixo no código.

## 2. Referência de fidelidade

- **Referência comportamental:** emulador (nome, versão, configuração e velocidade registrados) ou hardware PSP real. A escolha é do usuário (TASK-G3-05).
- O emulador é **só referência externa**: não é mecanismo de execução nem fonte de código ([ADR-0008](adr/ADR-0008-distribuicao-proveniencia.md)).
- Toda divergência é classificada como:
  - **jogo:** comportamento original, inclusive bugs;
  - **port:** defeito nosso;
  - **referência:** imprecisão do emulador.

  A classificação usa evidência cruzada: duas referências, ou documentação.
- **Tolerâncias** são fixadas **antes** de cada validação e justificadas por quantização, não determinismo ou condições da referência. Ver as tolerâncias temporais em [06](06-timing-and-60fps.md).
- **Hardware de referência para desempenho:** provisoriamente a máquina de desenvolvimento (Intel Core 7 150U, GeForce MX570 A, 31,7 GB). Nenhuma promessa de desempenho é feita antes da definição final (G5).

## 3. Cobertura de integração (local)

| Fluxo | Teste | Gate |
|---|---|---|
| Boot até o menu, sem imports faltantes nem PCs não registrados | TEST-QA-009, TEST-RT-* | G2 |
| Menus e criação de perfil | TEST-QA-010 | G3 |
| Briefing → missão 1 → ordens → combate → objetivos | TEST-QA-010 | G3 |
| Morte e reinício; conclusão | TEST-QA-010 | G3 |
| Áudio (efeitos, música, vozes) e vídeos PMF | TEST-AUD-* | G3 |
| Salvar → fechar o app → reabrir → carregar | TEST-QA-010, TEST-CFG-008 | G3 |
| Todas as missões da campanha | TEST-QA-011 | G7 |
| Estabilidade prolongada | TEST-QA-012 | G7 |

Um boot bem-sucedido **não** equivale a campanha compatível, e uma missão não equivale a todas.

## 4. Combinações representativas (priorizar maior risco)

Uma matriz completa é inviável. Cobrir pelo menos os pares (pairwise) abaixo, com prioridade para:
- 60 FPS × input de mouse;
- ultrawide × HUD;
- mods × saves.

| Dimensão | Valores |
|---|---|
| Proporção | 4:3 nativo · 16:9 · 16:10 · 21:9 · 32:9 |
| Resolução interna | Nativa PSP ×1 · ×2 · desktop |
| FPS | Original · 60 (estratégia de [ADR-0003](adr/ADR-0003-estrategia-60fps.md)) |
| Input | Teclado e mouse · XInput · troca a quente entre os dois |
| Mods | Nenhum · pack de texturas · preset de HUD · ambos · pack inválido |
| HUD | Original · minimalista · sem HUD de gameplay · cada toggle isolado · todos desligados |

Cada toggle da HUD é testado **isoladamente e todos em conjunto** (TEST-HUD-*).

## 5. Testes por área

### 5.1 Qualidade e processo (TEST-QA)

| ID | Teste | Classe | Gate | Requisito |
|---|---|---|---|---|
| TEST-QA-001 | Build do framework (e depois do perfil) + `ctest` 100% | Público | G0/G2 | REQ-QA-001 |
| TEST-QA-002 | Regenerar o corpus a partir das mesmas entradas e comparar byte a byte com `generated/` (detecta edição manual) | Local | G1+ | REQ-QA-002 |
| TEST-QA-003 | Varredura de `profiles/socom_ftb/`: cabeçalhos de proveniência nos arquivos copiados; nenhuma constante ou símbolo do VCS (`kVcs*`, `0x08E91200`, `vcs_` em código do SOCOM) | Público | G2 | REQ-QA-003, REQ-WS-005 |
| TEST-QA-004 | `git check-ignore` cobre `game/`, `generated/`, `analysis/`, `captures/`, `progress/` e `out/` | Público | G0 | REQ-QA-004 |
| TEST-QA-005 | Consistência dos docs: todo REQ tem TEST e GATE; links internos válidos | Público (script) | G0 | REQ-QA-005 |
| TEST-QA-006 | `psp_analyze` duas vezes, com saídas idênticas | Local | G1 | REQ-QA-006 |
| TEST-QA-007 | Corpus gerado compila em Release; tempo e memória registrados | Local | G1 | REQ-QA-006 |
| TEST-QA-008 | Sem fallback de CPU: PC não registrado gera `stop()` com diagnóstico (fixture sintética); nenhum interpretador ou JIT linkado | Público | G2 | REQ-QA-007 |
| TEST-QA-009 | Boot até o menu: 0 `Missing HLE import`, 0 PCs não registrados, histograma sem stubs "pesquisa" no caminho | Local | G2 | REQ-RT (04) |
| TEST-QA-010 | Fluxo de TASK-G3-06 completo, comparado com a referência | Local, manual guiado | G3 | REQ-QA-008 |
| TEST-QA-011 | Regressão de todas as missões da campanha | Local, manual guiado | G7 | REQ-QA-008 |
| TEST-QA-012 | Estabilidade prolongada (duração e limite de memória fixados antes) | Local | G7 | REQ-QA-009 |

### 5.2 Workspace e caminhos (TEST-WS), contrato §0.6

| ID | Teste | Classe | Gate | Requisito |
|---|---|---|---|---|
| TEST-WS-001 | Executar o app a partir de `dists/<versão>/app/` | Local | G7 | REQ-WS-002 |
| TEST-WS-002 | Executar por atalho e com outro diretório corrente (ex.: `C:\`) | Local | G2/G7 | REQ-WS-002 |
| TEST-WS-003 | Game root e `%LOCALAPPDATA%` em caminhos com espaços e acentos (ex.: `C:\Jogos Teste\Missão Ç\`) | Local | G2 | REQ-WS-003 |
| TEST-WS-004 | SHA-256 da ISO idêntico antes e depois de toda etapa que a consome | Local | G1+ | REQ-WS-001 |
| TEST-WS-005 | `iso/` sem escrita: listagem, tamanhos e mtimes inalterados após `prepare_game.py` | Local | G1 | REQ-WS-001 |
| TEST-WS-006 | `dists/` contém só pastas de versão; nenhum artefato de build, cache ou log | Público (script) | G7 | REQ-WS-004 |

### 5.3 Configuração e dados do jogador (TEST-CFG)

| ID | Teste | Classe | Gate | Requisito |
|---|---|---|---|---|
| TEST-CFG-001 | Config ausente → defaults; arquivo criado só quando o usuário salvar | Público | G4 | REQ-CFG-001 |
| TEST-CFG-002 | JSON corrompido → último backup ou defaults; original preservado como `.corrupt-*` | Público | G4 | REQ-CFG-002 |
| TEST-CFG-003 | Falha simulada no meio da gravação (processo encerrado) → arquivo anterior íntegro | Público | G4 | REQ-CFG-002 |
| TEST-CFG-004 | Migração `schema_version` N → N+1 com backup prévio | Público | G4 | REQ-CFG-001 |
| TEST-CFG-005 | Versão antiga diante de schema mais novo → somente leitura, sem escrita | Público | G7 | REQ-CFG-004 |
| TEST-CFG-006 | Restaurar padrões por seção e geral; modo seguro inicia sem mods e com HUD padrão | Público + local | G4 | REQ-CFG-003 |
| TEST-CFG-007 | Config, bindings, HUD e lista de mods preservados ao trocar de `vA` para `vB` | Local | G7 | REQ-CFG-001, REQ-PKG-006 |
| TEST-CFG-008 | Save criado em `vA` carregado em `vB`; backup antes de migração de save | Local | G7 | REQ-CFG-004 |

### 5.4 Empacotamento (TEST-PKG), contrato §0.6

| ID | Teste | Classe | Gate | Requisito |
|---|---|---|---|---|
| TEST-PKG-001 | Pacote contém **só** a allowlist | Público (script com pacote sintético) | G7 | REQ-PKG-003 |
| TEST-PKG-002 | Denylist por extensão e assinatura (`CD001`, `~PSP`, ELF MIPS, ZDB/PMF/BNK/ZAR, `generated/`) → falha intencional com fixture | Público | G7 | REQ-PKG-003 |
| TEST-PKG-003 | `build-manifest.json` sem caminhos absolutos nem nome de usuário; campos obrigatórios presentes | Público | G7 | REQ-PKG-004 |
| TEST-PKG-004 | Publicar `vB` não altera `vA` (checksums de `vA` antes e depois) | Público (staging sintético) | G7 | REQ-PKG-001 |
| TEST-PKG-005 | Republicar a mesma versão é **recusado**, com código ≠ 0 e `dists/` intacto | Público | G7 | REQ-PKG-001 |
| TEST-PKG-006 | Falha simulada em cada etapa (build, staging, validação, checksums, promoção) → sem pasta de versão incompleta, sem `.partial` residual, releases anteriores intactos | Público | G7 | REQ-PKG-002 |
| TEST-PKG-007 | `checksums.sha256` exclui a si mesmo e confere após a promoção | Público | G7 | REQ-PKG-002 |
| TEST-PKG-008 | Licenças presentes (MIT do kit, LGPL do FFmpeg + oferta de fonte); `THIRD_PARTY.md` revisado | Público + revisão | G7 | REQ-PKG-005 |
| TEST-PKG-009 | Duas publicações concorrentes → a segunda é recusada pelo lock | Público | G7 | REQ-PKG-002 |
| TEST-PKG-010 | Promoção entre volumes diferentes (forçada) usa `.partial` + verificação + `rename` | Público | G7 | REQ-PKG-002 |

### 5.5 Áreas detalhadas nos documentos de feature

| Área | IDs | Documento |
|---|---|---|
| Runtime/HLE e recompilação | TEST-RT-001…017 | [03-reverse-engineering](03-reverse-engineering.md), [04-runtime-and-hle](04-runtime-and-hle.md) |
| Áudio/vídeo | TEST-AUD-001…006 | [04-runtime-and-hle](04-runtime-and-hle.md) |
| Gráficos/widescreen | TEST-GFX-001…013 | [05-graphics-and-widescreen](05-graphics-and-widescreen.md) |
| Timing/60 FPS | TEST-TIM-001…014 | [06-timing-and-60fps](06-timing-and-60fps.md) |
| Input | TEST-INP-001…019 | [07-input](07-input.md) |
| Texturas | TEST-TEX-001…007 | [08-hud-and-textures](08-hud-and-textures.md) |
| HUD | TEST-HUD-001…008 | [08-hud-and-textures](08-hud-and-textures.md) |
| Mods | TEST-MOD-001…011 | [09-modding](09-modding.md) |

## 6. Critérios do contrato §0.6 → testes

| Critério do contrato | Testes |
|---|---|
| Workspace, kit, ISO e destino descobertos; ambiguidades registradas sem mudanças destrutivas | [00 §1](00-feasibility.md#1-mapa-de-caminhos-confirmado) (inspecionado nesta sessão), TEST-QA-004 |
| Kit reutilizado; ISO preservada com hashes comparáveis antes e depois | TEST-WS-004, TEST-WS-005, TEST-RT-002, TEST-RT-017, TEST-MOD-007 |
| Builds e staging fora de `dists/`; uma pasta por versão | TEST-WS-006, TEST-PKG-001 |
| Segunda versão sem modificar a primeira; republicação recusada | TEST-PKG-004, TEST-PKG-005 |
| Falha de build/publicação não altera releases nem deixa pacote incompleto | TEST-PKG-006, TEST-PKG-009, TEST-PKG-010 |
| Config, saves e mods preservados; incompatibilidade de schema tratada | TEST-CFG-005, TEST-CFG-007, TEST-CFG-008, TEST-INP-005, TEST-MOD-008 |
| Pacote verificado por allowlist, checksums e ausência de dados comerciais | TEST-PKG-001, TEST-PKG-002, TEST-PKG-007, TEST-TEX-007 |
| Caminhos com espaços; diretório corrente diferente | TEST-WS-002, TEST-WS-003 |
| Nada marcado como executado só por constar no plano | Regra do `validation-report.md` (§0 deste doc) |

## 7. Registro de execuções

Lista só testes **efetivamente executados**, com data, commit do kit e máquina. Máquina: Intel Core 7 150U, 31,7 GB, Windows 11 Pro 10.0.26300, MSVC 19.51.36248.

| Data | Teste | Escopo executado | Commit do kit | Resultado | Evidência |
|---|---|---|---|---|---|
| 2026-10-05 | TEST-QA-001 / TEST-RT-001 | Só o framework sem perfil (Ninja, Release) | `f6e7d41` (árvore limpa) | ✅ `ctest` 1/1 | Log local do build; [00 §1.3](00-feasibility.md#13-ambiente) |
| 2026-10-05 | TEST-WS-004 / TEST-RT-002 (parcial) | Cópia só do BOOT.BIN (leitor inline, não o `prepare_game.py`) | — | ✅ SHA da ISO, tamanho e mtime idênticos; BOOT.BIN `e0c59264…961b` | [00 §2.6](00-feasibility.md#26-resultados-do-exp-001-executado-em-2026-10-05) |
| 2026-10-05 | TEST-QA-006 | `psp_analyze` ×2 | `f6e7d41` | ✅ CSVs idênticos; JSON idêntico salvo o caminho dos artefatos | `profiles/socom_ftb/analysis/run1`, `run2` (locais) |
| 2026-10-05 | TEST-QA-001 (core) | `psprecomp_tests` com as correções do core (decoder, seções, codegen, `RegisterBank`) | `f6e7d41` + mudanças locais não commitadas | ✅ `ctest` 1/1 | Log local |
| 2026-10-05 | TEST-QA-009 / TEST-QA-010 (parcial) | Boot → título → perfil novo (teclado OSK) → save → reinício → load → campanha → vídeo PMF → briefing → missão 1 com movimento | idem | ✅ Sem import faltante nem PC não registrado; save gravado e relido após reiniciar | `SNAP`s em `captures/live/snaps` (locais) |
| 2026-10-05 | Desempenho em gameplay (missão 1, `/O2 /Ob0`, raster por software forçado para `SNAP`) | `PSPRECOMP_FRAME_TIME_DIAG` | idem | ❌ cerca de 12 vblanks/s: ~40 ms de raster por software + ~30 ms de CPU guest por quadro | `captures/live/stderr.txt` |
| 2026-10-05 | Idem, `/O2 /Ob1` (acessores de memória inline), caminho real DX12 sem raster por software | Idem, 600 vblanks andando | idem | ⚠️ 49,4 vblanks/s; mediana 15,8 ms; p95 31,6 ms; GPU/apresentação ~0,6 ms | Idem |

| 2026-10-05 | Desempenho, span `0x1000` + timer 1 ms + 125 ns/dispatch | Idem | idem | ✅ 60,0 vblanks/s; p95 18,7 ms; sem erros do SCREAM | Idem |
| 2026-10-05 | Áudio (WAV de 103 s: menus, vídeo e missão) | `PSPRECOMP_AUDIO_WAV` + `wavstats.py` | idem | ✅ 0 janelas silenciosas, 0 amostras saturadas, −22 a −40 dBFS | WAV local |
| 2026-10-05 | HUD no caminho DX12 (alfa em framebuffer 5650) | `GSNAP` com `PSPRECOMP_DX12_GE_READBACK=1` | idem | ✅ painéis translúcidos iguais à referência do raster por software | `captures/live/snaps` |
| 2026-10-06 | Mouse direto (hook de orientação) | `MOUSE 300 0` no canal de controle | idem | ✅ +33° instantâneo; ângulo persistente; sem regressão | Idem |
| 2026-10-06 | Sessão combinada: andar, girar com o mouse, atirar, *freelook*, pausa | Canal de controle | idem | ✅ contato e troca de tiros com inimigo; sem parada nem erro de áudio | Idem |
| 2026-10-06 | Cobertura AOT: seeds em lacunas após fim de função | `psprecomp_tests` + reexecução do *freelook* | idem | ✅ +203 funções; o *freelook* deixou de parar em `0x08A54718` | Idem |
| 2026-10-06 | TEST-HUD-001/002: menu de pausa → HUD, 5 toggles | `PRESS` + `GSNAP` na missão 1 | idem | ✅ Minimapa, mira, barras e objetivos somem; o minimapa volta ao religar; `hud.ini` gravado | `captures/live/snaps` |
| 2026-10-06 | TEST-HUD-001/002: Settings → painel `HUD ELEMENTS` | Detecção pelo subtítulo; △ abre; ✕ em 4 linhas; BACK; △ e ○ | idem | ✅ Dica só na tela de opções; 4 linhas viram ON no `hud.ini`; ○ fecha sem vazar (a tela segue em `OPTIONS LIST`); o segundo ○ volta ao menu e a dica some | `snaps/set5`, `panel1`, `panel2`, `back1` |
| 2026-10-06 | TEST-QA-011 (carga): as 14 missões de campanha | `PSPRECOMP_TEST_MISSION=pNNN` + roteiro de varredura (versão de sessão; hoje `scripts/mission_sweep.ps1`): boot → New Campaign → briefing → deploy; 30 s; andar, girar com o mouse e atirar; 10 s | idem | ✅ 14/14 (p311–p343): carga, render 3D, HUD e input; 0 paradas, 0 import faltante, 0 erro de áudio no log. Conclusão de cada missão **não** executada | `GSNAP` `<missão>_deploy/_play` (locais) |
| 2026-10-06 | Instant Action: uma variante por mapa, alternando `_HE/_SE/_SAC/_SAB/_SS` | Mesmo auxílio: p311_HE, p312_SE, p313_SAC, p314_SAB, p321_SS, p322_HE, p323_SE, p331_SAC, p331_HE, p332_SAB, p333_SS, p334_HE, p341_SE, p342_SAC, p342_SAB, p343_SS | idem | ✅ 16/16 carregam e rodam, sem parada. A 1ª execução de p312_SE falhou por tempo do roteiro (a introdução começou depois do START); reexecutada com `scripts/mission_sweep.ps1`, que espera o filme começar: PASS | Idem; `captures/sweep/results` |
| 2026-10-06 | Menu de pausa → HUD em outra missão (p312_SE) | Canal de controle | idem | ✅ Submenu, OFF/ON do minimapa e `hud.ini` funcionam fora da missão 1 | `snaps/p312se_play`, `p312se_menu` |
| 2026-10-06 | Modo online pelo auxílio (`pm32dem`) | Mesmo auxílio | idem | ⚠️ Sem parada, mas sem spawn do jogador nem mundo visível. Os modos online dependem da sessão de rede, que o HLE mantém "sem adaptador" (ADR-0012). Fora de escopo, não é falha de recompilação | Idem |
| 2026-10-06 | Infrastructure e Ad Hoc | Menu principal | idem | ✅ Diálogo nativo "WLAN switch turned off" com RETRY/BACK; volta ao menu sem parada | `snaps/net_*` |
| 2026-10-06 | Cobertura AOT final | `psp_analyze` + relatório de lacunas (`analysis/run4`) e regeneração do corpus comparada por hash | idem | ✅ 0 palavras de código fora do corpus; 0 `unsupported`; 20 `break 7`; corpus idêntico ao regenerado | [03 §6.5.1](03-reverse-engineering.md) |
| 2026-10-06 | Troca direta de arma (roda e 1–5) | Comandos `WHEEL`/`KEY` no canal de controle, missão 1 e p341 | idem | ✅ Roda ↓ M4 → SMG, tecla 3 → granada, roda ↑ → SMG, tecla 1 → M4, pelo equip nativo; com a pausa aberta a roda é ignorada | `snaps/k_*`, `r_p341` |
| 2026-10-06 | Mira vertical pelo mouse | `MOUSE 0 ±n` | idem | ✅ Câmera, personagem e arma olham para o chão (−0,98 rad) e para o céu; o *pitch* persiste entre quadros | `snaps/mp_down`, `mp_up2` |
| 2026-10-06 | Remapeamento (CONTROLS) | Pausa → CONTROLS; Enter em RELOAD/KEY 1 → `KEY T`; DEL; Settings → △ → PC OPTIONS → CONTROLS | idem | ✅ Reload = T, aplicado e salvo em `controls.ini`; DEL limpa; o painel abre igual em Settings. Botões do controle Xbox **não** testados (sem controle na máquina de teste) | `snaps/p_controls`, `p_bound`, `s_root`, `s_controls`, `r_clear` |
| 2026-10-06 | HUD de armas (WEAPON) | Pausa → HUD → WEAPON OFF | idem | ✅ A caixa de arma e munição some, e continua oculta após trocar de arma; `hud.ini` com `Weapon=0` | `snaps/p_hud2`, `p_noweapon*` |
| 2026-10-06 | Save states: menu de pausa | Pausa mostra RESUME / SAVE GAME / LOAD GAME / RESTART / ABORT / OPTIONS; SAVE GAME → SLOT 1; andar 4 s; LOAD GAME → SLOT 1 → ✕ ✕ | idem | ✅ Slot de 9,2 MB (34 MiB brutos) gravado em 136 ms numa thread à parte; a lista mostra VILLAGE RECON e data/hora; a carga volta à posição salva (CHARLIE 71 m / DELTA 119 m, contra 52 m / 103 m depois de andar) e retoma o jogo sozinha; depois disso o jogo segue a ~56 vblanks/s e o jogador anda | `snaps/s1_pause`…`s8_after` |
| 2026-10-06 | Save states entre processos | Slot gravado num processo, carregado em outro após reabrir o jogo | idem | ✅ Carrega e o jogo continua (dica de ajuda, movimento) | `snaps/x2_play` |
| 2026-10-06 | Áudio após carregar | `PSPRECOMP_AUDIO_WAV` (o WAV recomeça na reabertura do dispositivo) + `wavstats.py` | idem | ✅ 15,4 s depois da carga, 0 janelas silenciosas, 0 saturações | WAV local |
| 2026-10-06 | OPTIONS da pausa (mouse) | Passar o mouse e clicar em OPTIONS; clicar em LOOK (PAD); HUD ELEMENTS → ○ | idem | ✅ LOOK alterna NORMAL ↔ INVERTED pelo `Select` original; ○ no HUD ELEMENTS volta a OPTIONS | `snaps/s9_options`, `s10_invert` |
| 2026-10-06 | Morte real → MISSION FAILURE → opções | Ficar parado no início da missão 1 até os inimigos matarem o jogador | idem | ✅ Relatório do jogo aparece (título 0x08D8A72C = `MISSION FAILURE`, ator nulo); Enter abre MISSION FAILED; ○ volta ao relatório; clique abre de novo; passar o mouse + clique em LOAD LAST SAVE carrega o SLOT 1 e retoma | `snaps/d2`, `d3_panel`, `d6_loaded` |
| 2026-10-06 | MISSION FAILED → RESTART / MAIN MENU | ABORT (mouse) → relatório → ✕ → RESTART MISSION; de novo → setas + Enter → RETURN TO MAIN MENU | idem | ✅ RESTART carrega o START e recomeça na hora (pergunta das dicas de ajuda de novo); MAIN MENU leva ao menu principal (título `MAIN MENU`). Antes da correção, o △ do jogo levava ao briefing | `snaps/f2_restarted`, `g2_main`, `r2_after_restart` |
| 2026-10-06 | Controle Xbox nos novos menus | — | — | ⏳ Pendente: sem controle físico na máquina de teste. O A e o B usam o mesmo layout fixo de menu que Enter e Backspace | — |
| 2026-10-06 | Mira segurando o botão direito (ADS) | `KEY MOUSE2 2500` | idem | ✅ Segurando: 3ª pessoa → 1ª → scope x1.5; ao soltar volta à 3ª pessoa. Sem interferência no andar depois | `snaps/a_hold`, `a_release`, `i_ads`, `i_walk` |
| 2026-10-06 | Cursor do mouse nos menus | `POINT`/`CLICK` (entrada isolada com `PSPRECOMP_TEST_INPUT_ONLY`) | idem | ✅ Menu principal: o foco segue o mouse até SETTINGS e o clique entra. Pausa: passar destaca, clique seleciona; YES/NO segue o lado do mouse; painéis HUD e CONTROLS por clique; clique direito volta | `snaps/h_hover`, `e_yes`, `f_toggle`, `f_controls`, `i_hud2` |
| 2026-10-06 | Settings → CONTROLLER LAYOUT | Tabela sobre o desenho do PSP; clique numa célula, `KEY G`, clique direito | idem | ✅ Reload = G salvo; volta à coluna de abas sem sair do Settings; `controls.ini` v1 migrado (TARGET LOCK = Q / LB) | `snaps/cl_idle`, `cl_active`, `m_bound`, `m_back` |
| 2026-10-06 | INTERACT POPUPS | Pausa → HUD → clique | idem | ✅ `Interactions=0` gravado; missão segue normal. A interação em si (abrir porta) **não** foi exercitada em jogo; o Hide do módulo só altera visibilidade (desmontagem) | `snaps/i_hud2` |
| 2026-10-06 | Vídeo de introdução da campanha (Chile) | New Campaign sem pular; `SNAP` a cada 1,5 s + contagem de `sceMpegAvcDecode` | idem | ❌ antes: quadro fixo, 0–19 decodificações. ✅ depois da correção do `GetVcount`: 8/8 quadros diferentes, 84 → 527 decodificações | `snaps/mc_*` |
| 2026-10-06 | Menus pelo teclado | `KEY DOWN/ENTER/BACKSPACE` no menu principal | idem | ✅ Setas movem o foco, Enter entra em SETTINGS, Backspace volta. Controle 360 nos menus: layout fixo (A/B/D-pad/analógico/Start) **não** testado (sem controle na máquina) | `snaps/kb_*` |
| 2026-10-06 | MODS: menu e persistência | `KEY`/`POINT`/`CLICK` no menu principal | idem | ✅ AD HOC aparece como MODS (ajuda "GAMEPLAY MODIFIERS"); Enter abre; ← ×5 = 75%; → segurado = 190%; Enter alterna o Aim Assist; clique na barra = 149%; `gameplay_mods.ini` gravado e relido na sessão seguinte | `snaps/mods_menu2`, `mods_focus`, `m_edit` |
| 2026-10-06 | MODS: Health/Damage acima e abaixo de 100% | Config A (P 50/200, T 150/50, E 150/175) e B′ (P 150/75, T 50/175, E 50/50) + `PSPRECOMP_MODS_DIAG` na missão 1 | idem | ✅ Fator por acerto = Damage do atacante / Health da vítima: A → inimigo→jogador ×3,5, jogador→inimigo ×1,33, LONESTAR→inimigo ×0,33, inimigo→LONESTAR ×1,17; B′ → ×0,33, ×1,0, ×3,5. A perda de vida é proporcional (10,5 em vez de 31,5) | `captures/live/stderr.txt` |
| 2026-10-06 | MODS: Vanilla | Tudo em 100%, ON | idem | ✅ Todos os acertos ×1, nenhum SKIP, nenhuma ordem, nenhuma máscara | idem |
| 2026-10-06 | MODS: Aim Assist ON/OFF | Mesmo cenário de combate com R segurado | idem | ✅ ON: o lock gira o jogador até o inimigo. OFF: a mira fica parada com dois inimigos à frente, sem lock. ⏳ Analógico direito: sem controle na máquina | `snaps/bprime-lock`, `bprime_off-lock` |
| 2026-10-06 | MODS: Second Operator OFF | Missão 1: início, andar, combate, ordem FOLLOW, morte sozinho, relatório → RESTART | idem | ✅ HOLD POSITION nativo emitido; HUD só com SANDMAN; tiros de LONESTAR e contra ele = SKIP; morte → relatório → START → ordem reemitida. ⏳ Objetivo que exige LONESTAR (gerador P331) e conclusão da missão: pendentes de validação manual | `snaps/solo_hud`, `solo_restart`, `s_walk` |
| 2026-10-06 | Second Operator OFF: invisibilidade | Mesmo roteiro com ON e OFF, olhando para o lado de LONESTAR; depois FOLLOW e andar | idem | ✅ ON: LONESTAR no quadro e no minimapa. OFF: some dos dois (bit 0 de nó+0x98 desligado). FOLLOW aceito; a missão segue ("Infiltrate village") | `snaps/ghost_on-look`, `ghost_off-look`, `ghost_follow` |
| 2026-10-06 | DIGITAL CAMERA (tecla 0) | P334 (loadout com DIGI CAM) e P331 (sem); `KEY 0`, `MOUSE`, `KEY 1` | idem | ✅ P334: tecla 0 abre o visor com FREELOOK, igual à escolha nativa no WEAPON SELECT; o mouse move o visor; tecla 1 volta ao M4A1. P331: aviso "NO DIGITAL CAMERA IN THIS LOADOUT". A linha DIGITAL CAMERA aparece na tabela CONTROLS (pausa e Settings) | `snaps/cam_key0`, `camm1`, `cam_key1`, `cam_toast`, `cam_controls2` |
| 2026-10-06 | Conteúdo do front end | Tutorials (6 categorias, todas as páginas); Extras (Weapons, Characters, Movies); diálogos de bloqueio (Instant Action, filmes); Campaign → New Campaign → save | idem | ✅ Sem parada nem import faltante. Instant Action, filmes de região e créditos exigem progresso de campanha | `snaps/tut*`, `ext*`, `camp1`, `nc*` |

| 2026-10-07 | TEST-QA-001 (perfil) | Build completo com runtime estático (`/MT`), 1.007 unidades + host; `socom_profile_tests`, `socom_ge_tests` (18 casos portados do VCS, TASK-G2-09), `socom_audio_resampler_tests` | `f6e7d41` + mudanças locais | ✅ 84/84 verificações; GE 18/18; resampler PASS | Log local do build |
| 2026-10-07 | TEST-CFG-001…006 | Fixtures sintéticas: padrões sem arquivo, gravação que preserva comentários com `.bak`, arquivo corrompido (NUL) → `.corrupt-*` + backup, falha de escrita sem dano, schema mais novo só leitura, modo seguro, camadas exe < preset de mod < jogador, padrões gerados relidos | idem | ✅ todos | `socom_profile_tests` |
| 2026-10-07 | TEST-MOD-001…006/009/010 | Plano determinístico e ordem; dependências, versões, incompatibilidades e ciclos; manifestos inválidos, API futura, outra variante, permissão `code`, DLL, falta de permissão; modo seguro; allowlist e overlay (sem diferenciar maiúsculas; original intacto); liga/desliga, ordem e rollback; junction dentro do mod | idem | ✅ todos (link testado como junction, sem privilégio de symlink) | `socom_profile_tests` |
| 2026-10-07 | TEST-TEX-001/004 | ID por conteúdo, nome, PNG ida e volta sem perda (WIC), cadeia de mips, PNG inválido | idem | ✅ | `socom_profile_tests` |
| 2026-10-07 | TEST-PKG-001…010, TEST-WS-002/006 | `scripts/test_publish_dist.ps1` com `dists/` temporário: allowlist exata (18 arquivos), manifesto sem caminhos, checksums, `--version` de outro diretório, republicação recusada (3), vB sem alterar vA, lock (4), falha simulada em cada etapa sem resíduo, denylist por nome e assinatura (6), promoção por cópia + `.partial` | idem | ✅ 20/20 | Saída do script |
| 2026-10-07 | Executável GUI e logs | Boot com saída redirecionada, log em `logs\socom-ftb.log` com versão/commit/variante/camadas, título renderizado | idem | ✅ | `captures/v1boot` |
| 2026-10-06 | SPIKE-TIM-001 | Histogramas HLE em vblank 6200 e 6800 (missão 1), `[frame-time]` em 604 vblanks, contador do overlay | idem | ✅ 1 quadro por vblank: +600 SetFrameBuf, +603 leituras de pad, +604 listas GE; `guest_us` 16.683; FPS 59,9 ([06 §5.1](06-timing-and-60fps.md)) | `captures/v1tim`, `v1hist*`, `v1fps` |
| 2026-10-07 | Widescreen 21:9 (TEST-GFX-009/013 parcial) | `AspectRatio=21:9`, janela 1904×816: menu principal, briefing, missão 1 com HUD, diálogos, pausa → OPTIONS pelo clique do mouse, VIDEO / AUDIO | idem | ✅ Hor+ fator 1,3222 (alvo 1904×816); cena mais larga sem esticar; minimapa redondo; HUD e painéis no quadro central; marcadores sobre os alvos; clique do ponteiro acerta a linha | `captures/v1ws`, `v1wshud` |
| 2026-10-07 | VIDEO / AUDIO | VSync ligado pelo painel | idem | ✅ `VSync=true` gravado na seção `[Display]` do `settings.ini`, "SAVED" | `v1wshud/snaps/video_vsync_on` |
| 2026-10-07 | TEST-TEX-002 | `Dump=true` na missão 1 | idem | ✅ 95 texturas em `textures\dump` (cores corretas) | `captures/v1tex` |
| 2026-10-07 | TEST-MOD-011, TEST-TEX-003/005 | Mod com 95 PNGs 2× (xadrez), `hud.ini` (Minimap=0), `settings.ini` (ShowFPS) e um PNG com proporção errada | idem | ✅ texturas substituídas no mundo e na HUD; minimapa oculto; FPS 59,9 na tela; PNG inválido recusado no log, sem crash | `captures/v1mod` |
| 2026-10-07 | TEST-CFG-006 / TEST-MOD-005 (local) | Mesmo mod com `--safe-mode` | idem | ✅ `safe_mode=yes`, `mods\` não lido, texturas e HUD originais | `captures/v1modsafe` |
| 2026-10-07 | TEST-MOD-006/007 (local) | Mod `data\` troca `C0919_750_64.pmf` (intro do Chile) por `Credits.pmf`; New Campaign | idem | ✅ o decodificador abriu o arquivo do mod; o vídeo de créditos tocou; hash do original inalterado | `captures/v1movie` |
| 2026-10-07 | XInput por injeção (TEST-INP parcial) | `XPAD`: analógicos, RT, A, START, D-pad, A/B nos menus | idem | ✅ anda, gira, RT dispara (30→15), A dispara, pausa e painéis navegados, preset NO HUD gravado. Controle físico **não** testado | `captures/v1xpad`, `v1fire` |
| 2026-10-07 | Conclusão de missão (TASK-G3-06 parcial) | START da missão 1 → `MISSIONEND 1` (caminho de sucesso do jogo, objetivos não jogados) | idem | ✅ MISSION SUCCESS com notas → CONTINUE → save do perfil alterado → briefing da missão 2 | `captures/v1end` |
| 2026-10-07 | TEST-QA-011 (cadeia da campanha) | Da missão 1 até o fim: em cada missão, `MISSIONEND 1`, debriefing, save, briefing e deploy da missão que o jogo escolhe | idem | ✅ 14/14: p331→p332→p333→p334→p311→p312→p313→p314→p321→p322→p323→p341→p342→p343, cada uma jogável (START gravado); após a p343 o vídeo final e o menu de campanha; 0 paradas, 0 imports faltantes | `captures/v1campaign/campaign.txt` |
| 2026-10-07 | TEST-CFG-007/008 | Dados de jogador do build de 2026-10-06 (`captures/live`): config, save do jogo, slots 2 e START | idem | ✅ slots antigos carregam (`loaded SLOT 2`, `loaded START`); configurações antigas aplicadas; nenhum arquivo antigo alterado | `captures/v1olddata` |
| 2026-10-07 | TEST-GFX-007 | `PSPRECOMP_SIMULATE_DEVICE_LOST=600` | idem | ✅ parada limpa no vblank seguinte com a mensagem ao jogador, log e encerramento ordenado (13 s) | `captures/v1devlost` |
| 2026-10-07 | Ensaio de publicação (TASK-G7-03) | `publish_dist.ps1 -Version 1.0.0 -GameRoot …` com build real (`/MT`, `SOCOM_PORT_VERSION=1.0.0`) e `-DistRoot out/publish-rehearsal/dists` | idem | ✅ allowlist, denylist e manifesto validados; fumaça do staging com outro diretório corrente (`--version`, `--write-default-settings`, boot até o título com dados isolados); checksums conferidos após a promoção | `out/publish-rehearsal/dists/v1.0.0` |
| 2026-10-07 | Primeira execução com ISO (TEST-PKG fumaça) | `smoke_test_package.ps1 -IsoPath <ISO>` sobre o exe do pacote do ensaio, dados de jogador isolados | idem | ✅ 500 arquivos (509.376.910 bytes) importados em 4,392 s; dump reconhecido pelo SHA-256; BOOT.BIN conferido; SHA-256 da ISO igual antes e depois; jogo iniciado da cópia importada | saída do script (pasta temporária) |
| 2026-10-07 | TEST-QA-012 (TASK-G7-02) | `stability_test.ps1 -Minutes 60 -StateFixture p331-start.sst`: missão 1, ciclos de andar, girar, atirar (`KEY MOUSE1`), postura e roda de armas; `LOADSTATE 0` a cada 5 ciclos; limite de crescimento fixado antes em 200 MB | idem | ✅ PASS: 60,1 min, 234 ciclos, 47 cargas, vivo no fim, 0 linhas de erro; privada 513,4 MB após 5 min → 514,6 MB no fim (+1,2 MB), mínimo 512,4 e máximo 514,6; handles 547–586; threads 28–32. Exe com o código da v1.0.0 e versão `0.0.0-dev` | `captures/stability` (`stability.csv`, `stability_summary.txt`, logs) |
| 2026-10-07 | Manifesto do pacote (TEST-PKG-003) | Publicação de conferência com `-AppSource` em pasta temporária, depois do ajuste do manifesto | idem | ✅ JSON válido, sem BOM; MSVC 19.51.36248.0, Windows SDK 10.0.26100.0, CMake 4.3.1, Ninja 1.13.2; `player_data` com barras simples; `features_present`, `gates_passed` e `limitations` presentes; `test_publish_dist.ps1` 20/20 depois da mudança | pasta temporária (apagada) |
| 2026-10-07 | Publicação da v1.0.0 (TASK-G7-03) | `publish_dist.ps1 -Version 1.0.0 -GameRoot <GAME_WORK_ROOT>`: build `/MT` com `SOCOM_PORT_VERSION=1.0.0`, staging, validação, fumaça do jogo a partir do staging, checksums, promoção por rename | idem | ✅ código de saída 0; `smoke: PASS alive=True frame=True runtime_log=True`; 18 arquivos; 17/17 SHA-256 de `checksums.sha256` conferidos depois da promoção, nenhum arquivo fora da lista; `--version` do pacote = 1.0.0; manifesto sem BOM e sem caminhos pessoais. Errata achada depois (README cita itens marcados com `*`; a interface mostra "APPLIES AFTER A RESTART"): corrigida na fonte para a próxima versão, sem tocar no pacote publicado | `dists/v1.0.0` |
| 2026-10-07 | MODS no menu principal (relato do usuário: "tenta fazer verificação de WLAN") | Sessão do usuário com o exe da v1.0.0 e a pasta importada da ISO; reprodução com `PSPRECOMP_FORCE_SETTINGS_OVERLAY=1` (máscara do ✕ desligada) e `PSPRECOMP_HLE_TRACE_FILTER=Wlan` | `f6e7d41` + mudanças locais, build `0.0.0-dev` | ✅ reproduzido: ✕ no MODS → `sceWlanGetSwitchState` (ra 0x08961530) → popup "Your WLAN switch has been turned off ... RETRY / BACK". Pelo canal de testes (✕, Enter, clique) a máscara abriu o painel em todas as tentativas, também com a pasta importada; o caminho exato da sessão relatada não foi reproduzido | `captures/adhocflow`, `modsmenu`, `modsimport` |
| 2026-10-07 | INSTALLED MODS a partir do menu principal | ✕ no MODS, 8 × ↓, ✕ (build da v1.0.0) | idem | ❌ o painel filho fechava no quadro seguinte e voltava ao menu (defeito) | `captures/modlist_before` |
| 2026-10-07 | Correção do MODS, com a máscara desligada | `PSPRECOMP_FORCE_SETTINGS_OVERLAY=1`, `PSPRECOMP_MODS_DIAG=1`: ✕ no MODS, ○, ↓, ↑, ✕ de novo, INSTALLED MODS, ○ | idem | ✅ `PSPGetWLANState` interceptado com o foco em "MODS" → painel MODS; nenhuma chamada a `sceWlanGetSwitchState`; popup não aberto e respondido BACK pela variável de resultado; ao fechar o painel o menu está limpo e responde; segundo ✕ repete; INSTALLED MODS fica aberto e ○ volta ao MODS | `captures/popD` |
| 2026-10-07 | Correção do MODS, configuração normal | Pasta do jogo importada da ISO, sem forçar nada: ✕, INSTALLED MODS, ○ ○, clique do mouse no MODS, ✕ no INFRASTRUCTURE e BACK, Enter no MODS | idem | ✅ ✕, clique e Enter abrem o painel (o jogo nem consulta o WLAN); INSTALLED MODS abre; INFRASTRUCTURE mantém o popup de WLAN do jogo, que fecha com BACK. Testes do perfil 84/84, GE e resampler aprovados | `captures/modsfinal` |
| 2026-10-07 | UI / DISPLAY: configuração (TEST-CFG-009/010) | `OutputResolution`, `AntiAliasing`, `[Interface]`, escala 1–4, `calculate_output_image_layout` | `f6e7d41` + mudanças locais, build `0.0.0-dev` | ✅ `socom_profile_tests` 104/104; `socom_ge_tests` e resampler aprovados | `tests/socom_profile_tests.cpp` |
| 2026-10-07 | MODS reorganizado e UI / DISPLAY | Menu principal → MODS (✕): GAMEPLAY, UI / DISPLAY, INSTALLED MODS, RESET ALL MODS; VIDEO / AUDIO pelo △ do Settings | idem | ✅ MODS raiz, GAMEPLAY com RESET GAMEPLAY, UI / DISPLAY com valores pendentes marcados `<`; VIDEO / AUDIO sem RENDER SCALE e MSAA | `captures/uidisp`, `tri2` |
| 2026-10-07 | APPLY ao vivo (escala e AA) | No menu: 3x → 2x + AA ON → APPLY; depois `DISPLAYCFG` 62 vezes alternando escala 1–4 e AA | idem | ✅ `dx12 reconfigured 1440x816 msaa=1 -> 960x544 msaa=4 targets=2 carried=2`, menu redesenhado sem perder o fundo; RTV 2 e DSV 2 constantes; memória privada 536 → 535 MB depois de assentar | `captures/uidisp` |
| 2026-10-07 | RESOLUTION e `OSNAP` | Auto → 1280×720 (janela) → `FULLSCREEN on` → off → Auto | idem | ✅ janela 1280×720; tela cheia com imagem intermediária 1280×720; volta a 1280×720; Auto volta ao modo de janela. Defeito achado e corrigido: o `Map` da OSNAP falhava quando a largura não era múltipla de 64 px (último pitch) | `captures/outres` |
| 2026-10-07 | Matriz de escala e AA | Saída 1280×720, missão 1 (START), 10 s de jogo: 1x, 2x, 3x, 4x, 1x+AA, 4x+AA; testes A (Auto, 1x, AA off), B (1920×1080, 2x, AA on), C (2560×1440, 4x, AA on, Dot), D (1280×720, 1x, AA off, Dot); 3x, 4x, 4x+AA e C repetidos sem readback | idem | ✅ velocidade do guest 100% em todos; sem readback, 60 vblanks/s e quadro mediano 16,4–16,5 ms também em 4x, 4x+AA e C; com o readback de diagnóstico, 4x cai a 51–53 vblanks/s; caixas da HUD iguais a menos de 2 px em todas as escalas; nitidez crescente de 1x a 4x+AA | `captures/dm_*` |
| 2026-10-07 | CROSSHAIR DOT | `Crosshair=Dot`, missão 1: jogo, pausa, volta | idem | ✅ retículo nativo escondido e ponto laranja no centro medido (240,136); some na pausa e volta ao jogo | `captures/dot`, `reticle` |
| 2026-10-07 | Persistência e pedido durante a missão | APPLY 1280×720, 2x, AA on, Dot → reinício com os mesmos dados; `DISPLAYCFG scale=2` dentro da missão → `MISSIONEND 1` | idem | ✅ `settings.ini` com as chaves; após reiniciar o target nasce 960×544 MSAA 4 e a janela 1280×720; na missão o pedido fica pendente (0 aplicações) e é aplicado ao chegar ao front end | `captures/persist`, `pending` |
| 2026-10-07 | Estilos de retículo (CROSSHAIR) | Missão 1: `DISPLAYCFG` com os 7 estilos do PC, Cross dinâmico correndo e atirando, Cross + Dot verde 150% 60% sem contorno, Circle ciano 75% estático parado e correndo, pausa | `f6e7d41` + mudanças locais, build `0.0.0-dev` | ✅ todos desenhados no centro; a abertura dinâmica alarga a cruz ao correr e atirar; o estático não muda; cor, tamanho, opacidade e contorno aplicados; nada na pausa. Abertura medida antes: peças a ±0,5 parado e ±7,93 em movimento, 1,21 px PSP por unidade | `captures/xstyles`, `spread` |
| 2026-10-07 | UI / DISPLAY: prévia, FULLSCREEN e RESET | Menu principal → MODS → UI / DISPLAY: CROSSHAIR e COR com setas, FULLSCREEN ON e OFF, RESET UI / DISPLAY | idem | ✅ prévia ao lado do painel acompanha estilo e cor (Original mostra a forma do jogo); FULLSCREEN leva a janela 1440×816 a 1920×1200 e volta, `Fullscreen=false` gravado; RESET volta todas as chaves do retículo, tela cheia, resolução, escala e AA aos padrões; `socom_profile_tests` 106/106 | `captures/xmenu` |
| 2026-10-07 | Clique nas barras (GAMEPLAY) | Menu principal → MODS → GAMEPLAY, `POINT`/`CLICK L`: 1º clique na barra de PLAYER DAMAGE (25%), 2º clique, 1º clique em ENEMY HEALTH, volta a PLAYER DAMAGE (75%) com um clique, 2º clique, → | `f6e7d41` + mudanças locais, build `0.0.0-dev` | ✅ `gameplay_mods.ini`: 1º clique não grava nada ("CLICK THE BAR AGAIN TO SET IT"); 2º → PlayerDamage=51; clique em outra linha só arma; voltar desarma (sem mudança); 2º → 151; → 156. As barras ficam no mesmo y em todas as capturas (antes o painel subia ~7 px com o aviso). `socom_profile_tests` 106/106, GE e resampler OK | `captures/safeguard` |
| 2026-10-07 | Aviso de MODS no início da missão | START da missão 1 (`LOADSTATE 0`) com `gameplay_mods.ini` PlayerDamage=1, EnemyHealth=150, AimAssist=0; e com os valores originais | idem | ✅ "MISSION START LOADED" e depois "MODS: PLAYER DMG 1% ENEMY HP 150% NO AIM ASSIST", que some em ~6 s; com os originais, só "MISSION START LOADED" | `captures/modstoast`, `modstoast_vanilla` |
| 2026-12-14 | TEST-QA-001 (perfil) / build da 0.70.0 | Kit renomeado de `PSPRecomp/` para `engine/`: `out/socom` reconfigurado do zero (o cache guardava o caminho antigo); FFmpeg vindo de `profiles/socom_ftb/third_party/ffmpeg`; `socom_ftb` + os três testes | `f6e7d41` + mudanças locais, build `0.0.0-dev` | ✅ 1.070 etapas, 0 erros, 0 C4883; `socom_profile_tests` 106/106; `socom_ge_tests` "All SOCOM GE renderer and framebuffer tests passed."; resampler PASS | Log local do build |
| 2026-12-14 | TEST-PKG-001…010, TEST-WS-002/006 | `scripts/test_publish_dist.ps1` com `dists/` temporário | idem | ✅ 20/20 | Saída do script |
| 2026-12-14 | TEST-G3-SWEEP (14 missões) | `scripts/mission_sweep.ps1` com o build acima: New Campaign + `PSPRECOMP_TEST_MISSION`, deploy, ~25 s de jogo roteirizado | idem | ✅ 14/14 após correção do script. 1ª rodada 10/14: p313, p314, p332 e p342 terminaram em outros itens do menu principal (TUTORIALS, INSTANT ACTION, PLAY ONLINE, MODS > RESET), processo vivo e log sem paradas. Causa: o script não definia `PSPRECOMP_TEST_INPUT_ONLY=1`, e a janela em foco recebia o teclado e o mouse de quem usava a máquina. Com a variável no script, as 4 passaram (redirect para a missão pedida, quadros de jogo conferidos) | `captures/sweep/results` (`summary_run1.txt`, `summary.txt`) |
| 2026-12-14 | Mídia do README (pedido do usuário) | Sessão isolada (`captures/readme`, `readme_wide`), exe de desenvolvimento de 2026-10-07 (mesmo código de jogo): boot → título → MODS > UI / DISPLAY (`DISPLAYCFG` com CROSS + DOT verde 125%) → `LOADSTATE 0` (×4) → tiro, scope, retículo do PC em jogo → pausa → SAVE GAME (slot 1, gravar e sobrescrever) → LOAD GAME → OPTIONS → CONTROLS; janela 1280×720 e 1680×720 (Hor+ 21:9). Vídeo por `ddagrab` do ffmpeg na área cliente; áudio por `PSPRECOMP_AUDIO_WAV` | idem | ✅ Sem parada nem erro no log; "save SLOT 1 ok (34 MiB raw, 291 ms)"; vídeo 46 s a ~56 fps capturados. Sincronia do áudio medida pelo tiro com scope: clarão no vídeo em 13,58 s, disparo no WAV em 23,10 s → deslocamento 9,52 s (o WAV reabre a cada `LOADSTATE`, 9,31 s antes do início da captura + ~0,2 s de inicialização do ffmpeg) | `.preview/` na raiz (6 JPG, `gameplay.mp4` 30 s, `gameplay-preview.gif`) |
| 2026-12-14 | TEST-QA-001 (perfil) / kit em `sdk/` | Kit renomeado de `engine/` para `sdk/` (pedido do usuário): `CMakeCache.txt` e `CMakeFiles/` de `out/framework` e `out/socom` apagados (guardavam o caminho antigo; `user_play/` intocado) e reconfigurados do zero; framework + ctest, depois `socom_ftb` + os três testes | `f6e7d41` + mudanças locais, build `0.0.0-dev` | ✅ framework: ctest 1/1 (`psprecomp_tests`); jogo: 1.070 etapas, 0 erros, 0 C4883; `socom_profile_tests` 106/106; `socom_ge_tests` "All SOCOM GE renderer and framebuffer tests passed."; resampler PASS | Log local do build |
| 2026-12-14 | TEST-CFG-011, TEST-PERF-001/002/003 (draw distance e contador de desempenho) | Build incremental com `socom_draw_distance.inc` e `socom_performance.cpp` (`socom_ftb` + os três testes), com o padrão em 4 e de novo com o padrão em 3 | `f6e7d41` + mudanças locais, `0.0.0-dev` | ✅ 0 erros, 0 C4883; `socom_profile_tests` 136/136 nas duas vezes (parse e gravação de `ShowFPS` Off/Fps/Full e `DrawDistance`, janela e 1% low do medidor, resumo "AVG 60.7 FPS  1% LOW 25.0  MAX 40.0 MS", CSV); GE e resampler PASS | Logs locais do build |
| 2026-12-14 | Draw distance na p323 por fator ([05 §13.7](05-graphics-and-widescreen.md)) | Sessões novas por rodada: 1X, 2X e 8X uma vez; 3X três vezes; 4X duas vezes (sem contar três rodadas descartadas, que rodaram junto com uma busca pesada em disco e tiveram picos de até 792 ms). New Campaign + `PSPRECOMP_TEST_MISSION=p323`, deploy, `OSNAP`, `BENCH START`, 16 s de roteiro (andar, girar, atirar), `BENCH STOP`, `PEEKF` da câmera; 1280×720, escala 3, MSAA 4 | idem | ✅ log `[draw-distance] mission start env=0x0943D860 factor=k far=800->800k … fog=300..800->300k..800k` em todas; câmera +0x5CC = 800k e fog = 300k / 800k; ~60 FPS em todas (tabela da §13.7); CPU média ~6 ms em 1X–2X e ~8,5 ms de 3X a 8X, com até 3 ms de variação entre rodadas iguais; geometria distante visível a partir de 2X; paredões de limite nítidos de 4X para cima | `captures/dd1`…`dd4`, `dd3r4`, `dd3r5`, `dd4r3`, `dd8`, `dd_compare.png`, `dd3_vs_8.png`, `turn_2_3_8.png` |
| 2026-12-14 | Draw distance em outras fases (3X) | Mesmo roteiro em p331 (duas vezes), p313, p341 e p343; p331 também em 1X | idem | ✅ originais lidos de cada fase (p331 fog 300..780 → 900..2340; p343 far 650 → 1950, fog 300..640 → 900..1920); câmera com os valores escalados; imagens sem artefato; p331: 59,9 FPS em 1X (CPU média 6,00 ms) e 59,9 em 3X (6,64 ms); a primeira rodada de 3X (58,5 FPS, 8,69 ms, máximo 55,8 ms) e a da p313 rodaram durante uma compilação | `captures/dd3_p331`, `dd3b_p331`, `dd1_p331`, `dd3_p313`, `dd3_p341`, `dd3_p343`, `dd3_p331_p313.png`, `dd3_p341_p343.png` |
| 2026-12-14 | Draw distance em reinícios (3X) | Sessão `ddrestart` na p323: `LOADSTATE 0`; `MISSIONEND 2` → relatório → REPLAY MISSION → deploy; pausa → RESTART MISSION → YES | idem | ✅ 2400 / 900..2400 depois do `LOADSTATE` (sem log novo); REPLAY e RESTART registraram um início novo cada, a partir dos originais 800; nenhum valor escalado duas vezes. Obs.: o painel MISSION FAILED do host não apareceu depois do `MISSIONEND 2` (a tela foi direto ao relatório do jogo); o RESTART MISSION do host ficou sem teste nesta sessão | `captures/ddrestart` (stderr, `restart_flow.png`, `pause_confirm.png`, `replay1.png`) |
| 2026-12-14 | Linha DRAW DISTANCE do menu | Sessão `ddpanel`, exe final (padrão 3): menu principal → MODS → UI / DISPLAY; → na linha DRAW DISTANCE; DEL | idem | ✅ linha "DRAW DISTANCE 3X" entre ANTI-ALIASING e HUD STYLE; → mostrou 4X e gravou `DrawDistance=4`; DEL voltou a 3X e gravou `DrawDistance=3` | `captures/ddpanel` (`mods_display.png`, `dd_rows.png`, `config/settings.ini`) |
| 2026-12-14 | TEST-CFG-011 com o padrão 8 (pedido do usuário) | `draw_distance{8.0f}`; build incremental + os três testes; `--write-default-settings` | `f6e7d41` + mudanças locais, `0.0.0-dev` | ✅ 0 erros, 0 C4883; 136/136; GE e resampler PASS; o `settings.ini` padrão traz `DrawDistance=8` | Log local do build |
| 2026-12-14 | TEST-G3-SWEEP (14 missões) em 8X, 1ª rodada | `scripts/mission_sweep.ps1` antigo (menus por tempo), padrão 8 | idem | ❌ 7/14: as 7 falhas não chegaram à campanha (menu principal em INSTANT ACTION ou SETTINGS > CONTROLLER LAYOUT; sem `requested p…`); processo vivo e log sem paradas. Nas 7 aprovadas, o log trouxe `factor=8`. A depuração com uma captura por passo mostrou o CROSS caindo no menu principal, que abre o aviso de INSTANT ACTION e engole o DOWN. A falha de 4/14 da 0.70.0 tem a mesma assinatura, então o diagnóstico de entrada física daquela vez estava incompleto | `captures/sweep/results/summary-20261214-0.71.0-round1.txt`, `captures/sweepdbg/steps.png` |
| 2026-12-14 | TEST-G3-SWEEP em 8X, script corrigido | Menu principal detectado pelo subtítulo 0x08D88CD8 ("PL" = "DEPLOY TO INSTANT ACTION MISSION", via `PEEKF`); briefing com 9 s depois do START; PASS só com `[draw-distance] mission start` no log; só fecha a instância que abriu | idem | ✅ 14/14 entraram em jogo em 8X: 13/14 na 2ª rodada (a p333 parou no CAMPAIGN ARMORY, com um DOWN do briefing perdido) e a p333 PASS sozinha. Far 800 → 6400 (12 missões), 615 → 4920 (p322), 650 → 5200 (p343). Durante o ajuste, o critério antigo deu PASS a uma p311 parada no MISSION INTEL | `captures/sweep/results/summary-20261214-0.71.0-round2.txt`, `summary.txt`, `captures/sweep/sweep-0.71.0-deploy.png` |
| 2026-12-14 | TEST-PKG-001…010, TEST-WS-002/006 | `scripts/test_publish_dist.ps1` (publicador com a lista de recursos nova) | idem | ✅ 20/20 | Saída do script |
| 2026-12-14 | Desempenho em 8X | Benchmark de 16 s na p331 (duas sessões) e na p323 (FULL), exe com o padrão 8; 1280×720, escala 3, MSAA 4; nada mais rodando | idem | ✅ p331: 59,9 FPS / 1% low 50,7 / CPU média 7,74 ms e 59,9 / 52,3 / 6,20 ms; p323: 59,7 FPS, 1% low 47,1 | `captures/rel8_p331a`, `rel8_p331b`, `ddfull8` |
| 2026-12-14 | Publicação da 0.71.0 ([11 §6.6](11-packaging.md)) | `publish_dist.ps1 -Version 0.71.0 -GameRoot <absoluto>` | build `0.71.0` | ✅ fumaça PASS (alive, frame, ISO intacta, log); promovida para `dists/v0.71.0`; `--version` 0.71.0; `DrawDistance=8` no `settings.ini` padrão; 17/17 checksums | `dists/v0.71.0`, log do publicador |
| 2026-12-14 | Publicação da 0.71 no GitHub (pedido do usuário) | `export_source.ps1` → commit `2fd3fcd` → push; `sft-0.71.zip` (`dists/v0.71.0` em `sft-0.71/`, `tar.exe -a`) → `gh release create v0.71`; download do asset numa pasta vazia | `0.71.0` | ✅ exportação validada (312 arquivos, 23,6 MB; nenhum arquivo do jogo, `generated/` ou `vcs/`); zip extraído com 17/17 checksums; asset baixado com o SHA-256 do local (`b971890f…8d91d86`); v0.71 marcada como Latest | <https://github.com/felipeAguiarCode/rea-socom-fireteam-bravo/releases/tag/v0.71> |
| 2026-12-14 | Painel com o padrão 8 | Sessão `ddpanel8`, sem `DrawDistance` no `settings.ini` | idem | ✅ a linha DRAW DISTANCE mostra 8X | `captures/ddpanel8/snaps/mods_display.png` |
| 2026-12-14 | Contador de desempenho e benchmark ([05 §13.6](05-graphics-and-widescreen.md)) | Sessões `perf4` (4X) e `ddfull3` (3X, exe com o padrão 3): `ShowFPS=Full`; `KEY F9` ×3; `BENCH START/STOP`; `KEY L-SHIFT` + `KEY F9` duas vezes | idem | ✅ F9 alternou Full → Off → Fps → Full e gravou `ShowFPS`; FULL mostrou FPS, 1% LOW, MAX, CPU, PRESENT, DRAWS, TRIANGLES, 3D 1450X816, MSAA 4X e DRAW DIST; os dois benchmarks gravaram CSV (956 linhas no primeiro) e o resumo no aviso e no stderr. Um quadro de 206 ms de CPU apareceu numa rodada em 4X (`perf4`, t=6,95 s); não se repetiu nas rodadas sem outra carga na máquina (máximo de 23,8 a 39,2 ms); a origem não foi investigada | `captures/perf4` (`hotkeys.png`, `deploy4.png`, CSVs), `captures/ddfull3` |

**Não verificado em execução:** o teclado e o mouse físicos. A sessão de testes roda com a tela bloqueada, então `GetAsyncKeyState` e Raw Input não recebem nada; o caminho foi exercitado pelo canal de controle (`PRESS`/`MOUSE`). Do fluxo de TASK-G3-06, morte, reinício, conclusão (pelo caminho de sucesso do jogo), save e carga foram executados; os **objetivos** de cada missão não foram jogados à mão (a conclusão usa o gancho de teste `MISSIONEND`). Também sem verificação em execução: um controle Xbox físico (o caminho foi exercitado por injeção XInput) e a comparação com uma referência externa (emulador ou PSP), que depende de insumo do usuário (TASK-G3-05).

