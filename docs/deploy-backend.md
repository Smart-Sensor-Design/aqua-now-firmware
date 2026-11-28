# Deploy do back-end no VPS

Receita para publicar o back-end do AquaNow no mesmo VPS e no mesmo padrão das outras aplicações da Smart Sensor
Design (repositório `smart-infra`: um contêiner por aplicação na rede `app_network`, um vhost do nginx por subdomínio,
o código de cada app como submódulo em `src/`). O painel web (Fase 6) entra depois, como arquivos estáticos servidos
pelo mesmo nginx.

**Publicado em 28/11/2026** em `https://aquanow.smartsensordesign.com` (o painel web, Fase 6, ainda não existe: `/`
responde 404). As decisões que a publicação exigiu e o que ficou no servidor estão em "Decisões tomadas" e "Estado
atual". Antes, os artefatos foram verificados numa pilha local em Docker (com `AQN_ENV=prod` e segredos aleatórios), o
nginx foi testado em Docker de verdade e a restauração do backup foi ensaiada; só o Linux do VPS mostrou um defeito que
o Docker Desktop do Mac escondia (o broker precisa rodar como o uid 1001: passo 6).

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

## Decisões tomadas

1. **Subdomínio e DNS.** `aquanow.smartsensordesign.com`. Não foi preciso criar registro: a zona `smartsensordesign.com`
   (DNS da Hostinger, `ns1.dns-parking.com`) tem um registro curinga `*` que já aponta todo subdomínio para o IP do VPS
   (`dig +short aquanow.smartsensordesign.com` confirma).
2. **Repositório e submódulo.** `Smart-Sensor-Design/aquanow`, **privado**, com as três branches (`main`,
   `feat/firmware-estacao-nucleo` e `feat/backend-aquanow`), criado com o `gh` do próprio servidor (o `gh` do Mac está
   com o token inválido). O submódulo `src/aquanow` do smart-infra aponta para o commit publicado, não para a `main`:
   nenhuma branch foi mesclada.
3. **Firewall.** `ufw allow 8883/tcp`; a 1883, a 5432 e a 8000 do AquaNow não são abertas. Conferido de fora: a 8883
   abre, a 5432 e a 8000 não. Não há firewall do provedor barrando a 8883. A 1883 aberta é a do `mosquitto` do VPS
   (anônimo, sem TLS), que já estava liberada antes do AquaNow.
4. **Backup externo.** Cópia automática, quatro vezes ao dia, para o `vps2` (outro servidor da Smart Sensor Design): veja
   "Backup externo". Sem isso os dumps só existiriam na máquina que pode falhar.

## Passo a passo (na primeira vez)

Os comandos do servidor rodam em `~/ssd_docker` (o repositório `smart-infra`), via
`ssh -p 2233 ssdadmin@<IP-do-VPS>` (o mesmo acesso do `scripts/deploy-producao.sh` do admin-ssd).

### 1. Repositório e submódulo

Na sua máquina, publique o AquaNow (`git push`). No servidor:

```bash
cd ~/ssd_docker
git submodule add https://github.com/Smart-Sensor-Design/aquanow.git src/aquanow
git -C src/aquanow checkout <SHA>        # o commit testado; o submódulo nasce na main, que não recebeu o back-end
git add .gitmodules src/aquanow && git commit -m "aquanow: submódulo (<SHA>)" -- .gitmodules src/aquanow && git push origin main
```

Se o `git push` do Mac não autenticar (`gh auth login` resolve), leve os commits pelo servidor, que tem o `gh` logado:

```bash
git bundle create /tmp/aquanow.bundle <SHA-que-o-servidor-ja-tem>..feat/backend-aquanow
scp -P 2233 /tmp/aquanow.bundle ssdadmin@<IP-do-VPS>:/tmp/
ssh -p 2233 ssdadmin@<IP-do-VPS> 'cd ~/ssd_docker/src/aquanow && git fetch /tmp/aquanow.bundle feat/backend-aquanow && git push origin FETCH_HEAD:refs/heads/feat/backend-aquanow'
```

O commit do smart-infra leva só os caminhos do AquaNow (`git commit -- <caminhos>`): a árvore do servidor costuma ter
alterações de outras aplicações que não são suas.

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
guardando-o offline: ele só serve para emitir outro certificado de broker. O certificado vale 10 anos (anote a data:
o do AquaNow vence em 25/11/2036). Na publicação de 28/11/2026 o `ca.key`, o `ca.crt` e a senha do `gw01` foram para
`~/AquaNow-segredos/` **no Mac** (pasta 700, arquivos 600; checksums conferidos antes de apagar o `ca.key` e a senha do
servidor). Na mesma noite o `ca.key` do Mac foi criptografado (`ca.key.enc`, AES-256; a senha está no Keychain do
macOS, item "AquaNow CA key (ca.key.enc)") e o arquivo em texto puro foi removido, porque o disco do Mac não tem FileVault
e não havia mídia removível. Isso **não** substitui uma cópia offline: copie o `ca.key.enc` para um pendrive e guarde a
senha do Keychain num cofre de senhas.
Nenhuma senha vai em argumento de linha de comando: os scripts leem de variável de ambiente ou perguntam no terminal.

### 4. DNS e certificado HTTPS (nesta ordem)

Não há registro A a criar: o registro curinga `*` da zona já resolve o subdomínio para o VPS. Se o curinga deixar
de existir, crie o registro A e espere propagar. Emita o certificado **antes** de instalar o vhost: o bloco 443 aponta para arquivos que só existem depois do certbot, e o nginx não recarrega sem eles.
O desafio é atendido pelo `00-http-redirect.conf` (servidor padrão da porta 80), então não precisa do vhost novo.

```bash
sudo certbot certonly --webroot -w ~/ssd_docker/nginx/www -d aquanow.smartsensordesign.com
```

O `-w` é o caminho no host; o nginx enxerga a mesma pasta como `/var/www/certbot`. Antes de gastar uma emissão, vale
provar o caminho de fora: um arquivo em `nginx/www/.well-known/acme-challenge/` precisa responder 200 em
`http://aquanow.smartsensordesign.com/.well-known/acme-challenge/<arquivo>`. O certificado foi emitido em 28/11/2026 e
vale até 26/02/2027; a renovação já é automática (`certbot.timer` e o hook que recarrega o `proxy-nginx`, descritos no
README do smart-infra).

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
smart-infra (ou use os dois arquivos juntos com `-f`). O bloco colado vai do banner "AquaNow" até o `networks:` raiz e é
uma **cópia** do fragmento: quando o fragmento mudar, troque o bloco inteiro e confira com `docker compose config -q`. Opcional, no padrão de lá: acrescente
`aquanow-api: { condition: service_started }` ao `depends_on` do serviço `nginx`.

```bash
mkdir -p logs/aquanow src/aquanow/backend/deploy/mosquitto/data   # o dono é o ssdadmin (1001), o usuário da imagem e do broker
docker compose build aquanow-api aquanow-ingest
docker compose up -d --no-deps aquanow-db aquanow-mosquitto aquanow-api aquanow-ingest aquanow-backup
docker compose run --rm aquanow-api python -m app.seed          # 42 tanques, experimento e administrador (idempotente)
```

O broker roda com `user: "1001:1001"`: no Linux o Mosquitto 2.0 larga os privilégios para o uid 1883 antes de abrir o
`passwd` e a ACL, e com arquivos 600 do `ssdadmin` (uid 1001) ele cai em loop com `Unable to open pwfile`. Rodando como o
dono dos arquivos isso não acontece e não é preciso `sudo` para criar usuários do MQTT.

Se o build falhar com erro de versão da API do Docker, use o mesmo prefixo dos deploys do admin-ssd:
`DOCKER_API_VERSION=1.41 DOCKER_BUILDKIT=0 docker compose ...`.

### 7. Firewall

```bash
sudo ufw status                       # confira como o servidor está configurado
sudo ufw allow 8883/tcp comment "AquaNow MQTT TLS"      # só a 8883; nunca a 5432 ou a 8000 do AquaNow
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
docker ps --filter name=aquanow --format '{{.Names}} {{.Status}}'              # os cinco com (healthy): o ingest leva ~90 s, o backup até 5 min
curl -fsS https://aquanow.smartsensordesign.com/api/health                     # {"ok":true}
git add src/aquanow && git commit -m "aquanow: <assunto> (<SHA>)" && git push origin main
```

O `seed` roda antes do `up -d` porque o código novo pode esperar uma tabela ou coluna que só a migration cria; com a ordem
inversa, o serviço novo subiria contra o esquema velho. Mudança de esquema: escreva um `backend/migrations/00N_*.sql` **idempotente**; o `seed` aplica todos em ordem, fora de
transação (uma visão contínua do TimescaleDB não nasce dentro de uma).

**Reverter:** `git -C src/aquanow checkout <SHA-anterior>`, o mesmo `build` e `up -d --no-deps`. O banco não volta
sozinho: se a atualização trouxe uma migration, restaure o dump que o passo do backup gerou (veja abaixo).

## Verificação final

1. `docker ps --filter name=aquanow` mostra os cinco serviços `(healthy)` (o ingest leva ~90 s e o backup até 5 min
   depois de uma subida).
2. `curl -fsS https://aquanow.smartsensordesign.com/api/health` devolve `{"ok":true}`, e
   `curl -sI http://aquanow.smartsensordesign.com/` devolve `301` para o HTTPS.
3. Login pelo painel ou por `POST /api/auth/login` com o administrador, e `GET /api/saude` (perfil técnico ou acima).
4. TLS do broker, de fora do VPS: `openssl s_client -connect aquanow.smartsensordesign.com:8883 -CAfile ca.crt
   -verify_return_error </dev/null` termina com `Verify return code: 0 (ok)`.
5. Autenticação do broker: sem usuário, `mosquitto_pub -h aquanow.smartsensordesign.com -p 8883 --cafile ca.crt -t x -m 1`
   volta `not authorised`. Para provar usuário e ACL sem sujar os dados, crie um `gw99`
   (`criar_usuario_mqtt.sh gw99`, `docker restart aquanow-mosquitto`) e publique em
   `aquanow/nupelia/gw99/status`: o broker aceita, e o ingest ignora porque só assina o `gw01`. Remova o usuário depois.
6. De fora do VPS, `nc -zv aquanow.smartsensordesign.com 8883` conecta e a 5432 e a 8000 não (a 1883 aberta é a do
   `mosquitto` do VPS, anterior ao AquaNow, e não é a deste broker).
7. Backup: `docker exec aquanow-backup /bin/sh /backup.sh` grava `aquanow_AAAAMMDD_HHMMSS.dump` no volume
   (`docker exec aquanow-backup ls -l /backups`).
8. Antes de o gateway real entrar, **opcional**: rode o simulador contra o broker (`--ca ca.crt`, `AQN_SIM_SENHA` do
   `gw01`) por uns minutos e confira `/api/tanques`. Isso grava leituras de mentira no banco de produção: depois,
   `DELETE FROM leitura` e `CALL refresh_continuous_aggregate('leitura_15min', NULL, NULL)` (e `leitura_1h`, `leitura_1d`),
   enquanto ainda não há dados reais. O simulador grava em `leitura`, `estacao`, `evento_alarme`, `estado_alarme` e
   `status_gateway`: tire um backup antes e limpe as cinco depois (`TRUNCATE leitura, evento_alarme, estado_alarme,
   status_gateway; DELETE FROM estacao;`); sem limpar `estacao` e `status_gateway`, aparecem 42 alarmes de "estação offline".

## Backup externo

O `aquanow-backup` grava um dump por dia no volume do próprio VPS. Para os dados do experimento não dependerem de uma só
máquina, o **host** copia o dump mais recente para outro servidor: `backend/deploy/scripts/backup_externo.sh` (scp por
chave; confere tamanho e CRC no destino antes de aceitar a cópia; idempotente; só apaga os antigos do destino depois de
uma cópia conferida; retenção de 60 dias lá), disparado por `aquanow-backup-externo.timer` (03:30, 09:30, 15:30 e 21:30
UTC, com até 5 min de atraso aleatório). Roda no host porque o contêiner do backup (`postgres:alpine`) não tem ssh.

Instalação, uma vez (já feita no VPS, com o `vps2` como destino; o `ssdadmin` precisa entrar no destino por chave):

```bash
cd ~/ssd_docker
cat > src/aquanow/.env.backup-externo <<'EOF'          # só o destino, nunca as senhas; fica fora do git
AQN_BACKUP_REMOTO=usuario@host-do-destino
AQN_BACKUP_REMOTO_PORTA=2233
AQN_BACKUP_REMOTO_DIR=aquanow-backups
AQN_BACKUP_REMOTO_RETENCAO_DIAS=60
EOF
chmod 600 src/aquanow/.env.backup-externo
sudo install -m 644 src/aquanow/backend/deploy/systemd/aquanow-backup-externo.service src/aquanow/backend/deploy/systemd/aquanow-backup-externo.timer /etc/systemd/system/
sudo systemctl daemon-reload && sudo systemctl enable --now aquanow-backup-externo.timer
sudo systemctl start aquanow-backup-externo.service      # roda uma cópia agora
journalctl -u aquanow-backup-externo.service -n 5 --no-pager -o cat      # "backup copiado e conferido: ..."
```

Acompanhar: `systemctl list-timers aquanow-backup-externo.timer` (próxima execução) e `systemctl --failed` (uma cópia que
falhou aparece ali; sem dump com menos de 26 h no contêiner o script sai com código 2, sinal de que o backup local é
quem está falhando). Restaurar a partir do destino: traga o dump com `scp` e siga "Restaurar um backup". O volume de dados
cresce com o tempo e cada dump é completo: confira o tamanho de `~/aquanow-backups` no destino de tempos em tempos.

## Estado atual (28/11/2026)

- **No ar:** os cinco serviços `aquanow-*` (`healthy`), `https://aquanow.smartsensordesign.com/api/health` com
  `{"ok":true}`, HTTP→HTTPS por 301, broker em `aquanow.smartsensordesign.com:8883` (TLS pela CA privada, anônimo
  recusado). O smart-infra registra tudo no commit "aquanow: submódulo, serviços e vhost".
- **Prazos:** certificado HTTPS vence em 26/02/2027 (renovação automática); CA e certificado do broker, em 25/11/2036.
- **Banco:** só o `seed` (42 tanques, 1 experimento, 1 administrador). Uma rodada do simulador pelo TLS e pela ACL reais
  gravou 210 leituras (42 tanques × 5), todas válidas e sem alarme; foi limpa com os comandos do item 8 da verificação.
- **Segredos:** `src/aquanow/.env` no servidor (modo 600). A senha inicial do administrador foi trocada pela API em
  28/11/2026 e a nova existe só em `~/AquaNow-segredos/admin-senha.txt` no Mac; `AQN_ADMIN_PASSWORD` ficou vazia no `.env`
  (o `seed` só pede senha se o administrador não existir). `~/AquaNow-segredos/` também guarda `ca.key.enc`, `ca.crt` e
  `gw01-senha.txt`. O `ca.crt` público está em `docs/referencias/aquanow-mqtt-ca.crt`, para o firmware do gateway.
- **Falta:** o gateway real (usuário `gw01`, o `ca.crt` e a senha vão no firmware), o painel web (Fase 6) e o SMTP
  (`AQN_SMTP_*` vazios: os alarmes por e-mail estão desligados).

## Operação

- **Logs:** `docker logs aquanow-ingest` e, em arquivo rotativo, `logs/aquanow/api.log` e `ingest.log`. Falhas de
  autenticação do MQTT (`not authorised`) aparecem em `docker logs aquanow-mosquitto`.
- **Gateway novo:** `sh scripts/criar_usuario_mqtt.sh gwNN`, e depois `docker restart aquanow-mosquitto` (o broker já
  largou os privilégios e não relê um arquivo de modo 600 num SIGHUP; o buffer da estação cobre a pausa). A ACL dá a cada
  `gwNN` só o próprio prefixo.
- **Backup:** um dump por dia (`pg_dump -Fc`), retenção de 30 dias, gravado por inteiro antes de entrar na pasta e sem
  apagar nada se o dump falhar. O `healthcheck` do `aquanow-backup` avisa se não há dump com menos de 26 h. A
  cópia externa não usa o `AQN_BACKUP_HOOK` (ele roda dentro do contêiner, que não tem ssh): é o timer do host de
  "Backup externo".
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
