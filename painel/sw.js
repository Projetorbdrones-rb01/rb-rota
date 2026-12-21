"use strict";
// Guarda só as telas do painel, para o app abrir com internet ruim.
// Os registros (Supabase) e os mapas nunca passam por aqui nem ficam no aparelho.
const GUARDADO = "painel-telas-1";

self.addEventListener("install", () => self.skipWaiting());
self.addEventListener("activate", (e) => e.waitUntil((async () => {
  for (const nome of await caches.keys()) if (nome !== GUARDADO) await caches.delete(nome);
  await self.clients.claim();
})()));

self.addEventListener("fetch", (e) => {
  if (e.request.method !== "GET" || new URL(e.request.url).origin !== self.location.origin) return;
  // Internet primeiro: quem abre o app recebe sempre a versão mais nova.
  e.respondWith((async () => {
    const guardado = await caches.open(GUARDADO);
    try {
      const resposta = await fetch(e.request);
      if (resposta.ok) await guardado.put(e.request, resposta.clone());
      return resposta;
    } catch (erro) {
      const antigo = await guardado.match(e.request, { ignoreSearch: true });
      if (antigo) return antigo;
      throw erro;
    }
  })());
});
