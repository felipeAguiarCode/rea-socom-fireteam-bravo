# 🧰 09 — Sistema de mods

Status: proposto (planejamento) · Data: 2026-10-05 · Base: PSPRecomp `f6e7d41` · Variante: `ucus98615_v101` (UCUS-98615 v1.01)

Relacionados: [02-architecture](02-architecture.md) · [03-reverse-engineering](03-reverse-engineering.md) · [04-runtime-and-hle](04-runtime-and-hle.md) · [08-hud-and-textures](08-hud-and-textures.md) · [10-testing](10-testing.md) · [11-packaging](11-packaging.md) · [12-backlog-and-gates](12-backlog-and-gates.md) · [ADR-0001](adr/ADR-0001-limite-core-perfil.md) · [ADR-0007](adr/ADR-0007-extensoes-aot-mods.md) · [ADR-0008](adr/ADR-0008-distribuicao-proveniencia.md) · [ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md)

> Nada foi implementado ou testado. O loader, os manifestos, os diretórios e as flags abaixo são **propostas**, e nenhum deles existe no PSPRecomp hoje. Os formatos de dados do jogo (ZDB, TEX, BNK, ZAR, RAW) **não foram decodificados**, por isso nenhuma substituição de dado de jogo é prometida antes do SPIKE correspondente.

---

## 1. Objetivo e princípios

O objetivo é ter um sistema de mods **declarativo**, versionado e seguro, que nunca altera os dados originais.

1. **Os dados originais ficam intactos.** A ISO e o GAME_WORK_ROOT são somente leitura. Mods agem por sobreposição em runtime.
2. **Ordem determinística.** O mesmo conjunto e a mesma ordem produzem sempre o mesmo resultado.
3. **Dados × código.** Mods de dados são carregados em runtime. Mudança de código exige hook registrado no perfil ou regeneração do corpus, nunca patch de instrução MIPS em memória.
4. **Sem execução arbitrária.** Nenhuma DLL ou script é carregado no v1, nem silenciosamente nem com aviso.
5. **Falha segura.** Mod inválido ou incompatível é desativado com diagnóstico, e o jogo segue. Existe sempre um modo seguro sem mods.

---

## 2. Evidência relevante (inspecionado)

| Item | Evidência | Implicação |
|---|---|---|
| `Runtime::translate_path` remove o prefixo de dispositivo (`disc0:`, `ms0:`…), normaliza barras e **rejeita `..`**, juntando ao `game_root_` | `src/runtime.cpp:498-510` | Base reaproveitável. **Não** verifica links, junctions ou reparse points: o overlay precisa da própria validação. Todos os dispositivos colapsam na mesma raiz. |
| `sceIoOpen` (`IoFileMgrForUser 0x109F50BC`) no HLE do VCS chama `translate_path` | `profiles/vcs/host/vcs_profile.cpp:9086-9089` | **Ponto de integração** natural do overlay de VFS (no fork do HLE de IoFileMgr do perfil SOCOM) |
| Leitura UMD "crua" por `disc0:/sce_lbn0x…` no VCS | `vcs_profile.cpp:9095-9099` | Leituras por setor **contornam** nomes de arquivo; o overlay não se aplica a elas (SPIKE-MOD-001) |
| Savedata do VCS em `<exe>/SAVEDATA` ou `<game_root>/PSP/SAVEDATA` | `vcs_profile.cpp:2210-2212` | No SOCOM, saves vão para `%LOCALAPPDATA%` ([ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md)); mods nunca recebem escrita |
| Sem interpretador ou JIT; código executado é C++ AOT | `README.md:3`; `src/runtime.cpp:658-662` | Um patch MIPS escrito na memória guest **não muda** o código executado |
| `IoFileMgrForUser` do SOCOM: 16 NIDs importados, 5 ausentes do kit | [04-runtime-and-hle](04-runtime-and-hle.md) | O overlay depende do HLE de IO completo (G2) |

---

## 3. Layout e descoberta (proposto)

```text
%LOCALAPPDATA%\SOCOM-FTB\<variant_id>\
├── mods\
│   ├── <mod_id>\
│   │   ├── mod.json          # manifesto (§4)
│   │   ├── textures\…        # pack de texturas (08, parte A)
│   │   ├── hud\…             # presets/layout de HUD (08, parte B)
│   │   ├── config\…          # presets de configuração
│   │   └── data\…            # substituições de dados explicitamente suportadas (§5.4)
│   └── …
├── config\mods.json          # lista ordenada de mods ativos (§6)
└── config\mods.json.bak      # versão anterior para rollback
```

- **Mods ficam fora do pacote imutável** `dists/<versão>/`, conforme o contrato §0.5 e o [11-packaging](11-packaging.md), e por isso sobrevivem a atualizações.
- **v1 aceita só pastas descompactadas.** Arquivos compactados (`.zip`) ficam em P2, com os limites do §8.
- **Descoberta:** varredura de `mods\*\mod.json` na inicialização. O `mod_id` precisa ser igual ao nome da pasta.

---

## 4. Manifesto (schema proposto)

```json
{
  "schema_version": 1,
  "id": "author.example_hud",
  "name": "Example HUD preset",
  "version": "1.2.0",
  "author": "…",
  "license": "CC-BY-4.0",
  "api_version": 1,
  "compatible_variants": [
    { "variant": "ucus98615_v101", "boot_bin_sha256": "e0c59264362281904bd5149325f985a96d1b15269da4ba4fefa9afd66dea961b" }
  ],
  "dependencies": [ { "id": "author.base_textures", "version": ">=1.0.0 <2.0.0" } ],
  "incompatibilities": [ { "id": "other.hud_overhaul" } ],
  "priority": 100,
  "resources": [
    { "type": "texture_pack", "path": "textures/pack.json" },
    { "type": "hud_preset",   "path": "hud/minimal_plus.json" },
    { "type": "config_preset","path": "config/video.json" }
  ],
  "permissions": [ "textures", "hud", "config" ]
}
```

- **`id`:** minúsculas, dígitos, `.`, `_` e `-`; até 64 caracteres; único.
- **`version` e intervalos de dependência:** SemVer.
- **`api_version`:** versão da API/schema de mods do executável. Uma `api_version` maior que a suportada leva a mod desativado.
- **`compatible_variants`:** obrigatório. Combina o ID da variante e o hash do BOOT.BIN ([00-feasibility](00-feasibility.md)).
- **`permissions`:** precisa cobrir todos os `resources`. No v1 só valem `textures`, `hud`, `config` e `data`. `code` é **recusada**.
- **`license`:** obrigatório (identificador SPDX ou texto), e é exibido na UI.

---

## 5. Features

### 5.1 Loader, ordem determinística e lista de mods ativos

- **Objetivo:** carregar mods de forma previsível e reversível.
- **Escopo:**
  - leitura e validação de manifestos;
  - resolução de dependências e incompatibilidades;
  - ordenação;
  - aplicação por tipo de recurso;
  - UI nativa para listar, habilitar, desabilitar e reordenar.
- **Não objetivos:** download ou atualização automática de mods; repositório online.
- **Ordem:**
  1. ordem explícita em `config/mods.json`, definida pelo usuário;
  2. mods sem posição explícita são ordenados por `priority` (decrescente) e depois por `id` (lexicográfico);
  3. dependências sobem antes dos dependentes.
  
  **Regra de vitória:** o último aplicado vence por chave (caminho de dado, `key` de textura ou ID de elemento de HUD).
- **Evidência:** inexistente no kit (proposto).
- **Dependências:** config versionada ([ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md)); pipeline de texturas e HUD ([08](08-hud-and-textures.md)); HLE de IO (G2).
- **Integração:** módulo `host/mods/` do perfil, inicializado após a configuração e antes do primeiro `sceIoOpen` do guest.
- **API proposta (C++):**
  ```cpp
  // PROPOSTA — não existe no PSPRecomp.
  namespace socom::mods {
  struct LoadReport { std::vector<ModStatus> mods; std::vector<Conflict> conflicts; };
  LoadReport load_active_mods(const Paths&, const VariantInfo&, bool safe_mode);
  std::optional<std::filesystem::path> resolve_overlay(std::string_view guest_path); // §5.4
  }
  ```
- **Estados de erro:**
  - JSON inválido, `id` divergente da pasta, permissões insuficientes, dependência ausente ou incompatibilidade ativa → **o mod é desativado** e o motivo aparece no diagnóstico;
  - os demais mods seguem;
  - um ciclo de dependências desativa todos os mods do ciclo.
- **Fallback:** sem mods válidos, o jogo usa os dados originais.
- **Riscos:** ordem difícil de entender para o usuário; mitigar com a UI mostrando o "vencedor" por conflito.
- **Testes:** TEST-MOD-001, TEST-MOD-002, TEST-MOD-003.
- **Critérios de aceite:** mesma entrada → mesmo plano de carga (hash do plano igual); conflitos listados com vencedor.
- **DoD:** schema publicado em `config/schemas/` (G6); relatório de carga no log de cada sessão.

Requisitos: **REQ-MOD-001** (API/schema versionados) · **REQ-MOD-002** (ordem determinística, dependências e incompatibilidades).

### 5.2 Conflitos, habilitar/desabilitar, rollback e modo seguro

- **Objetivo:** permitir ao usuário controlar e reverter mods sem perder dados.
- **Escopo:**
  - ativação e desativação transacional (o novo `mods.json` é gravado de forma atômica, com o anterior preservado em `mods.json.bak`);
  - **rollback** para a lista anterior;
  - **modo seguro**: inicia sem mods, por opção da UI, por flag de linha de comando proposta (`--safe-mode`, nome provisório) ou automaticamente após falhas de inicialização consecutivas atribuídas a mods;
  - diagnóstico de conflitos.
- **Não objetivos:** merge de conteúdo entre mods conflitantes.
- **Estados de erro:**
  - falha ao gravar `mods.json` → a lista anterior permanece ativa;
  - crash na inicialização com mods → a próxima execução oferece o modo seguro.
- **Fallback:** modo seguro.
- **Riscos:** heurística de "falhas consecutivas" disparar sem necessidade; mitigar com contador limpo após sessão estável.
- **Testes:** TEST-MOD-004, TEST-MOD-005.
- **Critérios de aceite:** rollback restaura exatamente a lista anterior; o modo seguro não lê nenhum arquivo de `mods\`.
- **DoD:** UI nativa com estado por mod (ativo, desativado com motivo, conflito).

Requisito: **REQ-MOD-003** (lista de mods ativos, habilitar/desabilitar, conflitos, rollback e modo seguro).

### 5.3 Primeira entrega: tipos de recurso suportados

| Tipo | Efeito | Aplicação | Recarga |
|---|---|---|---|
| `texture_pack` | Substituição de texturas ([08](08-hud-and-textures.md) parte A) | Lookup por `key` | Hot reload opcional (P2), senão reinício |
| `hud_preset` | Preset ou layout de HUD ([08](08-hud-and-textures.md) parte B) | Config de elementos | Recarga em ponto seguro |
| `config_preset` | Valores de configuração (vídeo, input, HUD) dentro do schema | Mesclado sobre a config do usuário, sem sobrescrever o arquivo | Recarga ou reinício conforme a opção |
| `data_override` | Substituição de **arquivos de dados explicitamente suportados** (§5.4) | Overlay de VFS | Reinício do jogo, ou recarga se o jogo reabrir o arquivo (a medir) |

Qualquer outro `type` é recusado. Não há promessa de suporte irrestrito a formatos de asset.

Requisito: **REQ-MOD-004** (primeira entrega: texturas, presets e layout de HUD, configurações e substituições de dados explicitamente suportadas).

### 5.4 Overlay de VFS para `data_override` ([ADR-0007](adr/ADR-0007-extensoes-aot-mods.md))

- **Objetivo:** permitir substituir arquivos lidos pelo jogo sem tocar nos originais.
- **Escopo:**
  - no HLE de `IoFileMgrForUser` do perfil (open, getstat, dopen/dread, lseek), o caminho guest normalizado é resolvido primeiro nos mods ativos, em ordem reversa de vitória, e só depois no game root;
  - a resolução acontece somente para entradas da **allowlist de caminhos suportados** da variante, definida em `config/variants/` após o SPIKE-MOD-002;
  - o overlay é somente leitura: escrita e criação por guest nunca vão a `mods\` nem ao game root.
- **Não objetivos:**
  - overlay de leituras por setor (`sce_lbn`), cuja aplicabilidade depende do SPIKE-MOD-001;
  - patch binário parcial de arquivo (delta);
  - novos arquivos que o jogo não abre por nome.
- **Integração:** fork do `sceIoOpen` do VCS (`vcs_profile.cpp:9086-9089`). `resolve_overlay()` é chamado antes do `translate_path`. `sceIoGetstat`/`lseek` refletem o tamanho do arquivo do mod.
- **Estados de erro:**
  - caminho fora da allowlist → mod recusado na carga, sem tentativa em runtime;
  - arquivo de mod ausente ou ilegível no momento da abertura → fallback para o original, com aviso.
- **Riscos:**
  - o jogo pode mapear arquivos por tabelas internas ou offsets, e não por nome;
  - um dado substituído com formato inválido pode travar o guest;
  - mitigar com validação de formato quando o formato for conhecido; caso contrário, o tipo de arquivo fica fora da allowlist.
- **Testes:** TEST-MOD-006, TEST-MOD-007.
- **Critérios de aceite:** com o mod, o jogo lê o arquivo substituto; sem o mod, o original; o hash do original é idêntico antes e depois.
- **DoD:** allowlist publicada por variante; ao menos um tipo de arquivo validado ponta a ponta (a definir após o SPIKE-MOD-002).

Requisito: **REQ-MOD-005** (overlay de VFS somente leitura, com allowlist por variante; originais intactos).

### 5.5 Dados × código

| Mudança desejada | Mecanismo | Exige |
|---|---|---|
| Textura, HUD, config | Mods declarativos (§5.3) | Recarga em ponto seguro ou reinício |
| Arquivo de dados suportado | Overlay de VFS (§5.4) | Reinício (ou recarga, se medida) |
| Comportamento de jogo (código) | Hook registrado no perfil: `register_function` / `register_native_fast_path` / hooks de dispatch (`include/psprecomp/runtime.hpp:83, 113`) | **Novo build** do executável |
| Comportamento amplo | Regeneração do corpus AOT com configuração do gerador | **Novo build** (regenerar + compilar) |
| Patch de instrução MIPS na memória guest (estilo CWCheat) | **Não suportado**: o código executado é C++ compilado ahead-of-time; escrever na `.text` guest não altera o que roda | — |

Mods de gameplay ou de código ficam fora do v1. Quando entrarem, serão hooks revisados no perfil, versionados com a variante, nunca carregamento dinâmico.

Requisito: **REQ-MOD-006** (separação explícita dados × código; patch MIPS em memória não é tratado como alteração do AOT; declarar o que exige rebuild, reinício ou recarga).

### 5.6 Plugins executáveis (P2, fora do v1)

- Scripts, plugins e DLLs **não** são carregados no v1. O manifesto com permissão `code` é recusado com diagnóstico.
- Uma fase futura exige **ADR próprio** (API/ABI, segurança, isolamento, permissões, assinatura, compatibilidade entre versões) antes de qualquer implementação.
- O executável não procura DLLs em `mods\` nem na pasta de versão (evitar DLL hijacking).

Requisito: **REQ-MOD-007** (nenhuma DLL ou script arbitrário carregado; plugins só por ADR em P2).

### 5.7 Atualização de versão e compatibilidade

- **Objetivo:** atualizar o executável sem quebrar nem aplicar silenciosamente mods incompatíveis.
- **Escopo:**
  - a cada inicialização, reavaliar `api_version` e `compatible_variants`;
  - mods incompatíveis são **desativados com diagnóstico**, sem apagar arquivos;
  - o backup de `mods.json` é feito antes de migrações de schema;
  - uma versão antiga do executável não grava `mods.json` de schema mais novo: lê, se compatível, ou entra em modo seguro.
- **Testes:** TEST-MOD-008.
- **Critérios de aceite:** duas pastas de versão em `dists/` compartilham `mods\` sem corrupção; incompatibilidade gera diagnóstico e não aplica o mod.

Requisito: **REQ-MOD-008** (mods preservados entre versões; incompatíveis desativados com diagnóstico; schema protegido contra versões antigas).

---

## 6. Lista de mods ativos (schema proposto)

```json
{
  "schema_version": 1,
  "safe_mode": false,
  "active": [
    { "id": "author.base_textures", "enabled": true },
    { "id": "author.example_hud",   "enabled": true }
  ]
}
```

## 7. Diagnóstico

O relatório de carga por sessão, no log em `%LOCALAPPDATA%\SOCOM-FTB\<variant_id>\logs\`, contém:
- mods detectados, ativos e desativados, com motivo;
- plano de ordem;
- conflitos e vencedores;
- contagem de substituições efetivas (texturas, arquivos).

Os relatórios **não** incluem conteúdo dos arquivos do jogo nem dos mods.

## 8. Segurança de caminhos e limites

| Ameaça | Regra |
|---|---|
| Escape de diretório | Rejeitar caminhos absolutos, letras de unidade, UNC (`\\`), `..`, componentes vazios, `:` (inclusive ADS `arquivo:stream`), nomes reservados do Windows (`CON`, `NUL`…); normalizar e verificar que o caminho canônico fica dentro de `mods\<mod_id>\` |
| Links | Recusar arquivos ou pastas com `FILE_ATTRIBUTE_REPARSE_POINT` (symlinks, junctions) dentro do mod |
| Arquivos compactados (P2) | Limites de número de entradas, tamanho descompactado total, razão de compressão e profundidade; sem arquivos aninhados; mesmas regras de caminho por entrada |
| Imagens | Dimensão máxima, bytes decodificados máximos por imagem e por pack; decodificação só via WIC ([ADR-0006](adr/ADR-0006-pipeline-texturas.md)) |
| JSON | Tamanho máximo do arquivo, profundidade máxima, chaves desconhecidas ignoradas com aviso |
| Recursos | Orçamentos de memória por mod e global; excedeu → mod desativado com diagnóstico |

Os valores numéricos dos limites são definidos em G6, com testes (TEST-MOD-009). Até lá, são marcados como proposta.

Requisito: **REQ-MOD-009** (proteção contra escape de diretório, links e arquivos compactados; limites de expansão, memória e imagens).

---

## 9. Pesquisas (SPIKE)

| ID | Pergunta | Método | Saída | Gate |
|---|---|---|---|---|
| SPIKE-MOD-001 | O jogo lê dados por caminho de arquivo ou por setor (`sce_lbn`), ou por tabelas internas de offset? | Histograma de caminhos em `sceIoOpen`, `sceIoLseek`/`Read` e detecção de `sce_lbn` | Aplicabilidade do overlay de VFS | GATE-G2 (observação) / GATE-G6 |
| SPIKE-MOD-002 | Quais arquivos são candidatos seguros a `data_override` (formatos entendidos, sem checksums internos)? | Decodificação de formatos (depende de RE de ZDB/TEX/BNK/ZAR) | Allowlist por variante | GATE-G6 |
| SPIKE-MOD-003 | O jogo reabre arquivos durante a partida (permitindo recarga) ou só no carregamento do mapa? | Traço de aberturas por fase (menu, briefing, missão) | Política de recarga × reinício | GATE-G6 |

## 10. Testes

| ID | Descrição | Tipo |
|---|---|---|
| TEST-MOD-001 | Plano de carga determinístico (mesma entrada → mesmo plano) | público (fixture sintética) |
| TEST-MOD-002 | Dependências, incompatibilidades e ciclos resolvidos conforme regras | público (fixture sintética) |
| TEST-MOD-003 | Manifesto inválido, permissões insuficientes ou `api_version` futura → mod desativado com motivo | público (fixture sintética) |
| TEST-MOD-004 | Ativação transacional e rollback restauram a lista anterior | público (fixture sintética) |
| TEST-MOD-005 | Modo seguro não acessa `mods\` (verificação de acessos) | público (fixture sintética) |
| TEST-MOD-006 | Overlay resolve primeiro no mod, depois no original; fora da allowlist é recusado | público (fixture sintética de IO) |
| TEST-MOD-007 | Hash dos originais (ISO e GAME_WORK_ROOT) idêntico antes e depois de uma sessão com mods | local (exige o jogo) |
| TEST-MOD-008 | Duas versões em `dists/` compartilham `mods\`; mod incompatível com a nova versão é desativado com diagnóstico | público (fixture sintética) |
| TEST-MOD-009 | Rejeição de `..`, absolutos, UNC, ADS, nomes reservados e reparse points; limites de imagem e JSON | público (fixture sintética) |
| TEST-MOD-010 | Manifesto com permissão `code` ou DLL na pasta do mod: recusado, nada carregado | público (fixture sintética) |
| TEST-MOD-011 | Pack de texturas e preset de HUD via mod aplicados ponta a ponta | local (exige o jogo) |

## 11. Requisitos (resumo)

| ID | Requisito | Prioridade | Gate |
|---|---|---|---|
| REQ-MOD-001 | API/schema de mods versionados | P1 | GATE-G6 |
| REQ-MOD-002 | Ordem determinística, dependências e incompatibilidades | P1 | GATE-G6 |
| REQ-MOD-003 | Lista ativa, habilitar/desabilitar, conflitos, rollback, modo seguro | P1 | GATE-G6 |
| REQ-MOD-004 | Primeira entrega: texturas, HUD, config, dados suportados | P1 | GATE-G6 |
| REQ-MOD-005 | Overlay de VFS somente leitura com allowlist; originais intactos | P1 | GATE-G6 |
| REQ-MOD-006 | Separação dados × código; sem patch MIPS como alteração do AOT | P1 | GATE-G6 |
| REQ-MOD-007 | Sem DLLs ou scripts arbitrários; plugins só por ADR (P2) | P1 (proibição) / P2 (plugins) | GATE-G6 |
| REQ-MOD-008 | Mods preservados entre versões; incompatíveis desativados com diagnóstico | P1 | GATE-G6 / GATE-G7 |
| REQ-MOD-009 | Segurança de caminhos e limites de recursos | P1 | GATE-G6 |

## 12. Riscos

| Risco | Mitigação |
|---|---|
| Jogo acessa dados por setor ou offset, anulando o overlay | SPIKE-MOD-001 antes de prometer `data_override` |
| Formatos desconhecidos tornam substituições perigosas | Allowlist vazia até a validação (SPIKE-MOD-002) |
| Pressão por mods de código | Caminho documentado: hooks no perfil + rebuild; ADR futuro para plugins |

## 13. Definition of Done do documento

- Allowlist de `data_override` definida por variante, ou declarada vazia com justificativa.
- Limites numéricos fixados e testados.
- Todos os REQ-MOD com teste e gate em [10-testing](10-testing.md) e [12-backlog-and-gates](12-backlog-and-gates.md).

---

## 14. Modificadores de gameplay: Main Menu → MODS (implementado em 2026-10-06)

Camada opcional sobre o jogo original. O item **AD HOC** do menu principal (multiplayer local, sem uso offline neste port) virou **MODS**.

- **Estrutura (2026-10-07):** MODS → `GAMEPLAY >` (esta seção), `UI / DISPLAY >` ([05 §13.5](05-graphics-and-widescreen.md#135-ui--display-resolução-de-saída-escala-interna-e-anti-aliasing)), `INSTALLED MODS >` (§15), `RESET ALL MODS` (Gameplay e UI / Display aos padrões, com confirmação; não mexe em mods instalados) e `BACK`. GAMEPLAY tem as linhas abaixo, `RESET GAMEPLAY` e `BACK`.
- **Código:**
  - `host/socom_gameplay_mods.inc`: fonte única das configurações, `gameplay_mods.ini` e overlay do rótulo;
  - `host/socom_gameplay_hooks.inc`: dano, Aim Assist e segundo operador;
  - o painel `HostPanel::Mods` em `host/socom_hud_options.inc`.
- **Arquivo:** `config\gameplay_mods.ini`, ao lado de `hud.ini` e `controls.ini`. O save do jogo (`SOCOMPSP.BIN`) não é tocado.

### 14.1 Tela
| Seção | Opções | Faixa / padrão |
|---|---|---|
| PLAYER | Player Health, Player Damage, Aim Assist | 1–200% / 100%; ON |
| TEAMMATE | Teammate Health, Teammate Damage, Second Operator | 1–200% / 100%; ON |
| ENEMIES | Enemy Health, Enemy Damage | 1–200% / 100% |
| — | RESET GAMEPLAY, BACK | — |

- **Componente:** o jogo não tem slider nativo genérico.
  - As barras do Settings são nós de cena de `UISP.ZDB/dlgUI_Options.rdr` guiados por variáveis de script.
  - Uma tela nativa nova exigiria escrever bytecode de script.
  - Por isso a tela é um painel do host no estilo dos diálogos do jogo. Cada barra marca 100% (o original) e mostra o valor em %.
- **Navegação:**
  - setas/D-pad/analógico esquerdo sobem e descem, pulando os títulos de seção;
  - ←/→ mudam 5% e repetem se segurados;
  - ✕/Enter/A alternam um toggle e executam RESET/BACK;
  - DEL/□ voltam a linha ao padrão;
  - ○/Backspace/B/clique direito voltam;
  - passar o mouse só destaca. O primeiro clique numa barra só **arma** a linha ("CLICK THE BAR AGAIN TO SET IT"); o clique seguinte na barra da mesma linha fixa o valor exato. Mover o ponteiro para outra linha desarma. O mesmo vale para MASTER VOLUME em VIDEO / AUDIO. Motivo: um clique dado só para escolher a linha jogava o valor para a ponta da barra (caso real: PLAYER DAMAGE em 1% sem o jogador perceber, relatado como "tiros distantes não acertam");
  - GAMEPLAY, VIDEO / AUDIO e UI / DISPLAY reservam a linha de status mesmo vazia (`OverlayPanel::keep_status_room`). Antes, o painel encolhia ~7 px quando o aviso sumia e as linhas andavam sob o ponteiro: o clique seguinte caía na linha de cima.
  - Cada mudança é gravada na hora.
- **Aviso no início da missão:** com algum valor fora do original, quando o jogador local aparece (nova missão ou save state), o topo da tela mostra por 6 s um resumo como "MODS: PLAYER DMG 1% ENEMY HP 150% NO AIM ASSIST" (rótulos PLAYER HP/DMG, TEAM HP/DMG, ENEMY HP/DMG, NO AIM ASSIST, SOLO; até 56 caracteres). Se outro aviso estiver na tela (MISSION START LOADED), o resumo entra depois dele.
- **Rótulo:**
  - o texto "AD HOC" do nó `BC_Button4` (offsets 0xC310 e 0xC390 do `UISP.ZDB`) e a ajuda "PLAY AD HOC MULTIPLAYER" (4 cópias) são trocados por "MODS" e "GAMEPLAY MODIFIERS" no buffer, no momento em que o arquivo é lido;
  - a troca usa o mesmo comprimento ou menor, com NUL, e é conferida antes. O arquivo no disco fica intacto.
  - Com MODS focado, o subtítulo 0x08D88CD8 lê "GAMEPLAY MODIFIERS": ✕ é mascarado para o jogo, porque o fluxo WLAN do AD HOC não roda, e abre a tela. Se o ✕ chegar ao jogo mesmo assim, o comando de script do AD HOC é interceptado (§14.7).

### 14.2 Health e Damage
- **Caminho medido:** `0x089FCDAC` (receber acerto) resolve o atacante a partir da info do acerto e chama **ApplyDamage `0x08A0831C`** em `0x089FD088`.
  - Registradores nessa chamada: s1 = vítima, s2 = ator atacante (ou 0), s0 = info.
  - ApplyDamage recebe a0 = vítima, a1 = região 0–5, f12 = dano e f13 = termo de armadura.
- **Lado do ator:** máscara em **ator+0xD8**, copiada do registro da missão (+0x154).
  - 0x8… = SEAL (jogador e LONESTAR: 0x84000006);
  - 0x4… = inimigo (CLL Soldier: 0x40000020);
  - 0xD… = civil.
  - O jogador é `*0x08D1A9B8`.
- **Regra:** `f12, f13 × (Damage% do atacante / Health% da vítima)`.
  - Health X% equivale a vida × X/100, sem mexer na struct do ator nem nos valores do jogo.
  - Escalar f12 e f13 juntos mantém o golpe linear. Medido: inimigo com Health 150% perde 10,5 em vez de 31,5 por tiro do LONESTAR com Damage 50%, exatamente 1/3.
  - O multiplicador de dificuldade nativo continua aplicado pelo jogo, por baixo.
- **Sem atacante conhecido** (explosão de cenário, queda): só o Health da vítima vale.
- **Civis e reféns:** nunca são escalados.
- **Tudo em 100%:** o hook chama o original sem nenhuma conta.

### 14.3 Aim Assist
- **O que é assistência no jogo (investigado):**
  - **Lock de alvo:** ação `TargetLock`, botão R do PSP (no PC: Q/LB). Cones de `TARGET_LOCK_SP` em `dynamics.rdr`: 35°/47°.
  - **AutoAim:** byte 0x08C42210, desvio do tiro para o ponto do alvo em `0x08A06E90`. Vale **0** na campanha, medido.
  - **Pitch:** o automático acompanha o terreno, não o alvo.
- **OFF:**
  - durante a missão, o botão do lock não chega ao jogo (máscara de input), então não há lock, snap nem troca de alvo;
  - o AutoAim é forçado a 0 e restaurado ao ligar;
  - o analógico direito do controle Xbox passa a controlar o pitch (o mouse já controlava).
  - Armas, scope (botão direito), câmera, precisão e a mira do mouse ficam intactos.
- **Medido:** com ON, segurar R com inimigo próximo gira o jogador até o alvo. Com OFF, no mesmo cenário, a mira fica parada e os inimigos à frente não são travados.

### 14.4 Second Operator OFF ("operador fantasma")
- **Investigação:**
  - LONESTAR é exigido por **objetivos primários**: P331 gerador, P333 bomba, P341 caminhão, P334/P312 bombas, P343 equipamento, P332 rádio (provável).
  - Sua morte reprova a missão por script ("LONESTAR killed").
  - Ele é usado em teleportes e checkpoints.
  - **Não gerá-lo quebraria a campanha.**
- **Solução estrutural:** LONESTAR continua na missão, mas:
  1. Cerca de 1,5 s depois que a missão fica jogável, recebe a ordem nativa **HOLD POSITION**, pelos callbacks do menu de comandos `0x089510E0` (destinatário 1 = FIRETEAM) e `0x089510F0` (seleção 5). Assim fica no ponto de inserção.
  2. Não sofre nem causa dano: o hook pula ApplyDamage quando ele é vítima ou atacante, então não há "LONESTAR killed".
  3. Sai da HUD: o slot 1 da TeamInfoBox (+0xB4) fica nulo, e o caixa esconde barra e ícones; o rótulo (+0xB0, alpha em +0x6C) fica transparente.
  4. Fica **invisível**:
     - o nó de cena raiz do modelo (ator+0x2C) é da mesma classe dos widgets da HUD (vtable 0x08C59B7C);
     - o `SetVisible` nativo dessa classe, `0x088A9288`, só liga ou desliga o bit 0 de nó+0x98, e o host mantém esse bit desligado.
     - O marcador azul dele no minimapa some junto.
  5. Continua respondendo às ordens do jogador (FOLLOW medido; desarmar/breach para os objetivos).
- **Medido:**
  - ordem emitida;
  - HUD só com SANDMAN;
  - mesmo enquadramento: com ON, LONESTAR aparece ao lado do jogador e no minimapa; com OFF, some dos dois. Depois de FOLLOW, segue invisível e a missão continua;
  - jogador morre sozinho → relatório → RESTART MISSION (START) → ordem reemitida;
  - os tiros de LONESTAR não causam dano (SKIP).
- A mudança vale **a partir da próxima missão**.

### 14.5 Limitações conhecidas
- LONESTAR fica invisível, mas a IA inimiga ainda o percebe e pode atirar nele, sem efeito porque o dano é ignorado. Mudar o lado dele (ator+0xD8) para a IA ignorá-lo poderia afetar scripts e a falha "Teammate attacked", então não foi feito.
  - Nota de RE: o campo do nó em +0xC **não** é visibilidade; o jogo o regrava a cada quadro.
- Save states guardam o estado do operador do momento em que foram feitos (ordem, visibilidade).
- Objetivos que precisam dele exigem ordená-lo pelo menu de comandos; ele vai do ponto de inserção até o objetivo. O fluxo completo de um objetivo desses (ex.: gerador da P331) **não foi executado** na automação: **pendente de validação manual**.
- Dano sem atacante resolvido (explosões, quedas) aplica só o Health da vítima.
- O analógico direito do controle Xbox não foi testado (sem controle na máquina de teste).
- As configurações são globais e ficam fora dos save states: ao carregar um slot valem as atuais.

### 14.6 Diagnóstico
`PSPRECOMP_MODS_DIAG=1` registra:
- cada dano (vítima, atacante, lado, fator, SKIP, vida antes e depois);
- o AutoAim e a dificuldade no início da missão;
- as chamadas do menu de comandos;
- a ordem do modo solo;
- cada consulta de WLAN do front end (botão focado, decisão, instrução e contexto do script) e a resposta BACK dada ao popup do MODS (§14.7).

### 14.7 Entrada do MODS e o fluxo WLAN do AD HOC (corrigido em 2026-10-07)
- **Problema relatado:** o MODS do menu principal não abria; o jogo mostrava "Your WLAN switch has been turned off. Please turn it back on to continue. RETRY / BACK". É o que acontece quando o ✕ chega ao jogo com MODS focado: o script do botão segue o fluxo original do AD HOC.
- **Reprodução:** com `PSPRECOMP_FORCE_SETTINGS_OVERLAY=1` (a detecção pelo subtítulo desligada, então ✕ chega ao jogo), ✕ no MODS dá exatamente essa tela. Pelo canal de testes (✕, Enter, clique do mouse) e com a pasta do jogo importada, a máscara funcionou em todas as tentativas; o caminho exato que deixou o ✕ passar na sessão relatada não foi reproduzido.
- **Fluxo medido** (comandos nativos dos scripts de UI, ver [03 §12, SPIKE-RE-008](03-reverse-engineering.md#spike-re-008--comandos-nativos-dos-scripts-de-ui)):
  1. ✕ no botão → `PSPGetWLANState` (0x08918C0C) lê a chave pelo `sceWlanGetSwitchState` (o port responde "desligada");
  2. na mesma iteração, `PopUpDialog` (0x0890F7B4) abre o popup RETRY / BACK; o script consulta o comando a cada quadro até a resposta;
  3. a resposta é o botão (0 RETRY, 1 BACK) na variável de UI de chave 0xA4C84F34; RETRY volta ao passo 1, BACK encerra o handler.
- **Correção, em camadas:**
  1. a máscara do ✕ pelo subtítulo continua sendo o caminho normal;
  2. `PSPGetWLANState` é interceptado: sem jogador local e com o botão focado da lista lendo "MODS" (widget de texto da UI, mesma varredura do ponteiro do mouse; o subtítulo só vale como reserva quando nenhuma lista é achada), abre o painel MODS e não consulta o WLAN. Qualquer outro botão (INFRASTRUCTURE) segue o fluxo original;
  3. o `PopUpDialog` seguinte do mesmo script (mesmo contexto em `$a1`, instrução até 0x80 bytes depois) não é aberto: o comando responde "pendente" até o host gravar BACK na variável de resultado (no HLE do controle, onde chamadas ao jogo são seguras, com o anúncio de mudança que o callback do botão faz) e então "concluído". O estado global do popup (0x08C315C0) não é tocado.
- **INSTALLED MODS:** o painel filho saía da tela no quadro seguinte, porque a regra "sair da tela fecha o painel" só reconhecia o painel MODS como do menu principal. MODS e INSTALLED MODS agora ficam abertos enquanto o subtítulo for o do MODS ou o widget MODS achado pelo gancho seguir focado.
- **Validado em 2026-10-07** ([10 §7](10-testing.md)): com a máscara desligada, ✕ no MODS abre o painel, nenhuma chamada a `sceWlanGetSwitchState`, nenhum popup; fechando o painel o menu está limpo e responde; um segundo ✕ repete. Na configuração normal, com a pasta importada da ISO: ✕, Enter e clique do mouse abrem o painel; INSTALLED MODS abre e ○ volta ao MODS; INFRASTRUCTURE continua mostrando o popup de WLAN do jogo.

---

## 15. Loader de mods de usuário (implementado em 2026-10-07)

Implementação das §3–§8 em `host/socom_mods.{hpp,cpp}`, com testes em `tests/socom_profile_tests.cpp`.

**Decisão de formato.** Manifesto e lista ativa em **INI**, não JSON. Os outros arquivos do jogador (`settings.ini`, `hud.ini`, `controls.ini`, `gameplay_mods.ini`) já são INI, e o §4 permitia um parser mínimo próprio. O schema é o mesmo do §4, com os campos em `[Mod]`:

```ini
[Mod]
Id=autor.exemplo          ; = nome da pasta; [a-z0-9._-], até 64
Name=Exemplo
Version=1.2.0             ; SemVer
Author=...
License=CC-BY-4.0         ; obrigatório
ApiVersion=1              ; > 1 desativa o mod com diagnóstico
Variant=ucus98615_v101    ; obrigatório
BootSha256=e0c59264...    ; opcional; se presente, precisa ser o da variante
Priority=100              ; opcional (ordem dos mods fora da lista)
Permissions=textures,hud,config,data
Requires=autor.base>=1.0.0, outro.mod
Conflicts=outro.hud
```

**Recursos por convenção de pasta** (cada um exige a permissão correspondente):

| Recurso | Arquivo | Permissão | Aplicação |
|---|---|---|---|
| `texture_pack` | `textures\**\*.png` | `textures` | `socom_texture_packs.cpp`, por nome de conteúdo |
| `hud_preset` | `hud.ini` | `hud` | Camada antes do `hud.ini` do jogador |
| `config_preset` | `settings.ini` | `config` | Camada antes do `settings.ini` do jogador (o jogador vence) |
| `data_override` | `data\PSP_GAME\...` | `data` | Overlay de VFS somente leitura |

**Allowlist de `data_override` (SPIKE-MOD-002, primeira versão).** Só `PSP_GAME/USRDIR/RUN/MOVIES/COMMON/*.pmf`: os cinco vídeos são lidos por nome e decodificados pelo host (sceMpeg + FFmpeg), então um PMF válido no lugar de outro não depende de formato interno do jogo. ZDB, BNK, ZAR, TEX e RAW continuam fora até serem decodificados. Um mod com arquivo fora da allowlist é recusado inteiro na carga.

**Overlay.** `mod_overlay_resolve()` é aplicado em `sceIoOpen` (só leitura; escrita e criação vão sempre ao caminho original), `sceIoGetstat` e `sceIoDread` (o substituto ocupa o lugar do original também no UMD virtual, com tamanho e setores próprios). A chave é o caminho relativo à pasta do jogo, sem diferenciar maiúsculas.

**Ordem e lista ativa.** `config\mods.ini` (`[Mods]`, uma linha `id=on|off` por mod, na ordem de carga; o último vence). Mods fora da lista entram depois, por `Priority` decrescente e `Id`, ligados. Dependências sobem antes dos dependentes; ciclos desativam os mods do ciclo; `Requires` ausente, inativo ou de versão menor e `Conflicts` ativo desativam o mod com o motivo. O plano tem um hash (FNV-1a de `id@versão:on/off`) registrado no log de cada sessão.

**Segurança (§8).** Recusados: pasta ou arquivo que seja link ou junction (reparse point), nomes reservados do Windows, `:` em nomes, caminhos de `data\` que saiam da pasta, qualquer executável ou script (`.dll`, `.exe`, `.bat`, `.ps1`, `.lua`, `.py`, `.asi` …), permissão `code`, mais de 50.000 arquivos, `mod.ini` acima de 64 KiB, arquivo de dados acima de 512 MiB, PNG acima de 8192 px ou 64 MiB.

**Interface.** Menu principal → MODS → INSTALLED MODS: liga/desliga (✕), muda a ordem (← →), DESFAZER (`mods.ini.bak`). As mudanças valem no próximo início. **Modo seguro** (`--safe-mode` ou Shift ao iniciar) não lê `mods\`.
