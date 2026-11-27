# Contrato MQTT v1 (gateway → servidor)

O gateway publica por MQTT sobre TLS (porta 8883, usuário por gateway, QoS 1) no broker do servidor. Este documento é o contrato que o gateway (Fase 3) implementa e que o back-end (`backend/app/contrato.py`, `backend/app/ingest.py`) valida. Implementação de referência da validação: `parse_telemetria`.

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
| `tanque` | inteiro 1 a 42 | sim | número do tanque |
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

0 válida; 1 suspeita (temperatura fora de 0 a 45 °C, pH fora de 3 a 11, potência fora de 0 a 100, salto de temperatura maior que 2 °C em relação à leitura de até 5 min antes, ou `ts` com mais de 10 min no futuro ou mais de 8 dias no passado); 2 inválida (período anotado como manutenção ou calibração de pH aberta no servidor); 3 recebida com atraso (`atrasado` verdadeiro). Precedência: 2, depois 1, depois 3, depois 0. A leitura atrasada é gravada, mas não atualiza o último contato da estação, não gera alarme e não vai ao vivo. A detecção de "estação offline" usa o relógio do **servidor**, nunca o `ts` da estação.

## Eventos, status e comandos

Mantêm o formato do esboço (`backend/app/ingest.py`) e serão fechados junto com o protocolo da estação (Fase 2) e com o gateway (Fase 3): eventos com `tanque`, `tipo` (`hello` ou `evento`), `codigo`, `ativo`, `valor`, `mac`, `firmware`, `estacao`, `config_hash`; status com `online`; resultados com `cmd_id`, `codigo`, `erro`, `valor`. Os códigos de evento de hardware que não existe mais (nível baixo, rede elétrica, corrente) ficam reservados.
