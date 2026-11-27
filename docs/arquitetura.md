# Arquitetura (base da especificação inicial)

Resumo da especificação técnica inicial (@Sandro, 11/11/2026), o PDF completo está em [referencias/especificacao-inicial.pdf](referencias/especificacao-inicial.pdf). **Ainda é a base**, mas tudo que depende de hardware que mudou está marcado com ⚠ e precisa de revisão. Ver [hardware.md](hardware.md).

## Camadas

1. **Estações** (ESP32-S3 por tanque). Tipo M: só mede. Tipo C: mede e controla o aquecedor com PID. Leitura a cada 1–2 s, média enviada a cada 60 s, buffer em flash para ~7 dias (anel LittleFS, ~10 000 registros). ⚠ O ciclo de leitura muda: pH e temperatura são exclusivos no tempo.
2. **Gateway** local: ESP32-S3 + W5500 (Ethernet, de propósito: se entrasse no Wi-Fi do roteador, o canal do ESP-NOW seguiria o do roteador e uma troca de canal derrubaria as 42 estações). microSD (≥ 30 dias sem internet), RTC DS3231, nobreak ≥ 4 h, watchdog externo. Um gateway reserva idêntico.
3. **Servidor** (VPS 2 vCPU, 4 GB, 80 GB, região Brasil, Docker Compose): Mosquitto, ingestão, API, PostgreSQL 16 + TimescaleDB, Caddy.
4. **App/painel**: React + TypeScript + Vite, ECharts, TanStack Query, PWA.

O controle térmico e a referência ΔT funcionam sem internet, porque dependem só das estações e do gateway.

## ESP-NOW

- Estrela em torno do gateway, canal Wi-Fi fixo (1, 6 ou 11, após varredura de espectro). Estações em modo STA sem associação; modo Long Range opcional (nos dois lados).
- Telemetria a cada 60 s (configurável de 10 a 300 s) com atraso aleatório de 0–3 s. Quadro < 250 bytes.
- ACK de aplicação com o número de sequência; até 3 tentativas com espera crescente; depois vai para o buffer da estação e é reenviado em lotes.
- Gateway recebe de qualquer estação; para responder, adiciona o par, envia e remove (limite do ESP-NOW: 20 pares, 17 cifrados).
- Segurança: AES-128-CCM na camada de aplicação (chave por estação derivada de chave mestra + MAC) e contador anti-replay.
- Beacon broadcast do gateway a cada 60 s com UTC (via NTP) e a temperatura de referência dos naturais e de cada tanque. Cada estação C calcula `setpoint = referência + seu ΔT`.
- Meta de sinal: RSSI ≥ −80 dBm em todas; abaixo disso, um nó repetidor.

### Quadro

Cabeçalho de 12 bytes, little-endian: `magic` 0xA7 (1), `versao` (1), `tipo` (1), `station_id` (1; 0 = gateway, 1–42 = tanque), `seq` (4), `timestamp` UTC em segundos (4). Depois vêm a carga útil e uma etiqueta de autenticação de 8 bytes (AES-CCM).

| Tipo | Código | Sentido |
|---|---|---|
| TELEMETRIA | 0x01 | Estação → gateway |
| ACK | 0x02 | Gateway → estação |
| BEACON | 0x03 | Gateway → todos |
| COMANDO | 0x04 | Gateway → estação |
| RESULTADO | 0x05 | Estação → gateway |
| EVENTO | 0x06 | Estação → gateway |
| HELLO | 0x07 | Estação → gateway |

Telemetria (29 bytes): `temp_agua` (0,01 °C), `ph` (0,001), `ph_mv` (0,1 mV, bruto), ⚠ `temp_interna`, ⚠ `umid_interna`, ⚠ `vin`, `setpoint`, `potencia` (0,1 % do ciclo), ⚠ `corrente_aquec`, `flags` (32 bits), `rssi_beacon`, `buffer_pendente`, `amostras`, `reservado` (4 bytes, futuro OD). ⚠ Os campos de umidade, tensão e corrente e as flags associadas (umidade alta, aquecedor sem corrente, corrente sem comando, rede elétrica) dependem de hardware que não aparece no esquemático atual.

## Controle de temperatura (variante C)

- Modos: desligado; setpoint fixo; ΔT sobre a média dos naturais (padrão); ΔT sobre um tanque par; perfil horário (opcional).
- PID com antecipação (taxa de variação da referência e perda estimada proporcional ao ΔT), anti-windup, saída 0–100 % convertida em tempo ligado dentro de uma janela de 10 s, tempo mínimo ligado de 1 s, limite de potência configurável. ⚠ A especificação assumia SSR zero-cross; agora o acionamento é GPIO7 → AO3400, então revisar a janela e o tempo mínimo conforme o aquecedor e a carga reais.
- Sintonia por ensaio em degrau num tanque real; constantes na NVS, alteráveis pelo app (Administrador).
- Contingência: sem referência por mais de 10 min, mantém o último setpoint; por mais de 6 h, vai ao setpoint fixo de segurança.
- Boot seguro: aquecedor desligado até a primeira leitura válida de temperatura.
- Intertravamentos que desligam o aquecedor independentemente do PID: temperatura da água > Tmax (padrão 35 °C); sensor de temperatura em falha ou fora de 0–50 °C. ⚠ Os de boia, corrente e rede elétrica dependem de hardware ausente na folha atual.

## pH

Nernst com compensação de temperatura: `pH = 7 − (E − E0) / (S · (T + 273,15) / 298,15)`, com E em mV, E0 offset de calibração, S inclinação a 25 °C (ideal 59,16 mV/pH) e T a temperatura da água. Calibração em 2 pontos (7 e 4, ou 7 e 10) ou 3 pontos, feita no campo pelo app. Aceite: inclinação entre 92 % e 102 % da teórica e offset dentro de ±30 mV. Alerta de calibração vencida após 30 dias. ⚠ Coeficientes e faixa de tensão precisam ser reconferidos para o PH4502C.

## Configuração, OTA e versões

- NVS guarda: ID do tanque, tipo (M/C), par, modo de controle, ΔT, setpoint fixo, Tmax, constantes PID, calibração, intervalo de envio, canal, MAC do gateway e chave.
- OTA por ESP-NOW, imagem verificada por SHA-256, duas partições com reversão automática se a nova versão não confirmar em 5 min. Implantação em lotes (1, 5, todas), nunca as 21 estações C ao mesmo tempo.
- Versão em semver, informada no HELLO.
- Stack da especificação: ESP-IDF 5.x em C (a confirmar com o responsável).

## MQTT (gateway ↔ servidor, TLS, QoS 1)

`aquanow/nupelia/gw01/telemetria`, `/eventos`, `/status` (retido, com LWT "offline"), `/cmd` e `/cmd/resultado`. O que o broker não confirmar fica no microSD e é reenviado em ordem.

## Back-end

Mosquitto (TLS, usuário por gateway, ACL por tópico), ingestão em Python (paho-mqtt; deduplica por tanque + seq), API FastAPI (REST + WebSocket, JWT), PostgreSQL 16 + TimescaleDB (hypertable com compressão e agregados contínuos de 15 min, 1 h e 1 dia), Caddy com HTTPS automático, backup `pg_dump` diário com retenção de 30 dias. Volume: ~22 milhões de linhas por ano. Dados brutos de 60 s mantidos durante todo o experimento. Contrato da API em OpenAPI.

Entidades: experimento, tanque, estacao, leitura, evento_alarme, comando, calibracao, anotacao, usuario, auditoria. Marca de qualidade por leitura: 0 válida, 1 suspeita, 2 inválida (manutenção ou calibração anotada), 3 recebida com atraso. A exportação sempre leva essa coluna.

Rotas principais: `/auth/login`, `/auth/refresh`, `/tanques`, `/tanques/{id}`, `/leituras`, `/ao-vivo` (WebSocket), `/experimento/resumo`, `/alarmes`, `/comandos`, `/calibracoes`, `/anotacoes`, `/exportar`, `/saude`, `/usuarios`.

Perfis: Administrador (SSD; tudo, incluindo PID, OTA, usuários), Pesquisador (coordenação do Nupélia; experimento, setpoint/ΔT, exportar, auditoria), Técnico (campo; calibrar, anotar, reconhecer alarmes, saúde), Visualizador (somente leitura).

### Alarmes (valores iniciais, editáveis por experimento)

| Alarme | Condição | Severidade |
|---|---|---|
| Gateway offline | Sem status por > 3 min | Crítica |
| Sobretemperatura | T > Tmax | Crítica |
| Falha do aquecedor ⚠ | Comandado sem corrente, ou corrente sem comando | Crítica |
| Estação offline | Sem dado por > 5 min | Alta |
| Falta de rede elétrica ⚠ | Flag de rede | Alta |
| Bateria baixa ⚠ | Vin < 11,0 V | Alta |
| Falha de sensor | Flags de temperatura ou pH | Alta |
| Temperatura fora do alvo | Desvio do ΔT real sobre o alvo > 0,2 °C por > 15 min | Média |
| pH fora da faixa | Fora da faixa do experimento por > 15 min | Média |
| Umidade interna ⚠ | > 85 % | Média |
| Calibração vencida | > 30 dias | Baixa |

Todo alarme abre e fecha sozinho com histerese e pode ser reconhecido com comentário.

## App e painel

Telas: painel geral (grade com o layout físico dos 42 tanques, ΔT médio aquecidos × controles, alarmes, estações online), detalhe do tanque, experimento (% do tempo dentro de ±0,2 °C, comparação entre cenários), controle (confirmação dupla e justificativa na auditoria), calibração assistida de pH, alarmes, saúde do sistema, exportação (CSV/XLSX com marcas de qualidade), diário de campo, usuários.

Requisitos não funcionais: painel carrega em < 2 s em 4G; gráficos longos usam agregados do servidor; sem conexão, mostra as últimas leituras em cache com aviso de horário; estado nunca só por cor (cor + ícone + texto, legível ao sol); toda alteração de controle ou calibração vai para a auditoria.

A especificação previa Capacitor para Android/iOS com push. **Isso está fora do contrato** (ver [escopo.md](escopo.md)); começar pelo painel web/PWA.

## Segurança

HTTPS em tudo, senhas com Argon2, limite de tentativas de login, perfis por rota, MQTT com TLS e usuário por gateway, ESP-NOW cifrado com anti-replay, backups fora do servidor. Dados pessoais restritos a nome e e-mail (LGPD).
