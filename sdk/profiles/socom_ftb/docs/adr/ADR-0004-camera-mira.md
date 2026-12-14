# ADR-0004 — Integração de câmera e mira (mouse e analógico direito)

Status: **aceito** (2026-10-07) · Data: 2026-10-05 · Relacionados: [07-input](../07-input.md), [ADR-0001](ADR-0001-limite-core-perfil.md)

## Contexto

- O PSP tem um único analógico.
- O VCS implementou câmera por mouse **editando o corpus gerado** (unidades 0098 e 0102). Isso é proibido neste projeto.
- Os controles do SOCOM e os estados de câmera e mira são desconhecidos; o SPIKE-INP-001 vai levantá-los.

## Decisão

1. **Camada de ações no host.** O fluxo é: dispositivos → bindings → contextos → ações → adaptador guest.
2. **Adaptador provisório (G2/G3).** As ações viram entradas de `sceCtrl` (botões e analógico), preservando o esquema original. Serve para jogar e testar, mas **não cumpre** o requisito de mira de PC.
3. **Adaptador definitivo (G4).** Hooks nativos nos estados de câmera e mira identificados pelo SPIKE-INP-001.
   - Mecanismo: `register_function`, `register_native_fast_path` ou hooks de dispatch, todos registrados no manifesto de patches da variante.
   - Mouse: o delta é aplicado como deslocamento angular, sem multiplicar por deltaTime.
   - Analógico direito: integrado pelo tempo.
4. **Coerência obrigatória** entre câmera, retículo, direção de mira, seleção de alvo e trajetória do disparo.
5. **Lock-on e assistência de mira.** O comportamento é documentado por dispositivo. Nenhuma mecânica é removida sem declarar a mudança.

## Alternativas

- **Mouse convertido em entrada do sceCtrl** (pressionamentos digitais ou analógicos): só serve como solução provisória, porque não entrega mira de PC.
- **Editar o corpus gerado:** proibido, porque não é reproduzível.

## Validação

- Testes TEST-INP-* do doc 07.
- Teste de coerência: em cenário fixo, o projétil acerta o ponto sob o retículo.

## Situação (2026-10-07)

Implementado por hooks nativos: orientação do jogador (giro horizontal direto pelo mouse), `0x089FFD04 SetAimPitch` (pitch vertical), mira pelo scope segurando o botão direito e sensibilidade proporcional ao zoom ([07](../07-input.md) §2.4; testes em [10](../10-testing.md) §7).
