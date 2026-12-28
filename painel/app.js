"use strict";
// Guardado antes de o Supabase ler e limpar o endereço: veio do link de "Esqueci minha senha"?
const LINK = new URLSearchParams(location.hash.slice(1));
const VEIO_RECUPERAR = LINK.get("type") === "recovery";
const ERRO_NO_LINK = LINK.has("error_code") || LINK.has("error_description");
// Painel interno do RB Rota. Só o administrador lê os dados: quem garante isso é o
// banco (banco/001_registro_interno.sql), não esta página. A chave abaixo é pública.
const banco = supabase.createClient(
  "https://gtjuoumxwvngpkmyjqyq.supabase.co",
  "sb_publishable_e4QJ6maqbiVkqPwtnIJCdQ_4pBpP35w"
);

const $ = (id) => document.getElementById(id);
const POR_PAGINA = 100;

// Todo texto entra como texto, nunca como HTML: os registros vêm de aparelhos.
function h(tag, atributos, ...filhos) {
  const no = document.createElement(tag);
  for (const [chave, valor] of Object.entries(atributos || {})) {
    if (valor === null || valor === undefined || valor === false) continue;
    if (chave.startsWith("on")) no.addEventListener(chave.slice(2), valor);
    else if (chave === "class") no.className = valor;
    else no.setAttribute(chave, valor === true ? "" : valor);
  }
  no.append(...filhos.flat().filter((f) => f !== null && f !== undefined && f !== false));
  return no;
}

const dataHora = new Intl.DateTimeFormat("pt-BR", { day: "2-digit", month: "2-digit", year: "numeric", hour: "2-digit", minute: "2-digit" });
const quando = (iso) => dataHora.format(new Date(iso)).replace(",", "");
const num = (n, casas = 0) => Number(n || 0).toLocaleString("pt-BR", { maximumFractionDigits: casas });
const metros = (m) => (m >= 1000 ? `${num(m / 1000, 1)} km` : `${num(m)} m`);
const tamanho = (b) => (b >= 1048576 ? `${num(b / 1048576, 1)} MB` : `${num(Math.max(1, b / 1024))} KB`);
function duracao(s) {
  s = Math.max(0, Math.round(s || 0));
  if (s < 60) return `${s} s`;
  const m = Math.floor(s / 60);
  return m < 60 ? `${m} min` : `${Math.floor(m / 60)} h ${m % 60} min`;
}

const TIPOS = {
  login: "Entrou no app", logout: "Saiu do app", app_aberto: "Abriu o app",
  drone_conectado: "Conectou o drone", drone_desconectado: "Desconectou o drone",
  missao_enviada: "Enviou missão ao drone", missao_apagada: "Apagou a missão do drone", cerca_enviada: "Enviou cerca virtual",
  voo_inicio: "Armou o drone", voo_fim: "Terminou o voo",
  parametros_alterados: "Alterou configurações", comando: "Enviou comando",
  log_enviado: "Log recebido", log_nao_enviado: "Log não enviado",
};
// Nas listas, só os campos leves. Trajetos e missões são buscados ao abrir.
const LEVE = "id,user_id,tipo,ocorreu_em,sem_login,voo_id,drone,aparelho,versao_app,autor:dados->>autor,nome:dados->>nome," +
  "aceito:dados->aceito,duracao_s:dados->duracao_s,distancia_m:dados->distancia_m,altura_max_m:dados->altura_max_m," +
  "motivo:dados->>motivo,bytes:dados->bytes,arquivo:dados->>arquivo,origem:dados->>origem,inicio:dados->>inicio";

let equipe = [];
let mapaAtual = null;
let pedidoAtual = 0;

const pessoaPorEmail = (email) => { const p = equipe.find((e) => e.email === email); return p ? p.nome || p.email : email; };
const pessoaPorId = (id) => { const p = equipe.find((e) => e.user_id === id); return p ? p.nome || p.email : "Pessoa removida"; };
function quem(ev) {
  const enviou = pessoaPorId(ev.user_id);
  if (ev.sem_login || !ev.autor) return ["Ninguém logado", h("small", null, `enviado por ${enviou}`)];
  const autor = pessoaPorEmail(ev.autor);
  return autor === enviou ? [autor] : [autor, h("small", null, `enviado por ${enviou}`)];
}
const quemTexto = (ev) => (ev.sem_login || !ev.autor ? "Ninguém logado" : pessoaPorEmail(ev.autor));

// Armar o drone para testar motor ou calibrar não é voo: não subiu nem saiu do lugar.
const semVoo = (ev) => ev.tipo === "voo_fim" && Number(ev.altura_max_m || 0) < 1 && Number(ev.distancia_m || 0) < 30;
const oQueFez = (ev) => (semVoo(ev) ? "Desarmou o drone" : TIPOS[ev.tipo] || ev.tipo);

function detalhe(ev) {
  switch (ev.tipo) {
    case "voo_fim": if (semVoo(ev)) return `Motores armados por ${duracao(ev.duracao_s)}, sem voo registrado`;
      return `${duracao(ev.duracao_s)}, ${metros(ev.distancia_m)}, altura máxima ${num(ev.altura_max_m, 1)} m`;
    case "comando": return `${ev.nome}${ev.aceito === false ? " (recusado pelo drone)" : ""}`;
    case "log_enviado": return `${ev.nome} (${tamanho(ev.bytes)})`;
    case "log_nao_enviado": return `${ev.nome}: ${ev.motivo}`;
    default: return "";
  }
}

const doisDig = (n) => String(n).padStart(2, "0");
const chaveDia = (iso) => { const d = new Date(iso); return `${d.getFullYear()}-${doisDig(d.getMonth() + 1)}-${doisDig(d.getDate())}`; };
const nomeDia = new Intl.DateTimeFormat("pt-BR", { weekday: "short", day: "2-digit", month: "2-digit", year: "numeric" });
function limitesDoDia(chave) {
  const [a, m, d] = chave.split("-").map(Number);
  return [new Date(a, m - 1, d).toISOString(), new Date(a, m - 1, d + 1).toISOString()];
}

function inicioDoPeriodo(dias) {
  const d = new Date();
  d.setHours(0, 0, 0, 0);
  d.setDate(d.getDate() - (dias - 1));
  return d.toISOString();
}

function falha(erro) {
  console.error(erro);
  return h("p", { class: "vazio" }, "Não foi possível carregar. Verifique a internet e tente de novo.");
}

function tabela(colunas, linhas, vazio) {
  if (!linhas.length) return h("p", { class: "vazio" }, vazio);
  // No celular cada linha vira um cartão, e o nome da coluna aparece ao lado do valor.
  for (const linha of linhas) [...linha.children].forEach((celula, i) => { if (colunas[i]) celula.dataset.rotulo = colunas[i]; });
  return h("div", { class: "rolagem" }, h("table", null,
    h("thead", null, h("tr", null, colunas.map((c) => h("th", { scope: "col" }, c)))),
    h("tbody", null, linhas)));
}

const linhaAtividade = (ev) => h("tr", null,
  h("td", { class: "quando" }, quando(ev.ocorreu_em)), h("td", null, quem(ev)),
  h("td", null, oQueFez(ev), detalhe(ev) ? h("small", null, detalhe(ev)) : null),
  h("td", null, ev.drone || "", h("small", null, ev.aparelho || "")));

// --- Seções -----------------------------------------------------------------

async function resumo(area) {
  const { data, error } = await banco.from("eventos").select(LEVE).gte("ocorreu_em", inicioDoPeriodo(1))
    .order("ocorreu_em", { ascending: false }).limit(1000);
  if (error) return area.append(falha(error));
  const { data: ultimos, error: erro2 } = await banco.from("eventos").select(LEVE).order("ocorreu_em", { ascending: false }).limit(20);
  if (erro2) return area.append(falha(erro2));
  const conta = (tipo) => data.filter((e) => e.tipo === tipo).length;
  const parados = new Set(data.filter(semVoo).map((e) => e.voo_id));
  const voosHoje = data.filter((e) => e.tipo === "voo_inicio" && !parados.has(e.voo_id)).length;
  const cartao = (n, um, varios) => h("div", null, h("strong", null, num(n)), h("span", null, n === 1 ? um : varios));
  area.append(
    h("div", { class: "topo" }, h("h1", null, "Hoje")),
    h("div", { class: "numeros" },
      cartao(new Set(data.filter((e) => e.autor).map((e) => e.autor)).size, "pessoa usou o app", "pessoas usaram o app"),
      cartao(voosHoje, "voo", "voos"), cartao(conta("missao_enviada"), "missão enviada", "missões enviadas"),
      cartao(conta("parametros_alterados"), "alteração de configuração", "alterações de configuração"), cartao(conta("log_enviado"), "log recebido", "logs recebidos")),
    h("div", { class: "topo" }, h("h2", null, "Últimas atividades")),
    tabela(["Quando", "Quem", "O que fez", "Drone e aparelho"], ultimos.map(linhaAtividade),
      "Nenhum registro ainda. Eles aparecem aqui depois que alguém entrar no app com a versão nova."));
}

function filtros({ aoMudar, aoMudarData, comTipo, comData }) {
  const pessoa = h("select", { onchange: aoMudar }, h("option", { value: "" }, "Todas"),
    equipe.map((p) => h("option", { value: p.email }, p.nome || p.email)), h("option", { value: "-" }, "Ninguém logado"));
  const periodo = h("select", { onchange: aoMudar }, [[1, "Hoje"], [7, "7 dias"], [30, "30 dias"], [90, "90 dias"], [3650, "Tudo"]]
    .map(([v, t]) => h("option", { value: v, selected: v === 30 }, t)));
  const tipo = comTipo && h("select", { onchange: aoMudar }, h("option", { value: "" }, "Tudo"),
    Object.entries(TIPOS).map(([v, t]) => h("option", { value: v }, t)));
  const dia = comData && h("select", { onchange: aoMudarData }, h("option", { value: "" }, "Todas as datas"));
  const no = h("div", { class: "filtros" }, h("label", null, "Pessoa", pessoa), h("label", null, "Período", periodo),
    comTipo && h("label", null, "Atividade", tipo), comData && h("label", null, "Data", dia));
  // semDia: usado para montar a própria lista de datas.
  const aplica = (consulta, semDia) => {
    consulta = consulta.gte("ocorreu_em", inicioDoPeriodo(Number(periodo.value)));
    if (dia && dia.value && !semDia) {
      const [inicio, fim] = limitesDoDia(dia.value);
      consulta = consulta.gte("ocorreu_em", inicio).lt("ocorreu_em", fim);
    }
    if (pessoa.value === "-") consulta = consulta.eq("sem_login", true);
    else if (pessoa.value) consulta = consulta.eq("dados->>autor", pessoa.value);
    if (tipo && tipo.value) consulta = consulta.eq("tipo", tipo.value);
    return consulta;
  };
  // contagem: dia -> quantidade, do mais novo para o mais antigo.
  const poeDias = (contagem, rotulo) => {
    const atual = dia.value;
    dia.replaceChildren(h("option", { value: "" }, "Todas as datas"), ...[...contagem].map(([chave, n]) => {
      const [a, m, d] = chave.split("-").map(Number);
      return h("option", { value: chave }, `${nomeDia.format(new Date(a, m - 1, d))} (${num(n)} ${n === 1 ? rotulo[0] : rotulo[1]})`);
    }));
    dia.value = contagem.has(atual) ? atual : "";
  };
  return { no, aplica, poeDias };
}

// Lista com filtros e "carregar mais". monta(linhas) devolve o elemento da lista.
function secaoListada(area, titulo, { tipos, campos, comTipo, comData, monta }) {
  const corpo = h("div");
  let linhas = [];
  let rodada = 0;
  async function carrega(limpa) {
    const minha = ++rodada;
    if (limpa) linhas = [];
    let consulta = banco.from("eventos").select(campos || LEVE);
    if (tipos) consulta = consulta.in("tipo", tipos);
    const { data, error } = await f.aplica(consulta).order("ocorreu_em", { ascending: false }).order("id")
      .range(linhas.length, linhas.length + POR_PAGINA - 1);
    if (minha !== rodada) return;
    if (error) return corpo.replaceChildren(falha(error));
    linhas = linhas.concat(data);
    corpo.replaceChildren(monta(linhas),
      data.length === POR_PAGINA ? h("button", { class: "mais", type: "button", onclick: () => carrega(false) }, "Carregar mais") : "");
  }
  let rodadaDias = 0;
  async function atualizaDias() {
    const minha = ++rodadaDias;
    const contagem = new Map();
    for (let de = 0; de < 20000; de += 1000) {
      let consulta = banco.from("eventos").select("ocorreu_em");
      if (tipos) consulta = consulta.in("tipo", tipos);
      const { data, error } = await f.aplica(consulta, true).order("ocorreu_em", { ascending: false }).range(de, de + 999);
      if (error) return console.error(error);
      for (const ev of data) { const k = chaveDia(ev.ocorreu_em); contagem.set(k, (contagem.get(k) || 0) + 1); }
      if (data.length < 1000) break;
    }
    if (minha === rodadaDias) f.poeDias(contagem, comData);
  }
  const f = filtros({
    aoMudar: async () => { if (comData) await atualizaDias(); carrega(true); },
    aoMudarData: () => carrega(true), comTipo, comData,
  });
  area.append(h("div", { class: "topo" }, h("h1", null, titulo), f.no), corpo);
  return comData ? atualizaDias().then(() => carrega(true)) : carrega(true);
}

const atividade = (area) => secaoListada(area, "Atividade", {
  comTipo: true,
  monta: (l) => tabela(["Quando", "Quem", "O que fez", "Drone e aparelho"], l.map(linhaAtividade), "Nada registrado com esses filtros."),
});

const configuracoes = (area) => secaoListada(area, "Configurações alteradas", {
  tipos: ["parametros_alterados"], campos: "id,user_id,ocorreu_em,sem_login,drone,autor:dados->>autor,lista:dados->lista",
  monta: (l) => tabela(["Quando", "Quem", "Configuração", "Antes", "Depois", "Situação", "Drone"],
    l.flatMap((ev) => (Array.isArray(ev.lista) ? ev.lista : []).map((p) => h("tr", null,
      h("td", { class: "quando" }, quando(ev.ocorreu_em)), h("td", null, quem(ev)),
      h("td", null, String(p.nome), h("small", null, String(p.descricao || ""))),
      h("td", { class: "valor" }, String(p.antigo || "desconhecido")), h("td", { class: "valor" }, String(p.novo)),
      h("td", { class: p.situacao === "falhou" ? "situacao-ruim" : p.situacao === "confirmado" ? "situacao-ok" : null },
        { confirmado: "Confirmado", falhou: "Falhou" }[p.situacao] || "Sem confirmação"),
      h("td", null, ev.drone || "")))), "Nenhuma configuração alterada no período."),
});

async function baixa(ev, botao) {
  botao.disabled = true;
  const { data, error } = await banco.storage.from("logs").createSignedUrl(ev.arquivo, 120, { download: ev.nome });
  botao.disabled = false;
  if (error) { botao.textContent = "Falhou, tente de novo"; return console.error(error); }
  h("a", { href: data.signedUrl, rel: "noopener" }).click();
}

const logs = (area) => secaoListada(area, "Logs", {
  tipos: ["log_enviado", "log_nao_enviado"], comData: ["log", "logs"],
  monta: (l) => tabela(["Gravado em", "Quem", "Arquivo", "Tipo", "Aparelho", ""], l.map((ev) => h("tr", null,
    h("td", { class: "quando" }, quando(ev.ocorreu_em)), h("td", null, quem(ev)),
    h("td", null, ev.nome || "", h("small", null, tamanho(ev.bytes))),
    h("td", null, ev.origem === "drone" ? "Log interno do drone" : "Telemetria do voo"), h("td", null, ev.aparelho || ""),
    h("td", null, ev.arquivo ? h("button", { type: "button", onclick: (e) => baixa(ev, e.currentTarget) }, "Baixar")
      : h("span", { class: "situacao-ruim" }, `Não enviado: ${ev.motivo || "motivo desconhecido"}`)))),
    "Nenhum log no período."),
});

function criaMapa(no) {
  if (mapaAtual) { mapaAtual.remove(); mapaAtual = null; }
  const satelite = L.tileLayer("https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}",
    { maxZoom: 21, maxNativeZoom: 18, attribution: "Imagens: Esri, Maxar, Earthstar Geographics" });
  const ruas = L.tileLayer("https://tile.openstreetmap.org/{z}/{x}/{y}.png", { maxZoom: 21, maxNativeZoom: 19, attribution: "© OpenStreetMap" });
  mapaAtual = L.map(no, { layers: [satelite], center: [-15.8, -47.9], zoom: 4 });
  L.control.layers({ "Satélite": satelite, "Ruas": ruas }).addTo(mapaAtual);
  L.control.scale({ imperial: false }).addTo(mapaAtual);
  return mapaAtual;
}

const ehPonto = (p, i) => Array.isArray(p) && Number.isFinite(p[i]) && Number.isFinite(p[i + 1]);
function desenha(mapa, pontos, cor) {
  if (!pontos.length) return;
  L.polyline(pontos, { color: "#18213f", weight: 7, opacity: .7 }).addTo(mapa);
  L.polyline(pontos, { color: cor, weight: 3.5 }).addTo(mapa);
  const marca = (p, fill, nome) => L.circleMarker(p, { radius: 7, color: "#fff", weight: 2, fillColor: fill, fillOpacity: 1 }).bindTooltip(nome).addTo(mapa);
  marca(pontos[0], "#1d6b34", "Início");
  if (pontos.length > 1) marca(pontos[pontos.length - 1], "#b3261e", "Fim");
  mapa.fitBounds(L.latLngBounds(pontos).pad(.15), { maxZoom: 18 });
}

// Lista à esquerda, mapa e detalhes à direita.
function listaComMapa({ linhas, rotulo, vazio, mostra }) {
  if (!linhas.length) return h("p", { class: "vazio" }, vazio);
  const texto = h("div", { class: "texto" });
  const noMapa = h("div", { class: "mapa" });
  const lista = h("div", { class: "lista" });
  let escolha = 0;
  async function abre(ev, botao) {
    const minha = ++escolha;
    lista.querySelectorAll("button").forEach((b) => b.setAttribute("aria-pressed", String(b === botao)));
    texto.replaceChildren(h("p", { class: "suave" }, "Carregando..."));
    const { data, error } = await banco.from("eventos").select("dados").eq("id", ev.id).single();
    if (minha !== escolha || !noMapa.isConnected) return;
    if (error) return texto.replaceChildren(falha(error));
    texto.replaceChildren(...mostra(ev, data.dados, criaMapa(noMapa)));
  }
  lista.append(...linhas.map((ev) => {
    const b = h("button", { type: "button", "aria-pressed": "false" }, rotulo(ev));
    b.addEventListener("click", () => abre(ev, b));
    return b;
  }));
  queueMicrotask(() => abre(linhas[0], lista.firstElementChild));
  return h("div", { class: "mapa-lista" }, lista, h("section", { class: "detalhe" }, noMapa, texto));
}

const ficha = (pares) => h("dl", null, pares.filter(([, v]) => v !== null && v !== undefined && v !== "")
  .map(([t, v]) => h("div", null, h("dt", null, t), h("dd", null, v))));

function mostraVoo(ev, d, mapa) {
  const trajeto = (d.trajeto || (d.local ? [d.local] : [])).filter((p) => ehPonto(p, 0));
  const terminou = ev.tipo === "voo_fim";
  desenha(mapa, trajeto.map((p) => [p[0], p[1]]), "#bdd016");
  return [h("h2", null, `${semVoo(ev) ? "Acionamento sem voo" : "Voo"} de ${quando(ev.inicio || ev.ocorreu_em)}`),
    ficha([["Operador", quemTexto(ev)], ["Drone", ev.drone], ["Aparelho", ev.aparelho],
      ["Duração", terminou ? duracao(d.duracao_s) : "Fim ainda não recebido"],
      ["Distância", terminou && trajeto.length ? metros(d.distancia_m) : null],
      ["Altura máxima", terminou && trajeto.length ? `${num(d.altura_max_m, 1)} m` : null],
      ["Modos de voo", (d.modos || []).map((m) => m[1]).join(", ")]]),
    trajeto.length ? "" : h("p", { class: "suave" }, "Sem posição de GPS: altura, distância e trajeto não foram medidos."),
    d.conexao_perdida ? h("p", { class: "situacao-ruim" }, "A conexão com o drone caiu antes do fim do voo. O trajeto vai até esse ponto.") : ""];
}

function voos(area) {
  let mostraParados = false;
  return secaoListada(area, "Voos", {
    tipos: ["voo_inicio", "voo_fim"],
    monta: (l) => {
      const caixa = h("div");
      const comFim = new Set(l.filter((e) => e.tipo === "voo_fim").map((e) => e.voo_id));
      const todos = l.filter((e) => e.tipo === "voo_fim" || !comFim.has(e.voo_id));
      const parados = todos.filter(semVoo).length;
      const pinta = () => caixa.replaceChildren(
        parados ? h("button", { class: "antes", type: "button", onclick: () => { mostraParados = !mostraParados; pinta(); } },
          mostraParados ? "Ocultar acionamentos sem voo" : `Mostrar acionamentos sem voo (${num(parados)})`) : "",
        listaComMapa({
          linhas: mostraParados ? todos : todos.filter((e) => !semVoo(e)),
          vazio: "Nenhum voo no período.",
          rotulo: (ev) => [h("strong", null, quando(ev.inicio || ev.ocorreu_em)), h("span", null, quemTexto(ev)),
            h("span", { class: "suave" }, ev.tipo !== "voo_fim" ? "Fim ainda não recebido"
              : semVoo(ev) ? `Sem voo, motores armados por ${duracao(ev.duracao_s)}` : `${duracao(ev.duracao_s)}, ${metros(ev.distancia_m)}`)],
          mostra: mostraVoo,
        }));
      pinta();
      return caixa;
    },
  });
}

const missoes = (area) => secaoListada(area, "Missões e mapeamentos", {
  tipos: ["missao_enviada"],
  monta: (l) => listaComMapa({
    linhas: l, vazio: "Nenhuma missão enviada no período.",
    rotulo: (ev) => [h("strong", null, quando(ev.ocorreu_em)), h("span", null, quemTexto(ev)), h("span", { class: "suave" }, ev.drone || "")],
    mostra: (ev, d, mapa) => {
      // Comandos de navegação (16 a 95) formam a rota; posições de câmera e afins ficam de fora.
      const rota = (d.itens || []).filter((i) => ehPonto(i, 1) && i[0] >= 16 && i[0] <= 95);
      const pontos = rota.map((i) => [i[1], i[2]]);
      desenha(mapa, pontos, "#ffa94d");
      let total = 0;
      for (let i = 1; i < pontos.length; i++) total += L.latLng(pontos[i - 1]).distanceTo(pontos[i]);
      const alturas = rota.map((i) => i[3]).filter((a) => Number.isFinite(a) && a > 0);
      return [h("h2", null, `Missão de ${quando(ev.ocorreu_em)}`),
        ficha([["Enviada por", quemTexto(ev)], ["Drone", ev.drone], ["Aparelho", ev.aparelho], ["Pontos da rota", num(pontos.length)],
          ["Comandos no total", num((d.itens || []).length)], ["Comprimento da rota", metros(total)],
          ["Maior altura", alturas.length ? `${num(alturas.reduce((a, b) => Math.max(a, b)), 1)} m` : null]])];
    },
  }),
});

async function chamaEquipe(corpo) {
  const { error } = await banco.functions.invoke("equipe", { body: corpo });
  if (!error) return null;
  try { return (await error.context.json()).erro || "Não foi possível concluir."; } catch { return "Sem conexão. Tente de novo."; }
}

async function carregaEquipe() {
  const { data, error } = await banco.from("equipe").select("email,user_id,nome,papel,ativo").order("nome");
  if (error) throw error;
  equipe = data;
}

function pedeSenha(pessoa, feito) {
  const erro = h("p", { class: "erro", role: "alert" });
  const caixa = h("dialog", null, h("form", { onsubmit: async (e) => {
    e.preventDefault();
    const falhou = await chamaEquipe({ acao: "senha", email: pessoa.email, senha: e.target.senha.value });
    if (falhou) { erro.textContent = falhou; return; }
    caixa.close(); feito();
  } }, h("h2", null, `Nova senha de ${pessoa.nome || pessoa.email}`),
    h("label", null, "Senha (8 caracteres ou mais)", h("input", { name: "senha", type: "password", minlength: 8, maxlength: 72, required: true, autocomplete: "new-password" })),
    erro, h("div", { class: "acoes" }, h("button", { class: "principal", type: "submit" }, "Salvar senha"),
      h("button", { type: "button", onclick: () => caixa.close() }, "Cancelar"))));
  caixa.addEventListener("close", () => caixa.remove());
  document.body.append(caixa);
  caixa.showModal();
}

function secaoEquipe(area) {
  const aviso = h("p", { role: "status" });
  const corpo = h("div");
  const diz = (texto, ruim) => { aviso.textContent = texto; aviso.className = ruim ? "erro" : "situacao-ok"; };
  async function atualiza() {
    await carregaEquipe();
    corpo.replaceChildren(tabela(["Nome", "E-mail", "Acesso", ""], equipe.map((p) => h("tr", null,
      h("td", null, p.nome), h("td", null, p.email),
      h("td", null, p.papel === "admin" ? "Administrador: vê o painel" : p.ativo ? "Usa o app" : h("span", { class: "situacao-ruim" }, "Desativado")),
      h("td", null, p.papel === "admin" ? "" : h("div", { class: "acoes" },
        h("button", { type: "button", onclick: async (e) => {
          e.currentTarget.disabled = true;
          const erro = await chamaEquipe({ acao: p.ativo ? "desativar" : "ativar", email: p.email });
          diz(erro || (p.ativo ? "Acesso desativado." : "Acesso ativado."), erro);
          await atualiza();
        } }, p.ativo ? "Desativar" : "Ativar"),
        h("button", { type: "button", onclick: () => pedeSenha(p, () => diz("Senha trocada.")) }, "Trocar senha"))))), ""));
  }
  const form = h("form", { class: "equipe-form", onsubmit: async (e) => {
    e.preventDefault();
    const botao = form.querySelector("button");
    botao.disabled = true;
    const erro = await chamaEquipe({ acao: "criar", nome: form.nome.value, email: form.email.value, senha: form.senha.value });
    botao.disabled = false;
    diz(erro || "Funcionário adicionado. Passe o e-mail e a senha para ele entrar no app.", erro);
    if (!erro) { form.reset(); await atualiza(); }
  } }, h("h2", null, "Adicionar funcionário"),
    h("p", { class: "suave" }, "Um acesso por pessoa. Com conta compartilhada não dá para saber quem fez o quê."),
    h("label", null, "Nome", h("input", { name: "nome", required: true, maxlength: 120, autocomplete: "off" })),
    h("label", null, "E-mail", h("input", { name: "email", type: "email", required: true, autocomplete: "off" })),
    h("label", null, "Senha inicial (8 ou mais)", h("input", { name: "senha", type: "password", minlength: 8, maxlength: 72, required: true, autocomplete: "new-password" })),
    h("button", { class: "principal", type: "submit" }, "Adicionar"));
  area.append(h("div", { class: "topo" }, h("h1", null, "Equipe")), form, aviso, corpo);
  return atualiza();
}

const SECOES = {
  hoje: ["Hoje", resumo], atividade: ["Atividade", atividade], voos: ["Voos", voos], missoes: ["Missões", missoes],
  configuracoes: ["Configurações", configuracoes], logs: ["Logs", logs], equipe: ["Equipe", secaoEquipe],
};

async function abreSecao() {
  const nome = SECOES[location.hash.slice(1)] ? location.hash.slice(1) : "hoje";
  const meu = ++pedidoAtual;
  if (mapaAtual) { mapaAtual.remove(); mapaAtual = null; }
  $("menu").replaceChildren(...Object.entries(SECOES).map(([id, [titulo]]) =>
    h("a", { href: `#${id}`, "aria-current": id === nome ? "page" : null }, titulo)));
  const atual = $("menu").querySelector("[aria-current]");
  $("menu").scrollLeft = atual.offsetLeft - ($("menu").clientWidth - atual.offsetWidth) / 2;
  const area = h("div");
  $("conteudo").replaceChildren(h("p", { class: "suave" }, "Carregando..."));
  try {
    const pronto = SECOES[nome][1](area);
    if (nome !== "hoje") $("conteudo").replaceChildren(area);
    await pronto;
  } catch (erro) { area.replaceChildren(falha(erro)); }
  if (meu === pedidoAtual && !area.isConnected) $("conteudo").replaceChildren(area);
}

// --- Entrada ----------------------------------------------------------------

function mostraForm(id) {
  for (const form of $("entrada").querySelectorAll("form")) form.hidden = form.id !== id;
  for (const aviso of $(id).querySelectorAll(".erro, .feito")) aviso.textContent = "";
  $(id).querySelector("input")?.focus();
}

function mostraEntrada(erro, form = "form-entrar") {
  $("painel").hidden = true;
  $("entrada").hidden = false;
  $("conteudo").replaceChildren();
  mostraForm(form);
  $(form).querySelector(".erro").textContent = erro || "";
}

// Devolve a mensagem de erro, ou nada se a senha foi trocada.
async function salvaSenha(senha, repete) {
  if (senha !== repete) return "As duas senhas não são iguais.";
  if (senha.length < 8) return "A senha precisa ter 8 caracteres ou mais.";
  const { error } = await banco.auth.updateUser({ password: senha });
  if (!error) return null;
  console.error(error);
  return {
    same_password: "A nova senha precisa ser diferente da atual.",
    weak_password: "Senha fraca. Use letras, números e símbolos.",
    reauthentication_needed: "Por segurança, saia, entre de novo e troque a senha logo em seguida.",
    session_not_found: "O acesso expirou. Peça outro link em “Esqueci minha senha”.",
  }[error.code] || "Não foi possível trocar a senha. Tente de novo.";
}

async function abrePainel(sessao, depoisDeTrocarSenha) {
  try { await carregaEquipe(); } catch (e) { console.error(e); return mostraEntrada("Sem conexão com o servidor. Tente de novo."); }
  // Quem não é administrador recebe uma lista vazia do banco.
  if (!equipe.length) {
    await banco.auth.signOut({ scope: "local" });
    return mostraEntrada(depoisDeTrocarSenha ? "Senha trocada. Use a senha nova no app RB Rota." : "Esta conta não tem acesso ao painel.");
  }
  $("entrada").hidden = true;
  $("painel").hidden = false;
  $("conta-email").textContent = sessao.user.email;
  await abreSecao();
}

for (const botao of $("entrada").querySelectorAll("[data-ir]")) {
  botao.addEventListener("click", () => {
    const email = botao.closest("form").email?.value;
    mostraForm(botao.dataset.ir);
    if (email && $(botao.dataset.ir).email && !$(botao.dataset.ir).email.value) $(botao.dataset.ir).email.value = email;
  });
}

$("form-entrar").addEventListener("submit", async (e) => {
  e.preventDefault();
  const form = e.target;
  const botao = form.querySelector("button");
  botao.disabled = true;
  $("erro-entrar").textContent = "";
  const { data, error } = await banco.auth.signInWithPassword({ email: form.email.value.trim(), password: form.senha.value });
  form.senha.value = "";
  if (error) $("erro-entrar").textContent = error.status === 400 ? "E-mail ou senha incorretos." : "Não foi possível entrar. Tente de novo em instantes.";
  else await abrePainel(data.session);
  botao.disabled = false;
});

$("form-esqueci").addEventListener("submit", async (e) => {
  e.preventDefault();
  const form = e.target;
  const botao = form.querySelector("button");
  const [erro, feito] = [form.querySelector(".erro"), form.querySelector(".feito")];
  erro.textContent = feito.textContent = "";
  botao.disabled = true;
  const { error } = await banco.auth.resetPasswordForEmail(form.email.value.trim(), { redirectTo: location.origin + location.pathname });
  botao.disabled = false;
  if (error) {
    console.error(error);
    erro.textContent = error.code === "over_email_send_rate_limit" || error.status === 429
      ? "Muitos pedidos seguidos. Espere uma hora e tente de novo."
      : "Não foi possível enviar o e-mail agora. Tente de novo mais tarde.";
    return;
  }
  // A mesma resposta para qualquer e-mail: não revela quem tem acesso.
  feito.textContent = "Pronto. Se esse e-mail tiver acesso, o link chega em alguns minutos. Veja também a caixa de spam.";
});

$("form-nova-senha").addEventListener("submit", async (e) => {
  e.preventDefault();
  const form = e.target;
  const botao = form.querySelector("button");
  botao.disabled = true;
  const erro = await salvaSenha(form.senha.value, form.repete.value);
  botao.disabled = false;
  if (erro) { form.querySelector(".erro").textContent = erro; return; }
  form.reset();
  const { data } = await banco.auth.getSession();
  await abrePainel(data.session, true);
});

$("trocar-senha").addEventListener("click", () => {
  const erro = h("p", { class: "erro", role: "alert" });
  const caixa = h("dialog", null, h("form", { onsubmit: async (e) => {
    e.preventDefault();
    const form = e.target;
    form.querySelector("button").disabled = true;
    const falhou = await salvaSenha(form.senha.value, form.repete.value);
    form.querySelector("button").disabled = false;
    if (falhou) { erro.textContent = falhou; return; }
    form.replaceChildren(h("h2", null, "Senha trocada"), h("p", null, "Use a senha nova da próxima vez que entrar."),
      h("div", { class: "acoes" }, h("button", { class: "principal", type: "button", onclick: () => caixa.close() }, "Fechar")));
  } }, h("h2", null, "Trocar minha senha"),
    h("label", null, "Nova senha (8 caracteres ou mais)", h("input", { name: "senha", type: "password", minlength: 8, maxlength: 72, required: true, autocomplete: "new-password" })),
    h("label", null, "Repita a nova senha", h("input", { name: "repete", type: "password", minlength: 8, maxlength: 72, required: true, autocomplete: "new-password" })),
    erro, h("div", { class: "acoes" }, h("button", { class: "principal", type: "submit" }, "Salvar senha"),
      h("button", { type: "button", onclick: () => caixa.close() }, "Cancelar"))));
  caixa.addEventListener("close", () => caixa.remove());
  document.body.append(caixa);
  caixa.showModal();
});

$("sair").addEventListener("click", async () => { equipe = []; mostraEntrada(); await banco.auth.signOut({ scope: "local" }); });
addEventListener("hashchange", () => { if (!$("painel").hidden) abreSecao(); });

banco.auth.onAuthStateChange((evento) => { if (evento === "SIGNED_OUT" && !$("painel").hidden) mostraEntrada("Sua sessão terminou. Entre de novo."); });
banco.auth.getSession().then(({ data }) => {
  if (VEIO_RECUPERAR || ERRO_NO_LINK) history.replaceState(null, "", location.pathname + location.search);
  if (ERRO_NO_LINK) return mostraEntrada("O link de troca de senha expirou ou já foi usado. Peça outro em “Esqueci minha senha”.");
  if (VEIO_RECUPERAR && data.session) { $("painel").hidden = true; $("entrada").hidden = false; return mostraForm("form-nova-senha"); }
  return data.session ? abrePainel(data.session) : mostraEntrada();
});
