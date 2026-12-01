# Central e rádio dos tanques (Fases 2 e 3): design

Data: 30/11/2026. Decisões do responsável nesta conversa marcadas **(decidido)**; escolhas minhas marcadas **(proposta)**, para ele conferir.

## Por que

A especificação prevê uma central no campo, ligada à internet, que recebe os dados dos 42 tanques por rádio (ESP-NOW) e os
manda ao servidor (que já está no ar: `aquanow.smartsensordesign.com`, broker MQTT TLS na 8883, contrato em
[docs/contrato-mqtt.md](../../contrato-mqtt.md)). A central também calcula a temperatura de referência dos naturais, que os
21 aquecidos seguem: sem ela o experimento de ΔT não funciona. Hoje nada disso existe: as estações não têm rádio e não há
central.

## O que muda em relação à especificação

| Especificação | Agora | Por quê |
|---|---|---|
| Central = ESP32-S3 + W5500 (cabo), microSD, RTC DS3231 | **A mesma placa das estações, sem os componentes de leitura (decidido)** | hardware único |
| Internet por cabo no roteador | **Wi-Fi do próprio ESP32 no roteador 5G (decidido)** | não haverá cabo |
| Canal do rádio fixo (1, 6 ou 11) | **Canal = o do roteador, que pode mudar; a central segue e avisa os tanques (decidido)** | sem acesso ao roteador |
| Buffer de ≥ 30 dias no microSD | **~5 dias na flash da central + 7 dias em cada estação ≈ 12 dias (proposta)** | não há microSD |
| Hora por NTP + RTC | **Só NTP; sem internet, relógio interno (proposta)** | não há RTC |
| Firmwares separados de estação e gateway | **Um firmware só; o papel (estação ou central) vem da configuração (decidido)** | escolha do responsável |

## Objetivos

1. Cada estação mede (o que já existe na Fase 1), faz a média de 60 s e envia à central por ESP-NOW cifrado, com
   confirmação e reenvio; sem confirmação, guarda e reenvia depois.
2. A central recebe as 42 estações, confirma, guarda e publica no broker conforme o contrato MQTT, em ordem e sem perder.
3. A central manda a cada 60 s um aviso (beacon) com a hora UTC e a referência térmica; os aquecidos calculam o setpoint.
4. Comandos do painel chegam à estação certa e o resultado volta.
5. O roteador pode trocar de canal sem ninguém ir ao campo: tudo volta em menos de 30 s (com o aviso de canal) ou em até
   ~3 min (se um tanque perder o aviso).
6. Sem internet: o controle térmico continua (só depende das estações e da central) e nenhum dado se perde em até ~12 dias.

## Não objetivos

- Atualização remota de firmware (Fase 4), OD, nó repetidor, mais de uma central ao mesmo tempo no ar, buffer de 30 dias.
- Configurar o roteador: não temos acesso a ele.
- Solução de duas placas na central (uma no Wi-Fi, outra no rádio, ligadas pelo RS485): fica documentada como reserva se o
  roteador trocar de canal com frequência demais; não entra agora.

## Anti-objetivos (falha mesmo que "funcione")

- Uma troca de canal do roteador deixar tanques fora até alguém ir ao campo.
- Dado duplicado ou fora de ordem no servidor, ou perdido numa queda de internet de até ~12 dias.
- A placa no papel de central acionar o GPIO7 (aquecedor) ou o GPIO19 (NTC), ou uma estação virar central por engano.
- Um terceiro conseguir mandar os tanques para outro canal, mudar o setpoint ou injetar leituras (o aviso de canal e os
  comandos são cifrados e autenticados como o resto).

## Restrições

- Placa: ESP32-S3-WROOM-1, flash de 16 MB (a imagem hoje declara 2 MB: corrigir aqui, ver [docs/pendencias.md](../../pendencias.md)),
  console na UART0 (GPIO43/44), BOOT no GPIO0, RS485 reservado (GPIO9/10/11). Sem microSD, sem RTC, sem Ethernet.
- Rádio único: Wi-Fi (estação do roteador) e ESP-NOW no **mesmo canal**, o do roteador. Enquanto conectado ao roteador, o
  ESP32 não troca de canal por conta própria.
- Pinos e regras de [docs/hardware.md](../../hardware.md); regra de medição exclusiva pH × temperatura continua só nas estações.
- Contrato MQTT v1 já publicado e testado no servidor (tópicos `aquanow/nupelia/gw01/...`, usuário `gw01`, CA privada, QoS 1,
  dedupe por tanque + seq, LWT no `status`).
- ESP-IDF 5.4, C; testes de host em `firmware/tests/host` (o padrão do projeto: lógica pura testada no computador, cola fina
  no ESP-IDF).

## Abordagens consideradas

- **A. Dois firmwares (estação e central) com o protocolo num componente comum.** Imagens menores e central sem código de
  aquecedor; placa reserva = gravar o firmware da central.
- **B. Um firmware só, papel na configuração (escolhida pelo responsável).** Qualquer placa vira central ou reserva sem outra
  imagem; uma imagem para manter e atualizar. Custo: imagem maior (Wi-Fi, TLS e MQTT também nas estações) e o risco de
  papel errado, tratado abaixo.
- **C. Do zero, sem o esboço.** Descartada: o esboço do zip (`~/Downloads/aquanow_implementacao.zip`) já tem protocolo,
  cifra, log em anel e o gateway (`gw_espnow`, `gw_mqtt`, `gw_store`, `gw_net`) a adaptar.

## Design

### 1. Papel da placa (decidido: um firmware; detalhes propostos)

- O papel fica na NVS: `estacao` ou `central`. **Sem papel gravado = estação sem rádio ativo e aquecedor desligado** (o boot
  seguro da Fase 1 já garante o GPIO7 baixo).
- O papel só muda pela gravação de configuração no cabo (ferramenta de provisão, como o `gerar_nvs.py` do esboço). **Nunca
  pelo rádio nem pelo painel.**
- No papel de central: GPIO7 e GPIO19 ficam baixos o tempo todo, a máquina de medição e o controle não iniciam, o canal de
  ADC não é configurado.
- **Como se grava (proposta):** a imagem de firmware é a mesma para todas as placas. O que difere é a NVS, gerada por uma
  ferramenta de provisão (adaptada do `gerar_nvs.py` do esboço) a partir de uma tabela com uma linha por placa (MAC, papel,
  número do tanque, tipo) e gravada pelo cabo (UART0) junto com o firmware.
  - **Central:** papel `central`, Wi-Fi (rede e senha), CA do broker, usuário e senha MQTT e a **chave mestra**.
  - **Estação:** papel `estacao`, número do tanque, tipo, MACs das centrais aceitas e **a chave própria** (derivada da mestra
    + MAC). **A estação nunca recebe a chave mestra**: uma estação violada não consegue se passar por outra nem pela central.
  - O número do tanque na configuração passa de 1 byte (1..42) para 2 bytes (1..9999), como no quadro de rádio.
  - Placa sem papel: rádio e aquecedor desligados, e o log do boot diz "sem papel gravado".
- Cada estação tem gravados os MACs das centrais aceitas (a principal e a reserva) e ignora beacon, ACK, comando e aviso de
  canal de qualquer outro MAC. Duas placas no papel de central ao mesmo tempo: as estações só ouvem as que conhecem.

### 2. Protocolo de rádio (da especificação, revisto)

- Quadro: cabeçalho de 12 bytes (`magic` 0xA7, `versao`, `tipo`, `station_id` 0 = central / 1–9999 = tanque, `seq` 32 bits,
  `ts` UTC em s), carga, etiqueta AES-128-CCM de 8 bytes; total < 250 bytes. `station_id` passa de 1 byte para 2 bytes,
  porque o servidor aceita tanques de 1 a 9999 (contrato MQTT); o cabeçalho vira 13 bytes **(proposta)**.
- Tipos: TELEMETRIA 0x01, ACK 0x02, BEACON 0x03, COMANDO 0x04, RESULTADO 0x05, EVENTO 0x06, HELLO 0x07 e **CANAL 0x08 (novo)**.
- Telemetria sem os campos de hardware que não existe (umidade, tensão, corrente): `temp`, `ph`, `ph_v`, `setpoint`,
  `potencia`, `flags`, `rssi_beacon`, `buffer_pendente`, `amostras`, `reservado` (4 bytes, futuro OD). Os nomes e unidades
  seguem o contrato MQTT, para a central só traduzir.
- Cifra: chave por estação = derivada da chave mestra + MAC da estação; contador anti-replay por estação na central e da
  central em cada estação, persistido na NVS em blocos para não gastar a flash.
- Envio: a cada 60 s com atraso aleatório de 0 a 3 s; ACK de aplicação com o `seq`; até 3 tentativas com espera crescente;
  sem ACK, o registro vai para o anel da estação (LittleFS, ~10 000 registros, 7 dias) e volta em lotes quando houver ACK.

### 3. A central

- **Rede:** Wi-Fi em modo estação, sem economia de energia (`WIFI_PS_NONE`), senão perde quadros ESP-NOW. MQTT/TLS conforme
  o contrato, com a CA, o usuário e a senha gravados na NVS.
- **Recepção:** decifra, confere anti-replay e MAC, **grava no anel da flash e só então confirma** à estação. Tabela de
  estações (último contato, RSSI, firmware, buffer).
- **Publicação:** lê o anel em ordem e publica com QoS 1; apaga só depois do PUBACK. Ao voltar a internet, reenvia o
  atrasado com `atrasado: true` (contrato).
- **Anel da central:** partição LittleFS de ~11 MB (16 MB menos dois espaços de imagem de 2 MB para a Fase 4, NVS e reserva),
  ~40 bytes por registro, 42 × 1440 registros por dia ≈ 2,4 MB/dia: **~5 dias**. **Cheio: a central para de confirmar** e
  cada estação segura os seus 7 dias, total ≈ 12 dias **(proposta)**.
- **Beacon a cada 60 s:** UTC (com marca "hora válida"), referência dos naturais e o canal atual.
- **Referência térmica:** média filtrada dos naturais, sem sensores em falha nem valores a mais de 2σ, constante de ~5 min
  (filtro do esboço, `control.c`). Natural em falha sai da média, não contamina os aquecidos.
- **Hora:** SNTP. Sem internet, segue o relógio interno. Reiniciada sem internet, o beacon diz "hora não válida" e as
  estações marcam as leituras (bit 7 das flags, que o servidor já trata).
- **Comandos:** recebe em `cmd`, entrega por COMANDO à estação, devolve o RESULTADO em `cmd/resultado`. Estação sem resposta
  em 2 min: resultado de erro "sem resposta".
- **Status:** `status` retido com LWT `{"online": false}` e a tabela de estações; watchdog de tarefa.

### 4. Mudança de canal (decidido)

1. A central perde o roteador (desconexão). Procura a rede (varredura Wi-Fi) e descobre o canal novo.
2. Se o canal mudou: antes de reconectar, fica no canal antigo e manda o **aviso CANAL** (cifrado, com o canal novo), em
   rajada por ~5 s.
3. As estações que ouvem mudam para o canal novo; a central se conecta ao roteador nele. Meta: < 30 s.
4. Roteador sumiu (desligado, fora do ar): a central fica no canal atual atendendo as estações (o rádio dos tanques não para)
   e tenta achar o roteador a cada 60 s; cada varredura dura ~2 s e as estações cobrem o intervalo com as tentativas.
5. **Reserva nas estações:** sem beacon nem ACK por 3 min, a estação procura a central nos canais 1 a 13: manda um HELLO
   cifrado em cada canal e espera ~150 ms pela resposta; repete a volta até achar. Meta: < 3 min no total.
6. Se o roteador mudar de canal **sem desconectar** a central (anúncio de troca de canal do 802.11), ela é levada junto sem
   poder avisar: a reserva do item 5 cobre esse caso **(a confirmar na bancada)**.

### 5. Configuração no campo (proposta)

- A central guarda a rede Wi-Fi e a senha na NVS. Se o dono trocar a senha: segurando o BOOT por 5 s, a central abre uma
  rede própria com uma página para digitar a nova rede e senha pelo celular. Os dados continuam no anel nesse meio tempo.

### 6. Testes

- Host: quadro e cifra (incluindo adulteração, replay, tamanho), anel com reenvio em ordem, máquina de estados da mudança de
  canal (estação e central), referência térmica (natural em falha, valores fora de 2σ), validação da configuração recebida.
- Bancada: uma placa central + duas estações + o servidor real; queda de internet de algumas horas; troca de canal forçada
  num roteador/celular de teste nosso; ida e volta de comando.
- Campo (aceite): 7 dias com completude ≥ 99 %, RSSI ≥ −80 dBm em todas, ΔT dentro de ±0,2 °C em ≥ 95 % do tempo.

## Itens da Fase 2 que entram junto (do roadmap)

- Validação semântica da configuração recebida pelo rádio (Tmax 0–50 °C, setpoint ≤ Tmax, ΔT 0–60 décimos, floats finitos;
  fora disso, padrões seguros).
- Flag de falha do sensor de temperatura só depois da primeira medição (hoje sobe por ~0,5 s a cada boot).
- Modos ΔT (sobre a média dos naturais e sobre o tanque par) e contingência (sem referência > 10 min: último setpoint;
  > 6 h: setpoint de segurança).
- Tirar o modo de bancada (NTC contínuo, setpoint 34 °C) de qualquer build de campo.

## Fica para quem construir

- Nomes de componentes e arquivos, divisão em tarefas, formato exato dos registros no anel, valores finos de tempo
  (rajada do aviso, espera por canal, número de voltas), desde que respeitem as metas acima.
- Como adaptar cada arquivo do esboço (W5500 → Wi-Fi, microSD → LittleFS, campos de hardware removidos).
- Tabela de partições exata, respeitando: dois espaços de imagem para a Fase 4 e o maior anel possível na central.
