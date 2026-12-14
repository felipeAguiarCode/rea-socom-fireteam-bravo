# ADR-0003 — Estratégia de 60 FPS

Status: **aceito** (2026-10-07, com a evidência do SPIKE-TIM-001) · Data: 2026-10-05 · Relacionados: [06-timing-and-60fps](../06-timing-and-60fps.md)

## Contexto

- **Requisito:** fluidez real a 60 FPS, sem acelerar o jogo nem quebrar seu comportamento.
- **Lacuna de evidência:** a cadência original do SOCOM ainda **não foi medida**: simulação, renderização, apresentação, animação, câmera e áudio.
- **O que não serve:** o VCS sobe o FPS com um patch no endereço do limitador de quadros do próprio jogo (`vcs_profile.cpp:960-987`). Esse patch é específico do VCS e não pode ser reaproveitado.

## Opções em avaliação

- **A — simulação original + renderização desacoplada e interpolada.**
  - Vantagem: a lógica do jogo fica intacta.
  - Custo: exige snapshots dos estados visuais (transformações, câmera, animação) e interpolação no apresentador. Custos e limitações estão no doc 06.
- **B — simulação a 60 Hz, com correções de timing verificadas.**
  - Exige auditar: deslocamento, IA, animações, eventos, física, projéteis, cadência de tiro, recarga, timers de missão, scripts e sincronia audiovisual.

## Regras já decididas

- Não valem como solução definitiva:
  - dobrar o clock;
  - remover esperas indiscriminadamente;
  - acelerar o tempo do guest;
  - frame generation;
  - repetir quadros.
- O modo original fica sempre disponível, para comparação e como fallback. Ele **não conta** como cumprimento do requisito.
- Não anunciar "jogo inteiro a 60 FPS" quando só a câmera for atualizada.

## Critério de decisão

1. O SPIKE-TIM-001 entrega:
   - as cadências medidas;
   - os pontos de integração (hooks) candidatos;
   - a estimativa de esforço e de risco de cada opção.
2. Com essa evidência anexada, este ADR passa para o status "aceito".

## Validação

Pelos testes TEST-TIM-* do doc 06:

- testes em tempo real;
- frametimes p95 e p99;
- contagem de quadros realmente novos;
- eventos de gameplay cronometrados.

As tolerâncias são fixadas antes de qualquer medição.

## Decisão (2026-10-07)

**Nenhuma das opções A/B é implementada, porque a medição mostrou que não são necessárias.** O SPIKE-TIM-001 ([06 §5.1](../06-timing-and-60fps.md)) contou, em 600 vblanks de gameplay da missão 1, 600 trocas de framebuffer, 603 leituras de pad e 604 listas GE: o jogo produz um quadro novo por vblank (59,94 Hz) e o port o executa nessa cadência, com o relógio do guest avançando exatamente um período por quadro.

- O "modo original" **é** 60 FPS com estados distintos (nível N3), sem tocar no tempo do guest.
- A opção A (interpolação) não teria quadros intermediários a gerar; a B (simulação a 60 Hz) já é o comportamento original.
- `Timing.FrameRate` foi retirado das configurações publicadas; o valor nunca alterou o ritmo do guest.
- Taxas acima de 60 continuam fora de escopo (P2) e exigiriam a opção A.
