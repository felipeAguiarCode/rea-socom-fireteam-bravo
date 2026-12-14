# ⏱️ Timing, cadência e 60 FPS

Status: **medido e decidido** (SPIKE-TIM-001 executado em 2026-10-06; ADR-0003 aceito) · Data: 2026-10-05, revisão 2026-10-07 · Base: PSPRecomp `f6e7d41` · Variante: `ucus98615_v101` (UCUS-98615 v1.01)

Relacionados: [00-feasibility](00-feasibility.md) · [03-reverse-engineering](03-reverse-engineering.md) · [04-runtime-and-hle](04-runtime-and-hle.md) · [05-graphics-and-widescreen](05-graphics-and-widescreen.md) · [07-input](07-input.md) · [10-testing](10-testing.md) · [12-backlog-and-gates](12-backlog-and-gates.md) · [ADR-0001](adr/ADR-0001-limite-core-perfil.md) · [ADR-0003](adr/ADR-0003-estrategia-60fps.md) · [ADR-0007](adr/ADR-0007-extensoes-aot-mods.md)

> **Resultado (2026-10-06):** o laço principal do SOCOM FTB lê o pad, monta a lista GE e troca o framebuffer **uma vez por vblank** em gameplay. No port ele roda a 59,94 Hz com estados novos a cada quadro: o nível N3 da §2 já é o comportamento original medido, e nenhuma das estratégias A/B é necessária. Detalhes na §5.1. O texto a partir da §6 fica como registro do planejamento.

---

## 1. Objetivo e escopo

**Objetivo.** Oferecer um modo de 60 FPS com **fluidez real**, ou seja, estados visuais distintos a cerca de 60 Hz, sem acelerar nem quebrar o jogo. O modo original continua disponível para comparação e como fallback.

**Escopo.**
- Medir a cadência original.
- Separar os relógios do guest, da apresentação e do áudio.
- Escolher, com base em evidência, entre interpolação (estratégia A) e simulação a 60 Hz (estratégia B); a decisão fica em ADR-0003.
- Instrumentar frametimes.
- Definir testes de tempo real com tolerâncias fixadas antes da validação.

**Não objetivos.**
- Taxas acima de 60 Hz na primeira entrega (P2).
- Frame generation.
- Taxa variável sem limite.
- Compatibilidade com savestates.
- Multiplayer.

---

## 2. Os três níveis de "60"

| Nível | O que acontece | Atende "fluidez 60 FPS"? |
|---|---|---|
| **N1: apresentar a mesma imagem 60 vezes por segundo** | O swapchain apresenta a 60 Hz, mas a cada 2 apresentações a imagem é idêntica (ex.: jogo a 30 Hz em monitor de 60 Hz) | **Não.** Aumentar só o contador de apresentação não cumpre o objetivo |
| **N2: renderizar estados visuais distintos a 60 FPS** | Cada apresentação mostra um estado visual novo (interpolado ou simulado) | **Sim, se** a cobertura dos estados for declarada: câmera, entidades, animações e efeitos. Interpolar só a câmera deve ser anunciado como tal, nunca como "jogo inteiro a 60 FPS" |
| **N3: simulação a 60 Hz** | A lógica do jogo (movimento, IA, física, animação, scripts) avança 60 vezes por segundo | **Sim**, desde que os tempos observáveis de gameplay continuem iguais ao original (§9) |

Toda comunicação de recurso (README, `build-manifest.json`, `validation-report.md`; ver [11](11-packaging.md)) informa o nível atingido e a cobertura.

---

## 3. Evidência atual no kit

Referências relativas a `PSPRecomp/profiles/vcs/host/`. Todas foram **inspecionadas** e nenhuma foi testada.

| Elemento | Evidência | Classe | Uso no SOCOM |
|---|---|---|---|
| Relógio virtual do guest | `vcs_profile.cpp:958` `virtual_time_us` | genérico | Fork. Base do tempo do guest |
| Frequência de vblank virtual | `vcs_profile.cpp:968-978` `virtual_display_refresh_hz()` = `max(60, FrameRate)`; `virtual_vblank_period_us()` escala a partir de 16683 µs | genérico, com **risco** | No SOCOM, a cadência de vblank vista pelo guest **fica fixa no período do PSP** (~59,94 Hz) em todos os modos, salvo decisão contrária comprovada em ADR-0003. Elevar o vblank virtual acima de 60 equivale a acelerar o tempo do guest para qualquer lógica que conte vblanks, o que é proibido como solução definitiva (§8) |
| Unlock de FPS do VCS | `vcs_profile.cpp:960-962` (`kGuestFrameLimiterBranch = 0x08A070C8`) e `:980-987` `unlocked_frame_limiter_patch` (equivale ao CWCheat `0x202070C8`); registrado só com FrameRate > 30 | **específico do VCS** | Não reutilizável. O equivalente no SOCOM é **pendente** (SPIKE-TIM-002) |
| Pacer de tempo real | `vcs_profile.cpp:4192-4244` `limit_frame_rate()`: ancora o tempo virtual no relógio de parede; dorme e depois gira (`spin_margin` 1500 µs); se atrasado, avança o tempo do guest em até 4 períodos; `PSPRECOMP_FRAME_LIMIT=0` desliga | genérico | Fork. A correção limitada evita câmera lenta permanente sem saltos grandes |
| Espera de vblank | `vcs_profile.cpp:6903-7154` lambda `wait_vblank`: espera o GE assíncrono ficar ocioso, avança o relógio de áudio (`audio_output_advance`), apresenta, chama `limit_frame_rate()` (`:7107`) e agenda o handler de subinterrupção (30, 15) ou atrasa a thread; registrada em `:7156-7159` | genérico | Fork. Os NIDs `0x984C27E7` e `0x46F186C3` **são importados pelo SOCOM** e tratados por essa lambda no VCS |
| Taxa de quadros reportada ao guest | `vcs_profile.cpp:6885-6889` (`sceDisplay` `0xDBA6C4C4`) devolve um valor escalado por `virtual_display_refresh_hz()/60` | genérico, com **risco** | O SOCOM importa `0xDBA6C4C4`. O valor devolvido deve ser o do PSP no modo original; uma mudança precisa de auditoria (SPIKE-TIM-001) |
| Diagnóstico de frametime | `vcs_profile.cpp:4141-4144` `frame_time_diag_enabled()` (`PSPRECOMP_FRAME_TIME_DIAG`); linha `[frame-time]` em `:6915-6955` (`frame_us`, `ge_us`, `present_us`, `io_us`, `guest_us`, `ge_calls`) | genérico | Fork e renomeação. É a base da medição |
| Contador de quadros que tocaram o alvo exibido | `vcs_fps_overlay.hpp:13-18` `fps_overlay_observe_draw` / `fps_overlay_render_frame` | quase genérico | Base da métrica de "quadros novos" (§10) |
| Preempção por starvation | `vcs_profile.cpp:9473` `install_starvation_preemption()`; hook do core `set_runtime_starvation_hook` | genérico | Fork. Ajuda a diagnosticar busy-waits ([04](04-runtime-and-hle.md)) |
| Configuração `[Timing]` | `vcs_config.hpp:145-149` `TimingConfiguration`; padrão `frame_rate{240u}` diverge do INI distribuído (`FrameRate=120`) | parametrizável | O schema do SOCOM está no §11 e tem padrões únicos e testados |

**Imports do SOCOM ligados a tempo** (lista completa em [04](04-runtime-and-hle.md)):
- `sceDisplay`: `0x984C27E7`, `0x46F186C3` (espera de vblank, conforme o VCS), `0x9C6EAAD7`, `0xDBA6C4C4`, `0x0E20F177`, `0x289D82FE` e `0x7ED59BC4` (sem handler no kit).
- `ThreadManForUser`, todos com nome no core (`src/nid_registry.cpp`):
  - `0xCEADEB47` `sceKernelDelayThread`;
  - `0x68DA9E36` `sceKernelDelayThreadCB`;
  - `0xDB738F35` `sceKernelGetSystemTime`;
  - `0x82BC5777` `sceKernelGetSystemTimeWide`;
  - `0x369ED59D` `sceKernelGetSystemTimeLow`.
- `sceGe_user`: `0xB287BD61` e `0x03444EB4` (sincronização de listas no VCS; nomes a confirmar em SPIKE-RE-003).
- `sceRtc`: `0xE7C27D1B`.
- `sceAudio`: saídas de áudio, que podem bloquear e funcionar como relógio.

---

## 4. Relógios separados

| Relógio | Definição | Quem avança | Consumidores |
|---|---|---|---|
| **Tempo virtual do guest** | O tempo que o jogo observa (vblank, `GetSystemTime*`, delays, RTC) | Escalonador do HLE; pacer com correção limitada | Lógica do jogo, timers e threads |
| **Tempo de apresentação** | Instantes de `Present` no host | Presenter | Frametime e VSync |
| **Relógio de áudio** | Posição de consumo de amostras no dispositivo | Saída de áudio (waveOut no VCS, `audio_output.*`) carimbada com o tempo virtual | Mixagem e sincronia AV |

**Regras.**
- O tempo virtual do guest **nunca** avança mais rápido que o tempo real de forma sustentada. A recuperação de atraso é limitada por vblank, como no `limit_frame_rate`.
- A apresentação pode ocorrer mais vezes que o vblank do guest somente na estratégia A.
- Deriva entre áudio e tempo virtual é medida e corrigida por ressíncronia registrada, nunca por mudança de pitch.

---

## 5. SPIKE-TIM-001: cadência original

- **Pergunta.** A que taxa o SOCOM, na variante `ucus98615_v101`, executa:
  - simulação (lógica e física);
  - renderização (listas GE completas por quadro);
  - apresentação (trocas de framebuffer exibido);
  - animação;
  - câmera;
  - áudio (blocos e taxa de submissão).
  
  A cadência varia por cena (menu, briefing, missão, vídeo) ou por carga?
- **Método.** Instrumentação HLE no fork, sem alterar a semântica:
  1. **Vblank:** contar as chamadas aos NIDs de espera de vblank e o intervalo em vblanks entre trocas de framebuffer exibido (`0x289D82FE`, setter de framebuffer no VCS).
  2. **GE:** contar listas enfileiradas e concluídas por vblank, chamadas de sincronização (`0xB287BD61`, `0x03444EB4`) e o `ge_calls` da linha `[frame-time]`.
  3. **Quadros novos:** pelo contador "quadro tocou o alvo exibido" (`vcs_fps_overlay`), mais o hash do conteúdo do framebuffer exibido em build de diagnóstico, para distinguir N1 de N2.
  4. **Delays e tempo:** histograma de `sceKernelDelayThread*` (duração pedida), leituras de `sceKernelGetSystemTime*` por thread, e `sceRtc`.
  5. **Threads:** por thread, o número de dispatches entre vblanks, os waits e as prioridades, para identificar a thread de simulação, a de render e a de áudio.
  6. **Áudio:** tamanho e intervalo das submissões `sceAudio` e SAS.
  7. **Variáveis do guest:** se o SPIKE-TIM-002 localizar o contador de quadros ou o delta-time do jogo (endereços **pendentes**), registrar seus valores por vblank.
  8. Executar em menu, briefing, um vídeo e uma rota de missão de 5 min, com e sem carga (combate).
- **Saída.** Uma tabela com as cadências medidas (todas **desconhecidas** hoje), o modelo de threads e a dependência entre simulação e vblank (fixa por contagem de vblanks ou por delta de tempo), gravados em `analysis/` e resumidos neste documento.
- **Depende de:** GATE-G2 (menu) para a parte de menu e GATE-G3 para gameplay. Referência externa (emulador e versão: insumo pendente, ver [10](10-testing.md)).
- **Bloqueia:** ADR-0003, REQ-TIM-003 e REQ-TIM-004.

| Medida | Valor | Estado |
|---|---|---|
| Simulação (Hz) | 59,94: uma leitura de pad (`sceCtrlPeekBufferPositive`) por vblank, que é o início do quadro do jogo | **medido** |
| Renderização de estados distintos (Hz) | 59,94: uma `sceGeListEnQueue` por vblank; contador do overlay (quadros que desenharam no alvo exibido) = 59,9 | **medido** |
| Trocas de framebuffer exibido (Hz) | 59,94: um `sceDisplaySetFrameBuf` por vblank, alternando 0x0 e 0x44000 (buffer duplo) | **medido** |
| Câmera (Hz) | 59,94 (atualizada a cada quadro; o hook de mouse aplica o giro na leitura do pad de cada quadro) | **medido** |
| Animação (Hz / passo) | Por quadro do jogo (59,94) | inferido do laço |
| Áudio (bloco, Hz) | waveOut 44,1 kHz, blocos ancorados no tempo virtual | inspecionado |
| Simulação baseada em contagem fixa ou em delta-time | Não determinado; irrelevante para o port, que roda sempre a um quadro por vblank, como o hardware no melhor caso | — |

### 5.1 Execução do SPIKE-TIM-001 (2026-10-06)

- **Método:** missão 1 (p331), andar e girar; duas execuções com `PSPRECOMP_HLE_HISTOGRAM=1` paradas em `PSPRECOMP_STOP_VBLANK=6200` e `6800`. A diferença entre os histogramas é exatamente 600 vblanks de gameplay. Além disso, `PSPRECOMP_FRAME_TIME_DIAG=1` em 604 vblanks e o contador de FPS do overlay.
- **Contagens em 600 vblanks:** `sceDisplaySetFrameBuf` +600, `sceDisplayWaitVblankStartCB` +604, `sceCtrlPeekBufferPositive` +603, `sceGeListEnQueue` +604.
- **Linha `[frame-time]`:** 604/604 vblanks com `ge_calls=1`; `guest_us` médio 16.683 (o relógio do guest anda um período de vblank por quadro); `frame_us` mediana 16.689, p95 18.076, p99 19.155 (Core 7 150U + MX570 A, DX12, escala 3).
- **Overlay:** `FPS 59.9` em missão.
- **Conclusão:** o jogo não tem limitador a 30 Hz no caminho medido; ele espera o vblank e faz um quadro completo por vblank. O requisito de 60 FPS com estados distintos (REQ-TIM-003) é atendido pela cadência original, sem acelerar o guest (REQ-TIM-002/004 intactos). `Timing.FrameRate` deixou de constar das configurações: não existe ajuste de taxa.
- **Limite:** no PSP real o jogo pode cair abaixo de 60 em cenas pesadas; no port, com a CPU do host, o laço cabe no período em todas as missões medidas (varredura das 14 missões em [10](10-testing.md) §7).

### SPIKE-TIM-002: limitador de quadros e passo de simulação do guest

- **Pergunta.** Onde o jogo limita a taxa de quadros (espera por N vblanks, laço de delay) e como calcula o passo de simulação (constante por quadro ou delta medido)?
- **Método.**
  1. A partir do SPIKE-TIM-001, identificar as threads que chamam a espera de vblank.
  2. Rastrear os PCs chamadores (`PSPRECOMP_TRACE_PC`, histograma HLE).
  3. Inspecionar com `dump_function` e com o corpus AOT para localizar comparações com contadores de vblank e constantes de passo (endereços **pendentes**).
- **Saída.** Função e local candidatos, com assinatura, convenção e efeito, para o registro de hooks ([03](03-reverse-engineering.md)); classificação "passo fixo" ou "delta-time".
- **Depende de:** GATE-G1 (corpus) e SPIKE-TIM-001. **Bloqueia:** a estratégia B e os pontos de snapshot da A.

### SPIKE-TIM-003: estados visuais e pontos de snapshot para interpolação

- **Pergunta.** Que estados alimentam o desenho de cada quadro e onde ficam na memória do guest? Candidatos:
  - transformações das entidades e matrizes de ossos;
  - câmera (posição, orientação e FOV);
  - partículas e projéteis;
  - UI.
  
  Existe um ponto único "fim do tick de simulação → início da submissão de render"?
- **Método.**
  1. Correlacionar as matrizes enviadas ao GE (instrumentação de [05](05-graphics-and-widescreen.md), SPIKE-GFX-002) com escritas na memória do guest (`PSPRECOMP_TRACE_MEM`).
  2. Identificar a função de submissão de render (endereço **pendente**).
- **Saída.** Lista de estados interpoláveis e não interpoláveis, e o ponto de snapshot.
- **Depende de:** SPIKE-TIM-001, SPIKE-TIM-002 e SPIKE-GFX-002. **Bloqueia:** a estratégia A.

---

## 6. Estratégia A: simulação original com renderização desacoplada e interpolada

- **Objetivo.** Manter a simulação na cadência original medida e gerar quadros intermediários interpolando estados visuais entre dois ticks consecutivos.
- **Escopo.**
  - **Estados interpolados (candidatos, a confirmar no SPIKE-TIM-003):** câmera (posição por lerp, orientação por slerp, FOV); transformações de entidades (world matrix); matrizes de ossos de personagens; projéteis visíveis.
  - **Estados não interpolados:** UI e HUD (exibidas no último estado), eventos discretos (spawn, flash de disparo), partículas sem identidade estável e cortes de câmera (teleporte: detectar e não interpolar).
- **Não objetivos.** Extrapolação para reduzir latência; alterar a lógica.
- **Snapshots.**
  - No fim de cada tick, copiar os estados visuais (lista do SPIKE-TIM-003) para um buffer duplo do host.
  - O quadro intermediário renderiza com `alpha = (t_present − t_tick_anterior) / período_tick`.
- **Implementações possíveis.**
  - **A1, no nível do GE:** gravar duas listas GE consecutivas e interpolar as matrizes por draw correspondente.
    - Risco alto: a ordem e o número de draws mudam entre quadros, e o casamento de draws é ambíguo.
    - Draws sem correspondência repetem o estado mais recente.
  - **A2, semântica:** executar a submissão de render do guest uma segunda vez com estado interpolado, por hook registrado (endereço **pendente**).
    - Exige provar que a submissão não tem efeitos colaterais na simulação: contadores, RNG, áudio.
    - Executa em cópia ou com restauração do estado.
- **Custo.**
  - Até 2× o trabalho de GE e render por tick.
  - Memória dos snapshots.
  - **Latência adicional de um tick de simulação**, que é medida e documentada; impacto na mira em [07](07-input.md).
- **Limitações.**
  - Animações com passos discretos, efeitos gerados por tick e objetos físicos com colisão podem exibir artefatos.
  - A câmera controlada pelo mouse pode precisar de atualização na cadência de apresentação (ADR-0004), declarada explicitamente.
- **Pontos de integração.** Pacer e vblank (§3), processador GE ([05](05-graphics-and-widescreen.md)), registro de hooks ([03](03-reverse-engineering.md)) e ADR-0007.
- **Estados de erro.** Snapshot inconsistente (contagem de entidades divergente) faz o quadro ser renderizado sem interpolação e incrementa um contador. Falha repetida desativa a interpolação com aviso.
- **Fallback.** Modo original (§10).
- **Riscos.** Efeitos colaterais da re-submissão; ambiguidade de correspondência; custo em hardware modesto.
- **Testes.** TEST-TIM-006, TEST-TIM-007, TEST-TIM-008 e TEST-TIM-010.
- **Critérios de aceite.**
  - % de quadros com estado novo ≥ limiar definido antes da validação.
  - Tempos de gameplay idênticos ao original, já que a simulação não muda.
  - Cobertura de interpolação declarada.
- **DoD.**
  - SPIKE-TIM-003 concluído.
  - Hooks no registro.
  - Métricas no relatório.
  - ADR-0003 "aceito" com evidência.

## 7. Estratégia B: simulação a 60 Hz com correções verificadas

- **Objetivo.** Fazer a lógica do jogo avançar a 60 Hz, com todos os tempos observáveis iguais ao original.
- **Escopo.**
  - Alterar o passo e o limitador de simulação via hook registrado (SPIKE-TIM-002; endereço **pendente**).
  - Corrigir as constantes por quadro encontradas na auditoria.
- **Não objetivos.** Mudar o balanceamento; corrigir bugs originais.
- **Auditoria obrigatória**, item por item com método e teste:

| Subsistema | O que verificar | Método | Teste |
|---|---|---|---|
| Deslocamento | Velocidade de andar, correr e agachar | Tempo para cruzar uma distância fixa em mapa | TEST-TIM-003 |
| IA | Tempos de reação, patrulha e decisão | Cena roteirizada, tempo até o evento | TEST-TIM-007 |
| Animações | Duração das animações (recarga, troca de arma, portas) | Captura e contagem de quadros convertidos em tempo | TEST-TIM-008 |
| Eventos e scripts | Gatilhos de missão, diálogos, sequências | Tempo entre gatilho e efeito | TEST-TIM-007 |
| Física e colisão | Quedas, granadas, ragdoll (se existir) | Posição final de trajetórias padronizadas | TEST-TIM-009 |
| Projéteis | Velocidade e colisão (tunneling) | Acertos em alvo fino e a distância | TEST-TIM-009 |
| Cadência de tiro | Disparos por minuto por arma | Contador de munição e eventos de áudio em 10 s | TEST-TIM-004 |
| Recarga | Duração | Tempo entre o comando e a munição restaurada | TEST-TIM-005 |
| Timers de missão | Objetivos com tempo, se existirem | Comparação com o relógio de parede | TEST-TIM-006 |
| Sincronia audiovisual | Lábios e voz, efeitos sonoros, vídeos | Offset medido | TEST-TIM-011 |

- **Pontos de integração.** Pacer, vblank, HLE de tempo ([04](04-runtime-and-hle.md)), registro de hooks e input ([07](07-input.md): integração do analógico por tempo).
- **Estados de erro.** Constante não corrigida detectada em teste: o modo 60 é marcado "experimental" para a área afetada; nada é anunciado como validado.
- **Fallback.** Modo original.
- **Riscos.**
  - Constantes por quadro espalhadas pelo código.
  - Instabilidade numérica com passo menor.
  - Custo de CPU dobrado no host.
- **Testes.** Tabela acima, mais TEST-TIM-010 e TEST-TIM-012.
- **Critérios de aceite.** Todos os itens da auditoria dentro das tolerâncias pré-fixadas. Os quadros novos aproximam-se da taxa de apresentação no hardware de referência.
- **DoD.**
  - Auditoria completa, documentada por subsistema.
  - Hooks registrados com teste.
  - ADR-0003 "aceito".

## 8. Decisão (ADR-0003) e proibições

**Regra de decisão, a aplicar após SPIKE-TIM-001, 002 e 003:**

| Evidência | Escolha preferida |
|---|---|
| Simulação baseada em delta-time robusto, poucas constantes por quadro | B |
| Simulação com passo fixo por contagem de vblanks e constantes espalhadas | A (A2 se a re-submissão for segura; A1 só com correspondência inequívoca) |
| Nenhuma das duas viável no prazo do GATE-G5 | Manter o modo original como padrão e registrar o bloqueio. Uma solução híbrida exige ADR próprio e é mudança explícita de escopo |

**Proibido como solução definitiva** (pode existir apenas como experimento rotulado):
- dobrar o clock da CPU emulada ou multiplicar o tempo virtual;
- remover esperas indiscriminadamente (vblank, delays, syncs);
- acelerar o tempo do guest, inclusive elevar a frequência de vblank virtual sem auditoria (§3);
- frame generation ou interpolação de imagem por fluxo óptico;
- repetir quadros para inflar o contador (nível N1).

---

## 9. Testes comparáveis por tempo real e tolerâncias

**Princípios.**
1. Comparar por **tempo real medido** (segundos e ms), nunca apenas por número de quadros.
2. As tolerâncias de cada teste são **fixadas e registradas em [10](10-testing.md) antes da primeira execução de validação**. Não se ajustam depois de ver o resultado.
3. Diferenças só são aceitas com justificativa classificada:
   - **Quantização:** granularidade de quadro. A 30 Hz o erro de medição chega a 33,3 ms; a 60 Hz, a 16,7 ms. A tolerância mínima é ≥ 1 período do modo mais lento comparado.
   - **Não determinismo:** IA ou RNG. Usar N repetições e comparar mediana e dispersão.
   - **Condições da referência:** emulador ou hardware em velocidade diferente de 100%. O registro da velocidade da referência é obrigatório.
4. Cada teste roda no modo original e no modo 60, na mesma rota, com o mesmo input roteirizado (replay de input, se disponível; ver [07](07-input.md) e [10](10-testing.md)).

| ID | Descrição | Tipo | Cobre |
|---|---|---|---|
| TEST-TIM-001 | Pacer com relógio sintético: o tempo virtual acompanha o real; a correção de atraso tem limite; nenhuma aceleração sustentada | público (fixture sintética) | REQ-TIM-002, REQ-TIM-008 |
| TEST-TIM-002 | Separação de relógios: avançar o tempo de apresentação não altera o tempo virtual do guest; o relógio de áudio permanece monotônico | público (fixture sintética) | REQ-TIM-002 |
| TEST-TIM-003 | Deslocamento: tempo para percorrer um trajeto fixo, modo original × 60 | local (exige o jogo) | REQ-TIM-004 |
| TEST-TIM-004 | Cadência de tiro por arma (disparos/min em 10 s) | local (exige o jogo) | REQ-TIM-004 |
| TEST-TIM-005 | Duração da recarga por arma | local (exige o jogo) | REQ-TIM-004 |
| TEST-TIM-006 | Timers de missão e objetivos temporizados versus relógio de parede (se existirem no jogo) | local (exige o jogo) | REQ-TIM-001, REQ-TIM-004 |
| TEST-TIM-007 | IA e scripts: tempo entre gatilho e evento em cena roteirizada (N repetições) | local (exige o jogo) | REQ-TIM-004 |
| TEST-TIM-008 | Duração das animações-chave | local (exige o jogo) | REQ-TIM-004 |
| TEST-TIM-009 | Física e projéteis: posição final de granada padronizada; acerto em alvo fino a distância (sem tunneling) | local (exige o jogo) | REQ-TIM-004 |
| TEST-TIM-010 | Frametime médio, p95, p99, % de quadros novos e % de quadros repetidos em rota de referência no hardware de referência | local (exige o jogo) | REQ-TIM-003, REQ-TIM-006 |
| TEST-TIM-011 | Sincronia AV: offset em vídeo PMF e em fala in-game; continuidade sem cortes nem mudança de pitch | local (exige o jogo) | REQ-TIM-005 |
| TEST-TIM-012 | Sessão de 60 min: deriva entre tempo virtual e relógio de parede; underruns de áudio não crescentes | local (exige o jogo) | REQ-TIM-002, REQ-TIM-005 |
| TEST-TIM-013 | Modo original: cadência e tempos iguais à referência registrada (SPIKE-TIM-001) | local (exige o jogo) | REQ-TIM-001, REQ-TIM-007 |
| TEST-TIM-014 | Host lento simulado (limite artificial de CPU): o jogo não fica em câmera lenta permanente; o tempo virtual se recupera com o limite de correção | público (fixture sintética) e local | REQ-TIM-008 |

---

## 10. Orçamento, hardware de referência e métricas

- **Orçamento:** cerca de 16,67 ms por quadro apresentado no modo 60.
- **Hardware de referência:** **pendente** (insumo do usuário). O provisório, só para medições exploratórias e sem promessa de desempenho, é Intel Core 7 150U, GeForce MX570 A, 31,7 GB de RAM e Windows 11 Pro 26300.
- **Métricas**, sempre em rota de referência e de tempo fixo:

| Métrica | Definição |
|---|---|
| Frametime | Intervalo entre `Present` consecutivos (média, p50, p95, p99, máximo) |
| Quadros novos (%) | Apresentações cujo conteúdo deriva de estado visual novo, por contador de "alvo tocado" e hash do framebuffer em build de diagnóstico |
| Quadros repetidos (%) | Apresentações idênticas à anterior |
| Taxa de simulação efetiva | Ticks de simulação por segundo real (contador do SPIKE-TIM-002) |
| Desvio do tempo virtual | Tempo virtual menos tempo real, acumulado na sessão |
| Tempos de gameplay | Valores dos testes TEST-TIM-003 a TEST-TIM-009 |

Instrumentação pesada (hash de framebuffer, traces) só existe em build ou flag de diagnóstico e fica desativada em produção.

### 10.1 Desempenho do código AOT (medido em 2026-10-05, máquina provisória)

Na missão 1, o jogo envia uma lista GE por vblank. Para manter 60 Hz, a CPU guest precisa caber em cerca de 16 ms por vblank. O relógio virtual acompanha o tempo real, então um host lento **não** deixa o jogo em câmera lenta: ele reduz a taxa de vblanks (*guest_us* por vblank cresce junto).

Três problemas do MSVC foram medidos no corpus gerado, cada um com evidência no disassembly (`dumpbin /disasm` do `.obj`):

| # | Problema | Evidência | Correção |
|---|---|---|---|
| 1 | `/Ob0` ignora `__forceinline` | `aot_load32`/`aot_store32` chamados como funções (cerca de 1,2 mil chamadas por unidade) | Corpus com `/Ob1` |
| 2 | `std::array::operator[]` não é expandido em funções gigantes, mesmo com `/Ob1` | 6.233 chamadas a `array::operator[]` em uma unidade | `RegisterBank` (core) com `operator[]` `__forceinline` |
| 3 | Funções acima do limiar ficam **sem otimização** (C4883, aviso de nível 4, invisível por padrão) | Constantes multiplicadas em tempo de execução, tudo derramado na pilha (quadros de cerca de 240 KB) e `bit_cast` fora de linha. O profiler por amostragem apontou 81% do tempo em código gerado | Span de unidade `0x1000` em vez de `0x4000`; `/w14883` no build |

O profiler é ativado com `PSPRECOMP_HOST_PROFILE=<arquivo>` e o resultado é lido com `tools/host_profile.py <arquivo> socom-ftb.map`. Ele amostra a RIP da thread do guest a cerca de 1 kHz e mapeia os endereços pelo `.map` do linker.

| Build | vblanks/s em gameplay | CPU guest por vblank (mediana) |
|---|---|---|
| `/Ob0`, span `0x4000`, raster por software forçado | ~12 | ~30 ms |
| `/Ob1`, span `0x4000` | 49,4 | 15,3 ms (alocador de som do SCREAM travado; o tick não trabalhava) |
| `/Ob1` + `RegisterBank`, span `0x4000`, SCREAM corrigido | 38,9 | 22,7 ms |
| `/Ob1` + `RegisterBank`, span `0x1000` | 49,4 | 15,4 ms (p95 de quadro 35,8 ms) |
| + `timeBeginPeriod(1)` | 55,3 | 14,8 ms (p95 33 ms) |
| + relógio de execução calibrado (125 ns por dispatch) | **60,0** | 14,1 ms (**p95 de quadro 18,7 ms**; 98% dos quadros abaixo de 20 ms) |

Depois da correção do C4883, o profiler mostra o trabalho real da thread do guest em cerca de 28% do quadro; o resto é espera do *pacer* (`ntdll`). Os quadros longos que sobravam tinham duas causas, e as duas foram corrigidas:
- o `Sleep` com a resolução padrão de 15,6 ms do Windows;
- o relógio virtual dirigido por execução, que cobrava duas vezes o período de vblank porque o span `0x1000` gera cerca de 4× mais dispatches pelo mesmo trabalho. O padrão do perfil passou a ser `PSPRECOMP_TIME_NS_PER_DISPATCH=125` (o VCS usava 250).

---

## 11. Modo original e configuração

- **Modo original:** cadência medida, vblank do PSP e nenhum hook de timing. É sempre selecionável.
  - Serve de **fallback** quando o modo 60 falha ou é experimental, e de **comparação** nos testes.
  - **Nunca conta como cumprimento** do requisito de 60 FPS.
- **Schema (proposta; não é recurso do PSPRecomp):**

```json
{
  "schema_version": 1,
  "timing": {
    "mode": "original",
    "smooth_strategy": "auto",
    "frame_limit": true,
    "present_rate_hz": 60,
    "diagnostics": { "frame_time_log": false, "new_frame_hash": false }
  }
}
```

- **Enums:** `mode` ∈ {`original`, `smooth60`}; `smooth_strategy` ∈ {`auto`, `interpolate`, `simulate60`}, onde `auto` é a escolha do ADR-0003.
- Até o ADR-0003 ser aceito, `smooth60` só aparece como experimental.
- Valor inválido volta ao padrão `original` com aviso.

---

## 12. Requisitos

| ID | Requisito | Prioridade | Gate |
|---|---|---|---|
| REQ-TIM-001 | O modo original reproduz a cadência medida (SPIKE-TIM-001) e os tempos de gameplay da referência, dentro das tolerâncias | P0 | GATE-G3 |
| REQ-TIM-002 | Relógios separados (tempo virtual do guest, apresentação, áudio) com diagnóstico; nenhuma aceleração sustentada do tempo do guest | P0 | GATE-G2 |
| REQ-TIM-003 | Modo 60 FPS com estados visuais distintos a cerca de 60 Hz (nível N2 ou N3), comprovado por % de quadros novos; cobertura declarada | P1 | GATE-G5 |
| REQ-TIM-004 | No modo 60, deslocamento, IA, animações, eventos, física, projéteis, cadência de tiro, recarga, timers e scripts equivalem ao original dentro das tolerâncias | P1 | GATE-G5 |
| REQ-TIM-005 | Sincronia AV, pitch, duração e continuidade do áudio preservados nos dois modos | P0 (original) / P1 (modo 60) | GATE-G3 / GATE-G5 |
| REQ-TIM-006 | Relatório de frametime (média, p95, p99), % de quadros novos e repetidos e tempos de gameplay por rota de referência | P1 | GATE-G5 |
| REQ-TIM-007 | Modo original selecionável como fallback e comparação, sem contar como cumprimento do 60 FPS | P1 | GATE-G5 |
| REQ-TIM-008 | Com host lento, o jogo não entra em câmera lenta permanente nem acelera; a correção de atraso é limitada e registrada | P0 | GATE-G2 |
| REQ-TIM-009 | Nenhuma alegação de "60 FPS" em README, manifesto ou relatório sem evidência e sem o nível (N2 ou N3) e a cobertura declarados | P1 | GATE-G5 / GATE-G7 |

---

## 13. Dependências e DoD da área

**Dependências.**
- GATE-G2 e GATE-G3 (runtime e missão).
- SPIKE-GFX-002 (projeção e matrizes).
- Referência de fidelidade (emulador e versão, insumo pendente).
- Hardware de referência (insumo pendente).
- Registro de hooks ([03](03-reverse-engineering.md)).
- Integração com input ([07](07-input.md): a câmera do mouse na cadência de apresentação, se for a estratégia A).

**DoD.**
- SPIKE-TIM-001, 002 e 003 concluídos.
- ADR-0003 aceito com evidência.
- Testes TEST-TIM-001 a 014 executados nos modos aplicáveis, com as tolerâncias registradas antes.
- Relatório de métricas anexado ao `validation-report.md` do pacote correspondente ([11](11-packaging.md)).
