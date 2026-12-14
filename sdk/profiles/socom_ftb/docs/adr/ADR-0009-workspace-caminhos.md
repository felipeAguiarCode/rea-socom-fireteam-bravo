# ADR-0009 — Workspace e resolução de caminhos

Status: **aceito** (2026-10-07) · Data: 2026-10-05 · Relacionados: [00-feasibility](../00-feasibility.md#1-mapa-de-caminhos-confirmado), [CLAUDE.md do workspace](../../../../../CLAUDE.md)

## Decisão

**Sessões e build**
- As sessões de desenvolvimento partem de `WORKSPACE_ROOT = C:\Apps\socom\fireteam`, a pasta pai.
- Os comandos de build usam `KIT_ROOT` explicitamente (`cmake -S PSPRecomp -B PSPRecomp/out/...`), sem depender do diretório corrente.

**Pastas do contrato**
- As três pastas estão confirmadas: `PSPRecomp/`, `iso/` e `dists/`.
- Não criar `dist/`, `DIST/` nem `PSPRecomp/dists/`.

**Ambiente**
- Windows nativo; não misturar caminhos do WSL.
- Todo caminho vai entre aspas, porque o nome da ISO contém espaços e parênteses.

**Dados do jogo**
- O executável encontra os dados do jogo nesta ordem:
  1. argumento de CLI;
  2. config do usuário em `%LOCALAPPDATA%\SOCOM-FTB\<variant_id>\config` ([ADR-0011](ADR-0011-persistencia-dados-jogador.md)).
- **Nunca** embutir um caminho absoluto do desenvolvedor.
- A pasta do executável não serve como fonte de dados mutáveis.
- O executável funciona quando iniciado da pasta da versão, por atalho ou de qualquer outro diretório corrente (TEST-WS-*).

**Git**
- O workspace não é versionado e não deve ser inicializado automaticamente. Se um dia for, `iso/` e `dists/` ficam no ignore.
- No kit, adicionar `/profiles/socom_ftb/generated/` ao `.gitignore` antes de gerar o corpus (TASK-G0-02).

## Validação

Pelos testes TEST-WS-001 a TEST-WS-006 (doc 10).

## Situação (2026-10-07)

Seguido na implementação: o executável não depende do diretório corrente nem de caminho embutido (testado rodando do pacote com outro diretório corrente), os dados do jogador ficam em `%LOCALAPPDATA%`, builds e staging em `PSPRecomp/out/` e pacotes só em `dists/v<semver>/`.

## Situação (2026-12-14)

- **Kit renomeado.** O usuário renomeou a pasta do kit de `PSPRecomp/` para **`engine/`**. Os scripts derivam a raiz do kit da própria posição (`$PSScriptRoot`, `%~dp0`) e não precisaram mudar. O `CLAUDE.md`, o README do perfil e o README da raiz usam `engine/`. Os documentos acima e os docs 00–12 mantêm `PSPRecomp/` como registro histórico.
- **Cache de build reconfigurado.** O `CMakeCache.txt` guarda caminhos absolutos, então `engine/out/socom` foi reconfigurado do zero.
- **Kit renomeado de novo (2026-12-14).** A pedido do usuário, `engine/` passou a se chamar **`sdk/`**. O `CLAUDE.md`, os READMEs e o snapshot público usam `sdk/`. Como antes, os scripts não mudam, e os caches de `out/` são reconfigurados do zero.
- **Raiz publicada no GitHub.** A raiz do workspace passou a ser a fonte de um repositório público (snapshot por `scripts/export_source.ps1`, [11 §6.5](../11-packaging.md)). O `.gitignore` da raiz ignora `iso/` e `dists/`, como previsto acima. O workspace continua sem Git; o repositório vive numa pasta de exportação separada.
