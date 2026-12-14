# 📦 11 — Configuração, diagnóstico e distribuição versionada

Status: **implementado** (§6) · Data: 2026-10-05, revisão 2026-10-07 · Base: PSPRecomp `f6e7d41` · Variante: `ucus98615_v101` (UCUS-98615 v1.01)

Relacionados: [ADR-0008](adr/ADR-0008-distribuicao-proveniencia.md) · [ADR-0009](adr/ADR-0009-workspace-caminhos.md) · [ADR-0010](adr/ADR-0010-versionamento-publicacao.md) · [ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md) · [10-testing](10-testing.md) · [12-backlog-and-gates](12-backlog-and-gates.md)

> **Implementado em 2026-10-07.** As seções 1–5 abaixo são o planejamento original; a §6 registra o que foi construído, as diferenças e onde está cada peça.

---

## 1. Configuração do jogador

**Objetivo.** Ter configuração persistente, validada, versionada, restaurável e separada da instalação.

**Escopo**
- Vídeo: janela, resolução interna, proporção, VSync, FPS (doc 05/06).
- Controles: bindings, sensibilidade, deadzones, presets (doc 07).
- HUD: visibilidade e presets (doc 08).
- Mods: lista ativa e ordem (doc 09).
- Diagnóstico: níveis de log, overlays.

**Não objetivos**
- Launcher elaborado antes de GATE-G2.
- Sincronização em nuvem.
- Perfis online.

**Evidência**
- O `vcs_config.cpp` usa INI somente leitura na pasta do exe, sem schema nem escrita (`vcs_config.cpp:702-797`). Estado: inspecionado.
- Os defaults do código diferem do INI distribuído, por exemplo FrameRate 240 contra 120 (`vcs_config.hpp:149`). Esse é um risco a evitar.

**Proposta**
- Os arquivos ficam em `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\config\` ([ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md)):
  - `settings.json` (vídeo, áudio, diagnóstico);
  - `bindings.json`;
  - `hud.json`;
  - `mods.json`.
- **Defaults** vêm de `app/defaults/*.json` dentro do pacote, que é somente leitura. Existe uma **única fonte de defaults**, usada tanto pelo código quanto pelo pacote, gerada no build.
- **Schema:** cada arquivo tem `schema_version` (inteiro). O formato textual e a biblioteca JSON serão decididos em G4, preferindo não adicionar dependência nova. Um parser mínimo próprio, com testes, é aceitável.
- **Validação:** campo desconhecido gera aviso e é ignorado; valor fora da faixa é limitado e registrado; arquivo corrompido aciona o fluxo abaixo.
- **Recuperação:**
  1. tentar o último backup válido;
  2. se não houver, restaurar os defaults;
  3. em ambos os casos, o original corrompido é preservado como `*.corrupt-<timestamp>`.
- **Restaurar padrões:** existe na interface nativa e na CLI (flag a definir em G4), por seção e geral.
- **Gravação atômica:** conforme ADR-0011.
- **Migração:** `vN → vN+1` com backup prévio. Uma versão antiga que encontre schema mais novo fica em somente leitura e mostra diagnóstico.

**Estados de erro**

| Situação | Comportamento |
|---|---|
| Arquivo ausente | Defaults |
| JSON inválido | Recuperação (acima) |
| Schema mais novo | Somente leitura, com aviso |
| Disco cheio ou falha de escrita | Mantém o arquivo anterior intacto e registra o erro |

**Testes:** TEST-CFG-001..008 ([10](10-testing.md)).

**Critério de aceite / DoD**
- Configurações sobrevivem a reinício e à troca de versão.
- A falha simulada durante a gravação não corrompe o arquivo.
- A restauração funciona por seção.

## 2. Interface nativa de configuração

- **Requisito:** interface in-game ou overlay nativo para vídeo, controles, HUD e mods, sem launcher elaborado.
- **Ordem de prioridade:**
  1. arquivos JSON + CLI de diagnóstico (G2/G3);
  2. overlay mínimo em G4.
- A tecnologia da UI não está decidida. Uma UI imediata dependeria de biblioteca nova e exige justificativa e licença; registrar em ADR quando for escolher.
- **Recuperação garantida:** um atalho de teclado e uma flag de CLI de "modo seguro" iniciam sem mods, com HUD e config padrão, e são sempre acessíveis.

## 3. Diagnóstico e logs

| Item | Proposta | Origem reutilizável |
|---|---|---|
| Log | `logs\socom-ftb-<timestamp>.log`, com rotação de N arquivos. Cabeçalho: versão, commit, variante, SHA do BOOT.BIN, mods ativos, patches ativos, opções de vídeo | `vcs_runtime_log.*` (estado: inspecionado) |
| Crash | `logs\crash-<timestamp>.txt` com PC de dispatch do guest e thread | `host/main.cpp:34-88` (inspecionado) |
| Imports desconhecidos | O `stop("Missing HLE import …")` do core é preservado; o perfil registra a biblioteca/NID e o contexto | `src/runtime.cpp:1158-1186` |
| Código não coberto | `stop("No recompiled function registered at …")` + dump do contexto | `src/runtime.cpp:659-661` |
| Histograma HLE | Contagem por NID, com marcação de stubs | Variável de ambiente `PSPRECOMP_HLE_HISTOGRAM` (core) |
| Frames | Overlay de FPS e frametime; contagem de quadros novos | `vcs_fps_overlay.*` |
| HUD/texturas | Modos de identificação (doc 08) | Proposto |

**Regras**
- Instrumentação pesada fica desligada em produção e sai do build Release quando for de tempo de compilação.
- Nenhum relatório é enviado automaticamente.
- Os logs não incluem dumps de memória, assets nem conteúdo proprietário. Dumps de RAM e de framebuffer existem só sob flag explícita e vão para `%LOCALAPPDATA%\…\captures\`, nunca para o pacote.

## 4. Distribuição versionada em `dists/`

Contrato §0.4 e [ADR-0010](adr/ADR-0010-versionamento-publicacao.md).

### 4.1 Estrutura do pacote (proposta)

```text
dists/v<semver>/
├── app/
│   ├── socom-ftb.exe            # nome proposto; target ainda não existe
│   ├── avcodec-*.dll, avformat-*.dll, avutil-*.dll, swresample-*.dll, swscale-*.dll  # só as necessárias, a confirmar em G3
│   ├── defaults/                # settings/bindings/hud padrão (somente leitura)
│   └── licenses/                # LICENSE do PSPRecomp (MIT), COPYING.LGPLv2.1 (FFmpeg), avisos de terceiros
├── README.md                    # instruções de preparação local, limitações, gates não aprovados
├── CHANGELOG.md                 # mudanças reais
├── build-manifest.json          # ver §4.3
├── validation-report.md         # testes EFETIVAMENTE executados e resultados
└── checksums.sha256             # SHA-256 de todos os arquivos, exceto ele mesmo
```

### 4.2 Allowlist e denylist

- **Allowlist explícita** (gerada pelo build) dos arquivos de `app/` e da raiz do pacote. Qualquer arquivo fora dela **falha a validação**.
- **Denylist** (validação adicional):
  - por extensão e nome: `*.iso`, `*.cso`, `*.7z`, `*.zip` do jogo, `*.zdb`, `*.pmf`, `*.at3`, `*.bnk`, `*.zar`, `*.raw`, `*.tex`, `BOOT.BIN`, `EBOOT.BIN`, `*.prx`, `*.elf`, `generated*/`, `*.sav`/`SAVEDATA/`, `*.ppm` e dumps;
  - por conteúdo: varredura de assinaturas `CD001`, `~PSP` e `\x7FELF` com `e_machine 8`.
- **Manifesto:** sem caminhos absolutos (regex para `[A-Za-z]:\\` e `C:\Users`) e sem nome de usuário.

### 4.3 `build-manifest.json` (schema proposto, `schema_version: 1`)

```json
{
  "schema_version": 1,
  "version": "0.1.0-alpha.1",
  "build_utc": "YYYY-MM-DDThh:mm:ssZ",
  "sources": {
    "psprecomp_commit": "<sha>",
    "psprecomp_dirty": false,
    "local_changes_id": null
  },
  "toolchain": { "msvc": "14.51.36231", "windows_sdk": "10.0.26100.0", "cmake": "4.3.1", "ninja": "1.13.2", "build_type": "Release", "options": {} },
  "platform": "windows-x64",
  "variant": { "id": "ucus98615_v101", "disc_id": "UCUS98615", "boot_bin_sha256": "e0c59264…", "iso_sha256": "1bd7374c…" },
  "generator": { "tool": "psp_recomp", "commit": "<sha>", "load_base": "0x08804000", "unit_span": "0x20000" },
  "dependencies": [{ "name": "FFmpeg", "version": "7.1", "license": "LGPL-2.1-or-later", "linkage": "dynamic" }],
  "features_present": ["…somente recursos efetivamente presentes…"],
  "gates_passed": ["G0"],
  "tests_executed": "validation-report.md",
  "limitations": ["…"],
  "redistribution": "local-only"
}
```

Os valores entre `<>` e as reticências são **ilustrativos**. Os hashes de variante identificam o insumo e não contêm conteúdo do jogo.

**Regras do manifesto**
- `psprecomp_dirty` é obtido com `git status --porcelain`.
- `local_changes_id` é o hash do `git diff` quando houver modificações.
- `features_present` lista só o que passou nos testes correspondentes.

### 4.4 Fluxo de publicação (script proposto `scripts/publish_dist.ps1`, G7)

1. **Pré-condições:**
   - a versão é SemVer válida;
   - `dists/<versão>` **não existe**; caso contrário, recusa e sai com código ≠ 0;
   - lock exclusivo `out/staging/.publish.lock` (criação exclusiva; se o lock já existir, recusa);
   - a árvore do kit está limpa, ou o estado sujo é registrado.
2. **Build** em `out/build/<config>`, sempre fora de `dists/`.
3. **Staging** em `out/staging/<versão>`: copiar só os itens da allowlist e gerar README, CHANGELOG e manifesto.
4. **Validação:** allowlist, denylist, manifesto sem caminhos absolutos e `validation-report.md` presente. Os testes de fumaça do pacote rodam a partir do staging, em outro diretório corrente.
5. **Checksums:** `checksums.sha256` calculado por último, excluindo ele mesmo; em seguida, verificação por releitura.
6. **Promoção:**
   - se `out/` e `dists/` estão no mesmo volume (caso atual, C: NTFS): `rename`;
   - senão: copiar para `dists/.<versão>.partial`, verificar os checksums e então `rename`.
7. **Falha em qualquer etapa:**
   - remove só o staging e o `.partial` desta execução;
   - libera o lock;
   - **não toca** em `dists/<outras versões>`.
8. **Pós-condição:** releitura de `dists/<versão>/checksums.sha256` contra os arquivos.

Uma pasta publicada é **imutável**. Correções saem em nova versão (`-alpha.N+1`). Para remover uma versão é preciso um pedido explícito do usuário.

### 4.5 Proteção da ISO, de releases anteriores e dos dados do jogador

- **ISO:**
  - toda ferramenta que a lê (`prepare_game.py`) abre em `rb`;
  - registra o SHA-256 antes e depois e falha se mudar;
  - nunca escreve em `iso/`.
  - O 7z original também é preservado.
- **Releases anteriores:** o publicador só lista `dists/` para checar colisão. O teste TEST-PKG-004 compara os checksums de `v_anterior` antes e depois de publicar `v_nova`.
- **Dados do jogador:**
  - ficam em `%LOCALAPPDATA%`, nunca no pacote;
  - uma atualização de versão preserva config, saves e mods;
  - migração com backup;
  - mods incompatíveis são desativados com diagnóstico ([ADR-0011](adr/ADR-0011-persistencia-dados-jogador.md)).
- **Execução:** a partir de `dists/<versão>/app/socom-ftb.exe`, por atalho ou de outro diretório corrente. O game root vem da config do usuário ou da CLI, nunca de caminho embutido.

### 4.6 Maturidade e rótulos

- **Pré-1.0:** `v0.x.y-alpha.N` enquanto houver gates P0 abertos.
- **`-beta.N`:** só quando G3 estiver aprovado.
- **`v0.x.y` sem sufixo:** só quando G7 estiver aprovado.
- O README de cada pacote lista os gates aprovados e os pendentes. Nenhum pacote anuncia "campanha completa", "60 FPS validado" ou "release final" sem a evidência correspondente no `validation-report.md`.

## 5. Requisitos deste documento

| ID | Requisito | Prioridade | Gate |
|---|---|---|---|
| REQ-CFG-001 | Configuração persistente em `%LOCALAPPDATA%`, com `schema_version` e migração com backup | P1 | G4 |
| REQ-CFG-002 | Gravação atômica e recuperação de arquivo corrompido | P1 | G4 |
| REQ-CFG-003 | Restauração de padrões por seção e global; modo seguro sempre acessível | P1 | G4 |
| REQ-CFG-004 | Uma versão antiga não corrompe schema novo | P1 | G7 |
| REQ-CFG-005 | Logs com build, variante, mods, patches e falhas de HLE, sem dados proprietários | P0 | G2 |
| REQ-CFG-006 | Modos de diagnóstico para imports desconhecidos, código não coberto, frames, HUD e texturas, desligados em produção | P0 | G2 |
| REQ-PKG-001 | Uma pasta por versão em `DIST_ROOT`, no formato SemVer, sem sobrescrita | P1 | G7 |
| REQ-PKG-002 | Fluxo build → staging → validação → checksums → promoção, com lock e sem resíduo em falha | P1 | G7 |
| REQ-PKG-003 | Allowlist e denylist; nenhum conteúdo comercial, corpus ou dados privados no pacote | P0 | G7 |
| REQ-PKG-004 | `build-manifest.json` completo, sem caminhos pessoais | P1 | G7 |
| REQ-PKG-005 | Licenças e avisos (MIT do kit, LGPL do FFmpeg) e oferta de fonte do FFmpeg | P0 | G7 |
| REQ-PKG-006 | Pacote executável de qualquer diretório corrente, com dados do jogo resolvidos por config ou CLI | P1 | G7 |
| REQ-PKG-007 | Rótulos de maturidade coerentes com os gates aprovados | P0 | G7 |

Os testes correspondentes (TEST-CFG-*, TEST-PKG-*, TEST-WS-*) estão em [10-testing](10-testing.md).


---

## 6. Implementação (2026-10-07)

### 6.1 Configuração do jogador

- **Formato:** INI, não JSON. Os arquivos do jogador já eram INI (`controls.ini`, `hud.ini`, `gameplay_mods.ini`) e o §1 permitia evitar dependência nova. O schema vai em `[Meta] SchemaVersion`.
- **Arquivos** em `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\config\`: `settings.ini` (vídeo, áudio, mouse, texturas, jogo), `controls.ini`, `hud.ini`, `gameplay_mods.ini`, `mods.ini`.
- **Fonte única de padrões:** os valores padrão vivem no código (`host/socom_config.hpp`); `socom-ftb --write-default-settings <arquivo>` gera a cópia de referência que o publicador põe em `app/defaults/settings.ini` (o programa não lê esse arquivo).
- **Camadas:** padrões → `SocomFTB.ini` ao lado do exe (só em desenvolvimento; o pacote não traz) → presets de mods → `settings.ini` do jogador. `PSPRECOMP_CONFIG` substitui tudo por um arquivo (testes).
- **Gravação** (`update_player_settings`): mantém linhas e comentários, troca o valor no lugar, grava em `.tmp` e substitui com `ReplaceFileW`, deixando o anterior em `.bak` (REQ-CFG-002). Arquivo com NUL/binário → movido para `settings.ini.corrupt-<data>` e o `.bak` é usado. Schema mais novo → só leitura (REQ-CFG-004).
- **Restaurar padrões:** OPTIONS → VIDEO / AUDIO → RESTORE DEFAULTS; HUD → PRESET: ORIGINAL; MODS → RESET TO DEFAULTS; CONTROLS → RESET TO DEFAULTS; e `--reset-settings` (move todos os arquivos de config para `config\backup-<data>\`).
- **Modo seguro:** `--safe-mode` ou Shift segurado ao iniciar: padrões embutidos, sem `mods\`, HUD original, nada gravado (REQ-CFG-003).
- **Interface:** OPTIONS → VIDEO / AUDIO (tela cheia, VSync, widescreen, filtragem, FPS, segundo plano, volume, mouse) e MODS → UI / DISPLAY no menu principal (§13.5 do doc 05).
- **Chaves de UI / DISPLAY (2026-10-07):** `[Display] OutputResolution=Auto|LxA` (imagem final; não reutiliza `ResolutionMode`/`Width`/`Height`, que definem a janela e o k do widescreen), `[Rendering] InternalScale` (o menu oferece 1–4; o INI aceita 1–8) e `MSAA` (o menu grava 1 ou 4; `AntiAliasing=On|Off` também é aceito), `[Interface] HudStyle=Original`, `Crosshair`, `CrosshairColor`, `CrosshairSize`, `CrosshairOpacity`, `CrosshairSpread`, `CrosshairOutline` ([08 §B6.2](08-hud-and-textures.md)). Um `settings.ini` da v1.0.0 é lido sem mudanças.
- Testes: `tests/socom_profile_tests.cpp` (TEST-CFG-001…006).

### 6.2 Jogo do jogador e primeira execução

- Sem jogo configurado, o executável explica o que precisa, pede a ISO (diálogo do Windows) e importa `PSP_GAME/` (sem `SYSDIR/UPDATE`) para `%LOCALAPPDATA%\...\game\` com janela de progresso (`host/socom_game_import.cpp`). A ISO é aberta só para leitura com `FILE_SHARE_READ`; tamanho e data são comparados antes e depois; a imagem inteira é hasheada (identifica o dump) e o BOOT.BIN precisa ter o SHA-256 da variante. A cópia vai para `game.partial` e só é renomeada no fim.
- Arrastar a ISO sobre o exe, `socom-ftb <pasta do jogo>`, `[Game] Root=` e a pasta `PSP_DATA` antiga também funcionam (`host/socom_bootstrap_paths.cpp`).
- O executável é de subsistema GUI: erros aparecem em caixa de diálogo com o caminho do log; `--console` abre um console de diagnóstico.

### 6.3 Diagnóstico

- Log em `logs\socom-ftb.log` (versão, commit, variante, modo seguro, camadas de config, avisos, plano de mods, texturas, eventos), com as 5 sessões anteriores em `socom-ftb-1..5.log`.
- Relatório de falha `logs\crash-<data>.txt` (exceção, endereço, RVA, PC e thread do guest, registradores) e caixa de diálogo.
- O manifesto e o executável não contêm caminhos pessoais (verificado pelo publicador).

### 6.4 Publicação (`scripts/publish_dist.ps1`)

- Fluxo do §4.4 com os códigos de saída 2 (argumentos), 3 (versão existe), 4 (lock), 5 (build), 6 (validação), 7 (promoção), 8 (fumaça), 9 (falha simulada).
- Build com `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` (runtime C++ estático) e `-DSOCOM_PORT_VERSION=<versão>`, que vai para o recurso de versão do exe, o `--version`, o log e o relatório de falha.
- `build-manifest.json` segue o §4.3: commit do kit, `psprecomp_dirty`, hash do `git diff` (`local_changes_id`) e da árvore do perfil, versões de MSVC, Windows SDK, CMake e Ninja lidas do build (só os números, nunca caminhos), variante, FFmpeg, SHA-256 do exe e das DLLs, `features_present`, `gates_passed` (com as ressalvas), `limitations` e `redistribution`. Gravado em UTF-8 sem BOM.
- Allowlist exata de 18 arquivos; denylist por nome (ISO, ZDB, PMF, BNK, ZAR, PRX, ELF, BOOT/EBOOT, saves, save states, PDB/MAP, `generated/`, `PSP_GAME/`) e por assinatura (`CD001` em 0x8001, `~PSP`, `\0PSF`, `PSMF`, ELF MIPS); manifesto e documentos sem caminho absoluto nem nome de usuário; o exe sem o caminho do workspace.
- Fumaça a partir do staging com outro diretório corrente: `--write-default-settings`, `--version` e, com `-GameRoot`, um boot até o título com dados isolados (`scripts/smoke_test_package.ps1`, que também cobre a importação de uma ISO).
- Testes do próprio publicador: `scripts/test_publish_dist.ps1` (TEST-PKG-001…010, TEST-WS-002/006), com `dists/` temporário.

### 6.5 Rebatismo para 0.70.0 e publicação no GitHub (2026-12-14)

- A pedido explícito do usuário, o pacote local `dists/v1.0.0`, que nunca saiu da máquina, foi **rebatizado como 0.70.0**, a primeira versão pública e experimental.
  - A `v0.70.0` foi gerada pelo `publish_dist.ps1` a partir do código atual. Assim o exe, o `--version`, o manifesto e os READMEs dizem 0.70.0.
  - Depois disso, `dists/v1.0.0` foi removida, também a pedido explícito ([ADR-0010](adr/ADR-0010-versionamento-publicacao.md)).
- **Release no GitHub:**
  - repositório público <https://github.com/felipeAguiarCode/rea-socom-fireteam-bravo>, tag `v0.70`, título `v0.70`;
  - um único asset, `sft-0.70.zip`: a pasta `dists/v0.70.0` inteira dentro de `sft-0.70/`, gerado fora de `dists/` (em `out/release/`);
  - o SemVer interno continua `0.70.0`, porque o CMake e o publicador exigem SemVer.
- **Publicação executada (2026-12-14):**
  - 1ª tentativa, código 8: `-GameRoot` relativo não existe no diretório corrente da fumaça, e nada foi promovido;
  - 2ª tentativa, com caminho absoluto: fumaça PASS e promoção por rename;
  - `--version` → "0.70.0"; 17 checksums conferidos.
- **Erro conhecido no pacote:** o `validation-report.md` da `v0.70.0` diz "CMake 4.3.1", mas a versão medida é 4.4.4, que é a registrada no `build-manifest.json`. Como os pacotes são imutáveis, a correção foi feita só na fonte (`docs/release/v0.70.0-validation-report.md`).
- **Código-fonte no GitHub:** snapshot limpo, com histórico próprio, gerado por `scripts/export_source.ps1`. O checkout do kit (`sdk/`, antes `engine/`) não ganha commit, branch nem remote.
  - Entram a raiz do workspace (README em inglês, `LICENSE`, `.gitignore`, `CLAUDE.md`, os documentos de planejamento, `.preview/` e `.github/`) e `sdk/`. O script usa o nome atual da pasta do kit.
  - Ficam de fora `.git`, `out/`, `profiles/vcs/` (o corpus do GTA VCS e o CloudWorks NC), `docs/VCS_*.md` e os derivados locais (`generated/`, `game/`, `analysis/`, `captures/`, `progress/`).
  - O script valida o resultado com a mesma denylist por nome e por assinatura do publicador e procura caminhos pessoais.
- **FFmpeg do perfil:** passou a ficar em `profiles/socom_ftb/third_party/ffmpeg` (cópia idêntica à do VCS), para o perfil compilar sem `profiles/vcs`. O `.gitignore` do kit tem exceções só para essas DLLs e libs.
- **Mídia do README (pedido explícito do usuário):** o README da raiz segue o formato de `akitaonrails/rea-sega-rally-revo`, com prints e um trecho de gameplay.
  - A mídia fica em **`.preview/`** na raiz (pedido do usuário): JPGs, prévia em GIF e clipe MP4 com som. Cada imagem aparece no README junto da seção que ela mostra.
  - Ela foi capturada de uma sessão isolada (`captures/readme`, `OSNAP` e `ddagrab` do ffmpeg, áudio por `PSPRECOMP_AUDIO_WAV`) e convertida.
  - É a **única exceção** à regra de que capturas não são publicadas: `captures/` continua local e fora do Git, e só a mídia escolhida para o README vai para `.preview/`.

### 6.6 Versão 0.71.0 (2026-12-14)

- **Pedido explícito do usuário:** "deixe o draw distance default em 8x, crie uma nova dist". A versão sobe um minor por trazer recursos novos: draw distance (padrão 8X), contador de desempenho e benchmark ([05 §13.6 e §13.7](05-graphics-and-widescreen.md)).
- **Publicação executada:** `publish_dist.ps1 -Version 0.71.0 -GameRoot <caminho absoluto>`.
  - Build com `SOCOM_PORT_VERSION=0.71.0`, validação, fumaça PASS (processo vivo, quadro, ISO intacta, log) e promoção por rename para `dists/v0.71.0`.
  - Conferido: `--version` → "0.71.0"; `app/defaults/settings.ini` com `DrawDistance=8`; manifesto com CMake 4.4.4 e Ninja 1.13.2, iguais aos do relatório de validação; 17 checksums conferidos.
  - Depois, o `out/socom` voltou a `0.0.0-dev`, com os testes do perfil em 136/136.
- O `build-manifest.json` agora lista também UI / DISPLAY, o draw distance e o contador de desempenho em `features_present`.
- **GitHub (pedido explícito do usuário, "publique no github"):**
  - release `v0.71`, com um único asset, `sft-0.71.zip`: a pasta `dists/v0.71.0` dentro de `sft-0.71/`, gerado em `out/release/`;
  - o código foi exportado pelo `export_source.ps1` e enviado ao `main` do repositório público.
