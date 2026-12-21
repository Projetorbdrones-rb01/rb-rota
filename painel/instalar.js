"use strict";
// Convite para instalar o painel como app. Aparece só no celular e só se ainda não estiver instalado.
(() => {
  if ("serviceWorker" in navigator) navigator.serviceWorker.register("sw.js").catch(console.error);

  const barra = document.getElementById("instalar");
  const sim = document.getElementById("instalar-sim");
  const instalado = matchMedia("(display-mode: standalone)").matches || navigator.standalone === true;
  const celular = matchMedia("(pointer: coarse)").matches;
  const iphone = /iPhone|iPad|iPod/.test(navigator.userAgent) || (navigator.platform === "MacIntel" && navigator.maxTouchPoints > 1);
  const lembra = { le: () => { try { return localStorage.getItem("instalar") === "nao"; } catch { return false; } },
    grava: () => { try { localStorage.setItem("instalar", "nao"); } catch { /* sem armazenamento: só esconde agora */ } } };
  let convite = null;

  function mostra(texto, comBotao) {
    if (instalado || !celular || lembra.le()) return;
    document.getElementById("instalar-texto").textContent = texto;
    sim.hidden = !comBotao;
    barra.hidden = false;
  }

  addEventListener("beforeinstallprompt", (e) => {
    e.preventDefault();
    convite = e;
    mostra("Instale o painel como app neste celular.", true);
  });
  if (iphone) mostra("Para instalar como app: abra no Safari, toque em Compartilhar e em “Adicionar à Tela de Início”.", false);

  sim.addEventListener("click", async () => {
    if (!convite) return;
    barra.hidden = true;
    await convite.prompt();
    convite = null;
  });
  document.getElementById("instalar-nao").addEventListener("click", () => { barra.hidden = true; lembra.grava(); });
  addEventListener("appinstalled", () => { barra.hidden = true; });
})();
