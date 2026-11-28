# Contrato MQTT v1 (gateway → servidor)

O gateway publica por MQTT sobre TLS (porta 8883, usuário por gateway, QoS 1) no broker do servidor. Este documento é o contrato que o gateway (Fase 3) implementa e que o back-end (`backend/app/contrato.py`, `backend/app/ingest.py`) valida. Implementação de referência da validação: `parse_telemetria`.

## Conexão e permissões

O que o firmware do gateway precisa respeitar (verificado contra o broker de verdade nos testes do back-end):

- **Endereço e TLS.** `aquanow.smartsensordesign.com`, porta **8883**, TLS 1.2 ou 1.3 (1.1 e mais antigos são recusados).
  O gateway confia numa **CA privada**, não nas CAs públicas: o `ca.crt` gerado por `backend/deploy/scripts/gerar_certs_mqtt.sh`
  vai embutido no firmware, e o certificado do broker tem o domínio no SAN (a validade é de 10 anos). A CA do broker
  publicado em 28/11/2026 está em `docs/referencias/aquanow-mqtt-ca.crt` (só o certificado, que é público; vence em
  25/11/2036): copie esse arquivo para o firmware. A chave da CA e a senha do `gw01` **não** vão ao repositório: a senha
  entra na provisão de cada gateway (NVS), nunca no código. Conexão sem TLS na 8883 é recusada.
- **Usuário e senha.** O nome de usuário **é o id do gateway** (`gw01`) e tem senha própria. Anônimo, senha errada ou usuário
  inexistente são recusados no CONNACK.
- **Permissões** (`backend/deploy/mosquitto/acl`, `pattern` com o nome do usuário): o gateway publica só em
  `aquanow/nupelia/<usuário>/telemetria`, `/eventos`, `/status` e `/cmd/resultado`, e assina só `aquanow/nupelia/<usuário>/cmd`.
  Nada de curingas, do prefixo de outro gateway, nem do próprio `telemetria`.
- **Armadilha do MQTT 3.1.1: o broker não avisa.** Uma publicação proibida é **descartada em silêncio** (o PUBACK volta
  normal) e uma assinatura proibida volta como **sucesso no SUBACK** e simplesmente nunca entrega nada. Um id de gateway
  errado, ou um tópico com erro de grafia, parece silêncio. O sinal está no servidor: `docker logs aquanow-mosquitto`
  (`not authorised` quando a credencial falha).
- **Testamento (LWT).** Ao conectar, registre o testamento em `<prefixo>/status` com `{"online": false}`, QoS 1, **retido**; ao
  ficar online publique o estado verdadeiro no mesmo tópico, também retido. Quando a conexão cai sem DISCONNECT, o broker
  publica o testamento e o painel mostra o gateway offline na hora.
- **QoS 1 e duplicatas.** O broker pode entregar uma mensagem mais de uma vez e o gateway pode reenviar o buffer: a
  leitura é identificada por (`ts`, `tanque`, `seq`) e a repetida é descartada sem erro.
- **Se o servidor ficar fora do ar,** o broker guarda a telemetria para o ingest (`max_queued_messages 600000`, ~10 dias), e
  o ingest só confirma o que gravou; o buffer da estação segue sendo a rede de segurança do trecho estação → broker.
- **Um gateway por vez.** O ingest só trata o gateway configurado em `AQN_GATEWAY` (padrão `gw01`) e **ignora** o que vier
  de outro: um segundo gateway exige configuração no servidor.

## Tópicos

Prefixo `aquanow/nupelia/gw01/` (`gwNN` por gateway; o ACL só deixa o gateway tocar no próprio prefixo).

| Tópico | Sentido | Conteúdo | Retido |
|---|---|---|---|
| `telemetria` | gateway → servidor | uma leitura de 60 s por mensagem (JSON abaixo) | não |
| `eventos` | gateway → servidor | alarmes imediatos das estações e HELLO | não |
| `status` | gateway → servidor | estado do gateway e das estações; LWT `{"online": false}` | **sim** |
| `cmd` | servidor → gateway | comandos com id único | não |
| `cmd/resultado` | gateway → servidor | resultado de cada comando | não |

## Telemetria

```json
{"tanque": 12, "seq": 48213, "ts": "2026-11-11T10:31:00Z", "temp": 27.43, "ph": 7.812,
 "ph_v": 2.314, "setpoint": 27.40, "ref": 24.40, "potencia": 38.5, "rssi": -71,
 "flags": 18, "buffer": 0, "atrasado": false}
```

| Campo | Tipo | Obrigatório | Significado |
|---|---|---|---|
| `tanque` | inteiro 1 a 9999 | sim | número do tanque, o mesmo cadastrado no servidor: de um número não cadastrado (ou arquivado) a mensagem é ignorada e a estação aparece em `/saude` |
| `seq` | inteiro 0 a 4 294 967 295 | sim | sequência da estação; com `tanque` e `ts` é a chave da leitura (duplicata é descartada) |
| `ts` | epoch em segundos **ou** ISO-8601 **com fuso** | sim | instante da média de 60 s, em UTC. ISO sem fuso é recusada |
| `temp` | número, °C | não | temperatura da água |
| `ph` | número | não | pH já compensado pela temperatura |
| `ph_v` | número, V | não | tensão do PO do PH4502C, para auditoria (substitui o `ph_mv` do hardware antigo) |
| `setpoint` | número, °C | não | setpoint em uso (estações C) |
| `ref` | número, °C | não | temperatura de referência vista pela estação |
| `potencia` | número, % | não | ciclo de trabalho do aquecedor na janela de 10 s |
| `rssi` | inteiro, dBm | não | sinal do último beacon |
| `flags` | inteiro ≥ 0 | não (0) | bits abaixo |
| `buffer` | inteiro ≥ 0 | não (0) | registros da estação aguardando envio |
| `atrasado` | booleano | não (falso) | leitura reenviada do buffer depois de uma queda |

Campos do hardware antigo (`corrente_a`, `vin`, `umid_int`, `temp_int`, `ph_mv`) e qualquer campo desconhecido são **ignorados**. Mensagem que não é JSON, não é objeto ou viola um campo obrigatório é descartada sem erro.

### Flags

Numeração da especificação inicial: bit 1 aquecedor habilitado; bit 2 falha no sensor de temperatura; bit 3 falha no pH; bit 4 sobretemperatura; bit 6 sem temperatura de referência; bit 7 horário não sincronizado; bit 8 calibração vencida; bit 12 modo de contingência ativo. Os bits 0, 5, 9, 10 e 11 (rede elétrica, boia, umidade e corrente do aquecedor) não existem mais e ficam reservados.

### Qualidade atribuída pelo servidor

0 válida; 1 suspeita (temperatura fora de 0 a 45 °C, pH fora de 3 a 11, potência fora de 0 a 100, valor não finito, salto de temperatura maior que 2 °C em relação à leitura de até 5 min antes, `ts` com mais de 10 min no futuro ou mais de 8 dias no passado, ou o bit 7 das flags ligado, horário não sincronizado); 2 inválida (período anotado como manutenção ou calibração de pH aberta no servidor); 3 recebida com atraso (`atrasado` verdadeiro). Precedência: 2, depois 1, depois 3, depois 0. A leitura atrasada é gravada, mas não atualiza o último contato da estação, não gera alarme e não vai ao vivo. A detecção de "estação offline" usa o relógio do **servidor**, nunca o `ts` da estação, e os alarmes com duração (desvio de ΔT, pH fora da faixa) não contam o tempo pela hora de uma leitura sem hora confiável (as regras instantâneas, como a sobretemperatura, valem com o relógio do servidor). A qualidade 2 é reversível: a que a leitura tinha antes fica em `qualidade_original` e volta se a anotação for encurtada ou desligada, ou se a sessão de calibração for encerrada.

Quando o gateway volta depois de ficar offline, as estações têm 5 min, contados da volta, para reaparecer antes do alarme de "estação offline": o reenvio do buffer só traz leituras atrasadas, que não renovam o último contato.

## Eventos, status e comandos

Mantêm o formato do esboço (`backend/app/ingest.py`) e serão fechados junto com o protocolo da estação (Fase 2) e com o gateway (Fase 3): eventos com `tanque`, `tipo` (`hello` ou `evento`), `codigo`, `ativo`, `valor`, `mac`, `firmware`, `estacao`, `config_hash`; status com `online`; resultados com `cmd_id`, `codigo` (0 ok, 1 e 2 rejeitado, 3 e 4 erro), `erro`. Os códigos de evento de hardware que não existe mais (nível baixo, rede elétrica, corrente) ficam reservados.

### Calibração de pH (resultado dos comandos `cal_ponto` e `cal_aplicar`)

Em volts, contra os nominais do experimento (o módulo PH4502C tem ganho próprio, ajustado por trimpot).

- `cal_ponto`: o comando leva o tampão em `valor` (pH × 1000) e o lote em `justificativa` (`lote:L123`). O resultado com `codigo` 0 traz `volts` (V do PO) e `temp` (°C da água). Sem `volts` o ponto é recusado: o comando fica em `erro` e o ponto não conta para aplicar (mínimo de 2).
- `cal_aplicar`: o resultado com `codigo` 0 traz o ajuste da estação, `v7` (V em pH 7), `inclinacao_v_ph` (V por unidade de pH, negativa) e `t_cal_c` (°C da calibração). O **servidor** decide se vale, igual ao núcleo do firmware (`aqn_ph_cal_accept`): inclinação entre 92 % e 102 % da nominal, **com o mesmo sinal**, e `v7` a no máximo a tolerância do nominal. Os nominais ficam no experimento (`PATCH /experimento`: `ph_inclinacao_nominal_v_ph`, `ph_v7_nominal`, `ph_v7_tolerancia_v`) e **não têm padrão**: sem eles nenhuma calibração é aceita. Recusada, o comando termina em `rejeitado` e `resultado.motivo` diz por quê (o mesmo texto vai para `GET /tanques/{id}`, em `calibracoes[].motivo`); sem `v7` ou inclinação, termina em `erro`. `codigo` diferente de 0 é recusa da própria estação.
- Só calibração aceita atualiza a idade da última calibração (`calibracao_ph_dias` em `/saude`); a sessão de calibração fecha de qualquer jeito.

### Calibração do NTC (comando `temp_cal`)

`T_corrigida = ganho · T_medida + offset_c`, do banho de 3 pontos. `POST /calibracoes/temperatura` envia dois comandos por tanque: `param` 0 com `valor` = `offset_c` × 1000 e `param` 1 com `valor` = `ganho` × 1 000 000 (inteiros). Os coeficientes valem de 0,95 a 1,05 (ganho) e ±2 °C (offset); os dois campos são obrigatórios.

### Tempo real (`/ao-vivo`)

O painel recebe a telemetria ao vivo pelo WebSocket, já validada pelo contrato: leituras do buffer (`atrasado`) **não vão**, e
um valor não finito chega como ausente. O que chega é provisório (`provisoria`: sem `qualidade`); a qualidade definitiva
só existe depois da gravação e vem de `/leituras`.

### Calibração recusada pelo servidor

Se a estação aplica um ajuste (código 0) que o servidor recusa pelos nominais, o pH gravado desde então pode estar errado
até uma calibração aceita: o servidor abre o alarme `calibracao_recusada` (média) para o tanque, que fecha quando uma
calibração for aceita. Um protocolo de duas fases (a estação só grava depois da aprovação do servidor) fica para as Fases 2 e 3.

### Números que não são medida

- **Telemetria:** `NaN`, `Infinity` ou um número que estoura o ponto flutuante (`1e999`) em `temp`, `ph`, `ph_v`, `setpoint`, `ref` ou `potencia` vira campo ausente e a leitura fica com qualidade 1. O resto da mensagem é aproveitado.
- **Eventos, status e resultados:** JSON com `NaN`, `Infinity` ou número que estoura não é JSON válido e a mensagem inteira é descartada (log `JSON inválido`).
