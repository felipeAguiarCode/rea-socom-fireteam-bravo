# 🧩 08 — Texturas externas e controle individual da HUD

Status: **implementado** (parte A em §A12; parte B em §B2.1 e §B6.1) · Data: 2026-10-05, revisão 2026-10-07 · Base: PSPRecomp `f6e7d41` · Variante: `ucus98615_v101` (UCUS-98615 v1.01)

Relacionados: [02-architecture](02-architecture.md) · [03-reverse-engineering](03-reverse-engineering.md) · [05-graphics-and-widescreen](05-graphics-and-widescreen.md) · [09-modding](09-modding.md) · [10-testing](10-testing.md) · [12-backlog-and-gates](12-backlog-and-gates.md) · [ADR-0002](adr/ADR-0002-backend-grafico.md) · [ADR-0005](adr/ADR-0005-identificacao-hud.md) · [ADR-0006](adr/ADR-0006-pipeline-texturas.md) · [ADR-0007](adr/ADR-0007-extensoes-aot-mods.md) · [ADR-0008](adr/ADR-0008-distribuicao-proveniencia.md) · [ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md)

> **Dois sistemas independentes.** A substituição de texturas (parte A) e a visibilidade semântica da HUD (parte B) compartilham só a identificação de texturas como insumo. Desligar um elemento da HUD **não** é implementado com textura transparente.
>
> Nada foi implementado ou testado. Os elementos de HUD listados são **candidatos a confirmar**, e os formatos `UI/*.ZDB` e `*.TEX` **não foram decodificados**. APIs e schemas abaixo são **propostas**.

---

## 0. Evidência comum (inspecionado)

| Item | Evidência | Relevância |
|---|---|---|
| Descritor de draw do backend com formato, dimensões, mips, CLUT, scissor, through-mode, blend, alpha, depth e fog | `profiles/vcs/host/ge_gpu_backend.hpp:17-114` (`GeGpuDrawDescriptor`) | Base da identificação de texturas e do classificador de HUD |
| Checksum dos bytes da paleta (`clut_checksum`), motivado por paletas trocadas no mesmo endereço | `ge_gpu_backend.hpp:40-47` | Mostra que o endereço sozinho **não** identifica uma textura |
| Assinatura de conteúdo (`texture_content_signature`) **fora** da chave do cache | `ge_gpu_backend.hpp:48-52` | O cache atual é por endereço e layout, adequado para cache e **inadequado** para ID de substituição |
| Chave do cache D3D12 = hash de endereço, larguras, alturas, formato e endereço/formato da CLUT | `profiles/vcs/host/ge_gpu_backend_dx12.cpp:339-359` (`texture_key`) | Precisa de uma chave paralela por conteúdo |
| Limites de cache LRU (`TextureCacheEntries` 256..32768, `TextureCacheMB` 32..2048) | `profiles/vcs/host/vcs_config.cpp:355-361`; `ge_gpu_backend_dx12.cpp:2463-2481` | Modelo de limites a herdar |
| PRIM executado em `execute_ge_list` → `render_ge_primitive` | `profiles/vcs/host/vcs_profile.cpp:4419`; `ge_renderer.cpp:4003` | Ponto de integração do lookup de substituição e da supressão de HUD |
| Heurística 2D de HUD para widescreen (port do GTAVCS.WidescreenFix, MIT) | `profiles/vcs/host/ge_renderer.cpp:4814-4890` | Exemplo de heurística **ajustada ao VCS**; não serve ao SOCOM sem RE |
| Conteúdo de UI no disco: `PSP_GAME/USRDIR/RUN/UI/*.ZDB` (30 arquivos, 12,4 MB) e `RUN/*.TEX` (1) | Inventário da ISO ([00-feasibility](00-feasibility.md)) | Candidatos a fonte das texturas de HUD; formato **desconhecido** |

---

# Parte A — Substituição de texturas

## A1. Objetivo, escopo e não objetivos

- **Objetivo:** permitir que packs locais substituam texturas do jogo, inclusive da HUD, por imagens PNG de maior resolução, com fallback seguro para o original.
- **Escopo:**
  - captura (dump) local;
  - ID estável;
  - manifesto de substituição;
  - descoberta de packs (via [09-modding](09-modding.md));
  - carregamento assíncrono e cache;
  - fallback;
  - hot reload opcional.
- **Não objetivos:**
  - compatibilidade direta com packs do PPSSPP ou do PCSX2 (só com adaptador futuro e testes);
  - formatos comprimidos (DDS/BCn/KTX2) no v1, que serão avaliados depois por necessidade e licença;
  - upscale por IA;
  - edição de modelos 3D.

## A2. Identificação estável (SPIKE-TEX-001 valida)

A identidade é calculada **sobre o conteúdo**, nunca só sobre o endereço guest:

```text
tex_id  = H64( formato_GE, largura, altura, buffer_width, swizzled, nível_mip,
               bytes efetivamente amostráveis do nível (respeitando stride/padding) )
clut_id = H64( clut_format, clut_shift, clut_mask, clut_start,
               bytes da paleta no intervalo efetivamente indexável )        # só formatos indexados
key     = "<fmt>-<W>x<H>-<tex_id>[-<clut_id>][#<sub>]"
```

- **`#<sub>`** é um sub-recurso opcional para atlas: o retângulo UV efetivo arredondado à grade do atlas, usado **apenas** quando o manifesto pede substituição parcial.
- **Padding e stride:** só entram no hash os texels dentro de `largura × altura`. O padding de `buffer_width` é ignorado para não variar com lixo de memória.
- **Mipmaps:** cada nível tem ID próprio. O pack pode fornecer só o nível 0, e então os mips são gerados no host.
- **Memória reutilizada:** a mesma região recarregada com outro conteúdo gera outro ID, pois a assinatura de conteúdo é recalculada quando muda. Isso reaproveita a ideia do `texture_content_signature` (`ge_gpu_backend.hpp:48-52`).
- **Colisões:** com H64 a chance é baixa, mas não nula. O dump registra `(key, dimensões, formato)`, e na carga uma divergência de dimensões ou formato rejeita a entrada com diagnóstico.
- **Custo:** o hash só é calculado no upload ou refresh de textura (eventos já detectados pelo cache), nunca a cada draw.
- **Algoritmo:** função de 64 bits implementada no perfil, ou o SHA-256 do core (`include/psprecomp/sha256.hpp`) truncado para nomes de dump. A escolha final fica no ADR-0006 após medir o custo. **Sem nova dependência.**

## A3. Dump local

- É acionado por config ou atalho de diagnóstico e grava PNG + JSON por `key`.
- Pasta: `%LOCALAPPDATA%\SOCOM-FTB\<variant_id>\captures\textures\` (usuário) ou `profiles/socom_ftb/captures/` (desenvolvimento, já ignorada pelo `.gitignore` do kit).
- Os dumps são **conteúdo comercial derivado**: nunca entram em `dists/`, na CI pública ou em relatórios enviados ([ADR-0008](adr/ADR-0008-distribuicao-proveniencia.md)).
- A duplicação é evitada por `key`, com limite de quantidade e de bytes por sessão.

## A4. Manifesto de substituição (proposto)

```json
{
  "schema_version": 1,
  "pack_id": "example.hd_ui",
  "variant": "ucus98615_v101",
  "entries": [
    { "key": "<fmt>-<W>x<H>-<tex_id>-<clut_id>", "file": "ui/xyz.png", "alpha": "straight" },
    { "key": "<fmt>-<W>x<H>-<tex_id>#<sub>",     "file": "ui/xyz_part.png" }
  ],
  "limits": { "max_side_px": 4096, "max_scale": 8 }
}
```

- A escala é derivada de `png.width / largura_original`. A escala deve ser inteira ou racional consistente nos dois eixos; caso contrário, a entrada é rejeitada.
- A proporção do PNG precisa ser igual à da textura original, ou a entrada é rejeitada.

## A5. Carregamento, cache, alta resolução e alpha

- **Decodificação PNG via WIC** (Windows Imaging Component, componente do sistema; [ADR-0006](adr/ADR-0006-pipeline-texturas.md)), em thread de trabalho. O upload para D3D12 acontece em ponto seguro do frame.
- **UVs e layout inalterados:**
  - em modo 3D (UV normalizado) basta trocar o recurso;
  - em **through-mode (2D)** as coordenadas de textura do GE são **em texels**, então o backend deve normalizar pelo tamanho **original**, não pelo da substituta;
  - este é o ponto de maior risco de "HUD deslocada" e precisa de teste dedicado (TEST-TEX-004).
- **Alpha:** preservar alpha *straight* e a convenção de composição do draw original (blend e alpha test do `GeGpuDrawDescriptor`). Não pré-multiplicar implicitamente.
- **Filtragem:** respeita os estados min/mag/mip do draw; a escala maior não muda o filtro escolhido pelo jogo.
- **Limites (propostos, configuráveis):** lado ≤ 4096 px, escala ≤ 8×, orçamento de VRAM por pack e global, número máximo de entradas por pack. Excedeu → entrada ignorada com aviso.
- **Cache:** LRU separado do cache de texturas originais. Uma substituta só é destruída depois da fence do último frame que a usou.

## A6. Hot reload (opcional, P2)

- Desligado por padrão.
- Quando ligado: detectar mudança de arquivo, decodificar em segundo plano e trocar no início do próximo frame.
- O recurso antigo só é liberado após a fence. Nada de stall no thread de render.

## A7. Estados de erro e fallback

| Situação | Comportamento |
|---|---|
| Pack com manifesto inválido | Pack desativado e aviso no log e na UI; jogo segue com originais |
| PNG corrompido ou além dos limites | Entrada ignorada com aviso e original usado |
| Proporção ou dimensões divergentes | Entrada rejeitada com diagnóstico |
| Variante incompatível | Pack inteiro desativado ([09-modding](09-modding.md)) |
| Falta de memória | Despejo LRU de substitutas; persistindo, desativa o pack e volta aos originais |

**Nenhuma dessas situações pode causar crash.**

## A8. Pontos de integração

- **Cálculo de `key`:** no caminho de upload ou refresh do cache D3D12 (`ge_gpu_backend_dx12.cpp:2448-2531`, que vira fork no perfil).
- **Lookup por draw:** via `texture_cache_key_hint` estendido com a `key` de conteúdo (`ge_gpu_backend.hpp:57`).
- **Rasterizador de software** (`ge_renderer.cpp`): substituição **não suportada** no v1. Fica documentado como limitação do caminho de fallback.

## A9. Riscos

| Risco | Mitigação |
|---|---|
| Hash por upload pesa em streaming de mapas | Medir em SPIKE-TEX-002; hash incremental ou amostral só se medido e testado |
| Texturas animadas ou de render-to-texture (framebuffers usados como textura) | Excluir render targets do dump e da substituição (detecção pelo backend) |
| Atlas compartilhado entre HUD e mundo | Substituição por `#<sub>` e testes com atlas |
| UVs em texels no through-mode | TEST-TEX-004 obrigatório antes do G6 |

## A10. Requisitos

| ID | Requisito | Prioridade | Gate |
|---|---|---|---|
| REQ-TEX-001 | ID estável por conteúdo, formato, dimensões, paleta e sub-recurso (não só endereço) | P1 | GATE-G6 |
| REQ-TEX-002 | Dump local de texturas, nunca distribuído | P1 | GATE-G6 |
| REQ-TEX-003 | Manifesto de substituição versionado, com descoberta de packs | P1 | GATE-G6 |
| REQ-TEX-004 | PNG com alpha via WIC; maior resolução sem alterar UV ou layout | P1 | GATE-G6 |
| REQ-TEX-005 | Limites de tamanho, memória e quantidade; pack inválido → aviso e fallback, sem crash | P1 | GATE-G6 |
| REQ-TEX-006 | Hot reload opcional em ponto seguro, sem destruir recursos em uso | P2 | GATE-G6 |
| REQ-TEX-007 | Substituição de texturas da HUD pelo mesmo pipeline | P1 | GATE-G6 |

## A11. Critérios de aceite e Definition of Done

- Mesma textura → mesmo ID em duas sessões e em mapas diferentes. Conteúdo diferente no mesmo endereço → IDs diferentes.
- Substituta 4× em textura de HUD 2D e em textura de mundo 3D, sem deslocamento de UV nem halo de alpha (comparação de captura).
- Pack corrompido não derruba o jogo.
- **DoD:** schema publicado em `config/schemas/` (G6); testes TEST-TEX verdes; seção "Limitações" atualizada.

## A12. Implementação (2026-10-07)

Código em `host/socom_texture_packs.{hpp,cpp}`, ligado no único ponto de upload de textura do backend D3D12 (`prepare_texture_upload`).

- **ID por conteúdo** (REQ-TEX-001): FNV-1a de 64 bits do nível base **decodificado** em RGBA8 (portanto já com a paleta aplicada), mais largura e altura. Nome do arquivo: `<largura>x<altura>_<16 hex>.png`. Mesma imagem, mesmo nome em qualquer sessão, missão ou endereço; paleta animada gera IDs distintos, como deve. O custo só existe quando há pack ou dump ativo; sem eles o caminho de upload não muda.
- **Dump** (REQ-TEX-002): `[Textures] Dump=true` (ou `PSPRECOMP_TEXTURE_DUMP=1`) grava cada textura nova uma vez em `%LOCALAPPDATA%\SOCOM-FTB\<variante>\textures\dump\`, numa thread própria, via WIC. Os dumps são conteúdo do jogo: ficam na máquina do jogador e o publicador recusa qualquer PNG fora da allowlist.
- **Substituição** (REQ-TEX-003/004/007): PNG do mesmo nome em `textures\replacements\` (qualquer profundidade) ou no `textures\` de um mod ativo, na ordem de carga (o último vence; a pasta do jogador vence os mods). Qualquer resolução com a mesma proporção (tolerância de 1 px); os mips são gerados por filtro de caixa 2×2 no número de níveis da textura original. UVs normalizados pelo tamanho **original**, então 2D (through-mode) e 3D não se deslocam. Alpha reto, sem pré-multiplicação.
- **Limites e falhas** (REQ-TEX-005): PNG ilegível, acima de 8192 px ou 64 MiB, ou com outra proporção → recusado uma vez no log, original usado, sem crash.
- **Orientação:** algumas texturas são guardadas invertidas pelo próprio jogo (ex.: o logo do título); o dump reflete a memória, e a substituição deve manter a orientação do dump.
- **Fora do v1:** hot reload (P2), rasterizador de software (fallback de diagnóstico), sub-retângulos de atlas (`#<sub>`). O manifesto JSON do §A4 foi substituído pela convenção de nome, que identifica sem ambiguidade a textura e o tamanho.

---

# Parte B — Visibilidade semântica da HUD

## B1. Objetivo, escopo e não objetivos

- **Objetivo:** ligar e desligar **cada elemento** da HUD individualmente, removendo todas as suas subpartes visuais **sem** alterar a lógica do jogo.
- **Escopo:**
  - inventário real;
  - IDs estáveis;
  - identificação por elemento;
  - supressão de desenho;
  - config `visible`;
  - presets;
  - UI com estado de suporte por elemento.
- **Não objetivos:**
  - mover, escalar ou reancorar elementos no v1 (extensões priorizadas em B7);
  - esconder um atlas inteiro;
  - textura transparente global;
  - retângulo preto por cima;
  - alterar menus de sistema da UI nativa.

## B2. Inventário (SPIKE-HUD-001)

**Fontes:**
- **execução:** captura de listas GE por frame em situações de missão, classificando os draws do passe 2D/UI;
- **disco:** `UI/*.ZDB` (30 arquivos) e `*.TEX`, após decodificação (estado **desconhecido**);
- **RE:** funções de desenho de HUD no BOOT.BIN (SPIKE-HUD-002).

**Candidatos a investigar.** Nenhum está confirmado; todos têm estado **desconhecido**. Esta é a tabela modelo que o SPIKE preenche:

| ID proposto | Função visual (hipótese) | Subpartes | Condição de exibição | Método de identificação | Hook / ponto de desenho | Suporte | Testes |
|---|---|---|---|---|---|---|---|
| `health` | Vida/estado do jogador | a inventariar | a inventariar | a definir | pendente | desconhecido | TEST-HUD-001/002 |
| `ammo` | Munição | a inventariar | a inventariar | a definir | pendente | desconhecido | TEST-HUD-001/002/004 |
| `weapon` | Arma selecionada | a inventariar | a inventariar | a definir | pendente | desconhecido | TEST-HUD-001/002 |
| `crosshair` | Retículo | a inventariar | a inventariar | a definir | pendente | desconhecido | TEST-HUD-001/002 |
| `radar` | Radar/mapa | a inventariar | a inventariar | a definir | pendente | desconhecido | TEST-HUD-001/002 |
| `compass` | Bússola | a inventariar | a inventariar | a definir | pendente | desconhecido | TEST-HUD-001/002 |
| `objectives` | Objetivos | a inventariar | a inventariar | a definir | pendente | desconhecido | TEST-HUD-001/002 |
| `markers` | Marcadores projetados | a inventariar | a inventariar | a definir | pendente | desconhecido | TEST-HUD-001/002 |
| `squad_status` | Status do companheiro | a inventariar | a inventariar | a definir | pendente | desconhecido | TEST-HUD-001/002 |
| `orders` | Ordens | a inventariar | a inventariar | a definir | pendente | desconhecido | TEST-HUD-001/002/004 |
| `context_messages` | Mensagens contextuais | a inventariar | a inventariar | a definir | pendente | desconhecido | TEST-HUD-001/002 |
| `subtitles` | Legendas | a inventariar | a inventariar | a definir | pendente | desconhecido | TEST-HUD-001/002/006 |
| `damage_indicators` | Indicadores de dano | a inventariar | a inventariar | a definir | pendente | desconhecido | TEST-HUD-001/002 |

Elementos que não existirem no jogo saem da tabela. Elementos reais não previstos entram com novo ID. **Os IDs são estáveis entre versões:** renomear exige migração de schema.

### B2.1 Inventário real (RE em 2026-10-06, BOOT.BIN `ucus98615_v101`)

A HUD é um conjunto de módulos C++ estáticos (`CHUD Module` com nome `HMOD <x>`) no `.bss`, pertencentes ao `CHUD Root` (objeto 0x08D58290, vtable 0x08C5AA74). O construtor de cada módulo grava `this+4` = nome e `this+8` = vtable.

Todo módulo tem a mesma vtable base, com pares GCC-2 (delta, função):

| Slot | Papel |
|---|---|
| 1 | Init (chamado pelo root, método 1) |
| 2 | Reset (root, método 2) |
| 3 | **Show** |
| 4 | **Hide** |

A cada quadro, a lógica de estado da HUD (unidade 0x08937xxx) consulta `0x08935B8C(root, id)` e chama Show ou Hide em cada módulo; ambos só fazem `SetVisible(1/0)` no widget da UI (vtable +88).

| Opção | Módulo | Objeto | Show | Hide |
|---|---|---|---|---|
| Minimapa (radar) | `HMOD Compass` | 0x08D5867C | 0x0893F7CC | 0x0893F808 |
| Mira | `HMOD Reticule` | 0x08D588A0 | 0x0894578C | 0x089457C8 |
| Barras de vida | `HMOD TeamInfoBox` | 0x08D584D0 | 0x08958638 | 0x089586BC |
| Nomes | `HMOD HaloNames` | 0x08D59D10 | 0x08941564 | 0x089415C4 |
| Objetivos (marcadores 3D) | `HMOD 3DIndicator` | 0x08D58A00 | 0x08938D0C | 0x08938D14 |
| Arma (arma, munição, carregadores) | `HMOD WeaponInfoBox` | 0x08D58634 | 0x0895AAF8 | 0x0895AB88 |
| Avisos de interação (portas, itens) | `HMOD Actions` | 0x08D58980 | 0x0893B8F8 | 0x0893B9AC |

Desligar um elemento é só visual. O Show/Hide desses módulos apenas chama `SetVisible` nos widgets (o Hide de `HMOD Actions` não grava estado nenhum, conferido na desmontagem), então com INTERACT POPUPS em OFF as portas continuam abrindo com o botão de interagir.

Outros módulos, ainda sem toggle:
- MessageWindow (rádio);
- AutoTarget, Breath, Scopes, Threats, Timers, TCM, TACMAP, Scoreboard, PSP Icons, Fader, GameUpdate Window, MPInfoBox e Update Notification.

**Implementação (`host/socom_hud_options.inc`):**
- **Supressão:** o `Show` de um elemento desligado executa o `Hide` do próprio módulo. Nada é pulado no meio de um desenho, e as demais regras de visibilidade continuam sendo do jogo. Ao desligar no menu, o `Hide` é chamado na hora por uma chamada aninhada ao código guest.
- **Menu de pausa nativo** (`HMOD Pause Menu`, objeto 0x08D58D00):
  - 7 registros (id, label, widget, flags), com seleção em `this+128`; a UI tem widgets para os slots 0..5;
  - as seis linhas viram RESUME | **SAVE GAME** (id 1) | **LOAD GAME** (id 2) | RESTART | ABORT | **OPTIONS** (id 5). Os ids 1 e 5 não têm uso no jogo;
  - o id 2 era a inversão vertical do analógico (`GetValue` 0x08943778 mostra NORMAL/INVERTED a partir do float 0x08C2DFD4, 1.0 = NORMAL; o `Select` nega o float e grava no perfil). Ela passou para OPTIONS → LOOK (PAD), que roda o `Select` original do id 2 numa chamada guest aninhada, na leitura do pad; o `GetValue` do id 2 devolve 0;
  - hooks: `GetLabel` 0x089436D4, `GetValue` 0x08943778, `Select` 0x08943B04, `Show` 0x08943968 e `Hide` 0x08943974;
  - **TeamInfoBox** (0x08D584D0) com Second Operator OFF ([09 §14.4](09-modding.md)):
    - +0xB4 (ator do slot 1) é zerado, e a atualização nativa esconde barra e ícones;
    - o rótulo do slot (+0xB0 → objeto estático 0x08C371A0, RGBA em +0x60) fica com alpha 0, restaurado ao religar. Zerar o comprimento do texto não esconde o nome.
  - cada item novo abre um painel do host sobre o jogo pausado: OPTIONS (HUD ELEMENTS, CONTROLS, LOOK) e as listas de slots ([04 §7.1](04-runtime-and-hle.md)). ○ volta um nível, e o botão de fechar não chega ao jogo.
- **Menu principal → Settings:** a lista de opções é dado de script de UI (`UISP.ZDB`, `dlgUI_Options.rdr`, templates `HelpToggleButton`…), não código. Ali um painel desenhado pelo host no estilo dos diálogos do jogo assume:
  - **Detecção da tela:** o subtítulo do front end fica num buffer fixo em 0x08D88CD8. Na aba de opções ele vale `OPTIONS LIST` e, com o cursor dentro da lista, o texto de ajuda da linha (`ADJUST THE MUSIC VOLUME` … `SAVE SETTINGS CHANGES`, 8 textos). Valores medidos por dump de RAM em outras telas: `CONTROLLER LAYOUT`, `PROFILE SETTINGS`, `CHANGE GAME SETTINGS`; numa missão, `SHIFT`. `PSPRECOMP_FORCE_SETTINGS_OVERLAY` força o painel para diagnóstico.
  - **Controles:** a dica `△ HUD ELEMENTS` aparece na barra inferior da aba de opções, onde o jogo não usa △ (legenda nativa: □ DEFAULTS, ○ BACK, ✕ SELECT). △ ou um clique na dica abre a lista; ↑/↓ movem, ✕ alterna ON/OFF e ○ volta. Os controles ficam na aba CONTROLLER LAYOUT ([07 §2.4](07-input.md)).
  - **Entrada:** enquanto o painel está aberto, o jogo recebe pad neutro, e o botão que fecha só volta ao jogo depois de solto. Teste: ○ fecha o painel sem tirar a tela de `OPTIONS LIST`.
  - **Desenho:** o overlay observa o primeiro draw do framebuffer exibido para herdar o layout. O front end desenha em VRAM 0x04000000 (offset 0); por isso o "sem alvo" usa 0xFFFFFFFF, e não 0.
- **Persistência:** `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\config\hud.ini`, gravado pelos dois menus pelo mesmo caminho (`write_hud_options_file`). A mudança feita em Settings vale na próxima missão, porque os hooks de Show leem a mesma tabela em memória.

## B3. Identificação ([ADR-0005](adr/ADR-0005-identificacao-hud.md))

Em ordem de preferência:

1. **Semântica, por hook.** Ponto de desenho de cada widget no código do guest, localizado por RE e registrado com variante, endereço comprovado e assinatura. A supressão marca "elemento X ativo" durante a chamada e descarta os PRIMs emitidos nesse escopo. É a forma mais robusta para texto dinâmico e primitivas sem textura.
2. **Assinatura de draw**, quando o hook não for viável. Combina:
   - passe e render target;
   - through-mode;
   - `key` de textura (parte A) e retângulo UV;
   - tipo de primitiva e contagem de vértices;
   - retângulo de tela e scissor;
   - estado de blend e alpha;
   - posição na ordem do passe 2D.
3. **Rejeição de ambiguidade:**
   - uma assinatura que casa com mais de um elemento, ou que aparece também fora do contexto esperado, **não** é usada; o elemento fica como "parcial" ou "não suportado" e o diagnóstico é registrado;
   - em atlas compartilhado, a supressão é **por retângulo UV do widget**, nunca pelo atlas inteiro.

**Texto dinâmico e primitivas sem textura.** Glifos de fonte compartilham o atlas da fonte entre widgets. A identificação exige o hook semântico ou o contexto (região e ordem) com rejeição de ambiguidade. Retângulos e linhas sem textura são tratados do mesmo modo.

## B4. Supressão sem efeitos colaterais

- **Comandos de estado** do GE continuam sendo processados (matrizes, texturas, blend, scissor). **Só o PRIM** do elemento é descartado.
- **Se o draw suprimido escreve depth ou stencil** usados por passes seguintes, a supressão vira `color_write_mask = 0` (só a cor é suprimida). Esse é o padrão seguro até a análise provar que não há dependência.
- **BBOX, sinais e finais de lista** nunca são suprimidos.
- **A lógica não é tocada:** nenhuma escrita em memória do guest, nenhuma alteração de retorno de função. Ocultar munição não muda disparos; ocultar ordens não remove as ações de ordem.
- **Ponto de integração:** antes de `render_ge_primitive` em `execute_ge_list` (fork de `vcs_profile.cpp:4419`). O lookup consulta a tabela de elementos ativos e as assinaturas da variante.

## B5. Configuração (mínimo: `visible`)

O schema abaixo é **conceitual**, igual ao do prompt de planejamento. Os IDs serão confirmados pelo inventário e o schema não é suportado hoje pelo PSPRecomp.

```json
{
  "schema_version": 1,
  "preset": "custom",
  "elements": {
    "health": { "visible": true },
    "ammo": { "visible": true },
    "crosshair": { "visible": false },
    "squad_status": { "visible": false },
    "subtitles": { "visible": true }
  }
}
```

- O arquivo fica em `%LOCALAPPDATA%\SOCOM-FTB\<variant_id>\config\` ([ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md)). Presets de mods vêm de [09-modding](09-modding.md).
- **Elementos com suporte "não suportado"** aparecem na UI desabilitados e com o motivo. Nunca são um toggle falso.

## B6. Presets

| Preset | Conteúdo |
|---|---|
| `original` | Tudo visível, como no jogo |
| `minimal` | Conjunto reduzido, definido após o inventário |
| `no_gameplay_hud` | Oculta a HUD de gameplay; **mantém** legendas, menus, pausa, diálogos e telas de sistema |
| `custom` | Por elemento |

**Recuperação sempre possível:** restaurar o preset `original` pela UI nativa, pelo atalho de diagnóstico ou apagando o arquivo de config. A UI nativa de configuração **nunca** é afetada pelos toggles.

### B6.1 Presets implementados (2026-10-07)

No painel HUD ELEMENTS (pausa → OPTIONS, ou SETTINGS → PC OPTIONS), depois dos 7 elementos:

| Linha | Efeito |
|---|---|
| PRESET: ORIGINAL | Os 7 elementos ligados |
| PRESET: MINIMAL | Só mira, arma/munição e avisos de interação |
| PRESET: NO HUD | Os 7 desligados; legendas, menus, pausa e diálogos continuam |

Camadas do `hud.ini`: tudo ligado → presets de HUD de mods ativos (`hud.ini` do mod, mesmas chaves) → `config\hud.ini` do jogador. O arquivo do jogador é gravado de forma atômica (temporário + rename). O modo seguro ignora mods e o arquivo do jogador e nunca grava.

### B6.2 Crosshair e estilo de HUD (MODS > UI / DISPLAY, 2026-10-07)

- **Opções** (`settings.ini [Interface]`, gravadas na hora; o menu mostra uma prévia ao lado do painel enquanto uma delas está selecionada):

  | Linha | Chave | Valores (padrão em negrito) |
  |---|---|---|
  | CROSSHAIR | `Crosshair` | **Original** (o retículo do jogo), Dot, Cross, CrossDot, Circle, CircleDot, T (sem o braço de cima), Chevron (V invertido sob o ponto de mira) |
  | CROSSHAIR COLOR | `CrosshairColor` | **Original** (o laranja do retículo, 255,170,0), White, Green, Red, Cyan, Yellow, Magenta |
  | CROSSHAIR SIZE | `CrosshairSize` | 50–200%, passo 25, **100** |
  | CROSSHAIR OPACITY | `CrosshairOpacity` | 20–100%, passo 10, **100** |
  | CROSSHAIR SPREAD | `CrosshairSpread` | **Dynamic** (abre com o retículo do jogo), Static |
  | CROSSHAIR OUTLINE | `CrosshairOutline` | **true** (borda escura translúcida), false |

- **Mecanismo:** com qualquer estilo além de Original, o Show do `HMOD Reticule` (0x0894578C) passa a executar o Hide do módulo e anota que o jogo quer o retículo neste quadro; o Hide do jogo (0x089457C8) anota que não. Enquanto o jogo quer o retículo (anotado nos últimos 3 vblanks), há jogador local, a pausa não está aberta e nenhum painel do PC está aberto, o overlay desenha o estilo escolhido.
- **Posição medida:** o centro do retículo nativo fica em (239,8; 135,8) px PSP (captura da missão 1, pixels do ponto central), ou seja (240, 136).
- **Abertura do retículo (medida em 2026-10-07):** as quatro peças do módulo (nós em `Reticule+0x2C..+0x38`, vtable de nó de cena 0x08C59B7C; +0x44 nas verticais, +0x40 nas horizontais) ficam a ±0,5 unidade do centro parado e vão a ±7,93 correndo e atirando. Na tela, a borda interna dos traços passa de 7,17 para 16,17 px PSP: 1,21 px por unidade. Com SPREAD DYNAMIC a abertura extra `1,21 × (offset − 0,5)` alarga o vão da cruz e do T, o raio do círculo e afasta o chevron; não é multiplicada pelo tamanho, como os traços do jogo.
- **Tamanhos a 100%** (px PSP), próximos do retículo nativo (traços de 6,3 px, 2 px de espessura, a 7,2 px do centro; ponto central de 2,7 px): braços de 5 px, espessura 1,1, vão 3,5; ponto de raio 1 (DOT: 1,35); círculo de raio 6. Em coordenadas PSP, como a HUD: o tamanho na tela não depende da escala interna e acompanha o k do widescreen.
- **Interação com HUD ELEMENTS:** CROSSHAIR desligado esconde o retículo e qualquer estilo.
- **Limitação:** os estilos do PC não mudam de cor sobre um alvo, como o retículo do jogo pode mudar.
- **HUD STYLE:** só `ORIGINAL` nesta etapa. Os estilos Tactical e Minimalist (reposicionar módulos, arte nova) ficam como etapa própria ([12](12-backlog-and-gates.md)); exigem mapear a posição de cada módulo `HMOD` e as imagens de referência.

## B7. Extensões (prioridade separada)

| Extensão | Prioridade | Observação |
|---|---|---|
| `opacity` | P2 | Exige multiplicar alpha preservando o blend original |
| `anchor` (bordas / área central segura) | P1 tardio | Ligado a ultrawide ([05-graphics-and-widescreen](05-graphics-and-widescreen.md)) |
| `scale`, `offset` | P2 | Transformação 2D por elemento; risco de interação com scissor |

## B8. Estados de erro e fallback

| Situação | Comportamento |
|---|---|
| Config com elemento desconhecido | Ignorado com aviso, mantido no arquivo |
| Variante sem assinaturas de HUD | Todos os toggles "não suportados"; HUD original |
| Assinatura ambígua detectada em runtime | Elemento rebaixado a "parcial", diagnóstico registrado, desenho mantido |
| Hook ausente | Fallback para assinatura de draw, se houver; senão "não suportado" |

## B9. Riscos

| Risco | Mitigação |
|---|---|
| Widgets que compartilham atlas e ordem de desenho | Supressão por UV, testes com atlas compartilhado (TEST-HUD-003) |
| Supressão que quebra depth ou stencil de outro passe | Padrão `color_write_mask = 0` quando há escrita de depth/stencil |
| Elementos com várias subpartes em momentos diferentes (ex.: piscar ao levar dano) | Inventário por condição de exibição; testes em cenários de dano, recarga e ordens |
| Heurística geométrica (estilo VCS) frágil | Preferir hooks semânticos (ADR-0005) |

## B10. Requisitos

| ID | Requisito | Prioridade | Gate |
|---|---|---|---|
| REQ-HUD-001 | Inventário real da HUD com IDs estáveis e tabela completa por elemento | P1 | GATE-G6 |
| REQ-HUD-002 | Toggle individual remove todas as subpartes do elemento, sem afetar outros | P1 | GATE-G6 |
| REQ-HUD-003 | Desligar não altera a lógica do jogo | P1 | GATE-G6 |
| REQ-HUD-004 | Identificação semântica preferida; correspondências ambíguas rejeitadas; sem esconder atlas inteiro, textura transparente global ou retângulo preto | P1 | GATE-G6 |
| REQ-HUD-005 | Preservar estado e depth/stencil necessários a outros passes | P1 | GATE-G6 |
| REQ-HUD-006 | Texto dinâmico e primitivas sem textura cobertos ou marcados não suportados | P1 | GATE-G6 |
| REQ-HUD-007 | Elementos não mapeados aparecem como não suportados (sem toggle falso) | P1 | GATE-G6 |
| REQ-HUD-008 | Config `visible` persistente; presets original/minimal/no_gameplay_hud/custom; legendas e menus preservados; caminho de recuperação | P1 | GATE-G6 |
| REQ-HUD-009 | Extensões opacity/anchor/scale/offset | P1 tardio (anchor) / P2 | GATE-G6 |

## B11. Critérios de aceite e Definition of Done

- **Cada** elemento suportado alternado isoladamente, com captura demonstrando que os demais permanecem idênticos, inclusive os que compartilham textura ou atlas.
- **Todos** desligados juntos, no preset `no_gameplay_hud`, com legendas e menus intactos.
- Lógica preservada: munição continua sendo consumida com `ammo` oculto, verificado ao reexibir ou por observação de memória documentada.
- **DoD:** tabela B2 completa e sem "a inventariar" para elementos suportados; ADR-0005 aceito; testes TEST-HUD verdes no `validation-report`.

---

## C. Pesquisas (SPIKE)

| ID | Pergunta | Método | Saída | Gate |
|---|---|---|---|---|
| SPIKE-TEX-001 | A `key` por conteúdo é estável entre sessões, mapas e recargas? Há colisões? | Dump com contagem de keys por conteúdo e endereço; comparar duas sessões | Esquema de hash final (ADR-0006) | GATE-G6 (inicia após G3) |
| SPIKE-TEX-002 | Qual é o custo do hash no upload durante streaming de mapas? | Medir tempo por upload e por frame nos piores mapas | Orçamento e estratégia (completa × incremental) | GATE-G6 |
| SPIKE-TEX-003 | O jogo usa render-to-texture, CLUT animada ou texturas atualizadas por frame? | Histograma de formatos e endereços; detecção de framebuffer como textura | Lista de exclusões do dump e da substituição | GATE-G6 |
| SPIKE-HUD-001 | Quais são os elementos reais da HUD, suas subpartes e condições? | Capturas de listas GE em cenários (combate, dano, recarga, ordens, objetivos, legendas) | Tabela B2 preenchida | GATE-G6 (inicia após G3) |
| SPIKE-HUD-002 | Onde ficam as funções de desenho de HUD no BOOT.BIN? | RE estática + traço de chamadas que emitem PRIM no passe 2D | Candidatos de hook, com estado "pendente" até validar | GATE-G6 |
| SPIKE-HUD-003 | Os draws de HUD escrevem depth/stencil ou dependem de estado deixado por outros passes? | Inspeção do `GeGpuDrawDescriptor` dos draws classificados | Regra de supressão por elemento | GATE-G6 |

## D. Testes

| ID | Descrição | Tipo |
|---|---|---|
| TEST-TEX-001 | `key` determinística para fixtures de texturas (formatos indexados e diretos, swizzle, padding, mips) | público (fixture sintética) |
| TEST-TEX-002 | Mesmo endereço com conteúdo diferente → keys diferentes; mesma CLUT com bytes diferentes → keys diferentes | público (fixture sintética) |
| TEST-TEX-003 | Manifesto inválido, PNG corrompido ou além dos limites → aviso e fallback, sem crash | público (fixture sintética) |
| TEST-TEX-004 | Substituta 4× em draw through-mode (UV em texels) e em draw 3D: sem deslocamento ou halo | público (fixture GE sintética) + local |
| TEST-TEX-005 | Estabilidade de keys entre duas sessões e mapas | local (exige o jogo) |
| TEST-TEX-006 | Hot reload sem hitch perceptível nem destruição de recurso em uso | local (exige o jogo) |
| TEST-TEX-007 | Dumps nunca presentes no pacote (`dists/`) | público (fixture sintética, verificação de allowlist) |
| TEST-HUD-001 | Cada elemento suportado alternado isoladamente; os demais idênticos | local (exige o jogo) |
| TEST-HUD-002 | Todos os elementos desligados juntos e religados | local (exige o jogo) |
| TEST-HUD-003 | Widgets em atlas compartilhado: suprimir um não afeta o outro | público (fixture GE sintética) + local |
| TEST-HUD-004 | Lógica preservada com `ammo`/`orders` ocultos (consumo de munição, ações de ordem) | local (exige o jogo) |
| TEST-HUD-005 | Supressão com escrita de depth/stencil → só cor suprimida; passes seguintes corretos | público (fixture GE sintética) |
| TEST-HUD-006 | Preset `no_gameplay_hud` mantém legendas, menus e pausa; recuperação para `original` | local (exige o jogo) |
| TEST-HUD-007 | Elemento sem suporte aparece desabilitado e sem efeito | público (fixture sintética) |
| TEST-HUD-008 | Assinatura ambígua → elemento rebaixado e diagnóstico, sem supressão | público (fixture GE sintética) |
