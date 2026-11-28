# Deploy do back-end no VPS

Receita para publicar o back-end do AquaNow no mesmo VPS e no mesmo padrão das outras aplicações da Smart Sensor
Design (repositório `smart-infra`: um contêiner por aplicação na rede `app_network`, um vhost do nginx por subdomínio,
o código de cada app como submódulo em `src/`). O painel web (Fase 6) entra depois, como arquivos estáticos servidos
pelo mesmo nginx.

**Nada aqui foi executado no servidor.** Os artefatos foram verificados numa pilha local em Docker (com `AQN_ENV=prod` e
segredos aleatórios), o nginx foi testado em Docker de verdade e a restauração do backup foi ensaiada; a publicação em
si espera as decisões da seção seguinte.

## O que sobe

| Serviço (`container_name`) | Imagem | Expõe |
| --- | --- | --- |
| `aquanow-db` | `timescale/timescaledb:2.17.2-pg16` | nada (só a rede interna) |
| `aquanow-mosquitto` | `eclipse-mosquitto:2.0` | **8883/tcp** (TLS, direto na internet, para o gateway) |
| `aquanow-api` | `ssd/aquanow-api:latest` (build local) | nada: o nginx fala com `aquanow-api:8000` |
| `aquanow-ingest` | `ssd/aquanow-ingest:latest` (build local) | nada |
| `aquanow-backup` | `postgres:16-alpine` | nada (dump diário em um volume) |

O VPS já tem o `mysql` compartilhado e o `mosquitto` do VPS (anônimo, sem TLS, porta 1883): o AquaNow **não usa
nenhum dos dois** e o deploy **não pode tocá-los**. O banco e o broker do AquaNow são separados, e por isso as tarefas
abaixo usam sempre `--no-deps` e só os nomes `aquanow-*`.

Caminho dos dados: gateway → `mqtts://aquanow.smartsensordesign.com:8883` → `aquanow-mosquitto` → `aquanow-ingest` →
`aquanow-db` ← `aquanow-api` ← nginx (`proxy-nginx`) ← navegador em `https://aquanow.smartsensordesign.com`.

## Antes de começar: o que depende de você

Estes quatro pontos não são técnicos e precisam de uma resposta antes da publicação:

1. **Subdomínio e DNS.** O plano usa `aquanow.smartsensordesign.com`. O registro A do subdomínio precisa apontar para o
   IP do VPS (o mesmo dos outros subdomínios).
2. **Repositório e submódulo.** O AquaNow precisa estar num repositório da organização no GitHub (sugestão:
   `Smart-Sensor-Design/aquanow`) para entrar no `smart-infra` como submódulo em `src/aquanow`.
3. **Firewall.** A porta **8883/tcp** precisa estar aberta para a internet (no `ufw` e, se houver, no firewall do
   provedor do VPS). A 1883, a 5432 e a 8000 **não** podem ser abertas.
4. **Destino do backup externo.** O `backup.sh` já grava um dump por dia no próprio VPS, mas um backup que só existe na
   máquina que pode falhar não protege os dados do experimento. O gancho `AQN_BACKUP_HOOK` espera o programa que copia
   o dump para fora (rclone, scp...): o destino ainda está por definir.

## Passo a passo (na primeira vez)

Os comandos do servidor rodam em `~/ssd_docker` (o repositório `smart-infra`), via
`ssh -p 2233 ssdadmin@<IP-do-VPS>` (o mesmo acesso do `scripts/deploy-producao.sh` do admin-ssd).

### 1. Repositório e submódulo

Na sua máquina, publique o AquaNow (`git push`). No servidor:

```bash
cd ~/ssd_docker
git submodule add https://github.com/Smart-Sensor-Design/aquanow src/aquanow     # ajuste a URL ao repositório real
git commit -m "aquanow: submódulo" && git push origin main
```

### 2. Variáveis (`src/aquanow/.env`)

```bash
cp src/aquanow/backend/deploy/smart-infra/.env.example src/aquanow/.env
chmod 600 src/aquanow/.env
python3 -c "import secrets; print(secrets.token_urlsafe(48))"      # AQN_JWT_SECRET
python3 -c "import secrets; print(secrets.token_hex(16))"          # POSTGRES_PASSWORD e a senha do banco em AQN_DATABASE_URL
python3 -c "import secrets; print(secrets.token_hex(16))"          # AQN_MQTT_PASSWORD (a mesma do usuário "servidor", passo 3)
```

Preencha também `AQN_ADMIN_EMAIL` e `AQN_ADMIN_PASSWORD` (só o `seed` usa). O `.env` nunca vai ao git, e com
`AQN_ENV=prod` o back-end **não sobe** enquanto houver valor de exemplo ("troque-...") em segredo, banco ou senha do
MQTT: a mensagem lista o que falta. A lista completa das variáveis está no [README do back-end](../backend/README.md).

### 3. Certificados e usuários do MQTT

```bash
cd src/aquanow/backend/deploy
sh scripts/gerar_certs_mqtt.sh aquanow.smartsensordesign.com      # CA privada de 10 anos e certificado do broker
sh scripts/criar_usuario_mqtt.sh servidor                         # a senha (perguntada) é a de AQN_MQTT_PASSWORD
sh scripts/criar_usuario_mqtt.sh gw01                             # o gateway: o nome do usuário é o id dele na ACL
chmod 600 mosquitto/acl mosquitto/passwd
```

Copie `mosquitto/certs/ca.crt` para o firmware do gateway (é a CA que ele confia) e **tire o `ca.key` do servidor**,
guardando-o offline: ele só serve para emitir outro certificado de broker. O certificado vale 10 anos (anote a data).
Nenhuma senha vai em argumento de linha de comando: os scripts leem de variável de ambiente ou perguntam no terminal.

### 4. DNS e certificado HTTPS (nesta ordem)

Crie o registro A de `aquanow.smartsensordesign.com` e espere propagar. Depois emita o certificado **antes** de
instalar o vhost: o bloco 443 aponta para arquivos que só existem depois do certbot, e o nginx não recarrega sem eles.
O desafio é atendido pelo `00-http-redirect.conf` (servidor padrão da porta 80), então não precisa do vhost novo.

```bash
sudo certbot certonly --webroot -w ~/ssd_docker/nginx/www -d aquanow.smartsensordesign.com
```

O `-w` é o caminho no host; o nginx enxerga a mesma pasta como `/var/www/certbot`. A renovação já é automática
(`certbot.timer` e o hook que recarrega o `proxy-nginx`, descritos no README do smart-infra).

### 5. nginx

```bash
cp src/aquanow/backend/deploy/smart-infra/nginx-aquanow.conf nginx/conf.d/aquanow.conf
docker exec proxy-nginx nginx -t && docker exec proxy-nginx nginx -s reload
```

O arquivo traz o `limit_req_zone` (ele entra no nível `http{}` junto com o vhost), HTTP→HTTPS, a API em `/api/` e o
WebSocket em `/api/ao-vivo`. Ele **sobrescreve** o `X-Forwarded-For` com o IP real do cliente (o padrão do smart-infra,
`$proxy_add_x_forwarded_for`, deixaria o cliente forjar o IP e escapar do limite de tentativas de login). Antes de
publicar o painel, `https://aquanow.smartsensordesign.com/` responde 404: é esperado.

### 6. Compose

Cole os serviços e os volumes de `backend/deploy/smart-infra/docker-compose.aquanow.yml` no `docker-compose.yml` do
smart-infra (ou use os dois arquivos juntos com `-f`). Opcional, no padrão de lá: acrescente
`aquanow-api: { condition: service_started }` ao `depends_on` do serviço `nginx`.

```bash
mkdir -p logs/aquanow src/aquanow/backend/deploy/mosquitto/data   # o dono é o ssdadmin (1001), o usuário da imagem e do broker
docker compose build aquanow-api aquanow-ingest
docker compose up -d --no-deps aquanow-db aquanow-mosquitto aquanow-api aquanow-ingest aquanow-backup
docker compose run --rm aquanow-api python -m app.seed          # 42 tanques, experimento e administrador (idempotente)
```

Se o build falhar com erro de versão da API do Docker, use o mesmo prefixo dos deploys do admin-ssd:
`DOCKER_API_VERSION=1.41 DOCKER_BUILDKIT=0 docker compose ...`.

### 7. Firewall

```bash
sudo ufw status                       # confira como o servidor está configurado
sudo ufw allow 8883/tcp               # só a 8883; nunca a 1883, a 5432 ou a 8000
```

Atenção: o Docker publica a 8883 por conta própria, com regras do iptables que passam por cima do ufw, então o ufw não é
o que decide se ela está aberta: confirme de fora com `nc -zv` (verificação final). Quem protege as outras portas é nunca
publicá-las no compose, e o firewall do provedor do VPS, se houver, é onde a 8883 se abre ou se fecha de fato.

## Publicar uma atualização

No padrão do admin-ssd: testes primeiro, e só publica o commit que passou. Na sua máquina:

```bash
backend/.venv/bin/pytest -q backend/tests && git push origin main
```

No servidor (`~/ssd_docker`), o commit exato que você testou:

```bash
git -C src/aquanow fetch origin main && git -C src/aquanow checkout <SHA>      # ou: git pull --recurse-submodules
docker exec aquanow-backup /bin/sh /backup.sh                                  # antes, se o commit traz migrations/*.sql
docker compose build aquanow-api aquanow-ingest
docker compose run --rm aquanow-api python -m app.seed                         # migrations novas ANTES do código novo (idempotente)
docker compose up -d --no-deps aquanow-api aquanow-ingest
docker ps --filter name=aquanow --format '{{.Names}} {{.Status}}'              # os cinco com (healthy); o ingest leva ~90 s
curl -fsS https://aquanow.smartsensordesign.com/api/health                     # {"ok":true}
git add src/aquanow && git commit -m "aquanow: <assunto> (<SHA>)" && git push origin main
```

O `seed` roda antes do `up -d` porque o código novo pode esperar uma tabela ou coluna que só a migration cria; com a ordem
inversa, o serviço novo subiria contra o esquema velho. Mudança de esquema: escreva um `backend/migrations/00N_*.sql` **idempotente**; o `seed` aplica todos em ordem, fora de
transação (uma visão contínua do TimescaleDB não nasce dentro de uma).

**Reverter:** `git -C src/aquanow checkout <SHA-anterior>`, o mesmo `build` e `up -d --no-deps`. O banco não volta
sozinho: se a atualização trouxe uma migration, restaure o dump que o passo do backup gerou (veja abaixo).

## Verificação final

1. `docker ps --filter name=aquanow` mostra os cinco serviços `(healthy)`.
2. `curl -fsS https://aquanow.smartsensordesign.com/api/health` devolve `{"ok":true}`, e
   `curl -sI http://aquanow.smartsensordesign.com/` devolve `301` para o HTTPS.
3. Login pelo painel ou por `POST /api/auth/login` com o administrador, e `GET /api/saude` (perfil técnico ou acima).
4. TLS do broker, de fora do VPS: `openssl s_client -connect aquanow.smartsensordesign.com:8883 -CAfile ca.crt
   -verify_return_error </dev/null` termina com `Verify return code: 0 (ok)`.
5. Autenticação do broker: sem usuário, `mosquitto_pub -h aquanow.smartsensordesign.com -p 8883 --cafile ca.crt -t x -m 1`
   volta `not authorised`. Para provar usuário e ACL sem sujar os dados, crie um `gw99`
   (`criar_usuario_mqtt.sh gw99`, `docker restart aquanow-mosquitto`) e publique em
   `aquanow/nupelia/gw99/status`: o broker aceita, e o ingest ignora porque só assina o `gw01`. Remova o usuário depois.
6. De fora do VPS, `nc -zv aquanow.smartsensordesign.com 8883` conecta e a 1883, a 5432 e a 8000 não.
7. Backup: `docker exec aquanow-backup /bin/sh /backup.sh` grava `aquanow_AAAAMMDD_HHMMSS.dump` no volume
   (`docker exec aquanow-backup ls -l /backups`).
8. Antes de o gateway real entrar, **opcional**: rode o simulador contra o broker (`--ca ca.crt`, `AQN_SIM_SENHA` do
   `gw01`) por uns minutos e confira `/api/tanques`. Isso grava leituras de mentira no banco de produção: depois,
   `DELETE FROM leitura` e `CALL refresh_continuous_aggregate('leitura_15min', NULL, NULL)` (e `leitura_1h`, `leitura_1d`),
   enquanto ainda não há dados reais. O simulador grava em `leitura`, `estacao`, `evento_alarme`, `estado_alarme` e
   `status_gateway`: tire um backup antes e limpe as cinco depois (`TRUNCATE leitura, evento_alarme, estado_alarme,
   status_gateway; DELETE FROM estacao;`); sem limpar `estacao` e `status_gateway`, aparecem 42 alarmes de "estação offline".

## Operação

- **Logs:** `docker logs aquanow-ingest` e, em arquivo rotativo, `logs/aquanow/api.log` e `ingest.log`. Falhas de
  autenticação do MQTT (`not authorised`) aparecem em `docker logs aquanow-mosquitto`.
- **Gateway novo:** `sh scripts/criar_usuario_mqtt.sh gwNN`, e depois `docker restart aquanow-mosquitto` (o broker já
  largou os privilégios e não relê um arquivo de modo 600 num SIGHUP; o buffer da estação cobre a pausa). A ACL dá a cada
  `gwNN` só o próprio prefixo.
- **Backup:** um dump por dia (`pg_dump -Fc`), retenção de 30 dias, gravado por inteiro antes de entrar na pasta e sem
  apagar nada se o dump falhar. O `healthcheck` do `aquanow-backup` avisa se não há dump com menos de 26 h. Para
  a cópia externa, aponte `AQN_BACKUP_HOOK` (no `src/aquanow/.env`) para um programa que recebe o caminho do dump.
- **Banco fora do ar:** o `aquanow-ingest` NÃO confirma a mensagem ao broker e sai com código 1; o compose o reinicia e o
  broker reentrega o que ficou sem confirmação (guarda até 600 000 mensagens por cliente, ~10 dias). O `healthcheck` dele
  exige o banco e o broker: `unhealthy` por muito tempo é sinal de banco ou broker fora.
- **Desfazer uma invalidação de dados:** `PATCH /api/anotacoes/<id>` com `{"invalida_dados": false}` (ou um `fim` menor)
  devolve a qualidade original das leituras; uma sessão de calibração de pH sem resposta é encerrada pelo servidor em 2 h.
  `GET /api/tanques` mostra em `invalidacao_ativa` o que está invalidando cada tanque.
- **Trocar `AQN_JWT_SECRET`:** derruba todas as sessões (todo mundo entra de novo).

### Restaurar um backup

Ensaiado com o TimescaleDB 2.17 de verdade (1 440 leituras, a hypertable, as três visões e as políticas voltaram).
Restaure **num banco novo**, nunca por cima do de produção; o `pg_dump` avisa de chaves estrangeiras circulares em
tabelas internas do TimescaleDB, e isso é esperado.

```bash
docker exec aquanow-db psql -U aquanow -d postgres -c "CREATE DATABASE aquanow_restaurado"
docker exec aquanow-db psql -U aquanow -d aquanow_restaurado -c "CREATE EXTENSION IF NOT EXISTS timescaledb"
docker exec aquanow-db psql -U aquanow -d aquanow_restaurado -c "SELECT timescaledb_pre_restore()"
docker cp <dump> aquanow-db:/tmp/restaurar.dump
docker exec aquanow-db pg_restore -U aquanow -d aquanow_restaurado --no-owner /tmp/restaurar.dump
docker exec aquanow-db psql -U aquanow -d aquanow_restaurado -c "SELECT timescaledb_post_restore()"
docker exec aquanow-db psql -U aquanow -d aquanow_restaurado -Atc "SELECT count(*) FROM leitura"
```

Para trocar o banco de produção pelo restaurado, pare `aquanow-api` e `aquanow-ingest`, renomeie os bancos
(`ALTER DATABASE ... RENAME TO ...`) e suba os dois de novo.
