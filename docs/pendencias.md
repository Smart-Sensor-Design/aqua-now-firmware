# Pendências e decisões em aberto

Atualizado em 2026-11-27. Marcar como resolvido e registrar a resposta quando fechar.

## Hardware (bloqueiam o firmware da estação)

- [x] Como o módulo PH4502C é desligado entre as medições? Resolvido pela nota do responsável: o PH4502C fica sempre alimentado e só o NTC é chaveado pelo GPIO19 (ver docs/hardware.md).
- [ ] Tempos de assentamento do pH depois de desligar o NTC, e do NTC depois de ligar o GPIO19: medir em bancada.
- [ ] Como o PH4502C é alimentado (5 V?) e como o PO chega ao GPIO2 (a saída pode passar de 3,3 V em pH baixo)? Está nas outras folhas do esquemático.
- [ ] GPIO19 é o pino USB D− do S3. Como saída, a USB nativa some e a gravação/console ficam só pela UART0. Pelo código do ESP-IDF 5.4 isso é o esperado (`hal/esp32s3/include/hal/gpio_ll.h:339-341` limpa `USB_SERIAL_JTAG_USB_PAD_ENABLE` ao selecionar GPIO19/20 como GPIO); falta confirmar na placa que a gravação por UART0 funciona.
- [ ] O que está nas outras 7 folhas do esquemático? Alimentação, nobreak, aquecedor, conectores.
- [ ] A tensão da bateria, a corrente do aquecedor, a boia, a falta de rede e a umidade interna ainda existem? Sem hardware, os intertravamentos correspondentes saem do projeto.
- [ ] WROOM-1 (antena PCB) ou WROOM-1U (antena externa)?
- [ ] Precisão do NTC: como garantir ≤0,05 °C entre sondas e ±0,2 °C no controle? Planejar calibração por sensor e ensaio.
- [ ] Topologia do NTC (no lado do GND ou do 3,3 V; ponte Wheatstone). A fórmula do Fish Finder (`temperature_monitor.c`, branch `totalmente-funcional`) equivale a NTC no lado do GND, mas o comentário do próprio código diz o contrário.
- [ ] Existe resistor de pull-down no gate do AO3400? O GPIO7 flutua durante reset e boot.
- [ ] Setpoint fixo de segurança para mais de 6 h sem referência: o padrão provisório do firmware é 20 °C, definir com o Nupélia.

## Contrato e prazo (decisão comercial, não técnica)

- [ ] Prazo: 60 dias após o pagamento (proposta) ou "a combinar" a partir do pedido de compra (escopo do cliente)? A multa por atraso é de 0,5 % por dia.
- [ ] Pagamento: 100 % no pedido (proposta) ou após nota fiscal validada (escopo do cliente)?
- [ ] Local de entrega: Bloco T10 (proposta) ou Bloco H90, sala 16 (escopo do cliente)?

## Escopo do produto (da especificação inicial, "Pontos em aberto")

- [ ] Cenários: só +3 °C, ou +3 °C e +5 °C ao mesmo tempo? Quantos tanques por grupo (21/10/11 ou 14/14/14, que exige 7 estações C a mais)? Faixa de pH esperada.
- [ ] Referência pela média dos naturais ou por tanque par?
- [ ] Aquecedor: volume e dimensões das caixas, tipo, potência por tanque, tensão (127 ou 220 V) e se o fornecimento é nosso.
- [ ] Capacidade elétrica disponível para os 21 aquecedores e pontos de tomada em cada tanque.
- [ ] Layout físico: posição dos 42 tanques, distâncias, local do gateway e do roteador 5G, sombreamento.
- [ ] Boia de nível, termostato de segurança e bomba de recirculação ou aeração em todos os tanques: incluir?
- [ ] Hospedagem após a entrega: quem paga servidor e domínio, e por quanto tempo a SSD mantém a plataforma.
- [ ] Canal de alarmes: só no app, ou também push/e-mail/Telegram/WhatsApp (fora do contrato atual).
- [ ] Distribuição: só PWA, ou também lojas (conta Apple tem custo anual; fora do contrato atual).
- [ ] Eletrodos de pH são consumíveis (troca a cada 6–12 meses): estoque de reserva e quem compra.
- [ ] Intervalo de envio (60 s proposto) e retenção dos dados brutos.
- [ ] Custo da BOM por estação contra a meta (≈ R$ 2.101 por tanque com software, instalação e treinamento).
- [ ] Prazo de importação das PCIs frente aos 60 dias: fabricante nacional ou frete expresso.

## Técnicas

- [ ] Confirmar ESP-IDF 5.x em C como stack (a especificação e o esboço usam; o responsável não confirmou).
- [ ] Onde e como o esboço do zip entra no repositório (base a adaptar ou só referência).
- [ ] Firmware (`aqn_ph_cal_accept`, `firmware/components/aquanow_core/src/ph.c`): compara |inclinação| e aceitaria uma calibração de pH com o sinal trocado (eletrodo ligado ao contrário). O back-end exige o mesmo sinal da nominal; alinhar o firmware na bancada e acrescentar o teste em `test_ph.c`.
- [ ] Nominais do PH4502C (inclinação em V/pH, tensão em pH 7 e tolerância): medir na bancada e gravar com `PATCH /experimento`. Sem eles o back-end não aceita nenhuma calibração de pH.
- [ ] Formato dos resultados de calibração (`volts`, `v7`, `inclinacao_v_ph`, `t_cal_c`): conferir com o protocolo da estação (Fase 2) e com o gateway (Fase 3); está em `docs/contrato-mqtt.md`.
- [ ] Versões do `backend/requirements.txt` estão em `>=`: cada build da imagem instala as mais novas. Em 28/11/2026 a imagem publicada trouxe as mesmas versões dos testes, menos o `uvicorn` (0.55.0 no servidor, 0.54.0 nos testes). Fixar (por exemplo com `uv pip compile`) antes do próximo build, para que o que foi testado seja o que sobe; o `docs/openapi.json` também depende das versões do FastAPI e do Pydantic.
- [x] Mosquitto: `acl`, `passwd` e `server.key` ficam em modo 600 no servidor (28/11/2026) e o broker roda como o dono dos arquivos (`user: "1001:1001"`: com a imagem no usuário padrão ele larga os privilégios para o uid 1883 e não abre arquivo 600 do 1001). Criar usuário novo segue pedindo `docker restart aquanow-mosquitto`, que é o caminho testado; sem a queda de privilégios um SIGHUP talvez já releia os arquivos, mas isso não foi testado.
- [ ] Calibração de pH em duas fases (Fases 2 e 3): hoje a estação aplica o ajuste e o servidor, ao recusá-lo pelos nominais, só abre o alarme `calibracao_recusada`; o ideal é a estação calcular, o servidor aprovar e só então a estação gravar.
- [ ] Rede do compose: `aquanow-api`, o banco e o broker estão na `app_network` compartilhada, e qualquer contêiner do VPS alcança `aquanow-api:8000` (e forja o `X-Forwarded-For` que o uvicorn aceita de `*`, escapando do limite de login por IP). Uma rede própria `aquanow_net` para api/ingest/db/broker/backup, com só a api também na `app_network`, reduz isso; o IP do nginx não é fixo para restringir o `--forwarded-allow-ips`.
- [ ] Privilégios do compose: o `.env` inteiro (JWT, SMTP, MQTT) vai para `aquanow-db` e `aquanow-backup`, e a aplicação conecta como superusuário do PostgreSQL. Dar a cada serviço só as variáveis dele e criar um usuário de aplicação sem superpoderes.
- [ ] `Leitura.seq` é `Integer` (32 bits com sinal no PostgreSQL) e o contrato aceita até 2³²−1: acima de 2³¹−1 o insert falharia (o ingest descartaria a mensagem). Usar `BigInteger` ou limitar o contrato a 2³¹−1 (um contador de 1 por minuto leva milênios para chegar lá).
- [ ] Datas sem fuso: `/leituras`, `/exportar` e `/experimento` aceitam data sem fuso como UTC, enquanto `/anotacoes` recusa; `ExperimentoIn` aceita `ph_min` maior que `ph_max`. O painel (Fase 6) deve mandar sempre ISO com fuso.
- [ ] O e-mail de alarme é enviado de forma síncrona, antes do commit, com timeout de 15 s por alarme: um SMTP travado segura a ingestão. Mover para um envio fora da transação se a conta SMTP for ligada.
- [ ] Comandos ficam `enviado` para sempre se a estação nunca responde: falta expirar no servidor (depende do protocolo de comandos da Fase 3).
- [ ] Força bruta no listener público 8883 (o broker só registra `not authorised`): avaliar fail2ban ou um limite de conexões por IP no VPS. A 8883 está aberta para a internet desde 28/11/2026.
- [ ] Cópia offline da chave da CA do broker: hoje só existe `~/AquaNow-segredos/ca.key.enc` no Mac (criptografada, com a senha no Keychain; FileVault desligado, sem Time Machine). Copiar o `ca.key.enc` para uma mídia removível e guardar a senha num cofre; o certificado do broker e a CA vencem em 25/11/2036. Sem a chave, trocar a CA exige regravar o firmware dos gateways.
- [ ] Backup externo: os dumps no `vps2` são completos e ficam 60 dias; conferir o tamanho de `~/aquanow-backups` conforme os dados crescem. O destino é outro servidor da mesma conta, não um serviço de nuvem independente.
- [ ] Ligar o SMTP (`AQN_SMTP_*`, hoje vazio) se os alarmes por e-mail forem desejados. (A senha inicial do administrador já foi trocada em 28/11/2026.)
- [ ] Mais de um gateway ou site: o ingest só trata o `AQN_GATEWAY` e a ACL só vale para `aquanow/nupelia/...`.

