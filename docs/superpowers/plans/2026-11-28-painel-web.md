# Painel web (PWA) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** O painel web do AquaNow (Fase 6): login e perfis, painel dos 42 tanques em tempo real, detalhe com gráfico, alarmes e saúde, calibração assistida, experimento e controle, exportação, diário e usuários, instalável como PWA e publicado em `https://aquanow.smartsensordesign.com`.

**Architecture:** SPA estática (Vite) servida pelo nginx do `smart-infra` em `src/aquanow/painel/dist`, falando com a API em `/api` (mesma origem) e com o WebSocket `/api/ao-vivo`. Sem servidor próprio. Os tipos das respostas da API vêm de **fixtures geradas pela API de verdade** (o `openapi.json` só tipa os pedidos), então o TypeScript quebra se o back-end mudar.

**Tech Stack:** React 19.2, Vite 8 e TypeScript 6 (as versões do `sludge-dados`), Chart.js 4.5 (a biblioteca de gráficos que o Flow Ultra já usa), chroma-js (escala de cor da temperatura, como no `sludge-dados`), CSS puro com variáveis, vitest + Testing Library + jsdom, vite-plugin-pwa, Playwright-core com o Chrome instalado para o teste de fumaça e as capturas.

**Spec:** `docs/escopo.md` (contrato), `docs/arquitetura.md`, `backend/docs/openapi.json`, `docs/contrato-mqtt.md`, `backend/README.md` (perfis e API). A decisão de tecnologia está no commit deste plano: o painel segue o padrão dos dashboards `sludge-dados` e `fish-finder-knobs`.

## Global Constraints

- Interface em **pt-BR**, temperatura em **°C**, pH sem unidade, números com vírgula decimal. Horários chegam em UTC e são exibidos em **America/Sao_Paulo**; todo pedido com data envia ISO **com fuso** (o back-end trata data sem fuso como UTC e recusa nas anotações).
- **Só painel web.** Sem Capacitor, push, e-mail ou Telegram (fora do contrato). LGPD: o sistema guarda só nome e e-mail dos usuários.
- Perfis, do menor ao maior: `visualizador` < `tecnico` < `pesquisador` < `administrador`. A interface esconde o que o perfil não pode, **mas quem decide é o servidor**: todo 403 vira mensagem clara.
- Token de acesso só em memória; o refresh token fica no `localStorage` (a PWA precisa reabrir logada). Há **um único** `POST /auth/refresh` por vez (o refresh gira a cada uso e um reuso revoga todas as sessões do usuário).
- Um número nunca mente: `null` aparece como "—" (nunca 0), toda leitura mostra a idade, leitura de tempo real é **provisória** e marcada, dado do cache offline mostra a hora em que foi lido.
- Acessibilidade: contraste AA, navegação por teclado, estado nunca só por cor (ícone e texto), alvos de toque de 44 px, `prefers-reduced-motion`.
- Nenhum endpoint novo no back-end, salvo se uma tela for impossível sem ele (registrar como Ruling).
- Dev: `npm run dev` com proxy `/api` → `http://127.0.0.1:8000` (o nginx remove o prefixo `/api`; o proxy também). `npm run mock` serve as fixtures sem back-end.

## Review Focus

1. **Dado ausente, offline ou antigo:** estação sem leitura, `null`, NaN que virou `null` no tempo real, estação offline há mais de 5 min. Esperado: "—" e a idade, nunca 0 nem o último valor como se fosse atual (teste na Task 2).
2. **Refresh concorrente e token vencido:** dez pedidos ao mesmo tempo com o token vencido. Esperado: um refresh só; se falhar, volta ao login sem laço e sem apagar o que a pessoa digitou (Task 1).
3. **Relógio errado:** navegador com hora errada e estações com a flag de hora não sincronizada. Esperado: aviso visível e janelas de período calculadas com cuidado; nada de data sem fuso (Tasks 3 e 4).
4. **Conexão que cai:** WebSocket que fecha, rede que some, PWA aberta offline. Esperado: faixa "sem tempo real" ou "sem rede, dados de HH:MM", reconexão com bilhete novo, e o cache nunca apresentado como atual (Tasks 2 e 8).
5. **Perfil insuficiente, sessão revogada e 429:** 403 numa ação, senha trocada em outro lugar (sessão revogada), "muitas tentativas" no login. Esperado: mensagem em português, sem tela em branco e sem laço de login (Tasks 1, 5 e 7).
6. Texto longo e foto grande no diário; 42 tanques em tela de 360 px; período que o back-end recusa (bruto acima de 48 h) (Tasks 3 e 7).

---

### Task 1: Base, contrato da API, sessão e login

**Files:**
- Create: `backend/tools/gerar_exemplos_api.py`, `backend/tests/test_exemplos_api.py`
- Create: `painel/package.json`, `painel/tsconfig.json`, `painel/vite.config.ts`, `painel/index.html`, `painel/.gitignore`
- Create: `painel/src/main.tsx`, `painel/src/App.tsx`, `painel/src/estilos/tokens.css`, `painel/src/estilos/base.css`
- Create: `painel/src/api/{client.ts,tipos.ts,pedidos.ts}`, `painel/src/api/fixtures/*.json`
- Create: `painel/src/lib/{formato.ts,perfis.ts,rota.ts}`, `painel/src/estado/sessao.tsx`, `painel/src/telas/Login.tsx`, `painel/src/componentes/Casca.tsx`
- Test: `painel/src/api/client.test.ts`, `painel/src/lib/formato.test.ts`, `painel/src/lib/perfis.test.ts`, `painel/src/estado/sessao.test.tsx`

**Interfaces:**
- Produces `criarClient({ base, armazenamento, agora, fetchImpl }): Client` com `get<T>(caminho, params?)`, `post<T>`, `patch<T>`, `baixar(caminho, params): Promise<{blob, nome}>`, `login(email, senha)`, `sair()`, `restaurar()`; eventos `onSessao(cb)`. Erros: `ErroApi { status, mensagem, detalhe }` com `status` 0 para falha de rede.
- Produces `Usuario { id, nome, email, perfil }`, `podeNivel(perfil, minimo): boolean`.
- Produces formatadores: `temp(v)`, `ph(v)`, `potencia(v)`, `dataHora(iso)`, `hora(iso)`, `idade(iso, agora)`, `periodoIso(de, ate)` (sempre com fuso).
- Produces `gerar_exemplos_api.py`: sobe a API com SQLite, o `seed`, o simulador de gateway com relógio fixo e salva a resposta de cada GET em `painel/src/api/fixtures/<nome>.json` (valores voláteis como `criado_em` normalizados).

- [ ] **Step 1: Teste do back-end (RED).** `test_exemplos_api.py`: o script gera um arquivo por endpoint de leitura (`tanques`, `tanque_1`, `leituras_bruto`, `leituras_15min`, `alarmes`, `saude`, `experimento`, `experimento_resumo`, `usuarios`, `anotacoes`, `comandos`, `eu`, `auditoria`, `login`), os arquivos versionados em `painel/src/api/fixtures/` são **idênticos** ao que o script gera hoje (a fixture velha derruba o teste), e nenhum contém token, e-mail real ou senha.
- [ ] **Step 2: Implementar `gerar_exemplos_api.py`** reaproveitando `tests/helpers.py` (relógio `T0`, nominais do pH) e o simulador; rodar e commitar as fixtures. GREEN.
- [ ] **Step 3: Testes de `client.test.ts` (RED).** (a) manda `Authorization: Bearer` e prefixo `/api`; (b) dez GETs simultâneos com 401 disparam **um** `POST /auth/refresh`, todos repetem com o token novo e o refresh novo é gravado; (c) refresh que falha (401) limpa a sessão, emite `onSessao(null)` e os pedidos rejeitam com `ErroApi 401`, sem repetir em laço; (d) 429 do login vira mensagem "muitas tentativas, aguarde 15 min"; (e) falha de rede vira `ErroApi` com `status 0`; (f) `baixar` devolve o nome do `Content-Disposition`; (g) `restaurar()` com refresh salvo abre a sessão e sem refresh não chama a rede.
- [ ] **Step 4: Testes de `formato.test.ts` e `perfis.test.ts` (RED).** `temp(24.349)` = "24,3 °C"; `temp(null)` = "—"; `ph(7.021)` = "7,02"; `dataHora` em America/Sao_Paulo (UTC 03:00 = 00:00 do dia); `idade` em "agora", "há 3 min", "há 2 h", "há 5 dias"; `periodoIso` sempre termina em `Z` ou tem deslocamento; `podeNivel("tecnico", "pesquisador")` falso, `podeNivel("administrador", "tecnico")` verdadeiro.
- [ ] **Step 5: Scaffold e implementação** (`npm create` à mão: Vite 8, React 19, TS 6, vitest, jsdom, Testing Library), `client.ts`, `formato.ts`, `perfis.ts`, tokens de design e a casca (menu lateral no desktop, barra inferior no celular). Tipos de resposta em `tipos.ts` com `satisfies` contra as fixtures.
- [ ] **Step 6: `sessao.test.tsx` e `Login.tsx` (RED→GREEN).** Login com sucesso entra no painel; senha errada mostra a mensagem do servidor sem limpar o e-mail; sair chama `/auth/logout` e limpa o `localStorage`; sessão revogada (refresh 401) volta ao login com aviso "sua sessão terminou".
- [ ] **Step 7: Verificar** `cd painel && npm test && npm run build && npx tsc --noEmit`. Expected: tudo verde. Commit.

### Task 2: Painel geral dos 42 tanques e tempo real

**Files:**
- Create: `painel/src/estado/aoVivo.ts`, `painel/src/estado/tanques.ts`, `painel/src/lib/estado.ts`, `painel/src/telas/Painel.tsx`, `painel/src/componentes/{CartaoTanque,FaixaConexao,Selo}.tsx`, `painel/src/api/ws.ts`
- Test: `aoVivo.test.ts`, `estado.test.ts`, `ws.test.ts`, `Painel.test.tsx`

**Interfaces:**
- Consumes `client.get<Tanque[]>("/tanques")` e `client.post("/auth/ws-ticket")`.
- Produces `abrirAoVivo({ client, aoMensagem, aoEstado, agora }): { fechar() }` (bilhete novo a cada conexão, reconexão com recuo de 1 s a 30 s, estado `conectando | ao_vivo | sem_tempo_real`).
- Produces `aplicarLeitura(tanques, msg): Tanque[]` (ignora tempo mais antigo que o já mostrado, marca `provisoria`) e `rotuloEstado(tanque, agora)`.

- [ ] **Step 1: Testes (RED).** `aoVivo.test.ts`: leitura provisória atualiza só o tanque certo e só se o tempo for mais novo; `temp: null` apaga o valor mostrado em vez de manter o antigo; mensagem de outro tipo é ignorada. `estado.test.ts`: o rótulo segue o `estado` do servidor (`offline > alarme > atencao > normal`) e mostra ícone e texto; "sem leitura" quando `ultima` é nulo; idade com mais de 5 min força "desatualizado". `ws.test.ts`: pede um bilhete novo a cada tentativa, reconecta com recuo, passa a `sem_tempo_real` ao cair e volta a `ao_vivo`; fechar não reconecta. `Painel.test.tsx` (fixtures): 42 cartões na grade `linha × coluna`, filtro natural/aquecido, tanque offline sem número, faixa de conexão.
- [ ] **Step 2: Implementar** `aoVivo.ts`, `ws.ts`, `estado.ts`, `Painel.tsx` e os componentes. Escala de cor da temperatura (chroma-js) **ao lado** de um número e de um ícone, nunca sozinha.
- [ ] **Step 3: Design.** Invocar a skill `impeccable` antes do CSS (direção visual, hierarquia, estados), registrar o resultado em `painel/DESIGN.md`.
- [ ] **Step 4: Verificar** `npm test`; capturas em 360 px, 768 px e 1440 px com o Chrome (`painel/e2e/capturas.mjs`) contra o `npm run mock`, conferindo texto cortado e sobreposto. Commit.

### Task 3: Detalhe do tanque e gráfico

**Files:**
- Create: `painel/src/telas/Tanque.tsx`, `painel/src/componentes/{GraficoSerie,SeletorPeriodo,PainelConfigTanque}.tsx`, `painel/src/lib/{periodo.ts,serie.ts}`
- Test: `periodo.test.ts`, `serie.test.ts`, `Tanque.test.tsx`

**Interfaces:**
- Produces `consultaPeriodo(preset, agora): { de, ate, agregacao }` com presets `6h`, `24h`, `7d`, `30d` e `personalizado`; o `bruto` só até 48 h.
- Produces `montarSeries(resposta): { datasets, faixas, marcadores }` (buracos como `null`, bandas min/max nos agregados, qualidade 1 tracejada, 2 oculta salvo `incluir_invalidas`).

- [ ] **Step 1: Testes (RED).** `periodo.test.ts`: `24h` pede `bruto`, `7d` pede `15min`, `30d` pede `1h`, nunca `bruto` acima de 48 h, datas com fuso. `serie.test.ts`: ponto sem leitura vira buraco (não liga as pontas), agregado traz banda min/max, anotações viram faixas e `invalida_dados` ganha marca própria, alarmes viram marcadores, qualidade 3 (atrasada) aparece. `Tanque.test.tsx`: mostra a estação (firmware, RSSI, última calibração de pH em dias), calibrações recentes, e o formulário de configuração só aparece para `pesquisador` ou mais.
- [ ] **Step 2: Implementar** o gráfico com Chart.js (adaptador de tempo, decimação, eixo em America/Sao_Paulo), seletor de período e o painel de configuração (`PATCH /tanques/{id}` com `dt_alvo` 0 a 6, grupo, volume).
- [ ] **Step 3: Verificar** testes e capturas (gráfico com buraco, com anotação e com período sem dados). Commit.

### Task 4: Alarmes e saúde do sistema

**Files:**
- Create: `painel/src/telas/{Alarmes,Saude}.tsx`, `painel/src/lib/{alarmes.ts,flags.ts}`
- Test: `alarmes.test.ts`, `flags.test.ts`, `Alarmes.test.tsx`, `Saude.test.tsx`

- [ ] **Step 1: Testes (RED).** `flags.test.ts`: cada flag do back-end vira um texto em português (incluindo hora não sincronizada, calibração vencida, contingência e sem referência). `alarmes.test.ts`: ordenação por severidade e início; os 10 tipos têm título e ação sugerida. `Alarmes.test.tsx`: reconhecer exige comentário de 2 ou mais caracteres e só aparece para `tecnico` ou mais; 403 mostra mensagem. `Saude.test.tsx`: gateway offline destacado, estações com `idade_s`, `buffer` e dias da calibração de pH, aviso quando a estação reporta hora não sincronizada.
- [ ] **Step 2: Implementar** as telas. `/saude` só para `tecnico`+.
- [ ] **Step 3: Verificar** testes e capturas. Commit.

### Task 5: Calibração assistida (pH e NTC)

**Files:**
- Create: `painel/src/telas/Calibracao.tsx`, `painel/src/estado/calibracao.ts`, `painel/src/componentes/AcompanhaComando.tsx`
- Test: `calibracao.test.ts`, `AcompanhaComando.test.tsx`, `Calibracao.test.tsx`

**Interfaces:**
- Produces o reducer `calibracaoPh(estado, evento)` com passos `escolher → iniciada → pontos → conferir → aplicada | abortada`; `AcompanhaComando` consulta `GET /comandos/{id}` até um estado final ou 2 min.

- [ ] **Step 1: Testes (RED).** O reducer só deixa aplicar com 2 ou mais pontos (o servidor responde 409 abaixo disso) e aceita os tampões 4,01, 7,00 e 10,01; abortar volta ao início; o acompanhamento mostra o resultado da estação (aceita, inclinação em %, motivo da recusa) e para ao expirar; NTC (só `administrador`): validação de ganho 0,95 a 1,05 e offset -2,0 a 2,0 °C por tanque, pelo menos 1 tanque.
- [ ] **Step 2: Implementar** o assistente de pH (um passo por tela, instruções do tampão e do tempo de estabilização) e o formulário da NTC com confirmação.
- [ ] **Step 3: Verificar** testes e capturas. Commit.

### Task 6: Experimento e controle

**Files:**
- Create: `painel/src/telas/{Experimento,Controle}.tsx`, `painel/src/lib/controle.ts`
- Test: `controle.test.ts`, `Experimento.test.tsx`, `Controle.test.tsx`

- [ ] **Step 1: Testes (RED).** `controle.test.ts`: `montarControle(form)` envia só os campos preenchidos, valida `dt` 0 a 6, `setpoint_fixo` 5 a 40, tanques 1 a 42 sem repetição, **justificativa de 3 ou mais caracteres**, e `pid` só para `administrador`. `Controle.test.tsx`: **confirmação dupla** (tela de revisão com a lista de tanques e o que muda, e só então o envio) e estação de monitoramento (tipo M) não aceita aquecedor. `Experimento.test.tsx`: % dentro de ±tolerância por tanque e por cenário, período padrão de 7 dias, edição só para `pesquisador`+ (nominais do pH, tolerância 0 a 2 °C, `tmax` 20 a 40).
- [ ] **Step 2: Implementar** as duas telas e o acompanhamento dos comandos criados (reaproveita `AcompanhaComando`).
- [ ] **Step 3: Verificar** testes e capturas. Commit.

### Task 7: Exportação, diário de campo, usuários e auditoria

**Files:**
- Create: `painel/src/telas/{Exportar,Diario,Usuarios,Auditoria}.tsx`, `painel/src/lib/{foto.ts,anotacao.ts}`
- Test: `foto.test.ts`, `anotacao.test.ts`, `Exportar.test.tsx`, `Diario.test.tsx`, `Usuarios.test.tsx`

- [ ] **Step 1: Testes (RED).** `anotacao.test.ts` espelha as regras do servidor: `fim` não anterior ao `inicio`; com `invalida_dados` o `fim` é obrigatório e o período vai até 14 dias; datas com fuso. `foto.test.ts`: reduz a imagem para caber em ~2,5 MB de base64 (limite do servidor ~3 MB) e recusa o que não é imagem. `Exportar.test.tsx`: escolhe tanques e período, baixa CSV ou XLSX com o token (via `baixar`), mostra o nome do arquivo e a mensagem do 422 do XLSX acima de 1.048.575 linhas. `Diario.test.tsx`: criar, editar e **reabrir** (PATCH com `fim: null`) uma anotação; texto longo não estoura o layout. `Usuarios.test.tsx`: só `administrador`; o administrador não rebaixa nem desativa a si mesmo (a tela já impede, o 409 é tratado); trocar senha avisa que as sessões do usuário serão encerradas.
- [ ] **Step 2: Implementar** as quatro telas. `Auditoria` para `pesquisador`+ (somente leitura).
- [ ] **Step 3: Verificar** testes e capturas. Commit.

### Task 8: PWA instalável e cache offline com aviso de horário

**Files:**
- Create: `painel/src/pwa/{registro.ts,offline.ts}`, `painel/src/componentes/FaixaOffline.tsx`, `painel/public/icones/*`, ajuste em `painel/vite.config.ts`
- Test: `offline.test.ts`, `FaixaOffline.test.tsx`

**Interfaces:**
- Produces `salvarSnapshot(tanques, agora)` / `lerSnapshot(agora): { tanques, lidoEm, idadeS } | null` no IndexedDB (sem tokens e sem dados pessoais).

- [ ] **Step 1: Testes (RED).** O snapshot guarda a hora da leitura e `idadeS` cresce com o relógio; sem rede o painel mostra a faixa "Sem rede: dados de HH:MM (há N min)" e **nunca** esconde a idade; o cache da API não guarda `/auth/*`; um snapshot com mais de 24 h vira "dados antigos, não use para decidir".
- [ ] **Step 2: Implementar** manifesto em pt-BR, ícones, service worker (pré-cache do shell, sem cache de respostas da API além do snapshot próprio), aviso de nova versão e botão de instalar.
- [ ] **Step 3: Verificar** com o Chrome (`context.setOffline(true)` na tela do painel mostra a faixa com a hora) e Lighthouse "instalável". Commit.

### Task 9: Teste de fumaça, publicação e documentação

**Files:**
- Create: `painel/e2e/{fumaca.mjs,capturas.mjs}`, `painel/scripts/publicar.sh`, `painel/README.md`
- Modify: `backend/deploy/smart-infra/nginx-aquanow.conf` (CSP), `backend/tests/test_deploy.py`, `docs/deploy-backend.md`, `CLAUDE.md`, `docs/superpowers/plans/2026-11-27-roadmap.md`, `docs/pendencias.md`

- [ ] **Step 1: Teste de fumaça com o Chrome** contra a pilha local (`docker compose` + simulador): login, 42 tanques com valor, abrir um tanque e ver o gráfico, valor mudando em tempo real, reconhecer um alarme, exportar CSV, ir offline e ver a faixa com a hora.
- [ ] **Step 2: Teste do nginx (RED→GREEN).** Cabeçalho `Content-Security-Policy` (`default-src 'self'`, `connect-src 'self'`, `img-src 'self' data: blob:`, `object-src 'none'`, `frame-ancestors 'none'`) e `Cache-Control` sem cache para `index.html` e `sw.js`, com cache longo para `/assets/`.
- [ ] **Step 3: `publicar.sh`:** roda testes e build, envia o `dist` por `scp`/`tar` para `src/aquanow/painel/dist` e confere `https://aquanow.smartsensordesign.com/` (200) e a CSP. Publicar e capturar a produção.
- [ ] **Step 4: Documentar** (README do painel, runbook, CLAUDE.md, roadmap, pendências) e rodar a suíte inteira (`backend` e `painel`). Commit e PR da branch `feat/painel-web` (base `feat/backend-aquanow`).
