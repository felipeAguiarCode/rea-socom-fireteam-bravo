# 🖥️ Renderização, resolução e widescreen

Status: **implementado** (janela, VSync, DPI, perda de dispositivo, widescreen Hor+; ver §13) · Data: 2026-10-05, revisão 2026-10-07 · Base: PSPRecomp `f6e7d41` · Variante: `ucus98615_v101` (UCUS-98615 v1.01)

Relacionados: [00-feasibility](00-feasibility.md) · [02-architecture](02-architecture.md) · [04-runtime-and-hle](04-runtime-and-hle.md) · [06-timing-and-60fps](06-timing-and-60fps.md) · [08-hud-and-textures](08-hud-and-textures.md) · [10-testing](10-testing.md) · [12-backlog-and-gates](12-backlog-and-gates.md) · [ADR-0001](adr/ADR-0001-limite-core-perfil.md) · [ADR-0002](adr/ADR-0002-backend-grafico.md) · [ADR-0005](adr/ADR-0005-identificacao-hud.md) · [ADR-0007](adr/ADR-0007-extensoes-aot-mods.md) · [ADR-0008](adr/ADR-0008-distribuicao-proveniencia.md) · [ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md)

> Nada deste documento foi testado. Os estados de evidência seguem a escala: documentado, inspecionado, testado, proposto, desconhecido e bloqueado por insumo. Nenhum endereço do jogo é conhecido: toda localização no binário do SOCOM aparece como **pendente**.

---

## 1. Objetivo e escopo

**Objetivo.** Exibir o SOCOM FTB em resoluções modernas, com:
- proporção correta (16:9 e 16:10 primeiro; 21:9 e 32:9 depois, com critérios próprios);
- cena 3D sem esticar;
- HUD ancorável;
- vídeos com aspecto preservado.

Tudo isso precisa manter a fidelidade do pipeline GE original.

**Escopo.**
- Pipeline GE (processador de listas, rasterização e backend D3D12) herdado do perfil VCS por fork com proveniência (ADR-0001 e ADR-0002).
- Janela e apresentação.
- Resolução interna.
- Política de proporção (Hor+ e Vert+).
- Escala de UI e safe area.
- Política de vídeos.
- Diagnóstico e medição de custo.

**Não objetivos (primeira entrega).**
- Upscale por IA ou frame generation.
- Efeitos novos: nuvens, HDR simulado, Project2DFX ou SMAA do VCS.
- Troca de engine.
- Pacotes de shaders.
- Plataformas além do Windows 11 x64.
- Ray tracing.
- Substituição de modelos.

Texturas e visibilidade da HUD estão especificadas em [08](08-hud-and-textures.md). Este documento trata só da geometria de tela e da ancoragem.

---

## 2. Evidência atual no kit

Todas as referências são relativas a `PSPRecomp/`.

| Componente | Evidência (arquivo:linha / símbolo) | Estado | Classe | Ação para o SOCOM |
|---|---|---|---|---|
| Processador de listas GE | `profiles/vcs/host/vcs_profile.cpp:1019` `GeListRecord`; `:3226` `kGeCommandPrimitive`; `:4246` `execute_ge_list`; `:4852` `enqueue_ge_display_list` | inspecionado | genérico, embutido no VCS | Fork para `socom_ftb/host/graphics/` |
| Histograma de comandos GE | `vcs_profile.cpp:3333-3336` `ge_histogram_diag_enabled()` (`PSPRECOMP_GE_DIAG`); `:4251`, `:4364-4401` | inspecionado | genérico | Base do SPIKE-GFX-001 |
| HLE `sceGe_user` | `vcs_profile.cpp:6497-6723` (NIDs `0xE47E40E4`, `0x1F6752AD`, `0xB77905EA`, `0x03444EB4`, `0xB287BD61`, `0xDC93CFEF`, `0x438A385A`, `0x0BF608FB` e outros) | inspecionado | genérico | Fork. Os NIDs `0xB448EC0D` e `0x4C06E472` importados pelo SOCOM **não têm handler** (ver [04](04-runtime-and-hle.md)) |
| Rasterizador e transformação | `profiles/vcs/host/ge_renderer.hpp` `render_ge_primitive`, `test_ge_bounding_box`, `GeTransformState`; `ge_renderer.cpp` (5.040 linhas) | inspecionado | genérico com hooks do VCS | Fork, removendo `kVcsCameraPosition` (`ge_renderer.cpp:4204-4210`) e as observações de câmera do P2DFX |
| Heurística de encolher a HUD no widescreen | `ge_renderer.cpp:4816-4890` ("Ported from ThirteenAG's WidescreenFixesPack … GTAVCS.WidescreenFix, MIT") | inspecionado | **específico do VCS**; atribuição ausente no `THIRD_PARTY.md` | Não reutilizar como está. A HUD do SOCOM segue ADR-0005 |
| Descritor de draw do backend | `ge_gpu_backend.hpp:17` `GeGpuDrawDescriptor`; `:124` `GeGpuHardwareTransform` | inspecionado | genérico | Reutilizar, inclusive para classificar a HUD em [08](08-hud-and-textures.md) |
| Backend D3D12 | `ge_gpu_backend_dx12.cpp` (4.265 linhas). RTs nativos por framebuffer EDRAM; MSAA; cache LRU; HLSL via `D3DCompile` | inspecionado | genérico com extras do VCS | Fork, removendo `kVcsWorldFramebuffer` (`:2079-2082`) e a inserção de nuvens |
| Stencil | `ge_gpu_backend_dx12.cpp:1643`, `:1745`: `StencilEnable = FALSE` | inspecionado | lacuna genérica | Uso pelo SOCOM **desconhecido** (SPIKE-GFX-001) |
| Bezier/spline | Nenhuma ocorrência em `ge_renderer.cpp`, `ge_gpu_backend_dx12.cpp` e `vcs_profile.cpp` | inspecionado | lacuna genérica | Uso **desconhecido** (SPIKE-GFX-001) |
| Proporção e alargamento em widescreen (VCS) | `vcs_config.cpp:848-874` `resolve_widescreen_aspect_ratio` e `widescreen_stretch_factor`; `vcs_config.hpp:216` `kGameNativeAspectRatio = 16/9`; uso em `ge_gpu_backend_dx12.cpp:3240-3273` | inspecionado | parametrizável | A proporção nativa **do SOCOM** precisa ser medida (SPIKE-GFX-002). Não presumir 16/9 |
| Frustum 3D do VCS | Edições manuais em `profiles/vcs/generated/generated_unit_0076.cpp` e `generated_unit_0092.cpp` | inspecionado | **VCS; padrão proibido** | Usar hooks registrados (§5.6), nunca editar o corpus |
| Resolução interna e de saída | `vcs_config.hpp:38` `DisplayConfiguration`; `:80` `RenderingConfiguration`; `:131` `resolve_internal_resolution`; `:169` `WidescreenConfiguration` | inspecionado | parametrizável | Reaproveitar o conceito; o schema próprio está no §8 |
| Presenter | `dx12_presenter.cpp:687-688`: `Present(0u, …)` com tearing quando suportado | inspecionado | genérico | **VSync não é configurável**: novo requisito |
| Perda de dispositivo | `dx12_presenter.cpp:144`, `:692`; `ge_gpu_backend_dx12.cpp:585`, `:614`: `GetDeviceRemovedReason` só é registrado em log | inspecionado | lacuna | Recuperação ou encerramento limpo (REQ-GFX-009) |
| Janela | `display_window.cpp:436` (`WS_POPUP` em tela cheia, senão `WS_OVERLAPPEDWINDOW`); `:273` `WM_KILLFOCUS`; título "VCSNative" fixo no código | inspecionado | parametrizável | Sem DPI awareness: nenhuma chamada `SetProcessDpiAwareness`/`PER_MONITOR` encontrada |
| CloudWorks, SimulateHDR, SMAA, Project2DFX | `profiles/vcs/THIRD_PARTY.md`; `ge_cloud*`; `shaders/hdr`; `third_party/{smaa,cloudworks,project2dfx}` | inspecionado | extras do VCS; CloudWorks é **CC BY-NC-SA** | Excluir do perfil (ADR-0008) |

**Fato de hardware, não medição do jogo.** O display do PSP tem 480×272 (≈1,765:1). A proporção e o viewport que o SOCOM realmente usa na cena 3D, no 2D e nos vídeos são **desconhecidos** até o SPIKE-GFX-002.

---

## 3. Pesquisas (SPIKEs)

### SPIKE-GFX-001: estados e comandos GE usados pelo SOCOM

- **Pergunta.** Quais comandos e estados GE o jogo emite no menu, no briefing, em gameplay e nos vídeos? Itens a investigar:
  - famílias de primitivas, incluindo bezier/spline;
  - formatos de vértice, skinning e morph;
  - formatos de textura, CLUT e swizzle;
  - blend, alpha test, profundidade e **stencil**;
  - render targets fora do framebuffer exibido, cópias de bloco e leituras de framebuffer pela CPU;
  - composição 2D (through mode) e 3D.
- **Método.**
  1. Após o GATE-G2 (boot e menu), executar com o histograma GE ativo (`PSPRECOMP_GE_DIAG` herdado; no fork, renomear para um nome do perfil) e um contador por estado.
  2. Repetir no menu, no briefing, em uma missão e em um vídeo.
  3. Exportar a tabela comando × contagem × cena para `profiles/socom_ftb/analysis/` (local, fora do Git).
- **Saída.**
  - Lista de comandos usados, com marcação "suportado / parcial / ausente".
  - Lista priorizada de lacunas, com cena de reprodução.
- **Depende de:** GATE-G2. **Bloqueia:** REQ-GFX-001 e REQ-GFX-002 completos; [08](08-hud-and-textures.md) (classificação de draws).

### SPIKE-GFX-002: projeção, viewport e câmera do SOCOM

- **Pergunta.**
  - Onde e como o jogo monta a matriz de projeção da cena 3D (FOV, proporção, near/far) e o viewport e scissor da cena?
  - Faz culling no lado da CPU (frustum e LOD) com os mesmos parâmetros?
  - Existem passes adicionais com outra projeção: sombras, reflexos, render-to-texture, marcadores projetados na HUD, mira e mapa?
- **Método.**
  1. Registrar os uploads das matrizes de projeção, view e world, junto com viewport, scissor e offset, por draw (instrumentação no fork do processador de listas).
  2. Correlacionar com o PC do guest que submeteu a lista, via histograma de imports e trace do runtime (`PSPRECOMP_TRACE_PC`, `PSPRECOMP_TRACE_MEM`, que são variáveis reais do core).
  3. Localizar a função do guest que escreve a projeção e confirmar sua assinatura com `dump_function`.
- **Saída.**
  - Proporção nativa usada pelo jogo.
  - Função candidata (endereço **pendente**), com assinatura, convenção e efeitos.
  - Lista de consumidores dos parâmetros de projeção, incluindo o culling.
  - Recomendação entre as estratégias do §5.6.
- **Depende de:** GATE-G2 e o corpus AOT (GATE-G1). **Bloqueia:** REQ-GFX-004, REQ-GFX-005 e o alinhamento da mira com [07](07-input.md) e ADR-0004.

### SPIKE-GFX-003: inventário de vídeos e cenas não interativas

- **Pergunta.**
  - Resolução, proporção e taxa de quadros dos 5 PMF em `USRDIR/RUN/MOVIES/COMMON` e dos PMF em `PSP_GAME/` e `USRDIR/`.
  - Existem cutscenes renderizadas em tempo real (in-engine) que dependam de enquadramento fixo?
- **Método.** Inspecionar os cabeçalhos PSMF e os streams via o decodificador de mídia herdado (FFmpeg, ADR-0008) em ferramenta local, e observar as cenas em execução.
- **Saída.** Política por vídeo e por cena: expandir ou manter com barras.
- **Depende de:** GATE-G1 (insumos preparados). **Bloqueia:** REQ-GFX-007.

---

## 4. Feature F-GFX-1: pipeline GE herdado (fork)

- **Objetivo.** Reproduzir com fidelidade o que o GE do PSP desenharia, usando o processador de listas, o rasterizador de referência e o backend D3D12 do perfil VCS.
- **Escopo.**
  - Fork dos arquivos genéricos com cabeçalho de proveniência (commit `f6e7d41`, arquivo e linhas de origem), em `socom_ftb/host/graphics/`: `ge_renderer.*`, `ge_gpu_backend.hpp`, `ge_gpu_backend_dx12.cpp`, `dx12_presenter.*`, `framebuffer_capture.*` e o trecho GE de `vcs_profile.cpp`.
  - Remoção dos símbolos e hooks específicos do VCS listados no §2.
  - Diagnóstico de comandos não suportados.
- **Não objetivos.**
  - Reescrever o backend.
  - Adicionar API gráfica (Vulkan ou OpenGL).
  - Otimizar antes de ter paridade.
- **Evidência.** Tabela do §2 (inspecionado). Os testes de GE do VCS existem em `profiles/vcs/tests/vcs_profile_tests.cpp:65-681` (sprite, scissor, blend, matrizes, BBOX, clipping de profundidade, skinning, morph, iluminação, geração de UV, culling, flat shading, DXT, mips, formatos de framebuffer) e são candidatos a portar como testes públicos.
- **Dependências.** ADR-0001 (fork), ADR-0002 (backend), GATE-G1 (corpus), HLE de display e GE em [04](04-runtime-and-hle.md).
- **Pontos de integração.**
  - HLE `sceGe_user` (enfileirar e sincronizar listas, callbacks) e `sceDisplay` (`SetFrameBuf`, vblank).
  - `GuestMemory` e EDRAM do core.
  - Presenter.
  - Hooks de HUD e texturas em [08](08-hud-and-textures.md).
- **API proposta.** Mantém as assinaturas do VCS no fork (`execute_ge_list`, `render_ge_primitive`, `GeGpuDrawDescriptor`). Acrescenta o ponto de observação `ge_observe_draw(const GeGpuDrawDescriptor&)`, um nome proposto, para HUD, texturas e diagnóstico, sem alterar o desenho.
- **Estados de erro.**
  - Comando GE desconhecido ou não suportado: contador e log, uma vez por comando e cena, com o PC da lista.
  - Primitiva ausente (bezier/spline, se usada): o draw é omitido com contador `ge.unsupported.<cmd>` e aviso visível no overlay de diagnóstico.
  - Falha de compilação de shader: erro fatal com mensagem.
- **Fallback.** Rasterizador de software do fork (`ge_renderer`) como referência de comparação quando um caminho do D3D12 diverge. Nunca é um fallback silencioso em produção: é escolhido por configuração de diagnóstico.
- **Riscos.**
  - Leituras de framebuffer pela CPU não suportadas pelo caminho só-GPU.
  - Uso de stencil.
  - Diferenças de precisão de profundidade.
  - Custo de manter o fork sincronizado com o upstream.
- **Testes.** TEST-GFX-001, TEST-GFX-002, TEST-GFX-003 e TEST-GFX-012 (§11).
- **Critérios de aceite.**
  - Menu, briefing e uma missão sem artefatos visuais em comparação com a referência registrada (emulador e versão definidos em [10](10-testing.md)).
  - Zero comandos GE não suportados **silenciosos**: todo comando tem handler ou contador.
- **DoD.**
  - Fork compilando no perfil.
  - Testes públicos portados passando.
  - SPIKE-GFX-001 concluído e anexado.
  - Proveniência registrada em `THIRD_PARTY.md` do perfil.
  - Nenhum símbolo `kVcs*` nos arquivos de fork (verificado por grep no CI local).

---

## 5. Feature F-GFX-2: resoluções, janela e apresentação

### 5.1 Grandezas separadas

As grandezas abaixo são independentes e configuradas separadamente. Nenhuma é inferida de outra sem regra explícita.

| Grandeza | Definição | Origem |
|---|---|---|
| Resolução da janela (saída) | Tamanho da superfície de apresentação do swapchain | Config `video.window` / tamanho da janela / modo de tela |
| Resolução interna 3D | Tamanho dos render targets que representam os framebuffers do guest | Config `video.internal_resolution`: múltiplo de 480×272 ou dimensões explícitas, **com escalas X e Y independentes** (necessário para a renderização anamórfica do §5.6) |
| Proporção de saída | Largura/altura efetiva da imagem do jogo dentro da janela | `auto` (derivada da janela) ou forçada |
| Escala da UI | Fator aplicado às camadas 2D da HUD e dos menus | Config `video.ui_scale` |
| Safe area | Retângulo central onde a HUD é ancorada em telas largas | Config `video.safe_area_aspect` (ex.: 16:9 dentro de 32:9) |
| Política de vídeos | Como cada PMF ou cena não interativa ocupa a tela | Config por política (§6) |

### 5.2 Janela e modos

- **Requisitos.**
  - Janela redimensionável que mantém o aspecto e recalcula o letterbox ou pillarbox.
  - Modos janela, **borderless** (tela cheia sem trocar o modo do monitor; recomendado como padrão) e tela cheia exclusiva (P2, só se houver necessidade demonstrada).
  - **VSync** configurável: ligado, desligado e "adaptativo", este último só se o hardware suportar tearing. O presenter atual sempre chama `Present(0u, …)` (`dx12_presenter.cpp:687-688`).
  - **DPI per-monitor v2.** Hoje a DPI awareness está ausente; há risco de escalonamento borrado pelo Windows e de coordenadas de mouse incoerentes, com impacto em [07](07-input.md).
  - **Alt+Tab e perda de foco:** sem crash. A captura do mouse é liberada (ver 07) e a renderização pode pausar ou seguir conforme config `video.background_behavior` (`pause` | `continue`; proposto, padrão `pause`).
- **Perda de dispositivo D3D12** (`DXGI_ERROR_DEVICE_REMOVED` / `RESET`).
  - Hoje só é registrada em log.
  - Proposta: recriar device, swapchain e caches no próximo vblank, preservando o estado do guest. Se a recriação falhar, encerrar de forma limpa com diagnóstico e com os dados do jogador já persistidos.
  - O conteúdo de framebuffers EDRAM só existente na GPU se perde. **Risco:** artefato transitório de um quadro, aceitável se documentado.
- **Estados de erro.**
  - Falha ao criar swapchain: mensagem e saída com código.
  - Modo inválido em config: volta ao padrão com aviso (ver [11](11-packaging.md) para validação de schema).
- **Fallback.** Janela no modo padrão quando o modo pedido falha.
- **Testes.** TEST-GFX-004 a TEST-GFX-007.

### 5.3 Resolução interna

- Reaproveitar o conceito de `InternalResolutionMode` do VCS (`vcs_config.hpp:80-131`). A mudança proposta é acrescentar escala X/Y independente.
- Aplicar a resolução interna a todo framebuffer EDRAM promovido a RT nativo. Validar os passes que leem o framebuffer como textura (pós-processamento, render-to-texture), porque coordenadas e UVs dependem da escala.
- **Riscos.** Custo de VRAM e de banda na MX570 A (hardware provisório) e efeitos que dependem de amostragem pixel-exata.

### 5.4 Proporções suportadas e prioridade

| Proporção | Prioridade | Política de cena | Critérios de validação |
|---|---|---|---|
| Nativa do jogo (a medir) | P0 | Original | Paridade com a referência |
| 16:9 | P1 (GATE-G4) | Hor+ ou idêntica, conforme a proporção nativa medida (480×272 ≈ 1,765 está muito próximo de 16:9 ≈ 1,778) | Círculos circulares; HUD legível; mira alinhada |
| 16:10 | P1 (GATE-G4) | **Mais estreita** que 480×272. Proposta: preservar o FOV horizontal original (Vert+) para não perder visão periférica; alternativa: letterbox. Decisão em ADR-0002 após o SPIKE-GFX-002 | Nenhuma informação de gameplay cortada; círculos circulares |
| 21:9 | P1-tardia (após 16:9/16:10 aprovados) | Hor+ preservando o FOV vertical | Bordas sem pop-in de culling; HUD ancorada na safe area; vídeos com pillarbox |
| 32:9 | P1-tardia | Hor+ com limite de FOV horizontal configurável | Mesmos de 21:9, mais distorção de borda aceitável e documentada; legibilidade da HUD |

### 5.5 Política Hor+

- **Regra.** Preservar o FOV **vertical** original e ampliar o horizontal conforme a proporção. A cena nunca é esticada: a relação pixel/grau é igual nos dois eixos.
- **O que validar em cada proporção:**
  1. **Câmera:** posição e orientação inalteradas; nenhuma compensação dupla.
  2. **Zoom e mira com zoom:** a redução de FOV do zoom é aplicada sobre o FOV ampliado, mantendo a proporção. A sensibilidade de mira em zoom é tratada em [07](07-input.md).
  3. **Culling:** objetos nas novas bordas não podem sumir nem aparecer de repente (pop-in). Exige ampliar o frustum usado pelo culling da CPU, ou provar que o culling não afeta as bordas (SPIKE-GFX-002).
  4. **Scissor e viewport:** acompanham a largura nova; nenhuma faixa preta interna.
  5. **Transparências e ordenação:** inalteradas.
  6. **Pós-processamento e efeitos de tela cheia** (fade, flash, tela de dano): cobrem a tela inteira.
  7. **Marcadores projetados** (objetivos, aliados, alvos): continuam sobre o objeto 3D correto, o que exige que a projeção usada pelo código de marcadores seja a mesma.
  8. **Retículo e direção de disparo:** coerentes (ADR-0004).

### 5.6 Estratégias de implementação, sem editar o corpus gerado

Editar `generated_unit_*.cpp` à mão é **proibido** (ADR-0001, ADR-0007). As opções, a decidir após o SPIKE-GFX-002 e registrar em ADR-0002, são:

**(A) Hook semântico na montagem da projeção. Recomendado.**
- A função do guest que monta a projeção (endereço **pendente**) recebe um wrapper registrado via `Runtime::register_function` ou `register_native_fast_path` (API real do core: `include/psprecomp/runtime.hpp:83`, `:113`).
- O wrapper ajusta a proporção e o semi-extent horizontal, e executa a lógica original ou uma reimplementação nativa validada em A/B, no padrão de `profiles/vcs/host/vcs_native_fast_paths.cpp`.
- **Vantagem:** culling, marcadores e mira consomem os mesmos parâmetros.
- **Exige:** entrada no registro de hooks vinculado à variante ([03](03-reverse-engineering.md)), com variante, módulo, localização comprovada, assinatura, convenção, estado preservado, efeito, fallback e teste.

**(B) Ajuste da matriz de projeção no caminho GE. Fallback ou diagnóstico.**
- Alterar o upload da matriz de projeção ao processar a lista GE.
- **Riscos:**
  - o culling da CPU continua com o FOV original, causando pop-in nas bordas;
  - passes com outras projeções (sombras, render-to-texture) podem ser alterados por engano;
  - marcadores e mira ficam desalinhados.
- Aceitável só como visualização experimental, rotulada como tal, nunca como cumprimento do REQ-GFX-004.

**(C) Renderização anamórfica.**
- Manter o framebuffer lógico do guest, aplicar FOV ampliado por (A) e apresentar esticado na saída, com escala interna X maior que Y para preservar a densidade de pixels.
- As camadas 2D precisam ser "des-esticadas", o que depende da classificação da HUD (ADR-0005).
- **Vantagem:** compatível com efeitos que dependem do layout EDRAM. Era o modelo do VCS (`ge_gpu_backend_dx12.cpp:3240-3273`).
- **Risco:** classificar errado um quad 2D como cena ou o contrário.

**Recomendação inicial.** (A) para a cena, mais (C) se o SPIKE-GFX-001 mostrar efeitos ou leituras de framebuffer que impeçam aumentar a largura lógica dos RTs. (B) apenas para diagnóstico.

### 5.7 HUD em telas largas (interface com [08](08-hud-and-textures.md))

- Cada elemento da HUD recebe uma âncora (borda esquerda, direita, superior, inferior ou centro) e é posicionado relativo à **safe area** ou às bordas, conforme preferência.
- Elementos circulares (radar, bússola, se existirem; inventário real pendente) continuam circulares: escala uniforme em X e Y.
- Texto legível: escala mínima configurável.
- Identificação dos elementos, toggles e presets: ver 08 e ADR-0005.

---

## 6. Feature F-GFX-3: vídeos e cutscenes

- **Objetivo.** Exibir PMF (H.264 via sceMpeg e FFmpeg, ADR-0008) e cenas não interativas sem deformar a imagem.
- **Escopo.** Política por vídeo: `preserve` (padrão; barras pretas laterais ou superiores) ou `expand` (só para cenas in-engine validadas por SPIKE-GFX-003).
- **Não objetivos.** Remasterizar vídeos; interpolar quadros de vídeo.
- **Evidência.**
  - 5 PMF em `USRDIR/RUN/MOVIES/COMMON` (74,8 MB) e PMF em `PSP_GAME`/`USRDIR` ([00](00-feasibility.md)).
  - Decodificador de mídia do VCS inspecionado (`vcs_media_decoder.*`).
- **Pontos de integração.** HLE `sceMpeg` em [04](04-runtime-and-hle.md), presenter e safe area.
- **Estados de erro.** Falha ao decodificar: pular o vídeo com log e devolver ao jogo o estado de fim de stream coerente com o HLE. Nunca travar.
- **Riscos.** Vídeos compostos com HUD ou legendas pelo jogo, o que exige respeitar a camada 2D.
- **Testes.** TEST-GFX-008.
- **Aceite.** Nenhum vídeo esticado em 16:10, 21:9 ou 32:9; sincronia AV dentro da tolerância de [06](06-timing-and-60fps.md).
- **DoD.** Política configurada para cada PMF inventariado e teste local executado em cada proporção.

---

## 7. Medição de custo das melhorias

Cada melhoria é medida isoladamente contra a linha de base "nativo (480×272), proporção original, VSync desligado, sem MSAA", em uma cena de referência gravada (rota de replay determinística definida em [10](10-testing.md)).

| Melhoria | Métrica | Onde medir |
|---|---|---|
| Resolução interna ×N | Frametime médio, p95, p99; VRAM | Contadores do frame-time herdado (`PSPRECOMP_FRAME_TIME_DIAG`, `vcs_profile.cpp:4141-4144`; renomear no fork) |
| Hor+ 16:9 / 21:9 / 32:9 | Frametime; draws por quadro | Idem, mais o histograma GE |
| MSAA / anisotrópico | Frametime; VRAM | Idem |
| VSync | Latência de apresentação; tearing | Logs do presenter |

- O hardware de referência está **pendente**; o provisório é Core 7 150U + GeForce MX570 A.
- Nenhuma meta numérica de desempenho é prometida antes de definir esse hardware ([06](06-timing-and-60fps.md)).

---

## 8. Schema de configuração de vídeo

> **Proposta.** Não é um recurso existente do PSPRecomp. O formato, a localização e a migração seguem ADR-0011 e [11](11-packaging.md).

```json
{
  "schema_version": 1,
  "video": {
    "window_mode": "borderless",
    "window": { "width": 1920, "height": 1080 },
    "vsync": "on",
    "internal_resolution": { "mode": "scale", "scale_x": 4.0, "scale_y": 4.0 },
    "aspect": { "mode": "auto", "force": null },
    "widescreen_policy": "hor_plus",
    "narrow_policy": "vert_plus",
    "max_horizontal_fov_scale": 2.0,
    "ui_scale": 1.0,
    "safe_area_aspect": "16:9",
    "movie_policy": "preserve",
    "msaa": 1,
    "anisotropic_filtering": 1,
    "background_behavior": "pause",
    "diagnostics_overlay": false
  }
}
```

**Regras de validação.**
- **Enums fechados.** Enums válidos: `window_mode` ∈ {`window`, `borderless`, `exclusive`}; `vsync` ∈ {`on`, `off`, `adaptive`}; `widescreen_policy` ∈ {`original`, `hor_plus`}; `narrow_policy` ∈ {`vert_plus`, `letterbox`}; `movie_policy` ∈ {`preserve`, `expand`}.
- **Faixas.** As escalas ficam em [1, 8]. O FOV horizontal tem limite.
- **Valor inválido.** Volta ao padrão, com aviso no log e no diagnóstico.
- **Proporção extrema.** Proporções fora de [1,2:1; 4:1] são recusadas (inspirado no clamp de `widescreen_stretch_factor`, `vcs_config.cpp:870-873`).

---

## 9. Riscos consolidados

| Risco | Impacto | Mitigação |
|---|---|---|
| SOCOM usa bezier/spline ou stencil | Geometria ausente ou incorreta | SPIKE-GFX-001 cedo; implementação no fork com testes públicos |
| Culling da CPU com FOV original | Pop-in nas bordas em Hor+ | Estratégia (A) com hook semântico; teste específico (TEST-GFX-010) |
| Leituras de framebuffer pela CPU | Divergência entre GPU e EDRAM | Caminho de readback instrumentado; estratégia (C) |
| Fork do VCS diverge do upstream | Manutenção | Proveniência por arquivo; proposta futura de `profiles/common` (ADR-0001) |
| Hardware provisório fraco (MX570 A) | Metas de resolução inviáveis | Medir antes de prometer (§7) |
| Classificação 2D/3D errada na estratégia (C) | HUD deformada ou cena "des-esticada" | ADR-0005; correspondência ambígua rejeitada |

---

## 10. Requisitos

| ID | Requisito | Prioridade | Gate |
|---|---|---|---|
| REQ-GFX-001 | Renderizar menu, briefing e gameplay com paridade visual com a referência registrada, usando o pipeline GE herdado por fork | P0 | GATE-G2 (menu), GATE-G3 (missão) |
| REQ-GFX-002 | Todo comando ou estado GE não suportado gera diagnóstico contado e identificável; nada é omitido silenciosamente | P0 | GATE-G2 |
| REQ-GFX-003 | Resolução da janela independente da resolução interna 3D, com escalas X e Y configuráveis | P1 | GATE-G4 |
| REQ-GFX-004 | Widescreen 16:9 e 16:10 sem esticar a cena: Hor+ preservando o FOV vertical para proporções maiores que a nativa medida; política documentada (Vert+ ou letterbox) para as menores | P1 | GATE-G4 |
| REQ-GFX-005 | 21:9 e 32:9 com os critérios do §5.4 e limite de FOV horizontal configurável | P1 (após o REQ-GFX-004) | GATE-G4 |
| REQ-GFX-006 | Escala de UI e safe area configuráveis; a HUD pode ser ancorada às bordas ou à área central | P1 | GATE-G4 (geometria) e GATE-G6 (por elemento) |
| REQ-GFX-007 | Vídeos e cenas não expansíveis preservam o aspecto com barras; nunca deformam | P1 | GATE-G4 |
| REQ-GFX-008 | Janela redimensionável, borderless e janela, VSync configurável, DPI per-monitor e Alt+Tab sem crash | P1 | GATE-G4 |
| REQ-GFX-009 | Perda de dispositivo D3D12 resulta em recuperação ou encerramento limpo com diagnóstico, sem perda de dados do jogador já salvos | P1 | GATE-G4 |
| REQ-GFX-010 | O custo de cada melhoria gráfica é medido contra a linha de base e documentado | P1 | GATE-G4 e GATE-G5 |
| REQ-GFX-011 | O perfil não contém componentes nem símbolos específicos do VCS nem conteúdo de licença não comercial (CloudWorks) | P0 | GATE-G2 |
| REQ-GFX-012 | Marcadores projetados, retículo e efeitos de tela cheia permanecem corretos em todas as proporções suportadas | P1 | GATE-G4 |

---

## 11. Testes

| ID | Descrição | Tipo | Cobre |
|---|---|---|---|
| TEST-GFX-001 | Port dos testes GE do VCS (sprite, scissor, blend, matrizes, BBOX, clipping de profundidade, skinning, morph, iluminação, UV, culling, DXT, mips, formatos) para o fork | público (fixture sintética) | REQ-GFX-001 |
| TEST-GFX-002 | Lista GE sintética com comando desconhecido, bezier e stencil: verifica o contador e o log, sem crash | público (fixture sintética) | REQ-GFX-002 |
| TEST-GFX-003 | Comparação visual do menu, briefing e primeira missão contra capturas de referência locais, com a métrica e a tolerância fixadas em [10](10-testing.md) antes da execução | local (exige o jogo) | REQ-GFX-001 |
| TEST-GFX-004 | Redimensionamento contínuo da janela e troca janela ↔ borderless: aspecto preservado, sem vazamento de recursos | local (exige o jogo) | REQ-GFX-003, REQ-GFX-008 |
| TEST-GFX-005 | Alt+Tab 50 vezes em gameplay: sem crash; captura de input liberada ([07](07-input.md)) | local (exige o jogo) | REQ-GFX-008 |
| TEST-GFX-006 | Monitores com DPI de 100%, 150% e 200%: nitidez e coordenadas corretas | local (exige o jogo) | REQ-GFX-008 |
| TEST-GFX-007 | Perda de dispositivo simulada (ferramenta de depuração D3D12, como `ID3D12Device5::RemoveDevice`, em build de diagnóstico): recuperação ou saída limpa | público (fixture sintética com o probe D3D12 portado) e local | REQ-GFX-009 |
| TEST-GFX-008 | Cada PMF em 16:9, 16:10, 21:9 e 32:9: sem deformação; barras corretas | local (exige o jogo) | REQ-GFX-007 |
| TEST-GFX-009 | Círculo de calibração e elemento circular da HUD medidos em pixels em cada proporção: razão de eixos 1,00 ± tolerância fixada antes | local (exige o jogo) | REQ-GFX-004, REQ-GFX-006 |
| TEST-GFX-010 | Panorâmica lenta de câmera em mapa de campanha em 21:9 e 32:9: nenhum objeto some ou aparece nas bordas (pop-in) | local (exige o jogo) | REQ-GFX-004, REQ-GFX-005 |
| TEST-GFX-011 | Medição de custo por melhoria, conforme o §7 | local (exige o jogo) | REQ-GFX-010 |
| TEST-GFX-012 | Grep e verificação no build: ausência de `kVcs`, `CloudWorks`, `Project2DFX` e similares nos arquivos do perfil | público | REQ-GFX-011 |
| TEST-GFX-013 | Marcadores de objetivo e aliado e o retículo alinhados ao alvo 3D em cada proporção | local (exige o jogo) | REQ-GFX-012 |

---

## 12. Definition of Done do documento e da área

- SPIKE-GFX-001, SPIKE-GFX-002 e SPIKE-GFX-003 concluídos, com resultados anexados e ADR-0002 atualizado para "aceito".
- Requisitos REQ-GFX-001 a REQ-GFX-012 rastreados em [12](12-backlog-and-gates.md), cada um com teste associado em [10](10-testing.md).
- Nenhuma alteração no corpus gerado. Todo hook gráfico consta do registro de hooks da variante.


---

## 13. Implementação (2026-10-07)

### 13.1 SPIKE-GFX-002: projeção do SOCOM (RE estática do BOOT.BIN)

| Item | Medido |
|---|---|
| Função que monta toda projeção 3D | `0x088BAAB8` BuildPerspective(out=`$a0`, offset=`$a1`, fov=`$f12`, aspect=`$f13`, near=`$f14`, far=`$f15`) |
| Matriz | `M00 = cot(fov/2)`, `M11 = aspect·cot(fov/2)`: **FOV horizontal**; o vertical deriva do aspecto |
| Câmeras do jogo | Construtores em `0x08AA9ED0` e `0x08AB1360` gravam fov 70° (`0x3F9C61AB`) em +0x5C0 e aspecto 480/272 (`0x3FE1E1E2`) em +0x5C4; near 4, far 4096 |
| Proporção nativa | 480×272 = 1,7647 (não 16:9) |

### 13.2 Hor+ (estratégias A + C)

- **Projeção** (`host/socom_widescreen.inc`): o hook troca, só quando o aspecto recebido é o do PSP, `fov' = 2·atan(k·tan(fov/2))` e `aspect' = k·aspect`, o que dá `M00' = M00/k` e `M11' = M11` (FOV vertical preservado). Projeções com outro aspecto (render-to-texture) passam intactas. O zoom do scope muda o fov, então alarga coerentemente.
- **Alvo e apresentação:** `k = aspecto apresentado / (480/272)`, resolvido uma vez na inicialização (`active_widescreen_factor()`); a largura interna vira `480·escala·k` e a imagem é apresentada no aspecto largo.
- **HUD 2D:** a correção de retângulos do `ge_renderer.cpp` (derivada do WidescreenFixesPack, MIT) traz os draws 2D de volta ao quadro central 480:272 com o mesmo k; fundos de largura total continuam cobrindo a tela.
- **Marcadores projetados** (objetivos, nomes): o jogo os posiciona com o FOV original; a redução `x' = 240 + (x−240)/k` coincide exatamente com a posição na projeção alargada, então ficam sobre o alvo sem hook extra.
- **Overlay do host e ponteiro:** os painéis do PC são reduzidos com o mesmo k, e o ponteiro do mouse é convertido de volta (`x = 240 + (x'−240)·k`), então passar e clicar continuam certos.
- **Vídeos PMF:** o decodificador escreve o quadro no framebuffer exibido, sem lotes GE; depois de 4 vblanks sem GE a apresentação passa ao presenter, que decodifica a VRAM e, com a trava de aspecto (`display_window_set_aspect_lock`, ligada quando o framebuffer exibido é saída de vídeo), mostra 480:272 com barras. Verificado por inspeção do caminho de código; a captura `GSNAP` só cobre quadros GE e não registra vídeos.
- **Configuração:** `[Widescreen] Enabled`, `AspectRatio=auto|x:y` (1,2:1 a 4:1), também em OPTIONS → VIDEO / AUDIO (OFF / AUTO / 21:9 / 32:9; vale após reiniciar). `auto` usa o monitor (janela Auto, Desktop ou tela cheia) ou a janela Custom.

### 13.3 Janela, VSync, DPI, foco e perda de dispositivo

- **Janela** Auto (85% da área útil, centralizada, no aspecto do jogo), Custom ou Desktop; redimensionável; tela cheia sem bordas por Alt+Enter, F11 ou pelo menu.
- **VSync** (`Display.VSync`, também no menu): `Present(1, 0)`; desligado, `Present(0)` com tearing quando o swapchain permite.
- **DPI per-monitor v2** e caminhos longos pelo manifesto do executável (`host/resources/socom-ftb.manifest`).
- **Segundo plano:** `Display.RunInBackground=false` (padrão) pausa o jogo enquanto a janela não é a ativa (sem simulação nem áudio); o limitador reancora ao voltar.
- **Perda de dispositivo** (REQ-GFX-009): `DXGI_ERROR_DEVICE_REMOVED/RESET/HUNG` no Present vira parada limpa no vblank seguinte, com o motivo (`GetDeviceRemovedReason`) numa caixa de diálogo e no log. Saves e save states já gravados não são afetados. `PSPRECOMP_SIMULATE_DEVICE_LOST=<vblank>` exercita o caminho (TEST-GFX-007).

### 13.4 Medições (Core 7 150U + MX570 A)

Registradas em [10 §7](10-testing.md): 21:9 (fator 1,3222, alvo 1904×816) em menu, briefing, missão 1 com HUD, pausa, OPTIONS e VIDEO / AUDIO pelo mouse.

### 13.5 UI / DISPLAY: resolução de saída, escala interna e anti-aliasing (2026-10-07)

Menu principal → MODS → UI / DISPLAY: `RESOLUTION`, `FULLSCREEN` (ON/OFF, na hora; a mesma chave `Display.Fullscreen` de VIDEO / AUDIO e de Alt+Enter / F11), `INTERNAL RESOLUTION SCALE`, `ANTI-ALIASING`, `DRAW DISTANCE` (§13.7, desde 2026-12-14), `HUD STYLE` (só ORIGINAL nesta etapa), as seis linhas de `CROSSHAIR` ([08 §B6.2](08-hud-and-textures.md)), `APPLY`, `RESET UI / DISPLAY`, `BACK`. RESOLUTION, escala e AA ficam marcados com `<` até o APPLY; o RESET volta a Auto, janela, 3x, AA desligado, HUD e retículo originais. RENDER SCALE e MSAA saíram de OPTIONS > VIDEO / AUDIO.

**Arquitetura medida antes da mudança**
- O jogo desenha em 480×272 (stride 512). O backend DX12 cria um render target por endereço de framebuffer GE, todos no tamanho interno inteiro, fixado uma vez na criação do backend: `480·escala·k × 272·escala` (k = widescreen). Cor RGBA8 de amostra única (a que é amostrada), `msaa_color` com N amostras como RTV, depth D24S8 com N amostras; resolve por `ResolveSubresource`. O sample count é embutido nos PSOs.
- HUD (modo through) e overlay do host desenham no mesmo target, em coordenadas PSP mapeadas pela extensão lógica: o tamanho relativo da HUD não depende da escala; ela só fica mais nítida.
- A apresentação desenhava o target na janela com uma amostra por pixel (sem mips): um target maior que a janela era reduzido com aliasing. Não existia resolução de saída separada da janela; a tela cheia é borderless.
- Nada recriava targets em execução; os slots de RTV/DSV/SRV vêm de contadores que só crescem.

**Resolução de saída** (`[Display] OutputResolution`, `calculate_output_image_layout`)
- Auto mantém o comportamento anterior (a imagem é a janela). Com L×A, o quadro do jogo é encaixado numa imagem L×A e essa imagem é encaixada na janela, com o aspecto preservado. O mesmo cálculo serve ao renderer e ao ponteiro do mouse.
- Em janela, a janela assume L×A ao vivo (reduzida mantendo a forma se não couber na área útil; Auto volta ao modo de janela configurado), e a imagem é a própria janela. Em tela cheia, a imagem L×A é uma textura intermediária desenhada no monitor; ao sair da tela cheia a janela assume L×A.
- O swapchain continua do tamanho da janela; um swapchain L×A com `DXGI_SCALING_STRETCH` distorceria em monitores 16:10 ou 21:9.
- **Filtro de área** no passe de apresentação: quando a origem é maior que o destino, média de ⌈razão⌉ (até 8) amostras bilineares por eixo na área de cada pixel. É o que faz a escala interna funcionar como supersampling. Sem redução, a amostragem é a de antes, idêntica.

**Escala interna e anti-aliasing ao vivo** (`ge_gpu_backend_request_reconfigure`, `serve_display_reconfigure`)
- 1x é a resolução original (480×272×k); 2x a 4x multiplicam largura e altura. ANTI-ALIASING ON é MSAA 4x (o fallback já existente reduz se o adaptador não suportar). Os dois são independentes; combinam em qualquer ordem.
- O APPLY grava o `settings.ini` e pede a reconfiguração, executada no fim do vblank, depois do present, com o GE ocioso, **só fora de missão** (sem jogador local). Um pedido feito durante a missão (só possível pelo `DISPLAYCFG` de teste) espera o front end.
- A reconfiguração espera a GPU; cria todos os recursos novos num conjunto provisório (falha de alocação ou orçamento de vídeo insuficiente: mantém os antigos e responde `SAVED - RESTART THE GAME TO APPLY`); copia o conteúdo de cada target já usado para o novo (esticado; imagens offscreen em cache não voltam pretas); troca os recursos **nos mesmos slots** de descritor; limpa o cache de PSOs; recria o readback de diagnóstico.
- Alpha-to-coverage não foi ligado ([12](12-backlog-and-gates.md)).

**HUD e retículo:** continuam em coordenadas PSP, no mesmo target; o tamanho na tela segue a saída e não a escala interna (medido abaixo). Em 1x o ponto central do retículo sai com o arredondamento de pixel do próprio PSP (2–3 px a 480×272), mais fino que em 2x+.

**Medições** (Core 7 150U + MX570 A, missão 1 a partir do START, 10 s andando, girando e atirando; [10 §7](10-testing.md))

| Caso | Interno | Saída | Quadro mediano / p95 | vblanks/s |
|---|---|---|---|---|
| 1x, AA off | 480×272 | 1280×720 | 16,5 / 18,7 ms | 60 |
| 2x, AA off | 960×544 | 1280×720 | 16,5 / 18,9 ms | 60 |
| 3x, AA off (sem readback) | 1440×816 | 1280×720 | 16,5 / 20,6 ms | 60 |
| 4x, AA off (sem readback) | 1920×1088 | 1280×720 | 16,5 / 18,4 ms | 60 |
| 4x, AA on (sem readback) | 1920×1088 MSAA 4 | 1280×720 | 16,5 / 18,8 ms | 60 |
| Teste C: 4x, AA on, Dot (sem readback) | 1920×1088 MSAA 4 | 2560×1440 (imagem intermediária) | 16,4 / 19,3 ms | 60 |

- Com `PSPRECOMP_DX12_GE_READBACK=1` (diagnóstico: cópia do target inteiro e espera pela GPU a cada quadro), 4x cai para 51–53 vblanks/s e o teste C para 45–49; sem readback, como o jogador roda, todos mantêm 60. O relógio do guest acompanha o tempo real ([06](06-timing-and-60fps.md)); se a simulação é de passo fixo ou por delta não foi determinado, então uma GPU que não sustente 60 vblanks/s na escala escolhida pode desacelerar o jogo: nessa máquina 4x ainda cabe.
- Caixas da HUD na mesma saída 1280×720 (arma/munição e nomes do esquadrão) iguais em 1x, 2x, 3x, 4x, com e sem AA, a menos de 2 px.
- 62 reconfigurações seguidas (escala 1–4 × AA): RTV 2, DSV 2 sem crescer; memória do processo de volta a 535 MB.

**Limitações:** vídeos PMF (sem GE) continuam pelo apresentador de reserva, na janela inteira; a captura `GSNAP` mostra o target interno e a `OSNAP`, a imagem final; com widescreen AUTO, o k é resolvido na partida pela resolução de saída, então trocar a RESOLUTION para outro aspecto com widescreen ligado só corrige o k depois de reiniciar.

### 13.6 Contador de desempenho (FPS COUNTER, F9) e benchmark (2026-12-14)

**Uso**
- `[Display] ShowFPS = Off | Fps | Full`. Os valores antigos `true`/`false` são lidos como `Fps`/`Off`. Menu: OPTIONS > VIDEO / AUDIO > FPS COUNTER (OFF, FPS, FULL).
- Atalhos (só com a janela em foco; o `KEY F9` do canal de controle segue o mesmo caminho):
  - **F9** alterna OFF → FPS → FULL e grava o modo como o menu;
  - **Shift+F9** inicia e para um benchmark.
- **FPS** mostra só a taxa de quadros do jogo: verde a partir de 55, amarelo a partir de 30, vermelho abaixo.
- **FULL** acrescenta:
  - `1% LOW` e `MAX`;
  - `CPU` e `PRESENT` em ms por quadro;
  - `DRAWS` e `TRIANGLES` por quadro;
  - tamanho 3D interno, MSAA e `DRAW DIST`.

**Medição** (`note_performance_vblank` no HLE de vblank; `host/socom_performance.cpp`, sem GE nem janela, testável)
- Uma amostra por **quadro do jogo**: quadro GPU novo ou present do caminho de software. Um quadro GPU apenas mantido na tela não conta.
- O intervalo entre dois presents é o tempo de quadro:
  - **CPU**: do fim da espera do limitador ao início da apresentação, isto é, o código traduzido do jogo e as listas GE;
  - **PRESENT**: painéis do host, overlay, montagem do quadro e present.
- O quadro seguinte a uma pausa em segundo plano ou a um `LOADSTATE` não entra (o limitador se reancora): o intervalo dele não é tempo de quadro.
- `FPS`, `MAX` e as médias cobrem janelas de 0,5 s. `1% LOW` = 1000 / p99 do tempo de quadro (posto mais próximo) nos últimos 600 quadros. `DRAWS` e `TRIANGLES` são as diferenças por quadro de `game_draw_calls` e `game_triangles` do backend, lidas só em FULL ou com benchmark ativo.
- **Posição:** canto superior esquerdo da tela, desenhado no mesmo target dos painéis e por baixo deles. O layout é em unidades de tela: com Hor+ (fator k), x vai para x/k. O texto fica no canto, com a proporção certa, e não no quadro central da HUD.

**Benchmark** (Shift+F9 ou `BENCH START|STOP` no canal de controle)
- Grava todo quadro do jogo até ser parado, no máximo 1 h (216.000 quadros), em `logs\benchmark-<data>-<hora>.csv`. Colunas: `frame,time_s,frame_ms,cpu_ms,present_ms,draws,triangles`.
- O resumo `AVG … FPS  1% LOW …  MAX … MS` aparece num aviso, no stderr (`[bench]`) e no log do jogador. Durante a gravação, o canto mostra `BENCHMARK N S - SHIFT+F9 STOPS`, mesmo com o contador desligado.
- `DISPLAYCFG fpscounter=off|fps|full` grava o modo, como o menu.

**Medições** (Core 7 150U + MX570 A; [10 §7](10-testing.md)): ver a tabela da §13.7, feita com este benchmark.

### 13.7 Draw distance (MODS > UI / DISPLAY > DRAW DISTANCE, 2026-12-14)

**Engenharia reversa** (medida em execução e por leitura estática do corpus)
- O objeto de ambiente de cada missão guarda a visão da fase em env+0x1A8: near, far, far2, início do fog, fim do fog (p323: 4, 800, 800, 300, 800). Leitores:
  - a câmera (0x08D55110) lê o próprio ambiente a cada quadro: 0x08AA1C8C grava câmera+0x5C0 (fov de env+0x1A0 × 2), +0x5C8 (near) e +0x5CC (far2);
  - o fog da câmera (+0x9C / +0xA0) acompanha o início e o fim do fog (PEEKF depois da escala);
  - com os quatro valores multiplicados, a fase desenha mais objetos (torre de vigia, palmeiras, ilha de pedra na p323; draws médios 425 em 1X e 501–538 em 3X), não só um céu mais limpo.
- 0x0880A254(origem, bloco) copia os campos de visão para um bloco (disassembly):
  - bloco+0x00..+0x0F ← origem+0x160; +0x10/+0x14 ← +0x1A0/+0x1A4;
  - +0x18/+0x1C/+0x20 ← near, far, far2 (+0x1A8..+0x1B0); +0x28/+0x2C ← início e fim do fog (+0x1B4/+0x1B8);
  - +0x24 recebe os bits 29–31 das flags de +0x1DC; +0x30..+0x3C ← +0x1BC, +0x1CC, +0x1D0, +0x2C0.
- Chamadas de 0x0880A254:
  - 0x08936FD0 na **inicialização da missão** (retorno 0x08936FDC, bloco 0x08D09F90), seguida da marca de inicializado em s3+0x3431;
  - 0x0893705C **a cada quadro** (bloco 0x08D09FD0);
  - o invólucro 0x0880A350(obj), que copia obj → obj+0x1E0;
  - 0x0889ED34, que copia outro objeto para 0x08D6E1B0.
- 0x0880A36C (por quadro, com os dois blocos) devolve ao ambiente só env+0x1A0/+0x1A4/+0x1CC/+0x1D0/+0x1DC/+0x2C0, +0x2C4..+0x2DC e +0x334..+0x364, nunca far nem fog. Por isso nada se acumula.
- Os valores chegam com os dados da fase por um caminho que escreve na RAM sem passar pelos stores vigiados: uma vigia de escrita (`PSPRECOMP_WATCH_WRITE`) em env+0x1AC durante a carga da p323 só registrou o alocador.
- Experimentos com `POKEF`:
  - far 3200 no ambiente: a câmera passou a 3200 no quadro seguinte e a geometria distante apareceu;
  - os dois blocos em 3200 e o ambiente em 800: a câmera ficou em 800.

**Implementação** (`host/socom_draw_distance.inc`)
- Gancho em 0x0880A254 que só age quando `$ra` = 0x08936FDC, isto é, uma vez por início de missão. Antes da cópia original, multiplica far, far2, início e fim do fog do ambiente pelo fator.
- O bloco do início da missão e todas as cópias por quadro recebem os mesmos valores. Nada se multiplica de novo por quadro, e um save state guarda a fase já escalada.
- Um registro no host (endereço do ambiente, originais e valores gravados) faz um início repetido sobre o mesmo ambiente escalar a partir dos originais. Um teto de 50.000 unidades segura qualquer escala acidental em cadeia.
- Cada início registra no stderr e no log do jogador, por exemplo: `[draw-distance] mission start env=0x0943D860 factor=3 far=800->2400 far2=800->2400 fog=300..800->900..2400`.

**Configuração:** `[Rendering] DrawDistance` de 1 a 8 (aceita `Original` e sufixo `x`).
- Menu: ORIGINAL, 2X, 3X, 4X, 6X, 8X, gravado na hora e usado **a partir do próximo início de missão** (o menu fica no menu principal).
- Padrão: **8**, desde a 0.71.0, a pedido do usuário (2026-12-14). DEL volta ao padrão; RESET UI / DISPLAY também.
- `DISPLAYCFG drawdistance=N`.

**Medições** (p323; sessões novas por rodada, New Campaign + `PSPRECOMP_TEST_MISSION`; o mesmo roteiro de 16 s de andar, girar e atirar com o benchmark; 1280×720, escala 3, MSAA 4; notebook Core 7 150U + MX570 A)

| Fator | far / fog da p323 | Rodadas | FPS médio | 1% low | CPU média por rodada | Draws (média) | Triângulos (média) |
|---|---|---|---|---|---|---|---|
| 1X (original) | 800 / 300..800 | 1 | 59,9 | 49,7 | 6,25 ms | 425 | 13,9K |
| 2X | 1600 / 600..1600 | 1 | 59,9 | 47,2 | 6,05 ms | 487 | 14,4K |
| 3X | 2400 / 900..2400 | 3 | 59,6–59,8 | 43,5–48,6 | 6,95 / 8,41 / 9,96 ms | 501–538 | 14,8K–18,4K |
| 4X | 3200 / 1200..3200 | 2 | 59,6–59,9 | 42,8–51,5 | 8,32 / 9,03 ms | 517–548 | 16,5K–19,1K |
| 8X (padrão) | 6400 / 2400..6400 | 1 | 59,8 | 48,6 | 8,49 ms | 547 | 16,1K |

- Todos os fatores mantêm ~60 FPS nesta máquina. Com mais objetos, o código do jogo gasta mais: cerca de 6 ms por quadro em 1X e 2X, cerca de 8,5 ms de 3X a 8X.
- Entre rodadas iguais, a CPU média variou até 3 ms (3X: 6,95 a 9,96). As diferenças entre 3X, 4X e 8X ficam dentro desse ruído.
- Primeiro o padrão foi 3, escolhido pela imagem: a cena distante já aparece (ilha, palmeiras, torre), e a névoa ainda cobre parte dos paredões de limite, que ficam mais nítidos de 4X para cima.
- A pedido do usuário, o padrão passou a ser 8, o máximo (0.71.0). Com isso, os paredões ficam visíveis por padrão; ORIGINAL ou um fator menor os escondem de novo.
- Três rodadas (3X `dd3r2` e `dd3r3`, 4X `dd4r2`) rodaram junto com uma busca pesada em disco na mesma máquina e tiveram picos de até 792 ms. Ficaram fora da tabela.
- A primeira rodada da p331 (`dd3_p331`) e a da p313 rodaram durante uma compilação. Para a p331, vale a repetição (`dd3b_p331`).
- **As 14 missões em 8X** e o desempenho da p331 em 8X: ver [10 §7](10-testing.md) (validação da 0.71.0).
- **Outras fases em 3X:** p331, p313, p341 (porto, noite) e p343 (neve, noite) iniciaram com far e fog escalados a partir dos valores de cada fase. A p331 tem fog 300..780; a p343 tem far 650 e fog 300..640. Imagens sem artefato.
- **Reinícios em 3X** (sessão `captures/ddrestart`):
  - `LOADSTATE 0` (o START da missão) manteve 2400 / 900..2400;
  - REPLAY MISSION do relatório de falha e RESTART MISSION do menu de pausa recarregam a fase e registram um início novo (originais 800 → 2400).
  - Nenhum caso escalou duas vezes.

**Limitações**
- A névoa do PSP escondia o contorno das fases. Com o fator maior, os paredões de limite (geometria real da fase, de textura simples) aparecem: na p323 já se veem em 2X, com névoa, e nítidos em 8X, como uma parede cinza com o topo contornado. ORIGINAL devolve o visual do PSP.
- Um save state guarda a distância com que foi gravado: carregar um estado antigo, feito com outro fator, mantém o fator dele até o próximo início de missão. O START de cada missão é refeito a cada início.
- O efeito na percepção da IA não foi medido. O gancho só muda os campos de visão do ambiente, e a IA não foi rastreada até eles.
- Numa rodada (3X, `captures/ddturn3`), o roteiro de tiros terminou em MISSION FAILURE antes do fim do benchmark: os triângulos dos últimos 2 s caíram para 2,6K, a tela de relatório. Nas outras rodadas conferidas, os últimos 2 s mostram jogo (6K a 38K triângulos). A causa não foi investigada; o roteiro atira às cegas, perto do esquadrão. A tabela não usa essa rodada.

