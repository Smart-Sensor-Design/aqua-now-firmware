# Escopo, experimento e contrato

## Quem é quem

- **Contratante:** Fundação Parque Tecnológico Itaipu – Brasil (Itaipu Parquetec), Foz do Iguaçu.
- **Local de uso:** Nupélia/UEM, Maringá (PR). Coordenador do experimento: Roger Paulo Mormul.
- **Fornecedor:** Smart Sensor Design (SSD).
- Proposta de 28/09/2026: **R$ 88.234,88**, entrega em 60 dias após o pagamento (≈ R$ 2.101 por tanque). Escopo de Contratação do Itaipu Parquetec de 26/10/2026 (versão retificada), Lote 01, item único. A nota fiscal deve citar o nº do pedido de compra e o convênio 4500073228.

## Experimento

Os tanques aquecidos seguem a temperatura dos tanques naturais com acréscimo fixo (ΔT) e desvio máximo de ±0,2 °C (requisito do Nupélia, 11/11/2026).

- ΔT: usual +3 °C; desejável rodar +3 °C e +5 °C ao mesmo tempo; também citado +1,5 °C. Configurável por tanque, de 0 a 6 °C em passos de 0,1 °C.
- Referência: média filtrada dos tanques naturais (descartando sensores em falha e valores fora de 2 desvios-padrão, constante de ~5 min). Opção: "tanque par".
- Pior caso de potência: +5 °C sobre os naturais, à noite e com vento. Meta: no máximo 70 % da potência do aquecedor.
- Limite físico: o aquecedor só aquece. Se os naturais esfriarem mais rápido do que o tanque aquecido perde calor, o desvio pode passar de 0,2 °C. Esses períodos ficam registrados e o app mostra o % do tempo dentro da faixa.
- Mistura da água (bomba ou aeração em todos os 42 tanques, sensor a meia profundidade) é necessária para ±0,2 °C. Confirmar inclusão com o cliente.
- Com +3 °C e +5 °C simultâneos há três grupos. Com 21 aquecidos, por exemplo 10 a +3 °C e 11 a +5 °C, sem mudar o hardware. Grupos iguais (14+14+14) exigem 7 estações C a mais, o que altera o valor da proposta.

## O que o contrato inclui

**Software:** firmware das 42 estações (leitura dos sensores e ESP-NOW), algoritmo PID para 21 tanques, back-end (recepção, armazenamento, histórico), **painel web** em tempo real, configuração e publicação em servidor.

**Montagem:** projeto elétrico e das PCIs, fornecimento, solda, montagem e teste; 21 estações só de monitoramento (M) e 21 de monitoramento e controle (C), com sensores de temperatura e pH, controladora ESP32, nobreak e invólucro hermético; central de dados 5G; **materiais** da infraestrutura elétrica; calibração, instalação, documentação e treinamento.

**Fora do contrato:** oxigênio dissolvido (OD), **execução** física da infraestrutura elétrica (a proposta cobre projeto e suporte) e o plano de internet 5G (cliente). Hospedagem depois da entrega: não definida.

**Importante:** o contrato fala em "painel web". App Android/iOS nativo, push, e-mail, Telegram e WhatsApp não estão contratados. A proposta diz que qualquer acréscimo vira nova proposta. O PWA cobre o celular.

## Propriedade intelectual

Código-fonte, arquitetura e projetos de PCI ficam com a SSD. O cliente recebe os equipamentos e o direito de uso por prazo indeterminado, para pesquisa e fins comerciais.

## Critérios de aceite (propostos pela SSD na especificação inicial)

Operação contínua de 7 dias no Nupélia: completude de dados ≥ 99 % e ΔT dentro de ±0,2 °C em ≥ 95 % do tempo, nos cenários escolhidos. Só o limite de ±0,2 °C vem do Nupélia. Os demais critérios da bateria de testes (burn-in de 72 h, perda < 0,1 % na rede, RSSI ≥ −80 dBm, corte de intertravamentos em < 2 s etc.) estão no PDF da especificação inicial.

## Condições da Cartilha de Condições Gerais de Aquisição (Itaipu Parquetec)

- Garantia: serviços, no mínimo 90 dias (CDC); produtos, pelo prazo do fabricante.
- Conformidade com a LGPD. O sistema guarda só nome e e-mail dos usuários.
- Multa moratória de 0,5 % do contrato por dia de atraso (≈ R$ 441,17/dia). Acima de 10 % acumulado (≈ 20 dias) pode haver rescisão. Inexecução total (mais de 30 dias de atraso): 10 % (≈ R$ 8.823,49).

## Divergências entre a proposta e o escopo do cliente

| Item | Proposta | Escopo do Itaipu Parquetec |
|---|---|---|
| Prazo | 60 dias após o pagamento | "A combinar", a partir do pedido de compra |
| Pagamento | 100 % no pedido | Após nota fiscal validada pela fiscalização; NF de serviços só depois da conclusão |
| Local de entrega | Bloco T10 (Av. Colombo, 5790) | Bloco H90, sala 16 |

O cronograma de 60 dias da especificação parte da data do pagamento. Se o prazo fica "a combinar", fixar por escrito antes de começar a contar.
