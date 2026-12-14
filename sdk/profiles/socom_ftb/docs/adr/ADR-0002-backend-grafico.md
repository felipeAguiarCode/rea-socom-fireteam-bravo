# ADR-0002 — Backend gráfico: pipeline GE + D3D12 do VCS, sem bibliotecas novas

Status: **aceito** (2026-10-07) · Data: 2026-10-05 · Relacionados: [05-graphics-and-widescreen](../05-graphics-and-widescreen.md), [ADR-0001](ADR-0001-limite-core-perfil.md)

## Contexto

O perfil VCS já implementa:

- o processador de display lists GE com worker assíncrono (`vcs_profile.cpp:991-1172, 3222-4852`);
- o rasterizador e a decodificação de vértices e texturas, incluindo CLUT, swizzle e DXT (`ge_renderer.*`);
- o backend D3D12, com render targets de EDRAM, MSAA e cache de texturas (`ge_gpu_backend_dx12.cpp`);
- o presenter flip-model (`dx12_presenter.*`).

Lacunas conhecidas: bezier/spline e stencil, que não aparecem no código. O uso desses recursos pelo SOCOM é **desconhecido** e será medido no SPIKE-GFX-001.

A plataforma alvo é Windows 11 x64.

## Decisão

- Reutilizar, por fork, o pipeline GE + D3D12 + presenter.
- Remover os extras do VCS: nuvens, `kVcsWorldFramebuffer`, `kVcsCameraPosition`, Project2DFX, SMAA, HDR e a heurística de HUD do VCS.
- Não introduzir Vulkan, SDL, bgfx nem bibliotecas similares.
- Implementar bezier/spline e stencil **somente** se o SPIKE-GFX-001 mostrar que o SOCOM os usa.

## Widescreen (complemento; detalhes em 05)

- **Estratégia recomendada:** hook na montagem da projeção do jogo, depois do SPIKE-GFX-002, registrado no manifesto de patches. Essa abordagem preserva o FOV vertical (Hor+).
- **Alternativas aceitas:**
  - renderização anamórfica, com custos e riscos documentados em 05;
  - ajuste da matriz no caminho GE, só para diagnóstico.
- **Telas mais estreitas que 16:9 (16:10):** a escolha entre Vert+ e letterbox será decidida com evidência do SPIKE-GFX-002.

## Alternativas

- **Backend novo ou Vulkan:** custo alto, sem benefício comprovado para a plataforma inicial.
- **Renderer do PPSSPP:** licença GPL, e o projeto proíbe usá-lo como mecanismo de execução.

## Consequências

- Dependências: D3D12, DXGI e d3dcompiler, todos componentes do Windows.
- Os shaders são compilados em runtime (`D3DCompile`), portanto exigem `d3dcompiler_47.dll`, presente no Windows 11.
- Widescreen e HUD no SOCOM precisam de hooks próprios; ver [ADR-0004](ADR-0004-camera-mira.md) e [ADR-0005](ADR-0005-identificacao-hud.md).

## Validação

- Os probes `dx12_probe` e `dx12_ge_probe` portados passam.
- Os testes GE portados de `tests/vcs_profile_tests.cpp:65-681` passam.
- O menu e a missão 1 não mostram artefatos em comparação com a referência registrada (GATE-G2/G3).

## Decisão sobre o widescreen (2026-10-07, SPIKE-GFX-002 executado)

- **Hor+ = estratégia (A) + (C):** hook em `0x088BAAB8 BuildPerspective` (a única função que monta projeções 3D) alarga o FOV horizontal das projeções com o aspecto do PSP (480/272); o alvo interno é k vezes mais largo e é apresentado no aspecto largo (anamórfico); a HUD 2D, o overlay do host e o ponteiro do mouse usam o mesmo k. Detalhes e medições em [05 §13](../05-graphics-and-widescreen.md).
- **16:10 e telas mais estreitas que o PSP:** letterbox (o fator nunca fica abaixo de 1); nada é cortado.
- **16:9:** fator 1,0074, desligado por padrão (diferença imperceptível).
- Os testes GE portados do VCS passam (`socom_ge_tests`, TASK-G2-09).
