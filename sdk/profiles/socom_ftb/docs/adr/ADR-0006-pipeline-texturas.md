# ADR-0006 — Pipeline de substituição de texturas

Status: **aceito** (2026-10-07) · Data: 2026-10-05 · Relacionados: [08-hud-and-textures](../08-hud-and-textures.md), [ADR-0002](ADR-0002-backend-grafico.md)

## Decisão

- **Identidade estável da textura:** hash do conteúdo + dimensões + formato + CLUT/paleta + sub-recurso (mip, região). **Não** usar o endereço guest.
  - Reaproveitar o checksum de paleta já presente em `GeGpuDrawDescriptor` (`profiles/vcs/host/ge_gpu_backend.hpp:17-114`).
  - O algoritmo de hash será definido em G6, com teste de colisão.
- **Formato inicial: PNG RGBA**, decodificado via **Windows Imaging Component (WIC)**. É componente do SO, portanto não traz dependência nem licença nova.
- **Formatos comprimidos** (BC7 e outros): só depois de avaliar a necessidade e as licenças.
- **Fluxo:**
  1. dump local opcional, em `%LOCALAPPDATA%` e nunca distribuído;
  2. pack com manifesto;
  3. descoberta;
  4. carregamento;
  5. cache;
  6. fallback para a textura original.
- **Hot reload:** opcional e feito em ponto seguro (depois do flip), sem destruir recursos ainda em uso pela GPU.
- **Pack inválido:** gera aviso no log e cai no fallback; nunca derruba o jogo.

## Alternativas

- **Chave pelo endereço guest:** instável, porque a memória é reutilizada.
- **Bibliotecas de imagem de terceiros** (stb_image etc.): desnecessárias, já que o WIC resolve.

## Validação

Pelos testes TEST-TEX-* do doc 08, que cobrem:

- identidade estável entre sessões;
- colisões;
- atlas;
- mips;
- limites;
- pack corrompido.

## Situação (2026-10-07)

Implementado em `host/socom_texture_packs.cpp` ([08](../08-hud-and-textures.md) §A12): ID por conteúdo do nível base decodificado, dump assíncrono, PNG via WIC (sem dependência nova), substituição em qualquer escala com a mesma proporção, falhas recusadas sem crash. Testado com um pack 2× aplicado ao mundo e à HUD.
