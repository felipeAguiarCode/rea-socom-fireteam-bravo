# 🎯 01 — PRD: objetivos e requisitos

Status: proposto (planejamento) · Data: 2026-10-05 · Base: PSPRecomp `f6e7d41` · Variante: `ucus98615_v101` (UCUS-98615 v1.01)

Relacionados: [00-feasibility](00-feasibility.md) · [02-architecture](02-architecture.md) · [10-testing](10-testing.md) · [12-backlog-and-gates](12-backlog-and-gates.md)

---

## 1. Visão

Executar a lógica original de **SOCOM: U.S. Navy SEALs Fireteam Bravo** (PSP, 2005; UCUS-98615) como código nativo recompilado estaticamente para **Windows 11 x64**. O port preserva:
- campanha, regras, missões e IA;
- áudio, animações e progressão;
- comportamento de save/load.

Sobre essa base, acrescenta melhorias próprias de PC.

**O que o produto não é:**
- não é remake em outra engine;
- não é launcher de emulador;
- não é protótipo visual.

Não substitui o PSPRecomp por Unity, Unreal, Three.js ou PPSSPP. Um emulador pode servir **só** como referência comportamental externa.

Não confundir com Fireteam Bravo 2/3 nem com os SOCOM de PS2.

## 2. Objetivos do produto

| # | Objetivo | Prioridade | Gate principal |
|---|---|---|---|
| O1 | Execução nativa AOT fiel, da campanha completa até save/load | P0 | G2 → G3 → G7 |
| O2 | Resoluções modernas, widescreen correto, ultrawide planejado | P1 | G4 |
| O3 | 60 FPS sem acelerar nem quebrar o jogo | P1 | G5 |
| O4 | Teclado e mouse com câmera e mira de PC; XInput (controle Xbox 360) | P1 | G4 |
| O5 | Substituição de texturas externas, inclusive da HUD | P1 | G6 |
| O6 | Toggle individual dos elementos da HUD | P1 | G6 |
| O7 | Mods declarativos (dados, texturas, HUD, configuração) | P1 | G6 |
| O8 | Configuração persistente, restauração de padrões e diagnóstico | P1 (diagnóstico P0) | G2/G4 |
| O9 | Distribuições versionadas locais e reproduzíveis | P1 | G7 |

**Plataforma inicial:** Windows 11 x64. Outras plataformas ficam para P2.

**Prioridades:**
- **P0:** fidelidade básica, execução nativa e campanha.
- **P1:** melhorias obrigatórias de PC, 60 FPS, input, texturas, HUD e mods declarativos.
- **P2:** plugins executáveis, recursos avançados e outras plataformas.

Prioridade menor **não** autoriza declarar o produto pronto sem os requisitos obrigatórios.

## 3. Não objetivos (primeira entrega)

- Multiplayer (ad hoc ou infraestrutura), servidores, cross-play e voz/headset USB. A rede e o USB respondem "sem adaptador" ([ADR-0012](adr/ADR-0012-modulos-prx-e-stubs.md)), e a dependência de rede no fluxo offline **é investigada** (SPIKE-RE-008).
- Novos conteúdos, troca de engine e upscale por IA.
- Interpretador ou JIT de CPU como fallback. Uma solução híbrida seria mudança explícita de escopo.
- Compatibilidade com savestates de emulador ou com packs de textura de PPSSPP/PCSX2 sem adaptador testado.
- Plugins e DLLs de terceiros (P2, com ADR própria).
- Redistribuição pública do executável ou do corpus gerado sem revisão de proveniência ([ADR-0008](adr/ADR-0008-distribuicao-proveniencia.md)).
- Launcher elaborado antes de o jogo executar.

## 4. Premissas e hipóteses

| Hipótese | Estado | Verificação |
|---|---|---|
| `BOOT.BIN` em claro ≡ EBOOT decriptado | Inspecionado (layout) | SPIKE-RE-001 |
| Os 7 PRX são só bibliotecas Sony; não há overlays de código do jogo | Inspecionado (arquivos) | SPIKE-RE-004 |
| Os 14 diretórios de mapa sem `MP_` são a campanha | Hipótese | Inventário em G3/G7 |
| A cadência original é desconhecida (não presumir 30 FPS) | Desconhecido | SPIKE-TIM-001 |
| Os controles e os elementos de HUD reais ainda não foram inventariados | Desconhecido | SPIKE-INP-001, SPIKE-HUD-001 |

## 5. Requisitos

Os requisitos completos (objetivo, escopo, erro, fallback, aceite e DoD) estão no documento indicado. Os testes estão em [10-testing](10-testing.md) e em cada documento de feature.

### 5.1 Workspace e processo (WS, QA)

| ID | Requisito | Prio | Gate | Testes |
|---|---|---|---|---|
| REQ-WS-001 | ISO imutável: aberta só para leitura; hash idêntico antes e depois de toda etapa | P0 | G1+ | TEST-WS-004, TEST-WS-005, TEST-RT-002, TEST-RT-017 |
| REQ-WS-002 | Executável independente do diretório corrente; roda da pasta da versão e de atalho | P1 | G2/G7 | TEST-WS-001, TEST-WS-002 |
| REQ-WS-003 | Caminhos com espaços e acentos suportados | P0 | G2 | TEST-WS-003 |
| REQ-WS-004 | Builds e staging só em `out/`; `dists/` só com pastas de versão | P0 | G7 | TEST-WS-006, TEST-PKG-001 |
| REQ-WS-005 | Kit local reutilizado, sem clone, pull, reset ou troca de branch; mudanças no core só genéricas, com teste e autorização | P0 | G0+ | TEST-QA-001, TEST-QA-003 |
| REQ-QA-001 | Framework e perfil compilam; `ctest` 100% | P0 | G0/G2 | TEST-QA-001, TEST-RT-001 |
| REQ-QA-002 | Corpus gerado nunca editado à mão; geração reproduzível | P0 | G1+ | TEST-QA-002 |
| REQ-QA-003 | Código copiado do VCS com proveniência e sem endereços ou extras do VCS | P0 | G2 | TEST-QA-003 |
| REQ-QA-004 | Dados privados (game, generated, analysis, captures, progress, out) ignorados pelo Git | P0 | G0 | TEST-QA-004 |
| REQ-QA-005 | Rastreabilidade: todo REQ com TEST e GATE | P1 | G0 | TEST-QA-005 |
| REQ-QA-006 | Análise reproduzível e corpus compilável | P0 | G1 | TEST-QA-006, TEST-QA-007 |
| REQ-QA-007 | Sem fallback de interpretação ou JIT de CPU | P0 | G2 | TEST-QA-008 |
| REQ-QA-008 | Fidelidade comparada à referência: missão 1 (G3) e campanha (G7) | P0 | G3/G7 | TEST-QA-010, TEST-QA-011 |
| REQ-QA-009 | Estabilidade prolongada | P0 | G7 | TEST-QA-012, TEST-RT-016 |

### 5.2 Recompilação, runtime e HLE (RT): [03](03-reverse-engineering.md) e [04](04-runtime-and-hle.md)

| ID | Requisito (resumo) | Prio | Gate |
|---|---|---|---|
| REQ-RT-001 | Uma variante validada; recusa por SHA-256 de executável incompatível | P0 | G1 |
| REQ-RT-002 | ISO intacta em toda a preparação | P0 | G1 |
| REQ-RT-003 | Análise e geração determinísticas | P0 | G1 |
| REQ-RT-004 | Cobertura AOT completa dos caminhos necessários, sem interpretador ou JIT | P0 | G1–G2 |
| REQ-RT-005 | Decoder cobre `vsgn`, `vi2uc` e `break` | P0 | G1 |
| REQ-RT-006 | Nunca editar o código gerado | P0 | G1+ |
| REQ-RT-007 | Substituições registradas respeitadas por todos os caminhos de dispatch e chaining | P0 | G2 |
| REQ-RT-008 | Classe definida para cada import (implementado, offline, pesquisa, fatal) | P0 | G2–G3 |
| REQ-RT-009 | Semântica de threads, waits, callbacks, timers e sincronização | P0 | G2 |
| REQ-RT-010 | Arquivos do jogo somente leitura, com caminhos resolvidos | P0 | G2 |
| REQ-RT-011 | Allowlist de módulos PRX carregáveis (7 Sony); outros geram erro | P0 | G2 |
| REQ-RT-012 | Savedata com gravação atômica em `%LOCALAPPDATA%` | P0 | G3 |
| REQ-RT-013 | Rede e USB offline coerentes | P0 | G2 |
| REQ-RT-014 | Política de stubs: identificáveis, contados e não aceitos como solução final | P0 | G2 |
| REQ-RT-015 | Diagnóstico de imports desconhecidos, código não coberto e busy-wait | P0 | G2 |
| REQ-RT-016 | Três relógios separados: tempo virtual, apresentação e áudio | P0 | G2–G3 |
| REQ-RT-017 | Fluxo de save completo (criar perfil → … → carregar após reinício) | P0 | G3 |

Testes: TEST-RT-001…017 ([04](04-runtime-and-hle.md)).

### 5.3 Áudio e vídeo (AUD): [04](04-runtime-and-hle.md)

| ID | Requisito (resumo) | Prio | Gate |
|---|---|---|---|
| REQ-AUD-001 | Saída de áudio contínua (pitch, duração, continuidade) | P0 | G3 |
| REQ-AUD-002 | sceSasCore fiel | P0 | G3 |
| REQ-AUD-003 | Atrac3plus fiel | P0 | G3 |
| REQ-AUD-004 | Vídeos PMF com AV sincronizado e aspecto preservado (ver 05) | P0 | G3 |
| REQ-AUD-005 | Áudio correto no modo 60 FPS (ver 06) | P1 | G5 |
| REQ-AUD-006 | Licenças dos codecs (FFmpeg LGPL) cumpridas | P0 | G3/G7 |

Testes: TEST-AUD-001…006.

### 5.4 Gráficos e widescreen (GFX): [05](05-graphics-and-widescreen.md)

| ID | Requisito (resumo) | Prio | Gate |
|---|---|---|---|
| REQ-GFX-001 | Paridade visual com o pipeline GE em fork | P0 | G2/G3 |
| REQ-GFX-002 | Comando GE não suportado sempre gera diagnóstico | P0 | G2 |
| REQ-GFX-003 | Resolução da janela independente da resolução interna 3D | P1 | G4 |
| REQ-GFX-004 | 16:9 e 16:10 com Hor+ preservando o FOV vertical | P1 | G4 |
| REQ-GFX-005 | 21:9 e 32:9 com critérios explícitos | P1 | G4 (após REQ-GFX-004) |
| REQ-GFX-006 | Escala de UI, safe area e ancoragem | P1 | G4/G6 |
| REQ-GFX-007 | Vídeos e cutscenes preservam o aspecto, com barras | P1 | G4 |
| REQ-GFX-008 | Janela redimensionável, borderless, VSync, DPI e Alt+Tab | P1 | G4 |
| REQ-GFX-009 | Recuperação de perda de dispositivo D3D12 | P1 | G4 |
| REQ-GFX-010 | Custo de cada melhoria medido | P1 | G4/G5 |
| REQ-GFX-011 | Nenhum código específico do VCS nem conteúdo NC no perfil | P0 | G2 |
| REQ-GFX-012 | Marcadores, retículo e efeitos de tela cheia corretos em todas as proporções | P1 | G4 |

Testes: TEST-GFX-001…013.

### 5.5 Timing e 60 FPS (TIM): [06](06-timing-and-60fps.md)

| ID | Requisito (resumo) | Prio | Gate |
|---|---|---|---|
| REQ-TIM-001 | Modo original fiel à cadência medida | P0 | G3 |
| REQ-TIM-002 | Relógios separados; nunca acelerar o guest | P0 | G2 |
| REQ-TIM-003 | 60 FPS com estados visuais distintos (não só reapresentação) | P1 | G5 |
| REQ-TIM-004 | Tempos de gameplay equivalentes aos originais | P1 | G5 |
| REQ-TIM-005 | Sincronia audiovisual | P0/P1 | G3/G5 |
| REQ-TIM-006 | Relatório de métricas (frametime, p95/p99, quadros novos) | P1 | G5 |
| REQ-TIM-007 | Modo original disponível como fallback e comparação | P1 | G5 |
| REQ-TIM-008 | Host lento não causa câmera lenta permanente | P0 | G2 |
| REQ-TIM-009 | Nenhuma alegação de 60 FPS sem evidência | P1 | G5/G7 |

Testes: TEST-TIM-001…014.

### 5.6 Input (INP): [07](07-input.md)

| ID | Requisito (resumo) | Prio | Gate |
|---|---|---|---|
| REQ-INP-001 | Liberar botões e captura ao perder o foco | P0 | G2/G4 |
| REQ-INP-002 | Sem input duplicado ou preso | P0 | G3 |
| REQ-INP-003 | Remapeamento persistente | P1 | G4 |
| REQ-INP-004 | Preset original via sceCtrl | P0 | G3 |
| REQ-INP-005 | Coerência entre câmera, retículo, mira, alvo e trajetória | P1 | G4 |
| REQ-INP-006 | Mouse como deslocamento, sem deltaTime | P1 | G4 |
| REQ-INP-007 | Analógico direito integrado no tempo | P1 | G4 |
| REQ-INP-008 | Teclado e mouse configuráveis (WASD, sensibilidade, inversão, aceleração/suavização desativáveis) | P1 | G4 |
| REQ-INP-009 | XInput completo (dois analógicos, gatilhos, deadzones, curvas, hot-plug) | P1 | G4 |
| REQ-INP-010 | Presets original e moderno | P1 | G4 |
| REQ-INP-011 | Lock-on e assistência documentados por dispositivo | P1 | G4 |
| REQ-INP-012 | Menus 100% operáveis por controle | P0 | G3 |
| REQ-INP-013 | Prompts acompanham o dispositivo ativo, com histerese | P1 | G4 |

Testes: TEST-INP-001…019.

### 5.7 Texturas (TEX) e HUD (HUD): [08](08-hud-and-textures.md)

| ID | Requisito (resumo) | Prio | Gate |
|---|---|---|---|
| REQ-TEX-001 | Identidade da textura por conteúdo, não por endereço | P1 | G6 |
| REQ-TEX-002 | Dump local | P1 | G6 |
| REQ-TEX-003 | Manifesto e packs | P1 | G6 |
| REQ-TEX-004 | PNG via WIC sem alterar UV ou layout | P1 | G6 |
| REQ-TEX-005 | Limites e fallback; pack inválido não derruba | P1 | G6 |
| REQ-TEX-006 | Hot reload em ponto seguro | P2 | G6 |
| REQ-TEX-007 | Substituição de texturas da HUD | P1 | G6 |
| REQ-HUD-001 | Inventário e IDs estáveis dos elementos | P1 | G6 |
| REQ-HUD-002 | Toggle por elemento | P1 | G6 |
| REQ-HUD-003 | Ocultar não altera a lógica | P1 | G6 |
| REQ-HUD-004 | Identificação semântica e rejeição de ambiguidade | P1 | G6 |
| REQ-HUD-005 | Preservar estado e depth/stencil necessários | P1 | G6 |
| REQ-HUD-006 | Texto dinâmico e primitivas sem textura cobertos | P1 | G6 |
| REQ-HUD-007 | Elemento não mapeado aparece como não suportado | P1 | G6 |
| REQ-HUD-008 | Config `visible`, presets e caminho de recuperação | P1 | G6 |
| REQ-HUD-009 | Extensões: anchor (P1 tardio); opacity, scale e offset (P2) | P1/P2 | G6 |

Testes: TEST-TEX-001…007, TEST-HUD-001…008.

### 5.8 Mods (MOD): [09](09-modding.md)

| ID | Requisito (resumo) | Prio | Gate |
|---|---|---|---|
| REQ-MOD-001 | Manifesto e API com schema versionado | P1 | G6 |
| REQ-MOD-002 | Ordem de carregamento determinística | P1 | G6 |
| REQ-MOD-003 | Lista ativa, habilitar/desabilitar, rollback e modo seguro | P1 | G6 |
| REQ-MOD-004 | Tipos suportados no v1 | P1 | G6 |
| REQ-MOD-005 | Overlay de VFS com allowlist de arquivos substituíveis | P1 | G6 |
| REQ-MOD-006 | Separação dados × código, declarando rebuild, reinício ou recarga | P1 | G6 |
| REQ-MOD-007 | Nenhuma DLL carregada (plugins só em P2) | P1/P2 | G6 |
| REQ-MOD-008 | Compatibilidade entre versões; incompatíveis desativados com diagnóstico | P1 | G6/G7 |
| REQ-MOD-009 | Segurança de caminhos e limites de recursos | P1 | G6 |

Testes: TEST-MOD-001…011.

### 5.9 Configuração, diagnóstico e pacotes (CFG, PKG): [11](11-packaging.md)

| ID | Requisito (resumo) | Prio | Gate |
|---|---|---|---|
| REQ-CFG-001 | Config persistente em `%LOCALAPPDATA%`, com schema e migração com backup | P1 | G4 |
| REQ-CFG-002 | Gravação atômica e recuperação de corrupção | P1 | G4 |
| REQ-CFG-003 | Restaurar padrões; modo seguro | P1 | G4 |
| REQ-CFG-004 | Versão antiga não corrompe schema novo | P1 | G7 |
| REQ-CFG-005 | Logs com build, variante, mods, patches e falhas de HLE, sem dados proprietários | P0 | G2 |
| REQ-CFG-006 | Modos de diagnóstico desligados em produção | P0 | G2 |
| REQ-PKG-001 | Uma pasta SemVer por versão, sem sobrescrita | P1 | G7 |
| REQ-PKG-002 | Fluxo com staging, lock, checksums e promoção sem resíduo | P1 | G7 |
| REQ-PKG-003 | Allowlist e denylist: nenhum conteúdo comercial ou privado | P0 | G7 |
| REQ-PKG-004 | `build-manifest.json` completo, sem caminhos pessoais | P1 | G7 |
| REQ-PKG-005 | Licenças e avisos; oferta de fonte do FFmpeg | P0 | G7 |
| REQ-PKG-006 | Pacote executável de qualquer diretório corrente | P1 | G7 |
| REQ-PKG-007 | Rótulos de maturidade coerentes com os gates | P0 | G7 |

Testes: TEST-CFG-001…008, TEST-PKG-001…010 ([10](10-testing.md)).

## 6. Métricas de sucesso da primeira entrega

- Campanha completa (lista confirmada) jogável do início ao fim, com saves, sem crash, comparada à referência (G7).
- Nenhum `Missing HLE import`, PC não registrado ou stub "pesquisa" no caminho obrigatório.
- 60 FPS com estados visuais distintos e tempos de gameplay dentro das tolerâncias de [06](06-timing-and-60fps.md), no hardware de referência definido.
- Todos os toggles de HUD mapeados funcionam isoladamente e em conjunto; os não mapeados aparecem como não suportados.
- Duas versões publicadas coexistem em `dists/`, com dados do jogador preservados.
