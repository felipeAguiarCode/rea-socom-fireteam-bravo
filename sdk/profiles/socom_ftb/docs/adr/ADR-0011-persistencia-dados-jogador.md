# ADR-0011 — Persistência dos dados do jogador entre versões

Status: **aceito** (implementado, 2026-10-07) · Data: 2026-10-05 · Relacionados: [11-packaging](../11-packaging.md), [04-runtime-and-hle](../04-runtime-and-hle.md)

## Contexto

O VCS grava saves, config e log na pasta do executável (`vcs_profile.cpp:2203-2290`, `vcs_config.cpp:738-745`). Isso é incompatível com pacotes imutáveis em `dists/<versão>/`.

## Decisão

**Raiz dos dados**
- `%LOCALAPPDATA%\SOCOM-FTB\<variant_id>\`, com as subpastas `config\`, `saves\`, `mods\`, `cache\`, `logs\` e `backups\`.
- `<variant_id>` vale `ucus98615_v101`.
- Um override por variável de ambiente é permitido só para testes. O nome da variável será definido em G2.

**Schemas e migração**
- Todo arquivo de config ou manifesto tem `schema_version`.
- A migração só avança de versão, e antes dela é feito backup em `backups\<timestamp>\`.
- Uma versão antiga que encontre um schema mais novo **não escreve**: abre em somente leitura, com diagnóstico, ou recusa.

**Gravação atômica**
1. Gravar num arquivo temporário no mesmo diretório.
2. Fazer flush.
3. Substituir com `ReplaceFileW` ou `MoveFileExW(MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)`.

**Saves do jogo**
- A semântica de savedata do PSP, implementada via HLE, é mapeada para `saves\`, com estrutura compatível com `SAVEDATA/<gameName+saveName>/`.
- Savestates de emulador **não** são suportados nem prometidos.

**Mods após atualização**
- Mods incompatíveis com a nova versão são desativados com diagnóstico, nunca aplicados silenciosamente.

## Validação

Pelos testes TEST-CFG-001 a TEST-CFG-008 (doc 10):
- preservação dos dados entre versões;
- migração com backup;
- recusa de downgrade;
- gravação atômica sob falha simulada.
