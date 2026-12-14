# ADR-0008 — Distribuição e proveniência

Status: **aceito** (revisão 2, 2026-10-07; revisão 1 "proposto" de 2026-10-05) · Relacionados: [11-packaging](../11-packaging.md), [ADR-0001](ADR-0001-limite-core-perfil.md), [ADR-0010](ADR-0010-versionamento-publicacao.md), [`THIRD_PARTY.md`](../../THIRD_PARTY.md)

## Contexto

- O C++ gerado a partir do executável comercial **não é automaticamente redistribuível**, e o binário nativo resultante também não.
- A licença MIT do kit não concede direitos sobre o jogo.
- O FFmpeg é LGPL-2.1+ e vem em DLLs.
- O CloudWorks do perfil VCS é CC BY-NC-SA 3.0.
- Em 2026-10-06 o usuário pediu a **primeira distribuição para publicação pública** (`dists/v1.0.0`). A revisão 1 exigia, para isso, uma revisão formal de proveniência; ela está registrada abaixo.

## Decisão

1. **Nunca entram em Git, CI pública ou pacotes:** o corpus gerado (`generated/`), o BOOT.BIN, a ISO, os PRX, os assets (ZDB, PMF, BNK, ZAR, TEX, RAW), os saves, os save states, os dumps e as capturas. O publicador aplica isso por allowlist explícita, denylist por nome e assinatura (`CD001`, `~PSP`, `PSF`, `PSMF`, ELF MIPS) e falha se algo escapar (TEST-PKG-001/002).
2. **O jogador fornece o jogo.** Na primeira execução o `socom-ftb.exe` importa os arquivos da ISO do próprio jogador para `%LOCALAPPDATA%` e só aceita o BOOT.BIN com o SHA-256 da variante validada. Sem a cópia do jogador o executável não roda: segmentos de dados, strings, áudio, vídeo, texturas e modelos vêm da cópia dele em tempo de execução.
3. **O pacote publicado contém o `socom-ftb.exe`**, que inclui o código do jogo **traduzido** para x64 pela recompilação estática. É o mesmo modelo de outros ports por recompilação estática distribuídos publicamente. **Risco residual registrado:** o código traduzido é obra derivada do executável comercial; o titular dos direitos pode objetar à redistribuição. A publicação é ato do usuário (distribuidor), que conhece esse risco; o projeto não publica nada em serviços externos.
4. **Revisão de proveniência (2026-10-07), registrada no `THIRD_PARTY.md`:**
   - framework e perfil: MIT (PSPRecomp, inclusive o código copiado do perfil VCS com proveniência);
   - trecho de correção de HUD em widescreen portado do WidescreenFixesPack (ThirteenAG): MIT, com o aviso em `app/licenses/`;
   - FFmpeg 7.1: LGPL-2.1+, linkagem dinâmica, build `--disable-everything` só com `atrac3p` e `h264` (linha de configuração lida das próprias DLLs), sem `--enable-gpl`/`--enable-nonfree`; texto da licença, linha de configuração, fonte correspondente (release 7.1) e oferta de fonte em `app/licenses/FFmpeg-SOURCE.txt`;
   - runtime C/C++ da Microsoft ligado estaticamente (`/MT`), sem DLLs de redistribuível;
   - ícone original, gerado por `tools/make_icon.py`, sem arte do jogo;
   - **excluídos:** CloudWorks (NC), Project2DFX, SMAA e SimulateHDR do VCS; nenhum código de emulador (PPSSPP ou outro).
5. **Identificação no pacote:** o `build-manifest.json` registra versão, commit do kit, estado sujo e hash das mudanças locais, hash da árvore do perfil, toolchain, dependências e hashes da variante (que identificam o insumo esperado, sem conter conteúdo do jogo). O README declara o caráter não oficial, a ausência de afiliação e que nenhum dado do jogo acompanha o pacote.
6. **Código de outros projetos** só entra depois de verificar licença e proveniência. Usar um projeto como referência de comportamento não autoriza copiar o código dele.

## Validação

- TEST-PKG-001/002/003/008 (allowlist, denylist, manifesto sem caminhos pessoais, licenças) executados pelo `scripts/test_publish_dist.ps1` e pelo próprio publicador em cada versão.
- `validation-report.md` de cada pacote.
