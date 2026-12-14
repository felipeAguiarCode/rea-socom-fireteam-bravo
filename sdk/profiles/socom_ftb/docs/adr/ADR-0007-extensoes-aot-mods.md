# ADR-0007 — Extensões AOT e mods

Status: **aceito** (2026-10-07) · Data: 2026-10-05 · Relacionados: [09-modding](../09-modding.md), [03-reverse-engineering](../03-reverse-engineering.md)

## Decisão

1. **v1 aceita só mods de dados:**
   - packs de texturas;
   - presets e layout de HUD;
   - configurações;
   - substituições de arquivos de dados **explicitamente suportados**, via overlay de VFS no HLE de `IoFileMgrForUser`/UMD, aplicadas em ordem determinística.

   Os dados originais em `GAME_WORK_ROOT` permanecem intactos.
2. **Mods de código.** Patches de instruções MIPS em memória **não alteram** o C++ AOT já compilado, portanto mods desse tipo são **recusados**. Mudanças de código passam por um destes caminhos:
   - hooks registrados no manifesto de patches da variante;
   - substituições nativas (`register_function` ou `register_native_fast_path`);
   - regeneração do corpus, via gerador ou configuração.

   O manifesto de cada mod declara se exige rebuild, reinício ou apenas recarga.
3. **Nenhuma edição manual do corpus gerado.**
   - **Pendente (TASK-G1-08):** definir como o gerador intercepta pontos de hook. Duas opções:
     - entrada de função substituída via `register_function`, suficiente quando o hook substitui a função inteira;
     - lista de sites de chamada configurada no gerador (como o `vcs_codegen_main.cpp` faz por código), nesse caso como configuração de dados e não como fork do gerador.

     Os critérios estão em [03](../03-reverse-engineering.md).
4. **Plugins e DLLs ficam fora do v1 (P2).** Exigem uma ADR própria cobrindo API/ABI, segurança, isolamento, permissões e compatibilidade. Nenhuma DLL é carregada silenciosamente.

## Validação

- Testes TEST-MOD-* do doc 09.
- Verificação de que nenhum patch de corpus existe fora do gerador (TEST-QA-002).

## Situação (2026-10-07)

Mods são só de dados (texturas, presets de HUD e de configuração, vídeos da allowlist), carregados por `host/socom_mods.cpp` ([09](../09-modding.md) §15); manifesto com permissão `code` ou qualquer executável/script recusa o mod. Mudança de comportamento continua sendo hook registrado no perfil + novo build; o corpus gerado nunca é editado.
