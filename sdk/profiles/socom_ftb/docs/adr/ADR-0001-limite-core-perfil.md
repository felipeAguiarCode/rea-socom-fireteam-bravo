# ADR-0001 — Limite core/perfil e reuso do VCS por fork com proveniência

Status: **aceito** (2026-10-07) · Data: 2026-10-05 · Base: PSPRecomp `f6e7d41` · Relacionados: [02-architecture](../02-architecture.md), [04-runtime-and-hle](../04-runtime-and-hle.md)

## Contexto

- O `psprecomp_core` (MIT) contém loader, decoder, análise, codegen, memória e dispatch, mas **nenhum serviço HLE**.
- A emulação reutilizável fica dentro do perfil `vcs`: cerca de 225 NIDs HLE, GE, D3D12, áudio e input.
  - A maior parte está em `host/vcs_profile.cpp` (10.484 linhas), misturada com hooks de endereços do GTA VCS.
- `docs/PROFILE_GUIDE.md` e `docs/SOURCE_PROVENANCE.md` exigem um core sem endereços de jogo. Mesmo assim, o core atual já contém diagnósticos com endereços do VCS (`src/runtime.cpp:546-550, 737-925, 992-1025`).

## Decisão

1. **O core fica inalterado até GATE-G1.**
   - Exceções permitidas:
     - correções genéricas do decoder (`vsgn`, `vi2uc`, `break`);
     - a inicialização do prefixo VFPU, se o teste confirmar o problema.
   - Cada exceção exige:
     - teste isolado;
     - regressão de `psprecomp_tests`;
     - commit próprio, sujeito a autorização.
2. **Os componentes genéricos do VCS são copiados (fork)** para `profiles/socom_ftb/host/…`.
   - Cada arquivo copiado recebe um cabeçalho de proveniência com:
     - origem e commit `f6e7d41`;
     - faixas de linhas;
     - lista de remoções.
   - Todo endereço e hook do VCS é removido.
3. **O perfil `vcs` não é alterado.**
4. **Biblioteca comum fica para depois.** Criar `profiles/common/` ou um módulo do core é uma proposta upstream futura, a fazer depois que os dois perfis estiverem estáveis.

## Alternativas consideradas

- **Extrair agora uma biblioteca comum e migrar o VCS.** Reduz a duplicação, mas altera código de terceiros sem que os testes do VCS possam rodar aqui. O risco de regressão no VCS é alto.
- **Linkar diretamente os fontes do VCS.** Acopla o SOCOM aos hooks do VCS (`install_profile`, unidades geradas), o que torna essa opção inviável.
- **Escrever o HLE do zero.** Desperdiça código já testado na prática.

## Consequências

- **Duplicação de código:** correções relevantes precisam ser sincronizadas manualmente e registradas na proveniência e em `THIRD_PARTY.md`.
- **Licenças:**
  - o kit é MIT, então a cópia é permitida mantendo o aviso de copyright;
  - componentes de terceiros dentro do VCS **não são copiados**: CloudWorks (CC BY-NC-SA), Project2DFX, SMAA e SimulateHDR.
- **Problemas do core:** os itens CORE-01 a CORE-05 de [02-architecture](../02-architecture.md#6-problemas-do-core-a-reportar-upstream-sem-editar-agora) serão reportados upstream.

## Validação

- `git diff` sem alterações em `profiles/vcs/`.
- O build do framework sem perfil continua passando (`ctest`).
- Todo arquivo copiado tem cabeçalho de proveniência (TEST-QA-003).

## Situação (2026-10-07)

Mantido em toda a implementação: endereços, hooks e HLE do SOCOM só no perfil. As mudanças locais no core são genéricas e têm teste (`psprecomp_tests`): decoder (`vsgn`, `vi2uc`, `break`), filtro de seções executáveis, codegen e `RegisterBank`. O prefixo VFPU inicial (CORE-03) foi corrigido no perfil, onde as threads nascem, sem alterar o core.
