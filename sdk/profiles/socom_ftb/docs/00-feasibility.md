# 🔎 00 — Diagnóstico e viabilidade

Status: proposto (planejamento) · Data: 2026-10-05 · Base: PSPRecomp `f6e7d41` · Variante: `ucus98615_v101` (UCUS-98615 v1.01)

Relacionados: [01-prd](01-prd.md) · [02-architecture](02-architecture.md) · [03-reverse-engineering](03-reverse-engineering.md) · [04-runtime-and-hle](04-runtime-and-hle.md) · [12-backlog-and-gates](12-backlog-and-gates.md) · [ADR-0009](adr/ADR-0009-workspace-caminhos.md)

Este documento registra **o que foi verificado** na sessão de planejamento de 2026-10-05 e o que ainda é hipótese. Toda a coleta foi feita em modo somente leitura:

- nenhuma compilação, execução do jogo ou extração para disco;
- nenhuma alteração no kit, em `iso/` ou em `dists/`.

Estados usados: **documentado** (consta em README ou doc), **inspecionado** (lido no código ou nos bytes), **testado** (executado; nenhum item desta sessão), **proposto**, **desconhecido** e **bloqueado por insumo**.

---

## 1. Mapa de caminhos confirmado

| Nome lógico | Caminho resolvido | Estado |
|---|---|---|
| `WORKSPACE_ROOT` | `C:\Apps\socom\fireteam` | Inspecionado. Windows nativo, NTFS. **Não é repositório Git** e não deve ser inicializado automaticamente. |
| `KIT_ROOT` | `C:\Apps\socom\fireteam\PSPRecomp` | Inspecionado. Checkout local existente, reutilizado sem clone, pull, reset ou troca de branch. |
| `ISO_ROOT` | `C:\Apps\socom\fireteam\iso` | Inspecionado. Somente leitura. |
| `DIST_ROOT` | `C:\Apps\socom\fireteam\dists` | Inspecionado. Existe e está vazio. **Não há `DIST/` nem `dist/` concorrente**, portanto não há ambiguidade. |
| `PROFILE_ROOT` | `…\PSPRecomp\profiles\socom_ftb` | Criado nesta etapa apenas com `README.md` e `docs/`. |
| `BUILD_ROOT` | `…\PSPRecomp\out` | Não existe. Já está ignorado (`/out/` no `.gitignore` do kit). |
| `GAME_WORK_ROOT` | `…\PSPRecomp\profiles\socom_ftb\game\ucus98615_v101` | Proposto. Já está ignorado (`/profiles/*/game/`). |

Os nomes lógicos são conceitos desta especificação, **não variáveis nem flags do PSPRecomp**.

### 1.1 Estado do kit (`KIT_ROOT`)

- **Revisão:** branch `main`, commit `f6e7d415c7f447b934cc3865a31eb725f353d659` (2026-08-13, "Merge pull request #2 … revert-aot-hot-register-cache").
- **Remoto:** `origin https://github.com/jessicanataliagta/PSPRecomp`.
- **Árvore de trabalho:** limpa antes desta etapa, sem modificações e sem arquivos ignorados presentes.
- **Arquivos rastreados:** 511, incluindo 237 do corpus gerado do VCS (`profiles/vcs/generated/`) e 148 de `profiles/vcs/third_party/` (FFmpeg e outros).
- **Política de ignore existente** (`.gitignore`): `*.elf`, `*.iso`, `*.cso`, `PSP_DATA/`, `SAVEDATA/`, `/profiles/*/{game,analysis,progress,captures}/`, `/out/`, `/build/`.
- **Lacuna:** `profiles/socom_ftb/generated/` **não** está ignorado, porque o corpus do VCS é versionado. É preciso adicionar a regra (TASK-G0-02) antes de gerar o corpus do SOCOM.

### 1.2 Insumos em `ISO_ROOT`

| Arquivo | Natureza real | Tamanho | SHA-256 |
|---|---|---|---|
| `SOCOM_ U.S. Navy SEALs - Fireteam Bravo.zip` | **Arquivo 7z** (assinatura `7z\xBC\xAF`) com extensão `.zip`; contém só a ISO abaixo | 286.811.210 | `797fc890cb61f1f52d1988870e770074231f1e5ab6c39d7879a2bc5273564d04` |
| `SOCOM - U.S. Navy SEALs - Fireteam Bravo (USA).iso` | ISO9660 (`CD001`), extraída pelo usuário durante a sessão | 560.168.960 | `1bd7374ce5cdde045ea8d2b8705a8b46d6926dde683d0c0b1afd93bb4c6499c9` |

Os dois arquivos são preservados. **A fonte selecionada explicitamente é a ISO**, conforme o manifesto de variante proposto em [03](03-reverse-engineering.md). O 7z fica registrado apenas como origem. Toda etapa futura que ler a ISO deve conferir o hash antes e depois.

### 1.3 Ambiente

| Item | Valor | Estado |
|---|---|---|
| SO | Windows 11 Pro 10.0.26300 (nativo; WSL presente, não utilizado) | Inspecionado |
| CPU / GPU / RAM | Intel Core 7 150U · NVIDIA GeForce MX570 A + Intel Graphics · 31,7 GB | Inspecionado |
| Compilador | VS 2026 Build Tools 18.7, MSVC 14.51.36231 (`cl` 19.51.36248), Windows SDK 10.0.26100.0 | **Testado** (framework compilado em 2026-10-05) |
| CMake / Ninja | 4.3.1-msvc1 / 1.13.2, **embutidos no VS e fora do PATH** | Inspecionado |
| Ativação | `C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\Tools\VsDevCmd.bat -arch=x64 -host_arch=x64` | Inspecionado (existe) |
| Python | 3.14.6 (somente stdlib; sem `py7zr` ou `pycdlib`) | Inspecionado |
| Ausentes no PATH | cmake, ninja, cl, clang, 7z, Ghidra | Inspecionado |

**Divergência:** o README e os scripts do VCS pedem Visual Studio 2022 (`-G "Visual Studio 17 2022"`), que não está instalado. A solução é usar `-G Ninja` dentro do ambiente do `VsDevCmd.bat`, como já documentado em `docs/VCS_NINJA_BUILD.md` (para o VCS).

**Testado em 2026-10-05 (TASK-G0-01):**
- o framework sem perfil compila em cerca de 31 s;
- avisos: C4244 ×4, C4324 ×1 e D9025 (`/Ob2` → `/Ob3`), sem impacto;
- `ctest`: 1/1 aprovado (`psprecomp_tests`).

O `VsDevCmd.bat` também imprime "`vswhere.exe` não é reconhecido", o que é inofensivo.

---

## 2. Identidade da variante

Fonte: metadados lidos diretamente da ISO, sem gravar nada em disco.

| Campo | Valor |
|---|---|
| Título (`PARAM.SFO`) | SOCOM: U.S. Navy SEALs Fireteam Bravo |
| `DISC_ID` | `UCUS98615` · `UMD_DATA.BIN`: `UCUS-98615\|7C20878FC7BB73AB\|0001\|G` |
| `DISC_VERSION` | 1.01 |
| `REGION` | 32768 (0x8000) |
| `PSP_SYSTEM_VER` | 2.00 |
| `CATEGORY` / `PARENTAL_LEVEL` | UG / 9 |
| Volume ISO | `SOCOM_FTB`, criado 2005-10-09, 273.520 setores |
| `variant_id` proposto | `ucus98615_v101` |

Não confundir com Fireteam Bravo 2/3 nem com os SOCOM de PS2. A identidade é confirmada pelo `DISC_ID` e pelo título.

### 2.1 Executáveis e módulos

| Caminho na ISO | Tipo | Tamanho | SHA-256 | Observação |
|---|---|---|---|---|
| `PSP_GAME/SYSDIR/EBOOT.BIN` | `~PSP` **criptografado** (tag `0xC0CB167C`, decrypt_mode 9) | 5.604.704 | `e981c61c92e7d15235639fe6e95df0248588420c27ed38e2190e768a295297bf` | modname `APP_APPLICATION_NAME`, elf_size 5.604.368 |
| `PSP_GAME/SYSDIR/BOOT.BIN` | **ELF em claro**, `e_type 0xFFA0` (PRX), `e_machine 8` | 5.604.368 | `e0c59264362281904bd5149325f985a96d1b15269da4ba4fefa9afd66dea961b` | Ver §2.2 |
| `USRDIR/RUN/PRX/kmodule/audiocodec.prx` | `~PSP` kernel, comprimido | 3.200 | `01b1fb6c…3b920` | `sceAudiocodec_Driver` |
| `USRDIR/RUN/PRX/kmodule/mpegbase.prx` | idem | 5.792 | `63215718…19e3d` | `sceMpegbase_Driver` |
| `USRDIR/RUN/PRX/kmodule/sc_sascore.prx` | idem | 6.400 | `8b0d7b40…f3fce` | `sceSAScore` |
| `USRDIR/RUN/PRX/kmodule/usbpspcm.prx` | idem | 14.960 | `d77b7213…87ef7` | `sceUSB_PSPComm_Driver` |
| `USRDIR/RUN/PRX/kmodule/videocodec.prx` | idem | 4.016 | `ff5c874a…98cc4` | `sceVideocodec_Driver` |
| `USRDIR/RUN/PRX/module/libatrac3plus.prx` | `~PSP` user | 20.288 | `f5102cb6…dc89` | `sceATRAC3plus_Library` |
| `USRDIR/RUN/PRX/module/mpeg.prx` | `~PSP` user | 46.160 | `363dc3c0…c514` | `sceMpeg_library` |
| `PSP_GAME/SYSDIR/UPDATE/*` | Updater de firmware 2.00 | — | — | Irrelevante; excluído |

Os hashes completos dos PRX estão em [03-reverse-engineering](03-reverse-engineering.md).

### 2.2 BOOT.BIN × EBOOT.BIN

O cabeçalho `~PSP` do EBOOT declara exatamente o layout do BOOT.BIN:

| Campo | `~PSP` (EBOOT) | ELF (BOOT.BIN) |
|---|---|---|
| Tamanho do ELF | 5.604.368 | 5.604.368 |
| Entry | `0x4DDC` | `0x4DDC` |
| Module info | `0x3EE47C` | `p_paddr` PH0 = `0x3EE47C` |
| BSS | `0x11F824` | `0x12146C − 0x1C48 = 0x11F824` |
| Segmentos | {`0x0`/`0x45B5F4`, `0x45B5F8`/`0x12146C`} | PH0 `0x0`/`0x45B5F4` RX · PH1 `0x45B5F8`/`0x12146C` RW |

**Hipótese forte:** o BOOT.BIN é o executável em claro equivalente ao EBOOT, o que **dispensa decriptação** como pré-requisito. Esse estado é *inspecionado (layout)*: os bytes não foram comparados. Confirmação em SPIKE-RE-001, ou de forma comportamental em GATE-G2.

### 2.3 Estrutura do BOOT.BIN

- **Seções:** 64 nomeadas; **sem tabela de símbolos**. `.text` = `0x3ED94C` bytes (cerca de 1,03 M palavras). Inclui `.rodata`, `.data`, `.bss` (`0x11F824`), `.ctors/.dtors`, `.cplinit` e `.linkonce.d`, com 32 seções `.sceStub.text.*`, uma por biblioteca importada.
- **Relocações** (`SHT 0x700000A0`): `R_MIPS_32` 13.503, `R_MIPS_26` 55.495, `R_MIPS_HI16` 27.141 e `R_MIPS_LO16` 31.947. **Não há relocações tipo B (`0x700000A1`).**
- **Module info:** `APP_APPLICATION_NAME`, versão 0x0101, attr 0. As exportações são só o syslib: 3 funções e 3 variáveis.
- **Imports:** 258 funções em 32 bibliotecas, sem imports de variáveis.

| Biblioteca | Funções | Biblioteca | Funções |
|---|---|---|---|
| ThreadManForUser | 35 | sceUtility | 12 |
| sceMpeg | 26 | sceAudio | 12 |
| sceNetInet | 22 | sceAtrac3plus | 11 |
| sceSasCore | 19 | sceUmdUser | 8 |
| IoFileMgrForUser | 16 | ModuleMgrForUser | 7 |
| sceGe_user | 15 | sceDisplay | 7 |
| sceNetApctl | 7 | sceNetAdhoc | 7 |
| SysMemUserForUser | 6 | sceNetAdhocctl | 6 |
| sceSuspendForUser | 5 | sceNetResolver | 5 |
| UtilsForUser | 4 | sceNet | 4 |
| sceUsb | 4 | StdioForUser | 3 |
| Kernel_Library | 3 | LoadExecForUser | 3 |
| sceWlanDrv | 2 | scePower | 2 |
| sceCtrl | 2 | sceDmac, sceRtc, sceAudioRouting, sceImpose, sceOpenPSID | 1 cada |

### 2.4 Censo estático de instruções (`.text`)

Varredura linear de todas as palavras do `.text`. É **indicativa**: palavras de dados embutidas podem distorcer a contagem. O número oficial virá do `psp_analyze` (EXP-001).

| Classe | Contagem | Suporte no decoder do core |
|---|---|---|
| `jal` / `jr` / `jalr` | 53.303 / 18.733 / 6.144 | Suportado |
| COP1 (FPU) | 42.439 | Suportado (cfc1/ctc1 só FCR31) |
| VFPU load/store (`lv/sv .s/.q`) | 7.503 | Suportado |
| VFPU ALU | ≈ 3.716 (vdot 354, vscl 320, vsqrt 298, vcmp 294, vzero 284, vrsq 252, vcmov 251, vmul 237, vcst 187, …) | Suportado, **exceto as linhas abaixo** |
| `vsgn` | 25 | **Não suportado** |
| `vi2uc` | 1 | **Não suportado** |
| `break` | 20 | **Não suportado** (provável trap de assert) |
| MADD/MADDU/MSUB/MSUBU, ADDI, LL/SC, COP0, lvl/lvr.q, svl/svr.q, `syscall` | 0 | — |

**Conclusão:** a lacuna do decoder para esta variante é pequena e genérica (três instruções). Ela entra como correção do core com teste isolado (TASK-G1-04), sujeita a autorização. O EXP-001 confirmou essa lacuna no código alcançável (§2.6).

### 2.5 Conteúdo de dados (inventário, não decodificado)

| Grupo | Quantidade | Observação |
|---|---|---|
| Mapas sem prefixo `MP_` (`BANG_*`, `CHILE_*`, `MOROCCO_*`, `POLAND_*`) | 14 diretórios, cerca de 14 `.ZDB` cada | **Hipótese:** campanha |
| Mapas `MP_*` | 14 diretórios | Multiplayer (fora do escopo de execução online) |
| `RUN/UI/*.ZDB` | 30 | Candidato a UI/HUD |
| `RUN/SOUNDS/*.BNK` / `*.ZAR` | 52 / 9 (195 MB) | Formatos desconhecidos |
| `RUN/MOVIES/COMMON/*.PMF` | 5 (74,8 MB) | Vídeo PSMF |
| `RUN/RAW/*.RAW` | 7 | Desconhecido |
| `RUN/*.TEX`, `RUN/*.CER`, `PSP_GAME/*.AT3`, `*.PMF`, `*.PNG` | 1, 1, 1, 1, 2 | Ícones e trilhas do XMB |

### 2.6 Resultados do EXP-001 (executado em 2026-10-05)

**Procedimento** ([12 · EXP-001](12-backlog-and-gates.md#exp-001)):
- framework compilado em `PSPRecomp/out/framework` (Ninja, Release); `ctest` 1/1 aprovado;
- BOOT.BIN copiado da ISO, aberta em `rb`, para `GAME_WORK_ROOT/PSP_GAME/SYSDIR/BOOT.BIN`, com SHA-256 `e0c59264…961b` conferido;
- ISO com SHA-256, tamanho e mtime idênticos antes e depois;
- `psp_analyze` executado duas vezes, em `profiles/socom_ftb/analysis/run1` e `run2` (pastas locais, ignoradas pelo Git).

**Métricas** (`socom_report.json`):

| Métrica | Valor |
|---|---|
| Entry em runtime (base `0x08804000`) | `0x08808DDC` |
| Relocações | 128.086 (R_MIPS_32 13.503 · 26 55.495 · HI16 27.141 · LO16 31.947), **0 não suportadas, 0 inválidas** |
| Segmentos | `0x08804000` (filesz/memsz 4.568.564, RX) · `0x08C5F5F8` (filesz 7.240, memsz 1.184.876, RW) |
| Module info | `APP_APPLICATION_NAME` v1.1 em `0x08BF23FC`; stubs `0x08BF2178`–`0x08BF23F8` |
| Imports | **258 em 32 bibliotecas**, idênticos ao inventário da §2.3 |
| Seeds / funções automáticas | 24.739 / 24.739 (`direct_jal_target` 10.990 · `materialized_code_pointer` 7.374 · `relocated_r_mips32_code_pointer` 5.816 · `relocated_data_code_pointer` 558 · `elf_entry` 1) |
| Rótulos de instrução únicos / entradas de bloco | 948.250 / 211.020 |
| Chamadas indiretas | 7.900 |
| `unsupported_instruction_occurrences` | 33.297 (ver a análise abaixo) |
| `truncated_functions` | **0** |
| Reprodutibilidade | CSVs byte a byte idênticos entre `run1` e `run2`; o JSON só difere no caminho dos artefatos |

**Análise das ocorrências `unsupported`.** Agrupando as funções pela seção ELF do endereço de início:

| Seção | Funções | `unsupported` | Funções com `unsupported` |
|---|---|---|---|
| `.text` | 17.699 | **28** | 21 |
| `.sceStub.text` | 247 | 0 | 0 |
| `.lib.*`, module info, resident, NIDs | 70 | 363 | 59 |
| `.rodata` | 5.420 | 31.403 | 4.752 |
| `.data` | 1.303 | 1.503 | 156 |

- **No código real (`.text`), verificado com `dump_function`:**
  - 25 × `vsgn.s` (`0xD04A0020`);
  - 1 × `vi2uc.q` (`0xD03C9191`, em `0x08A9B034`);
  - 2 × `break 7` (`0x0007000D`), a armadilha de divisão por zero emitida pelo compilador depois de `divu`, alcançável só com divisor 0.
  
  Isso coincide com o censo estático (§2.4). A lacuna do decoder é exatamente `vsgn`, `vi2uc` e `break`.
- **As outras 33.269 ocorrências são falsos positivos.** O PT_LOAD 0 do PRX tem flags RX e cobre `.text`, `.rodata` e `.data`, e a análise trata todo segmento executável como código (`src/program_analysis.cpp:15-27`). Por isso, seeds `materialized_code_pointer`, que são constantes apontando para tabelas e strings, e alvos `R_MIPS_32` em dados viram "funções" que decodificam dados.
  - **Impacto:** cerca de 6.800 funções falsas; aproximadamente 2,4 M rótulos-instrução contados com sobreposição em `.rodata`, contra 1,19 M em `.text`. Se nada for feito, o EXP-002 geraria C++ para dados, mais que dobrando o corpus, o tempo de build e o tamanho do executável.
  - **Funcionalmente inofensivo:** nenhum código real salta para essas entradas.
  - **Mitigação:** TASK-G1-09 (CORE-06 em [02](02-architecture.md#6-problemas-do-core-a-reportar-upstream-sem-editar-agora)), que restringe as faixas de código às seções `SHF_EXECINSTR` (`.text` e `.sceStub.text`) quando houver section headers.

---

## 3. Capacidade do kit para este jogo (síntese)

A matriz completa está em [02-architecture](02-architecture.md). Pontos decisivos:

1. **Carregamento:** `Elf32Image` aceita PRX `0xFFA0` e aplica exatamente os quatro tipos de relocação usados (`src/elf32.cpp:252-291`). O module info é encontrado pelo nome `.rodata.sceModuleInfo`, que existe no BOOT.BIN. **Esperado: carga sem lacunas.**
2. **Análise e codegen:** `psp_analyze` e `psp_recomp --auto` existem e são genéricos.
   - Os seeds vêm de `jal`, de constantes materializadas, de palavras de dados que apontam para código e de alvos `R_MIPS_32`. Isso deve cobrir vtables C++ (6.144 `jalr`) e jump tables.
   - **Não há interpretador nem JIT**: um PC sem registro resulta em `stop()` com diagnóstico, o que atende o requisito de AOT puro.
3. **HLE:** o core **não implementa nenhum serviço**. O perfil VCS implementa cerca de 225 NIDs.
   - Cruzamento textual dos 258 NIDs do SOCOM: **58** aparecem no core (só nomes ou CSV), **93** só no VCS e **107** em lugar nenhum.
   - O inventário por registro de handler (Anexo A de [04](04-runtime-and-hle.md)) mostra **149** NIDs com HLE registrado no VCS, **2** só com nome no core e **107** ausentes.
   - 52 dos 107 são de rede, que fica fora do escopo e terá respostas offline coerentes.
   - Convenção conferida: NID = SHA-1(nome) bate nos 88 nomes do core. O SPIKE-RE-003 só nomeia NIDs com essa verificação.
4. **Gráficos, áudio e input:** o VCS traz processador GE, rasterizador, backend D3D12, presenter, waveOut, SAS, Atrac3+, Mpeg com FFmpeg LGPL, XInput e Raw Input, todos reutilizáveis por fork ([ADR-0001](adr/ADR-0001-limite-core-perfil.md)).
   - **Não reutilizáveis:** widescreen 3D, câmera e unlock de FPS do VCS, que dependem de endereços do VCS ou de edições manuais no corpus gerado.
5. **Riscos no core** (registrar e reportar upstream; não corrigir nesta fase):
   - endereços do VCS em diagnósticos de `src/runtime.cpp` (546-550, 737-925, 992-1025);
   - hook pós-import não declarado em `runtime.hpp`;
   - `vfpu_ctrl` iniciado em 0, possivelmente diferente do prefixo identidade `0xE4` (verificar com teste).

## 4. Veredito de viabilidade

| Pergunta | Resposta | Confiança |
|---|---|---|
| Há executável em claro aceito pelo loader sem decriptação? | Sim, provavelmente (BOOT.BIN) | Alta (layout idêntico; bytes não comparados) |
| O loader cobre as relocações? | Sim: 128.086 aplicadas, 0 não suportadas | **Alta (testado no EXP-001)** |
| O decoder cobre o código? | Quase: faltam `vsgn` (25), `vi2uc` (1) e `break` (2, trap de divisão por zero) no código alcançável | **Alta (testado no EXP-001)** |
| A análise distingue código de dados? | Não: o segmento RX inclui `.rodata`/`.data`, o que gera cerca de 6.800 funções falsas | Alta (testado); mitigação em TASK-G1-09 |
| Há código do jogo carregado dinamicamente? | Não detectado: os 7 PRX são bibliotecas Sony | Média (SPIKE-RE-004 confirma em runtime) |
| O HLE necessário existe? | Cerca de 58% referenciado (core ou VCS); 107 NIDs a escrever ou decidir | Média |
| 60 FPS, widescreen, mira e HUD | Exigem RE específica do SOCOM; nenhum endereço conhecido | Baixa até G4/G5 |

**Conclusão:** o port é **viável em princípio** com o PSPRecomp. O caminho crítico é: framework + análise (G1) → fork do HLE/GE + HLE faltante (G2) → áudio, vídeo e saves (G3). Os requisitos de PC (G4–G6) dependem de pesquisa de engenharia reversa ainda não iniciada.

Nenhum gate está aprovado:
- o G0 só depende agora da regra de `.gitignore` (TASK-G0-02);
- o G1 avançou com o EXP-001.

## 5. Limites desta análise

- O framework foi compilado e testado (EXP-001). O perfil e o corpus **não** foram gerados nem compilados (EXP-002 pendente).
- A equivalência BOOT.BIN ≡ EBOOT decriptado não foi verificada byte a byte.
- O censo estático (§2.4) foi confirmado pelo analisador no `.text` (§2.6). As métricas do analisador, porém, incluem dados interpretados como código até TASK-G1-09.
- A presença textual de um NID no kit não prova implementação correta.
- Não houve engenharia reversa de funções do jogo; nenhum endereço do jogo é afirmado.
- Os formatos ZDB, BNK, ZAR, TEX e RAW não foram abertos.
- A cadência original de simulação e renderização não foi medida.
- O hardware de referência para desempenho não está definido (provisoriamente, a máquina acima).

## 6. Próximo passo

O EXP-001 foi concluído em 2026-10-05 (§2.6).

Antes do **EXP-002** (gerar e compilar o corpus), é preciso autorização para:

1. **TASK-G0-02:** adicionar `/profiles/socom_ftb/generated/` ao `.gitignore` do kit;
2. **TASK-G1-09** (recomendado antes da geração): restringir as faixas de código às seções executáveis, para não gerar C++ a partir de dados. É uma mudança genérica no core, com teste;
3. **TASK-G1-04:** suporte a `vsgn`, `vi2uc` e `break` no decoder e no codegen do core, com testes.

O EXP-002 pode rodar sem os itens 2 e 3: o corpus fica maior e as 28 ocorrências viram paradas diagnosticadas se forem executadas. Mesmo assim, recomenda-se aplicá-los antes.
