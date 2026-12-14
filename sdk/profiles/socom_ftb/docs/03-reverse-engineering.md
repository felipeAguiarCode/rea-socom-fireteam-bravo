# 🔬 03 — Engenharia reversa e pipeline AOT

Status: proposto (planejamento) · Data: 2026-10-05 · Base: PSPRecomp `f6e7d41` · Variante: `ucus98615_v101` (UCUS-98615 v1.01)

Relacionados: [00-feasibility](00-feasibility.md) · [02-architecture](02-architecture.md) · [04-runtime-and-hle](04-runtime-and-hle.md) · [10-testing](10-testing.md) · [12-backlog-and-gates](12-backlog-and-gates.md) · [ADR-0001](adr/ADR-0001-limite-core-perfil.md) · [ADR-0007](adr/ADR-0007-extensoes-aot-mods.md) · [ADR-0009](adr/ADR-0009-workspace-caminhos.md) · [ADR-0012](adr/ADR-0012-modulos-prx-e-stubs.md)

> **Leitura obrigatória.** Tudo o que este documento chama de "medido" veio de leitura **somente leitura** da ISO e do checkout em 2026-10-05. Nenhum binário foi compilado ou executado. Nenhum endereço de função do jogo é conhecido; todos aparecem como **pendente**. Comandos citados existem no kit (`tools/*.cpp`, README). Arquivos, schemas e scripts marcados **(proposto)** ainda não existem.

---

## 1. Objetivo e escopo

**Objetivo.** Estabelecer um caminho reproduzível e verificável do binário original até um corpus C++ AOT compilável e registrado no runtime. O caminho deve começar com uma única variante validada e não usar interpretador/JIT nem edição manual de código gerado.

**Escopo.**
- Insumos da variante e o manifesto de variante.
- Características do executável principal.
- Pipeline de análise e geração com as ferramentas reais do kit.
- Censo e lacunas de instruções.
- Módulos dinâmicos.
- Formato do registro de hooks/patches.
- Pesquisas de engenharia reversa (`SPIKE-RE-*`).

**Não objetivos.**
- Decriptar `EBOOT.BIN` ou embutir um decriptador.
- Baixar insumos.
- Tratar outras variantes (EU/JP, revisões).
- Implementar hooks de gameplay (câmera, HUD, 60 FPS). Aqui eles só são listados como RE futura; a especificação está em 05–09.

---

## 2. Insumos da variante (medidos)

Fonte selecionada: `iso/SOCOM - U.S. Navy SEALs - Fireteam Bravo (USA).iso`, extraída pelo usuário do arquivo 7z `iso/SOCOM_ U.S. Navy SEALs - Fireteam Bravo.zip`, cuja extensão é enganosa. Os dois arquivos são preservados e não podem ser modificados ([ADR-0009](adr/ADR-0009-workspace-caminhos.md)).

| Item | Valor medido | Estado |
|---|---|---|
| ISO — tamanho / SHA-256 | 560.168.960 B · `1bd7374ce5cdde045ea8d2b8705a8b46d6926dde683d0c0b1afd93bb4c6499c9` | inspecionado |
| 7z de origem — tamanho / SHA-256 | 286.811.210 B · `797FC890CB61F1F52D1988870E770074231F1E5AB6C39D7879A2BC5273564D04` | inspecionado |
| Volume ISO9660 | `SOCOM_FTB`, sistema `PSP GAME`, criado `2005100913590100`, 273.520 setores | inspecionado |
| `UMD_DATA.BIN` | `UCUS-98615\|7C20878FC7BB73AB\|0001\|G` · SHA-256 `821a53fa698aaa2d5622524288a35704d0e2f17fd64eb49eb5eac097cbb4b323` | inspecionado |
| `PSP_GAME/PARAM.SFO` | DISC_ID `UCUS98615`, DISC_VERSION `1.01`, REGION 32768, PSP_SYSTEM_VER `2.00`, CATEGORY `UG`, PARENTAL_LEVEL 9, TITLE `SOCOM: U.S. Navy SEALs Fireteam Bravo` · SHA-256 `069af3e4acd2a78543f6b990678f7303e985bce67d10b68fbaaeccbeb11c42f0` | inspecionado |
| `PSP_GAME/SYSDIR/EBOOT.BIN` | `~PSP`, modname `APP_APPLICATION_NAME`, tag `0xC0CB167C`, decrypt_mode 9, elf_size 5.604.368, psp_size 5.604.704 · SHA-256 `e981c61c92e7d15235639fe6e95df0248588420c27ed38e2190e768a295297bf` | inspecionado (criptografado) |
| `PSP_GAME/SYSDIR/BOOT.BIN` | ELF32 MIPS, e_type `0xFFA0` (PRX), 5.604.368 B · SHA-256 `e0c59264362281904bd5149325f985a96d1b15269da4ba4fefa9afd66dea961b` | inspecionado (em claro) |
| `PSP_GAME/SYSDIR/UPDATE/*` | Updater do firmware 2.00 (`PARAM.SFO` DISC_ID `MSTKUPDATE`, `EBOOT.BIN` `~PSP` "updater", `DATA.BIN` `PSAR`) | inspecionado; **excluído** |

### 2.1 BOOT.BIN × cabeçalho `~PSP` do EBOOT

| Campo | Cabeçalho `~PSP` (EBOOT) | BOOT.BIN (ELF) |
|---|---|---|
| Tamanho do ELF | 5.604.368 | 5.604.368 |
| Entry | `0x4DDC` | `0x4DDC` |
| Offset do module info | `0x3EE47C` | `p_paddr` do PH0 = `0x3EE47C` |
| BSS | `0x11F824` | memsz − filesz do PH1 = `0x11F824` |
| Segmentos | {`0x0`/`0x45B5F4`, `0x45B5F8`/`0x12146C`}, align {128, 64} | PT_LOAD {vaddr `0x0` memsz `0x45B5F4`; vaddr `0x45B5F8` memsz `0x12146C`} |
| Nome do módulo | `APP_APPLICATION_NAME` | `APP_APPLICATION_NAME`, versão `0x0101` |

**Conclusão:** o layout é idêntico, mas os bytes não foram comparados. A hipótese de trabalho é que `BOOT.BIN` é o equivalente em claro do EBOOT e pode alimentar o AOT sem decriptação. A confirmação fica no [SPIKE-RE-001](#spike-re-001--bootbin--eboot-decriptado).

---

## 3. 📄 Manifesto de variante (proposto)

Arquivo proposto: `profiles/socom_ftb/config/variants/ucus98615_v101.toml`, criado em GATE-G1. Diferente do `profiles/vcs/config/vcs_ulus10160.toml`, que nenhum código lê (auditoria VCS §2), este manifesto **será consumido** pelo bootstrap. O bootstrap recusa ELFs cujo SHA-256 diverge, com mensagem clara (REQ-RT-001). Os valores abaixo foram medidos; os campos `pendente` dependem de execução.

```toml
# PROPOSTO — não existe ainda; schema_version 1
schema_version = 1

[variant]
id            = "ucus98615_v101"
title         = "SOCOM: U.S. Navy SEALs Fireteam Bravo"
region        = "USA"            # PARAM.SFO REGION = 32768 (0x8000)
disc_id       = "UCUS98615"
disc_version  = "1.01"
umd_data      = "UCUS-98615|7C20878FC7BB73AB|0001|G"
psp_system_ver = "2.00"

[source]
iso_name      = "SOCOM - U.S. Navy SEALs - Fireteam Bravo (USA).iso"   # só informativo; a resolução é por config local
iso_size      = 560168960
iso_sha256    = "1bd7374ce5cdde045ea8d2b8705a8b46d6926dde683d0c0b1afd93bb4c6499c9"
archive_sha256 = "797fc890cb61f1f52d1988870e770074231f1e5ab6c39d7879a2bc5273564d04"  # origem 7z registrada

[executable]
elf_source    = "PSP_GAME/SYSDIR/BOOT.BIN"
elf_sha256    = "e0c59264362281904bd5149325f985a96d1b15269da4ba4fefa9afd66dea961b"
eboot_sha256  = "e981c61c92e7d15235639fe6e95df0248588420c27ed38e2190e768a295297bf"  # ~PSP, não consumido
equivalence   = "layout"          # layout | bytes | behavioral  (SPIKE-RE-001)
elf_type      = "0xFFA0"          # PRX relocável
module_name   = "APP_APPLICATION_NAME"
module_version = "0x0101"
entry         = "0x4DDC"          # relativo à base
module_info   = "0x3EE47C"
load_base     = "0x08804000"      # kDefaultPspUserLoadBase (include/psprecomp/elf32.hpp:15)
ram_mb        = 32
segments = [
  { vaddr = "0x0",      memsz = "0x45B5F4", filesz = "0x45B5F4", flags = "RX" },
  { vaddr = "0x45B5F8", memsz = "0x12146C", filesz = "0x1C48",   flags = "RW" },
]
relocations = { r_mips_32 = 13503, r_mips_26 = 55495, r_mips_hi16 = 27141, r_mips_lo16 = 31947 }
imports = { libraries = 32, functions = 258, variables = 0 }

[modules]   # PRX carregados pelo jogo; todos HLE (ADR-0012)
"USRDIR/RUN/PRX/kmodule/audiocodec.prx"   = "01b1fb6c46a69cdb6e849284c601357420b137942fa4ce44896464fd28d3b920"
"USRDIR/RUN/PRX/kmodule/mpegbase.prx"     = "63215718461bff73f27a1cc48bd29e287f51b93a29d0efe9381374206fa19e3d"
"USRDIR/RUN/PRX/kmodule/sc_sascore.prx"   = "8b0d7b4080f723ca39ca96eab1093b543fad425bce88a5e06ffb3f3ef31f3fce"
"USRDIR/RUN/PRX/kmodule/usbpspcm.prx"     = "d77b72138d76de533d8dec60c5cf4469fffdffa36c798b801577e42d14e87ef7"
"USRDIR/RUN/PRX/kmodule/videocodec.prx"   = "ff5c874acfcdc050622c82d8e65e14df28c575c2b41f06ac9b2565d76c498cc4"
"USRDIR/RUN/PRX/module/libatrac3plus.prx" = "f5102cb6c52429ef9791647bf639833360ace5c89e67f526de0b065953afdc89"
"USRDIR/RUN/PRX/module/mpeg.prx"          = "363dc3c0e309195d24b38aa43bc6299108290747a7989cb7c8cdd0624025c514"

[generator]
kit_commit    = "f6e7d415c7f447b934cc3865a31eb725f353d659"
codegen       = "psp_recomp --auto"   # core; fork só se exigido (ADR-0001)
unit_span     = "pendente"            # padrão do core 0x20000; VCS usou 16384 — medir em EXP-002
corpus_sha256 = "pendente"            # hash agregado do diretório generated/ (determinismo, TEST-RT-004)

[policy]
missing_function        = "stop"
unsupported_instruction = "stop"
interpreter_fallback    = false
jit_fallback            = false
```

---

## 4. 🧭 Pipeline verificável

O pipeline é: identificar insumos → analisar → mapear código → gerar AOT → compilar → registrar funções e imports → inicializar o runtime → carregar dados → testar.

Todos os comandos rodam com caminhos resolvidos e entre aspas (ver [ADR-0009](adr/ADR-0009-workspace-caminhos.md)), a partir de um shell com `VsDevCmd.bat -arch=x64 -host_arch=x64`. O CMake e o Ninja estão embutidos no VS 2026 Build Tools e fora do PATH.

| # | Etapa | Mecanismo real (ou proposto) | Entrada | Saída | Estado | Verificação |
|---|---|---|---|---|---|---|
| 1 | Identificar insumos | **(proposto)** `profiles/socom_ftb/tools/prepare_game.py`: leitor ISO9660 só com stdlib Python; abre a ISO em `rb`; confere o SHA da ISO antes e depois; copia `PSP_GAME/` (sem `SYSDIR/UPDATE`) para GAME_WORK_ROOT. O `prepare_game.ps1` do VCS **não** lê ISO, só uma pasta já extraída (auditoria VCS §2). | ISO + manifesto | `profiles/socom_ftb/game/ucus98615_v101/PSP_GAME/…` (ignorado pelo Git) | proposto | TEST-RT-002 |
| 2 | Analisar | `psp_analyze <ELF> [report.json] [load_base_hex]` (`tools/analyzer_main.cpp:75-100`). `load_base` usa `stoul(…,0)`, então é preciso passar `0x08804000` com o prefixo. | `BOOT.BIN` | `report.json`, `<stem>_imports.csv`, `<stem>_function_seeds.csv`, `<stem>_functions_auto.csv` em `profiles/socom_ftb/analysis/` (ignorado) | documentado no código; não executado | TEST-RT-003 |
| 3 | Mapear código | `dump_function <elf> <addr_hex> <count_hex>` (`tools/dump_function.cpp:15-23`; os dois argumentos em hex, sem validação). Ghidra: `tools/ghidra/ExportPSPFunctions.java` gera `name,address,size` para o modo manual do codegen. | ELF, Ghidra (não instalado) | Listagens, CSV de funções | documentado | Revisão manual + SPIKE-RE-002 |
| 4 | Gerar AOT | `psp_recomp <ELF> --auto <generated_dir> [load_base_hex] [unit_span_bytes]` (`tools/codegen_main.cpp:1615-1640`). O modo manual `psp_recomp <ELF> <functions.csv> <manifest.cpp>` é reservado a diagnóstico. | `BOOT.BIN` | `generated_units.hpp`, `generated_unit_NNNN.cpp`, `generated_registry.cpp`, `auto_codegen_report.json` em `profiles/socom_ftb/generated/` | documentado; **bloqueado** até a regra de `.gitignore` | TEST-RT-004 |
| 5 | Compilar | `cmake -S <KIT_ROOT> -B <KIT_ROOT>/out/<dir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DPSPRECOMP_PROFILE=socom_ftb` + `cmake --build`. **O alvo do perfil ainda não existe.** O `CMakeLists.txt` de `socom_ftb` será criado em GATE-G2, a partir do template do VCS. | Corpus + host | Executável do perfil (nome proposto em [11-packaging](11-packaging.md)) | proposto | Build limpo em Release |
| 6 | Registrar | `register_generated_functions` (de `generated_registry.cpp`) registra unidades e wrappers de import nos endereços de stub. O HLE usa `Runtime::register_hle(library, nid, fn)` (`src/runtime.cpp:488-490`). | — | Tabela de dispatch | documentado | TEST-RT-008 |
| 7 | Inicializar o runtime | Sequência do bootstrap do VCS (`profiles/vcs/host/main.cpp:157-301`): `Elf32Image::from_file` → `Runtime(32 MiB)` → `set_game_root` → `load_and_relocate(kDefaultPspUserLoadBase)` → `register_generated_functions` → instalação do perfil → gp do module info → `runtime.run(entry)`. O bootstrap SOCOM acrescenta a verificação de SHA do manifesto. | ELF + manifesto + game root | Processo em execução | proposto | TEST-RT-007 |
| 8 | Carregar dados | HLE de IoFileMgr/UMD sobre `Runtime::translate_path` (`src/runtime.cpp:498-510`; remove `disc0:` e recusa `..`), com o game root apontando para GAME_WORK_ROOT, somente leitura | `PSP_GAME/USRDIR/RUN/**` | — | proposto | TEST-RT-010, TEST-RT-017 |
| 9 | Testar | `ctest --test-dir <KIT_ROOT>/out/<dir> --output-on-failure` (públicos) + testes locais ([10-testing](10-testing.md)) | — | Relatórios | proposto | Gates G1–G3 |

**Regras do pipeline**
- Todo artefato derivado do jogo fica em pastas locais e ignoradas: `game/`, `analysis/`, `generated/`, `captures/`, `progress/` e `out/`. A regra `/profiles/*/{game,analysis,progress,captures}/` e `/out/` já existe no `.gitignore` do kit. A regra para `generated/` precisa de autorização (TASK do G0; ver [12-backlog-and-gates](12-backlog-and-gates.md)).
- O pipeline é determinístico: a mesma entrada e o mesmo commit do kit produzem o mesmo corpus (REQ-RT-003). O hash agregado do corpus entra no manifesto de build.
- Ferramentas que leem a ISO nunca recebem caminho de escrita dentro de `iso/`.

---

## 5. Características do executável principal (BOOT.BIN)

| Aspecto | Medido | Consequência para o pipeline |
|---|---|---|
| Tipo | PRX relocável (`0xFFA0`), `flags` `0x10A23001`, `e_machine` 8 | `apply_relocations` só roda para `0xFFA0` (`src/elf32.cpp:206-296`) ✔ |
| Relocações (SHT `0x700000A0`) | R_MIPS_32 13.503 · R_MIPS_26 55.495 · HI16 27.141 · LO16 31.947 (total 128.086), em `.rel.text`, `.rel.lib.ent`, `.rel.lib.stub`, `.rel.rodata.sceModuleInfo`, `.rel.rodata.sceResident`, `.rel.rodata`, `.rel.data`, `.rel.cplinit`, `.rel.linkonce.d` | Os 4 tipos são suportados (`src/elf32.cpp:252-291`). Não foram vistas seções "tipo B" (`0x700000A1`). **Confirmado no EXP-001 (2026-10-05):** 0 não suportadas e 0 inválidas. |
| Seções | 64 nomeadas, **sem symtab**; `.text` `0x3ED94C` B (~1,03 M palavras), `.rodata` `0x304C8`, `.data` `0x3C664`, `.bss` `0x11F824`, `.ctors`/`.dtors` (8 B cada), `.cplinit` `0x458`, `.linkonce.d` `0x17F0` | `find_module_info` acha `.rodata.sceModuleInfo` por nome ✔ (`src/elf32.cpp:325-343`). Sem nomes de funções: a nomeação vem do RE. A origem do toolchain (indicada por `.cplinit`) está **desconhecida**. |
| Stubs de import | 32 seções `.sceStub.text.<lib>`, de `0x3ED94C` a `0x3EE15C` (relativos) | O codegen gera `import_<i>` nos endereços de stub (`tools/codegen_main.cpp:1148-1160`) |
| Exports | 1 entrada "syslib" (3 funções, 3 variáveis) em `.lib.ent` | `scan_imports` não analisa exports (`src/elf32.cpp:345-369`). Os exports syslib (module_start etc.) ficam a investigar no SPIKE-RE-003. |
| Imports | 258 funções / 32 bibliotecas / 0 variáveis | Tabela completa em [04-runtime-and-hle](04-runtime-and-hle.md) |

---

## 6. Código: instruções, controle de fluxo e lacunas

### 6.1 Censo estático do `.text` (varredura linear, indicativa)

A varredura conta todas as palavras de `.text`, inclusive eventuais dados embutidos. O número oficial é o da coluna `unsupported` de `<stem>_functions_auto.csv` (EXP-001).

> **Atualização EXP-001 (2026-10-05):** no código alcançável do `.text` o analisador encontrou exatamente 25 `vsgn.s`, 1 `vi2uc.q` e 2 `break 7` (trap de divisão por zero). O total do relatório, 33.297, inclui cerca de 33.269 ocorrências de dados de `.rodata`, `.data` e `.lib.*` decodificados como código, porque o segmento RX do PRX cobre essas seções (CORE-06 → TASK-G1-09). Detalhes em [00 §2.6](00-feasibility.md#26-resultados-do-exp-001-executado-em-2026-10-05).

| Classe | Contagem | Suporte no core (`src/decoder.cpp`) |
|---|---|---|
| `jal` | 53.303 | ✔ |
| `jr` (retornos + saltos indiretos) | 18.733 | ✔ (local, se a entrada estiver na unidade; senão, dispatcher) |
| `jalr` (chamadas indiretas, provável C++ virtual) | 6.144 | ✔ via `invoke_chained_call` |
| COP1 (FPU) | 42.439 | ✔ (cfc1/ctc1 só FCR31) |
| VFPU load/store (`lv.s/lv.q/sv.s/sv.q`) | 7.503 | ✔ |
| VFPU ALU (ops 0x18/0x19/0x1B/0x34/0x37/0x3C) | 3.716 | ✔, exceto as linhas abaixo |
| COP2 transfer (`mfv/mtv/bv*`) | 103 | ✔ |
| SPECIAL3 (`ext/ins/seb/seh/wsbh…`) | 192 | ✔ |
| `syscall` | 0 | — (imports só via stubs) |
| MADD/MADDU/MSUB/MSUBU, ADDI, LL/SC, COP0, `lvl/lvr.q`, `svl/svr.q` | **0** | ✘ no core, mas sem uso |
| **`vsgn`** | **25** | ✘ (`Unsupported`) |
| **`vi2uc`** | **1** | ✘ |
| **`break`** | **20** | ✘ (provável trap de assert; semântica a definir) |

**VFPU usada** (top): vdot 354, vscl 320, vsqrt 298, vcmp 294, vzero 284, vrsq 252, vcmov 251, vmul 237, vcst 187, vone 167, VFPU6 (vtfm/vhtfm e outras) 332, vcos 68, vadd 68, vocp 66, vsin 58, vasin 50. Transcendentais (`vsin/vcos/vasin/vsqrt/vrsq/vexp2/vlog2`) usam `std::` no host (`tools/codegen_main.cpp:686-704`) e **não são bit-exatas**. Risco de divergência numérica, coberto pelos testes de fidelidade.

**Prefixos VFPU:** `vfpu_ctrl` inicia com 0, não com a identidade `0xE4` (`include/psprecomp/allegrex_context.hpp:20-31`, `:1410-1414`). Se algum código rodar uma instrução VFPU com prefixo antes de qualquer reset, o resultado diverge. Vira item de teste público no core (TEST-RT-005), sujeito a autorização.

### 6.2 Delay slots e branch-likely

O codegen captura a condição antes do slot, executa o slot só no caminho tomado (branch-likely) e escreve `$ra` antes do slot (`tools/codegen_main.cpp:1016-1039`). Fluxo de controle dentro de delay slot vira `rt.unsupported("control flow in delay slot")`, que é falha diagnosticada. O censo não detecta essa ocorrência estaticamente; o EXP-001 mede.

### 6.3 Chamadas indiretas e jump tables

- O jogo tem 13.503 R_MIPS_32. Em PRX, `relocated_r_mips32_code_pointer` transforma cada alvo em `.text` em **seed** (`src/program_analysis.cpp:309-312`). `relocated_data_code_pointer` varre todas as palavras de segmentos não executáveis (`:273-287`). Hipótese: jump tables em `.rodata` e vtables em `.data` ficam cobertas como seeds globais.
- Não há recuperação explícita de jump tables (`sltiu/lw/jr`). O `--auto` emite blocos com entradas registradas, e um `jr` para entrada fora da unidade volta ao dispatcher. Uma entrada ausente vira `stop("No recompiled function registered at …")` (`src/runtime.cpp:659-661`).
- Riscos: falsos positivos da varredura de dados (seeds espúrios, só custo) e alvos calculados sem relocação (falso negativo, `stop`). Medição e critérios no [SPIKE-RE-002](#spike-re-002--jump-tables-e-chamadas-indiretas).

### 6.4 Escritas em regiões de código

**Desconhecido.** Não há `syscall` nem COP0. Um único import de cache tem nome no core: UtilsForUser `0x79D1C3FA` = `sceKernelDcacheWritebackAll` (`src/nid_registry.cpp`). Três NIDs de UtilsForUser estão sem nome. Ver [SPIKE-RE-005](#spike-re-005--escrita-em-regiões-de-código).

### 6.5 Política sem interpretador/JIT

O core não tem interpretador nem JIT (README:3; auditoria do core §4). Cada caso abaixo é **falha diagnosticada**, com PC, unidade, thread e último import:
- PC não registrado;
- instrução `unsupported`;
- import sem HLE: `stop("Missing HLE import …")` (`src/runtime.cpp:1158-1162, 1182-1186`);
- overflow de ADD/SUB (`rt.arithmetic_overflow`, `src/runtime.cpp:1101-1103`).

Uma alternativa híbrida seria **mudança de escopo** e exige ADR própria. Ela não conta como cumprimento da recompilação estática.

### 6.5.1 Cobertura final do corpus (medida em 2026-10-06)

Ferramentas atuais do core, incluindo os seeds `gap_after_function_end`:
- `psp_analyze` com `PSPRECOMP_ANALYSIS_GAP_REPORT`, em `analysis/run4`;
- `psp_recomp --auto … 0x08804000 0x1000`.

| Medida | Valor |
|---|---|
| Relocações | 128.086 (0 inválidas, 0 sem suporte) |
| Imports | 258 (todos com stub gerado) |
| Seeds de função / PCs de código emitidos / blocos registrados | 18.148 / 861.572 / 200.023 |
| Unidades geradas | 1.007 (span `0x1000`) |
| Palavras não cobertas nas seções executáveis | 168.659 em 168.630 lacunas: **todas** são *delay slots* (emitidos junto com o desvio) ou padding zero. **0 palavras de código fora do corpus** |
| Instruções `unsupported` no corpus | **0**. O único `rt.unsupported` por unidade é a guarda "invalid internal function entry" do despacho interno |
| `BREAK` | 20 sítios, todos `break 7`: guarda de divisão por zero emitida pelo compilador. Viram `rt.stop` com o endereço, como a exceção no PSP |
| Reprodutibilidade | Corpus regenerado num diretório temporário em `out/` **idêntico byte a byte** ao de `generated/` (1.010 arquivos, comparação por hash) |

Ou seja, todo o código do executável foi recompilado estaticamente; não existe caminho de interpretação. Um PC só fica fora do corpus se for um alvo calculado em tempo de execução que a análise não viu. Nesse caso o jogo para com diagnóstico (§6.5), e a regressão de missões (§6.6) serve para pegar exatamente isso.

### 6.6 Missões da campanha e seleção de missão (medido em 2026-10-06)

O conteúdo jogável é dado, não código. O executável não cita nenhum diretório de mapa. A lista vem do `RUN/GLOBAL.ZDB`, que tem duas tabelas.

**Tabela de mapas:** 0x88 bytes por entrada: hash, nome[64], caminho[64] e uma palavra final com o `map_id`. Exemplo: `Chile Village` → `RUN\CHILE_VILLAGE\`, hash `0x3BA323F2`.

**Tabela de missões:** 144 entradas contíguas de 0x58 bytes. Cada uma tem hash, nome[64], arquivo[16] e, em +0x54, a palavra `{u16 índice|flags, u16 map_id}`. A função irmã 0x0888B134 lê esse campo como `record[0x54] & 0x7FF`. As entradas se dividem assim:

| Faixa | Entradas | Conteúdo |
|---|---|---|
| Campanha | 14 | p311 … p334, uma por missão |
| Variantes de Instant Action | 70 | 5 por mapa de campanha: `_HE`, `_SE`, `_SAC`, `_SAB`, `_SS` (ex.: `p331_HE.zdb`, "Chile Village") |
| Modos online | 60 | `pm11` … `pm43` × SUP/SP/FFA/CAPTIVE/DEMO/EXTRACT, nos 13 mapas `MP_*` |

Ordem da campanha pelo índice de +0x54, que coincide com a ordem dos filmes em Extras:

| Região | Missões (índice, arquivo, nome) |
|---|---|
| Chile | 0 p331 VILLAGE RECON (primeira da New Campaign), 1 p332 POWDERKEG, 2 p333 UNDERTOW, 3 p334 CLEAN SWEEP |
| Marrocos | 4 p311 ISOLATED AGENT, 5 p312 SHORT FUSE, 6 p313 LETHAL CROSSING, 7 p314 DESERT SIEGE |
| Sul da Ásia | 8 p321 SONGBIRD, 9 p322 BIOHAZARD, 10 p323 UNDER FIRE |
| Polônia | 11 p341 SUPPLY AND DEMAND, 12 p342 UNDERMINING AUTHORITY, 13 p343 CHEMICAL REACTION |

**Como a missão é escolhida:**
- O comando de app "iniciar missão" (0x0890F640…) busca a entrada e chama `0x0888B0B4(mission_manager = 0x08D1AD60, entry)`.
- Essa função só faz `manager+8 = entry->hash`.
- Em seguida, `0x0888F180(manager)` resolve o hash em diretório e arquivos (`RUN\CHILE_VILLAGE\p331.zdb`, `run/chile_village/chile_vi.zdb`, …).
- Os ZDB do mapa são lidos por setor bruto do UMD (`sceIoDread` dá o setor; depois `disc0:/sce_lbn…`). Por isso um redirecionamento por diretório não funciona.

Medição: write-watch em 0x08D1AD68, `PSPRECOMP_WATCH_WRITE`.

**Auxílio de teste** (`host/socom_test_mission.inc`):
- Com `PSPRECOMP_TEST_MISSION=pNNN`, o hook de `0x0888B0B4` troca a entrada pedida pela entrada `pNNN.zdb` vizinha na mesma tabela.
- Só pedidos de missão (`p<dígito>…`, `pm<dígito>…`) são trocados. A mesma função também escolhe as "missões" do front end (`default.zdb`, `primary.zdb`, `postmiss.zdb`), que passam intactas.
- O resto do carregamento é o caminho do próprio jogo.
- Sem a variável, nada é registrado.
- Serve para a regressão das 14 missões sem um save com a campanha liberada ([10 §7](10-testing.md#7-registro-de-execuções)). O roteiro é `scripts/mission_sweep.ps1`:
  - roda numa sessão própria (`captures/sweep`), com Memory Stick separado;
  - percorre os menus pelo canal de controle e grava frames DX12 e logs por missão;
  - na primeira execução, `-SaveSource` copia um save com perfil para essa sessão.
- Limites:
  - o filme de introdução e o rótulo do mapa-múndi seguem a região da campanha em curso;
  - o progresso gravado no save não muda.

---

## 7. Módulos PRX carregados dinamicamente

| Arquivo (`PSP_GAME/USRDIR/RUN/PRX/`) | Nome do módulo (`~PSP`) | attr | comp | Tamanho | SHA-256 | Estratégia |
|---|---|---|---|---|---|---|
| `kmodule/audiocodec.prx` | `sceAudiocodec_Driver` | `0x1006` | `0x1` | 3.200 | `01b1fb6c…3b920` | HLE |
| `kmodule/mpegbase.prx` | `sceMpegbase_Driver` | `0x1006` | `0x1` | 5.792 | `63215718…19e3d` | HLE |
| `kmodule/sc_sascore.prx` | `sceSAScore` | `0x1006` | `0x1` | 6.400 | `8b0d7b40…f3fce` | HLE |
| `kmodule/usbpspcm.prx` | `sceUSB_PSPComm_Driver` | `0x1006` | `0x1` | 14.960 | `d77b7213…87ef7` | HLE (offline) |
| `kmodule/videocodec.prx` | `sceVideocodec_Driver` | `0x1006` | `0x1` | 4.016 | `ff5c874a…498cc4` | HLE |
| `module/libatrac3plus.prx` | `sceATRAC3plus_Library` | `0x6` | `0x0` | 20.288 | `f5102cb6…fdc89` | HLE |
| `module/mpeg.prx` | `sceMpeg_library` | `0x6` | `0x0` | 46.160 | `363dc3c0…5c514` | HLE |

São todas bibliotecas Sony, criptografadas (`~PSP`) e, no caso dos kmodules, comprimidas. **Não entram no AOT.** As funções que o jogo usa delas já aparecem como imports do BOOT.BIN (sceAtrac3plus, sceMpeg, sceSasCore e outros), resolvidos por HLE.

O ModuleMgr devolve handles HLE para estes caminhos exatos. Qualquer outro módulo resulta em erro diagnosticado ([ADR-0012](adr/ADR-0012-modulos-prx-e-stubs.md); plano em [04-runtime-and-hle](04-runtime-and-hle.md) §5). Não há overlays de código do jogo nos arquivos listados; a confirmação em runtime fica no [SPIKE-RE-004](#spike-re-004--módulos-e-overlays-carregados-em-runtime).

---

## 8. 🧩 Registro de hooks e patches (proposto)

### 8.1 Regra de ouro: nunca editar o corpus gerado à mão

Lição do perfil VCS: as unidades `generated_unit_0076.cpp`, `0092.cpp` (widescreen), `0098.cpp` (câmera/veículo) e `0102.cpp` (pitch de câmera) foram editadas à mão. Nenhuma fonte do gerador reproduz essas edições, então uma regeneração as perde em silêncio. Além disso, `auto_codegen_report.json` declara `rewritten_translation_units: 1`, o que não bate com quatro unidades editadas.

**No SOCOM, editar o corpus gerado é proibido.** Toda alteração de comportamento deve ser reproduzível a partir de um destes caminhos:
1. **Substituição de função:** `Runtime::register_function(addr, fn, name)` (`include/psprecomp/runtime.hpp:83`).
2. **Fast path nativo com fallback:** `register_native_fast_path(addr, fn)` + `invoke_native_fast_path` (`runtime.hpp:113`; `src/runtime.cpp:1117-1146`). Se não houver registro, o corpo AOT executa. O modo de validação A/B do VCS (`profiles/vcs/host/vcs_native_fast_paths.cpp:30-95`) é o modelo para validação.
3. **Hooks globais:** pré/pós-dispatch, pré/pós-chamada encadeada e pós-import (`runtime.hpp:375-398`). O hook pós-import existe em `src/runtime.cpp:112`, mas não está declarado no header. É lacuna do core a reportar.
4. **Regra do gerador:** configuração versionada que o gerador consome para emitir pontos de interceptação. O fork do gerador do VCS faz isso com patches embutidos (`profiles/vcs/tools/vcs_codegen_main.cpp:993-1042, 1086-1122, 1166`). No SOCOM, a forma preferida é **uma regra genérica e opt-in no gerador**, com teste público. Decisão em [ADR-0007](adr/ADR-0007-extensoes-aot-mods.md), sujeita a autorização para tocar o core.

### 8.2 Formato do registro (proposto)

Arquivo proposto: `profiles/socom_ftb/config/patches/ucus98615_v101.toml`, criado sob demanda a partir do GATE-G2. Um hook sem evidência fica `status = "pendente"` e **não é instalado**.

```toml
# PROPOSTO — exemplo de forma; nenhum hook existe ainda
schema_version = 1
variant        = "ucus98615_v101"
module         = "APP_APPLICATION_NAME"
module_sha256  = "e0c59264362281904bd5149325f985a96d1b15269da4ba4fefa9afd66dea961b"

[[hook]]
id                 = "HOOK-EXEMPLO-001"
status             = "pendente"        # pendente | experimental | validado | removido
kind               = "replace_function" # replace_function | native_fast_path | pre_dispatch | post_import | generator_rule
purpose            = "descrição do efeito esperado"
location.address   = "pendente"        # endereço canônico pós-load_base
location.evidence  = "pendente"        # como foi comprovado (xref, trace, comparação com referência)
signature.sha256   = "pendente"        # hash dos bytes originais da função/trecho (canonical, pós-relocação)
signature.length   = 0
calling_convention = "pendente"        # documentar args/retorno observados; não presumir ABI
preserves          = "pendente"        # registradores/estado que o hook garante preservar
side_effects       = "pendente"        # memória guest escrita, estado host alterado
fallback           = "desinstalar e executar o corpo AOT original"
requires           = { rebuild = false, restart = true }
test               = "TEST-…"          # teste que prova o efeito e a ausência de regressão
```

**Regras de instalação (propostas)**
- O bootstrap valida `module_sha256` contra o ELF carregado e `signature.sha256` contra a memória guest pós-relocação **antes** de instalar.
- Se a assinatura divergir, o hook não é instalado. O log registra o motivo e o recurso dependente aparece como "não suportado". Não pode haver crash nem aplicação parcial.
- Cada hook instalado aparece no log de inicialização e no manifesto de build com `id`, `status` e `kind`.
- Hooks de outra variante são recusados.

### 8.3 Substituições × dispatch otimizado (verificação obrigatória)

O codegen emite chamadas diretas entre unidades como `rt.invoke_chained_direct<&recomp_unit_X_entry, unit, id, pc>`, ligadas em tempo de compilação (`tools/codegen_main.cpp:838-887`). Saltos dentro da unidade são locais (tabela densa de entradas, `:1107-1113`). Só nomes com prefixo `recomp_unit_` são encadeáveis (`src/runtime.cpp:438`).

**Hipótese a verificar:** uma substituição registrada por `register_function` no endereço de uma função pode **não** ser vista por chamadas diretas ou encadeadas já ligadas no corpus. Ela só seria vista por chamadas que passam pelo dispatcher (`jalr`, retorno ao loop externo).

Essa é uma propriedade crítica, coberta por REQ-RT-007 e TEST-RT-006. O teste público usa um ELF sintético em que A chama B por 4 caminhos: `jal` na mesma unidade, `jal` entre unidades, `jalr` e `j` de tail call. Ele registra uma substituição de B e exige que todos os caminhos a executem, ou que o hook use o mecanismo 2/4, que intercepta na entrada.

Enquanto o TEST-RT-006 não passar, só `native_fast_path` com ponto de interceptação gerado conta como hook confiável. O mesmo vale para `PSPRECOMP_NO_CHAIN`, `PSPRECOMP_CHAIN_DEPTH` (`src/runtime.cpp:153-160`) e `PSPRECOMP_AOT_PRODUCTION_FASTPATHS`: o resultado deve ser idêntico com e sem chaining.

---

## 9. Requisitos

| ID | Requisito | Prioridade | Gate |
|---|---|---|---|
| REQ-RT-001 | O executável aceita só a variante `ucus98615_v101`. Um ELF com SHA-256 diferente do manifesto é recusado antes de qualquer execução, com mensagem que cita o esperado e o encontrado. Offsets de outra versão nunca são aplicados. | P0 | G1 |
| REQ-RT-002 | A preparação de insumos não altera a ISO (SHA-256 igual antes e depois). Os derivados ficam só em GAME_WORK_ROOT, fora do Git. | P0 | G1 |
| REQ-RT-003 | Análise e geração são reproduzíveis: com a mesma entrada e o mesmo commit, `report.json`, os CSVs e o corpus `generated/` são byte-idênticos. | P0 | G1 |
| REQ-RT-004 | Todo código alcançável é coberto por AOT ou substituição nativa verificada. Não há interpretador/JIT. Um PC não coberto produz diagnóstico (PC, thread, último import) e encerra de forma controlada. | P0 | G1–G2 |
| REQ-RT-005 | O decoder e o codegen cobrem todas as instruções alcançáveis do jogo (`vsgn`, `vi2uc`, `break`), com semântica testada isoladamente. `break` gera diagnóstico com código, sem continuar em silêncio. | P0 | G1 |
| REQ-RT-006 | Nenhuma edição manual do corpus gerado. Toda alteração de comportamento é reproduzível pelo gerador, pela configuração ou pelo registro de hooks vinculado à variante (§8). | P0 | G1+ |
| REQ-RT-007 | Substituições e hooks registrados são respeitados em todos os caminhos de dispatch: chamada local, encadeada entre unidades, `jalr`, tail call e com o chaining ligado ou desligado. | P0 | G2 |

Os requisitos REQ-RT-008 em diante e REQ-AUD-* estão em [04-runtime-and-hle](04-runtime-and-hle.md).

## 10. Testes

| ID | Teste | Tipo | Gate |
|---|---|---|---|
| TEST-RT-001 | Suíte do framework (`ctest`, alvo `psprecomp_tests`) passa sem perfil | público (fixture sintética) | G0 |
| TEST-RT-002 | `prepare_game.py`: SHA-256 da ISO igual antes e depois; `BOOT.BIN` copiado com SHA `e0c59264…961b`; nenhum arquivo criado fora de GAME_WORK_ROOT | local (exige o jogo) | G1 |
| TEST-RT-003 | `psp_analyze` no BOOT.BIN: termina sem exceção; `_imports.csv` com 258 linhas e 32 bibliotecas iguais ao inventário; soma de `truncated` = 0; `unsupported` só nas classes esperadas (§6.1) ou com justificativa registrada | local (exige o jogo) | G1 |
| TEST-RT-004 | Determinismo: duas execuções de `psp_analyze` e `psp_recomp --auto` em diretórios distintos produzem hashes idênticos de todos os arquivos | local (exige o jogo) | G1 |
| TEST-RT-005 | Decoder/codegen: `vsgn` (incluindo ±0 e NaN), `vi2uc` (saturação), `break` (diagnóstico) e o estado inicial dos prefixos VFPU (`0xE4`) com ELFs sintéticos | público (fixture sintética) | G1 |
| TEST-RT-006 | Substituição respeitada nos 4 caminhos de chamada (§8.3), com chaining ligado e desligado | público (fixture sintética) | G2 |
| TEST-RT-007 | O bootstrap recusa uma cópia do BOOT.BIN com um byte alterado: mensagem clara, código de saída ≠ 0, nenhum hook instalado | local (exige o jogo) | G1–G2 |

---

## 11. Fichas das features de RE

### F-RE-1 — Preparação de insumos e manifesto de variante

| Campo | Conteúdo |
|---|---|
| Objetivo | Produzir GAME_WORK_ROOT e um manifesto verificável a partir da ISO, sem alterá-la |
| Escopo | Leitor ISO9660 só leitura, cópia de `PSP_GAME/` sem `UPDATE`, hashes, manifesto TOML |
| Não objetivos | Decriptar EBOOT, ler CSO/PBP, suportar outras variantes, baixar dados |
| Evidência | §2 (metadados medidos); `prepare_game.ps1` do VCS exige pasta extraída (auditoria VCS §2) |
| Dependências | Autorização para criar derivados (insumo ausente em [00-feasibility](00-feasibility.md)); ADR-0009 |
| Pontos de integração | Bootstrap (validação SHA), EXP-001, `.gitignore` (`/profiles/*/game/` já ignorado) |
| Schema/API (proposta) | Manifesto §3; CLI proposta `prepare_game.py --iso <caminho> --variant ucus98615_v101 --dest <GAME_WORK_ROOT>` |
| Estados de erro | ISO com SHA divergente (recusa); destino existente com conteúdo diferente (recusa sem sobrescrever); espaço insuficiente (aborta e remove só o parcial que criou) |
| Fallback | Nenhum caminho alternativo silencioso; o usuário corrige o insumo |
| Riscos | Caminhos com espaços (`iso/` tem espaços no nome), antivírus bloqueando cópia, ISO alterada por ferramenta externa |
| Testes | TEST-RT-002, TEST-RT-007 |
| Critérios de aceite | Hash da ISO idêntico; árvore copiada com contagem de arquivos igual à da ISO menos `UPDATE`; manifesto validado |
| DoD | Script revisado; testes locais executados e registrados; nenhum arquivo do jogo no Git |

### F-RE-2 — Análise e geração AOT reproduzíveis

| Campo | Conteúdo |
|---|---|
| Objetivo | Corpus AOT completo, determinístico e compilável para o BOOT.BIN |
| Escopo | `psp_analyze`, `psp_recomp --auto`, correções genéricas do decoder, medição de tempo/memória de compilação |
| Não objetivos | Otimizações pós-geração (`optimize_generated_*.py` do VCS), PGO, LTO, fork do gerador sem necessidade |
| Evidência | §4–§6; auditoria do core §2–§4 |
| Dependências | TEST-RT-001 (framework OK); regra `.gitignore` para `generated/`; F-RE-1 |
| Pontos de integração | `profiles/socom_ftb/CMakeLists.txt` (G2), registro de funções, relatório no manifesto de build |
| Schema/API (proposta) | Nenhuma API nova; parâmetros fixados no manifesto (`load_base`, `unit_span`) |
| Estados de erro | Exceção do loader; relocação não suportada; `unsupported` > esperado; função truncada (cap 131.072 instruções, `include/psprecomp/program_analysis.hpp:44`); compilação excedendo memória |
| Fallback | Nenhum em runtime. Na geração, ajustar `unit_span` e configuração, nunca editar a saída. |
| Riscos | ~1 M palavras de `.text` → tempo de compilação alto (o VCS gerou 234 unidades / 107 MB); seeds espúrios; jump tables não cobertas |
| Testes | TEST-RT-003, TEST-RT-004, TEST-RT-005 |
| Critérios de aceite | Relocações não suportadas = 0; `truncated` = 0; `unsupported` alcançável = 0; corpus compila em Release; hash do corpus estável |
| DoD | Números registrados em [00-feasibility](00-feasibility.md); correções do decoder com teste público e commit isolado autorizado |

### F-RE-3 — Registro de hooks e patches

| Campo | Conteúdo |
|---|---|
| Objetivo | Toda intervenção no comportamento original declarada, vinculada à variante, testável e reversível |
| Escopo | Formato §8.2, validação de assinatura, log, manifesto de build, verificação do §8.3 |
| Não objetivos | Hooks de gameplay concretos (definidos em 05–09 após RE) |
| Evidência | Edições manuais do VCS (unidades 0076/0092/0098/0102); APIs do core `runtime.hpp:83-113, 375-398` |
| Dependências | F-RE-2; decisão do [ADR-0007](adr/ADR-0007-extensoes-aot-mods.md) sobre a regra de interceptação no gerador |
| Pontos de integração | Bootstrap, diagnóstico, empacotamento ([11-packaging](11-packaging.md)) |
| Schema/API (proposta) | TOML §8.2; função proposta `install_patch_registry(Runtime&, const PatchRegistry&, const VariantManifest&)` no perfil |
| Estados de erro | Variante errada, assinatura divergente, endereço não registrado, conflito entre dois hooks no mesmo endereço → hook recusado e motivo logado |
| Fallback | Executar o corpo AOT original e marcar o recurso como "não suportado" |
| Riscos | Hooks contornados por chamadas diretas (§8.3); ABI presumida errada |
| Testes | TEST-RT-006; cada hook declara seu próprio teste |
| Critérios de aceite | 100% dos hooks instalados aparecem no log e no manifesto de build; 0 instalações com assinatura divergente |
| DoD | Formato documentado; TEST-RT-006 aprovado; nenhum `generated_unit_*.cpp` modificado após a geração (verificado por hash) |

---

## 12. 🔎 Pesquisas (SPIKE-RE / SPIKE-AUD)

### SPIKE-RE-001 — BOOT.BIN ≡ EBOOT decriptado

- **Hipótese:** os bytes do `BOOT.BIN` são iguais aos do ELF interno do `EBOOT.BIN`.
- **Evidência atual:** os 7 campos do §2.1 coincidem.
- **Método:**
  - (a) Se o usuário fornecer, por conta própria, um EBOOT decriptado da própria cópia (insumo **opcional**), comparar os SHA-256.
  - (b) Sem esse insumo, validar pelo comportamento: boot até o menu (G2) e primeira missão (G3) sem anomalias atribuíveis a código divergente.
- **Saída:** campo `equivalence` do manifesto (`layout` → `bytes` ou `behavioral`) e nota em [00-feasibility](00-feasibility.md).
- **Critério:** SHA idêntico, ou G3 aprovado com `equivalence = "behavioral"` registrado como risco residual.
- **Bloqueio:** nenhum para prosseguir, porque (b) segue o fluxo normal.
- **Gate:** G1 (layout) → G3 (comportamento).

### SPIKE-RE-002 — Jump tables e chamadas indiretas

- **Hipótese:** os alvos de jump tables e vtables estão cobertos como seeds pelas 13.503 R_MIPS_32 e pela varredura de dados.
- **Método:**
  1. Rodar `psp_analyze`.
  2. Cruzar os alvos de R_MIPS_32 que caem em `.text` com as entradas emitidas pelo codegen.
  3. Classificar cada `jr` que não usa `$ra` (local, dispatcher ou sem alvo conhecido).
  4. Em runtime, contar os `stop("No recompiled function registered…")` com `PSPRECOMP_TRACE_ON_ERROR`.
- **Saída:** relatório local em `analysis/` e resumo agregado em 00/03.
- **Critério:**
  - 100% dos alvos R_MIPS_32 em `.text` são entradas registradas;
  - 0 paradas por PC não registrado em boot, menu e missão 1;
  - cada `jr` sem alvo conhecido tem justificativa.
- **Gate:** G1–G2.

### SPIKE-RE-003 — Inventário de NIDs com nomes

- **Hipótese:** os nomes dos 258 NIDs podem ser obtidos de fontes públicas compatíveis e **verificados criptograficamente**. Na convenção PSP, o NID é o prefixo de 32 bits (little-endian) do SHA-1 do nome da função.
- **Método:**
  1. **Validar o método** com os 88 nomes já presentes em `src/nid_registry.cpp`. Se algum controle falhar, o método é rejeitado para aquela biblioteca. **Controle feito em 2026-10-05 por cálculo SHA-1 (um cálculo, não um teste do produto): 88/88 conferem**, nas 9 bibliotecas do registro do core.
  2. Coletar nomes candidatos de fontes com licença compatível. O comentário do core cita o PSPSDK; o PPSSPP (GPL) só pode servir de referência factual, sem copiar código.
  3. Aceitar um nome só se o SHA-1 conferir.
  4. Os exports "syslib" do módulo entram no mesmo inventário.
- **Saída:** `config/nids/socom_ftb_nids.csv` (proposto) com `library,nid,name,source,verified` e a tabela de [04-runtime-and-hle](04-runtime-and-hle.md) atualizada.
- **Critério:** 258/258 com nome verificado ou marcados explicitamente "desconhecido" com plano.
- **Gate:** G1.

### SPIKE-RE-004 — Módulos e overlays carregados em runtime

- **Hipótese:** o jogo carrega só os 7 PRX Sony (§7). Não há overlays de código nem código gerado em runtime.
- **Método:**
  - o HLE do ModuleMgr registra cada carga (caminho, flags, resultado);
  - o HLE do IoFileMgr marca aberturas de arquivos cujo cabeçalho seja `~PSP` ou `\x7FELF`;
  - leitura estática (somente leitura) dos cabeçalhos dos contêineres de dados em busca dessas assinaturas.
- **Saída:** lista de módulos por fase (boot, menu, missão, MP desativado).
- **Critério:**
  - 0 cargas desconhecidas nos caminhos cobertos por G3 e G7;
  - qualquer módulo novo gera plano (AOT do módulo ou HLE) antes do gate.
- **Gate:** G2–G7.

### SPIKE-RE-005 — Escrita em regiões de código

- **Hipótese:** não há escrita em `.text` depois da relocação.
- **Método:**
  - `PSPRECOMP_WATCH_WRITE` e `PSPRECOMP_WATCH_WRITE_SIZE` (`src/guest_memory.cpp:20-69`) sobre a faixa canônica de `.text` durante boot e missão 1;
  - nomear os 3 NIDs de UtilsForUser sem nome (SPIKE-RE-003) e verificar se há operação de cache de instruções.
- **Critério:** 0 escritas, ou cada escrita documentada com estratégia (dados em `.text` ou patch equivalente no gerador).
- **Gate:** G2.

### SPIKE-RE-006 — Identificação dos contêineres de dados

- **Evidência medida** (só cabeçalhos):
  - 407 `.ZDB`, todos começando com `c8000000 58000000`;
  - 52 `.BNK` com `03000000`;
  - `SOUNDS/BNKSTORE.ZAR` (29.943.936 B), `VAGSTORE.ZAR` (164.974.592 B) e `VAGS_<ENG|FRN|GER|ITL|JPN|KOR|SPN>.ZAR` (4.096 B cada);
  - 7 `RAW/*.RAW` (5 × 327.680 B, 2 × 1.146.880 B);
  - `loadscreen.tex` (134.560 B);
  - `SOCOM_PSP_FB_16.cer` (DER X.509, evidência de recurso online, fora do escopo).
- **Método:** documentar a estrutura dos cabeçalhos e índices por leitura somente leitura, sem extrair conteúdo para o repositório. Correlacionar com os acessos via IoFileMgr em runtime.
- **Saída:** a enumeração de entradas necessária para texturas e HUD ([08](08-hud-and-textures.md)), mods de dados ([09](09-modding.md)) e o SPIKE-AUD-001.
- **Critério:** cada contêiner tem cabeçalho, índice e compressão descritos ou marcados como desconhecidos.
- **Gate:** G3–G6.

### SPIKE-RE-007 — Threads, prioridades e padrões de espera

- **Método:**
  - registrar `sceKernelCreateThread` (nome, prioridade, stack) e as esperas (semáforos, event flags, delays, vblank) no boot, no menu e na missão 1;
  - medir loops de polling (mesmo HLE chamado N vezes sem avanço de tempo virtual).
- **Saída:** mapa de threads usado por [04](04-runtime-and-hle.md) §4 e [06-timing-and-60fps](06-timing-and-60fps.md).
- **Critério:** todas as threads identificadas com papel provável; 0 deadlocks; busy-waits catalogados.
- **Gate:** G2.

### SPIKE-AUD-001 — Formatos e caminhos de áudio

- **Evidência:**
  - VAG armazenado em `.ZAR` (provável consumo pelo SAS);
  - `.BNK`;
  - `SND0.AT3` (`RIFF`, 79.124 B, música do XMB, duplicado em `USRDIR`);
  - 5 PMF `PSMF0012` em `MOVIES/COMMON` (`C0919_750_64`, `Credits`, `M0922_750_64`, `P0922_750_64`, `SA0922_750_64`);
  - `ICON1.PMF` `PSMF0014`;
  - imports sceAtrac3plus (11), sceSasCore (19), sceAudio (12), sceMpeg (26).
  - **A origem dos dados Atrac3plus em jogo é desconhecida.**
- **Método:** logar no HLE:
  - chamadas de set-data do Atrac (tamanho, cabeçalho);
  - setup de vozes SAS (endereço, tamanho, formato);
  - formatos de canal do sceAudio.
  
  Depois, correlacionar com as leituras do IoFileMgr.
- **Saída:** tabela formato → caminho HLE → decoder → licença.
- **Critério:** todos os caminhos de áudio audíveis nas fases de G3 têm estratégia definida.
- **Gate:** G3.

### SPIKE-AUD-002 — Decoder de mídia por arquivo × streaming do SOCOM

- **Evidência:** o VCS identifica a mídia pelo arquivo de origem (`identify_pmf_source`, `identify_atrac_source`, `profiles/vcs/host/vcs_profile.cpp:779, 867`).
- **Método:** verificar se o SOCOM entrega PMF e Atrac por buffers em memória compatíveis com esse mapeamento ou se exige decodificação de stream.
- **Critério:** decisão registrada; os 5 PMF reproduzem com áudio.
- **Gate:** G3.

### SPIKE-RE-008 — Comandos nativos dos scripts de UI

**Medido em 2026-10-07** (correção do MODS, [09 §14.7](09-modding.md#147-entrada-do-mods-e-o-fluxo-wlan-do-ad-hoc-corrigido-em-2026-10-07)).
- **Tabela:** os scripts de UI do front end (bytecode dos `.rdr` dentro dos `UI/*.ZDB`) chamam comandos nativos pela tabela em **0x08C315DC**: 200 entradas de 24 bytes, função em +12, chave do nome em +20. As chaves são calculadas a partir dos nomes na inicialização (o código em torno de 0x08920000–0x08922FFF passa cada nome em `$a1` e grava a chave por `$s1`).
- **Despachante** 0x08919D3C: procura a chave e chama a função com a instrução do script em `$a0` e o contexto em `$a1`. O comando devolve **1** quando termina e **0** para ser chamado de novo no tick seguinte (é assim que o script espera um popup).
- **Listagem:** `python tools/list_ui_commands.py <dump_function.exe> <BOOT.BIN>` imprime índice, nome e endereço (só nomes e endereços). Exemplos: `IsMissionSuccessful` 0x0891A32C, `PopUpDialog` 0x0890F7B4, `KillPopUp` 0x08910718, `SwitchMenu` 0x0890FA90, `PSPGetWLANState` 0x08918C0C, `PSPNetworkInit` 0x08918C78.
- **Variáveis de UI:** 0x08A4DB44(&chave, criar) devolve a variável (valor u16 em +4); 0x08A4D910(variável, código) anuncia a mudança (o mesmo anúncio do resultado de missão, `host/socom_test_mission.inc`).
- **Popup** (`PopUpDialog`): estado global em 0x08C315C0 (0 abre, 1 aberto, 2 respondido → devolve 1 e zera). O callback dos botões, 0x0890F6D0, grava o índice do botão na variável de chave 0xA4C84F34 e põe o estado em 2.
- **Gate:** G6 (MODS).

---

## 13. RE futura (todos os endereços: pendente)

| Alvo | Para quê | Método previsto | Spike/doc dono | Estado |
|---|---|---|---|---|
| Matriz de projeção e câmera 3D | Widescreen Hor+, FOV | Rastrear as matrizes enviadas ao GE (`GeTransformState`) e localizar o código que as monta | SPIKE-GFX-002 · [05](05-graphics-and-widescreen.md) | pendente |
| Limitador de frame e cadência | 60 FPS | Padrão de `sceDisplayWaitVblank*` por iteração do loop; threads de update | SPIKE-TIM-001 · [06](06-timing-and-60fps.md) | pendente |
| Rotinas de desenho da HUD | Toggles semânticos | Correlacionar draw calls de UI com funções chamadoras e contêineres `UI/*.ZDB` | [08](08-hud-and-textures.md) | pendente |
| Estado de mira e câmera do jogador | Mouse/analógico direito | Diferenciar o estado da câmera do vetor de mira e da seleção de alvo; validar trajetória | SPIKE-INP-001 · [07](07-input.md) | pendente |
| Inventário real de controles | Ações e bindings | Mapear o uso de `sceCtrlPeekBufferPositive` por contexto (menu, gameplay, ordens) | [07](07-input.md) | pendente |
| Estrutura do save | Compatibilidade e migração | Observar buffers do savedata HLE (tamanho, campos estáveis) | [04](04-runtime-and-hle.md) §7 | pendente |
| Contêineres de dados | Texturas, HUD, mods | SPIKE-RE-006 | [08](08-hud-and-textures.md), [09](09-modding.md) | pendente |

---

## 14. Riscos principais

| Risco | Impacto | Mitigação |
|---|---|---|
| BOOT.BIN diverge do EBOOT real | Comportamento incorreto difícil de diagnosticar | SPIKE-RE-001; comparação comportamental com referência |
| Hooks contornados por chamadas diretas | Recursos de PC falham só em alguns caminhos | TEST-RT-006; interceptação na entrada pelo gerador (ADR-0007) |
| VFPU transcendental não bit-exata | Divergência numérica (física, IA, animação) | Testes de fidelidade com tolerância; tabela exata no core só se necessário |
| Tempo e memória de compilação do corpus | Ciclo de iteração lento | Medir em EXP-002; ajustar `unit_span`; builds incrementais |
| Endereços do VCS no core (`src/runtime.cpp:546-550, 737-925, 992-1025`) | Diagnósticos enganosos se ativados por engano | Não ativar essas variáveis no SOCOM; reportar upstream |
| Seeds espúrios da varredura de dados | Corpus maior, possível código inválido emitido | Revisar contagens; falha só se o código for executado |
