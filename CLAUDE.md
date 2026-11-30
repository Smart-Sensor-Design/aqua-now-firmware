# AquaNow

Sistema que mede temperatura e pH em 42 caixas d'água do Nupélia/UEM e controla o aquecimento de 21 delas (tanques aquecidos seguem a temperatura dos naturais + ΔT, desvio máximo ±0,2 °C). Desenvolvido pela Smart Sensor Design, contratado pelo Itaipu Parquetec. Idioma do projeto: pt-BR.

Estado (2026-11-27): Fase 1 (firmware da estação) em andamento. O núcleo de medição e controle está em `firmware/components/aquanow_core`, testado no PC (`firmware/tests/host/run.sh`); a camada ESP-IDF em `firmware/station` compila, mas falta a verificação em bancada. Progresso por tarefa em [docs/superpowers/plans/](docs/superpowers/plans/). O esboço antigo está no zip descrito em [docs/esboco.md](docs/esboco.md) e não foi copiado.

Back-end (Fase 5): tarefas 1 a 12 prontas e testadas, inclusive de ponta a ponta com Mosquitto e TimescaleDB de verdade ([backend/README.md](backend/README.md)). Publicado em 28/11/2026 no VPS do smart-infra: `https://aquanow.smartsensordesign.com` (API) e broker MQTT TLS na 8883, com backup copiado para o `vps2`; o painel web (Fase 6) ainda não existe. Os tanques são dinâmicos (o administrador cadastra e arquiva; o painel desenha um anel por grupo só com os cadastrados): ver o README do back-end. O que foi decidido e onde ficaram os segredos está em [docs/deploy-backend.md](docs/deploy-backend.md) ("Decisões tomadas" e "Estado atual").

## Ordem de autoridade das fontes

1. **[docs/hardware.md](docs/hardware.md)**: esquemático ([docs/referencias/esquematico-esp32s3.pdf](docs/referencias/esquematico-esp32s3.pdf)) e decisões de hardware do responsável. Vence tudo.
2. **[docs/escopo.md](docs/escopo.md)**: o que o contrato exige entregar.
3. [docs/referencias/especificacao-inicial.pdf](docs/referencias/especificacao-inicial.pdf): especificação inicial. Parte está desatualizada; ver o que mudou em [docs/hardware.md](docs/hardware.md).
4. Esboço do zip: foi escrito para o hardware antigo. Reaproveitar só o que [docs/esboco.md](docs/esboco.md) indica.

## Regras que não mudam

- **Pinos fixos** (ESP32-S3, do esquemático): pH = GPIO2 (analógico), temperatura = GPIO8 (analógico, "ESP T+") e referência Vcc/2 em GPIO3 ("ESP T−", desde 30/11/2026) com alimentação do sensor em GPIO19 (3,3 V), aquecedor = GPIO7 (AO3400), RS485/OD = GPIO9 (DIR), 10 (TX), 11 (RX), console UART0 = GPIO43/44, BOOT = GPIO0. Tabela completa em [docs/hardware.md](docs/hardware.md).
- **pH e temperatura nunca ficam ligados ao mesmo tempo** (a água aterra os dois e distorce o pH). O pH lê até 32 amostras e desliga; depois liga a temperatura, e assim alternando. O firmware precisa de uma máquina de estados exclusiva de medição.
- **OD (oxigênio dissolvido) não é para implementar agora.** Só manter o RS485 reservado.
- Não presumir hardware que não está no esquemático: corrente do aquecedor (TC), boia, medição de tensão da bateria, SHT40 e detecção de falta de rede estavam na especificação inicial, mas não aparecem na folha atual. Tratar como pendente, não como requisito.
- O contrato exige **painel web**. App nativo (Android/iOS), push, e-mail e Telegram/WhatsApp são acréscimos fora do contrato; PWA cobre o celular.
- Horários gravados em UTC; exibidos em America/Sao_Paulo. Interface em pt-BR, temperatura em °C.

## Pendências

Perguntas abertas de hardware, de contrato e de escopo estão em [docs/pendencias.md](docs/pendencias.md). Antes de assumir uma resposta, perguntar ao responsável.

## Mapa dos documentos

| Arquivo | Conteúdo |
|---|---|
| [docs/hardware.md](docs/hardware.md) | Pinos, sensores, regra de medição, o que mudou frente à especificação |
| [docs/escopo.md](docs/escopo.md) | Requisitos do experimento, contrato, divergências proposta × escopo |
| [docs/arquitetura.md](docs/arquitetura.md) | Camadas, ESP-NOW, protocolo, MQTT, back-end, app, alarmes (base da especificação inicial) |
| [docs/esboco.md](docs/esboco.md) | O que o esboço do zip tem, o que reaproveitar e o que conflita |
| [docs/pendencias.md](docs/pendencias.md) | Perguntas e decisões em aberto |
| [docs/contrato-mqtt.md](docs/contrato-mqtt.md) | Contrato MQTT v1: tópicos, telemetria, qualidade, calibração em volts, valores que não são medida |
| [backend/README.md](backend/README.md) | Back-end: como rodar e testar, variáveis `AQN_*`, marcadores `timescale` e `e2e`, API e perfis |
| [docs/deploy-backend.md](docs/deploy-backend.md) | Runbook do VPS: submódulo, `.env`, DNS, certbot, firewall, compose, nginx, publicação, verificação e restauração do backup |
| [backend/docs/openapi.json](backend/docs/openapi.json) | Contrato da API REST para o painel web (gerado por `backend/tools/gerar_openapi.py`) |
| [docs/superpowers/plans/2026-11-27-roadmap.md](docs/superpowers/plans/2026-11-27-roadmap.md) | Roadmap de todas as fases, com caixas para marcar o progresso |
| [docs/superpowers/plans/2026-11-27-firmware-estacao-nucleo.md](docs/superpowers/plans/2026-11-27-firmware-estacao-nucleo.md) | Plano detalhado da Fase 1 (firmware da estação), passo a passo com testes |
| [docs/superpowers/plans/2026-11-27-backend.md](docs/superpowers/plans/2026-11-27-backend.md) | Plano detalhado da Fase 5 (back-end e deploy no VPS), passo a passo com testes |
