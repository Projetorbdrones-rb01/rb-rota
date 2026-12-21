// RB Rota: o administrador cria, desativa e troca a senha de funcionários.
import { createClient } from "npm:@supabase/supabase-js@2";

const ORIGEM = "https://projetorbdrones-rb01.github.io";
const cors = {
  "Access-Control-Allow-Origin": ORIGEM,
  "Access-Control-Allow-Headers": "authorization, x-client-info, apikey, content-type",
  "Access-Control-Allow-Methods": "POST, OPTIONS",
  "Vary": "Origin",
};
const resposta = (status: number, corpo: unknown) =>
  new Response(JSON.stringify(corpo), { status, headers: { ...cors, "Content-Type": "application/json" } });

Deno.serve(async (req: Request) => {
  if (req.method === "OPTIONS") return new Response(null, { headers: cors });
  if (req.method !== "POST") return resposta(405, { erro: "Método não aceito." });

  const servico = createClient(Deno.env.get("SUPABASE_URL")!, Deno.env.get("SUPABASE_SERVICE_ROLE_KEY")!, {
    auth: { persistSession: false, autoRefreshToken: false },
  });

  // Quem está chamando? Só administrador ativo passa daqui.
  const token = (req.headers.get("Authorization") ?? "").replace(/^Bearer\s+/i, "");
  const { data: quem, error: erroQuem } = await servico.auth.getUser(token);
  if (erroQuem || !quem.user) return resposta(401, { erro: "Entre novamente." });
  const { data: chefe } = await servico.from("equipe").select("email")
    .eq("user_id", quem.user.id).eq("papel", "admin").eq("ativo", true).maybeSingle();
  if (!chefe) return resposta(403, { erro: "Sem permissão." });

  let corpo: Record<string, unknown>;
  try { corpo = await req.json(); } catch { return resposta(400, { erro: "Pedido inválido." }); }
  const acao = String(corpo.acao ?? "");
  const email = String(corpo.email ?? "").trim().toLowerCase();
  const senha = String(corpo.senha ?? "");
  const nome = String(corpo.nome ?? "").trim().slice(0, 120);
  if (!/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(email) || email.length > 200) return resposta(400, { erro: "E-mail inválido." });
  const senhaRuim = senha.length < 8 || senha.length > 72;

  const { data: pessoa } = await servico.from("equipe").select("email,user_id,papel").eq("email", email).maybeSingle();

  if (acao === "criar") {
    if (senhaRuim) return resposta(400, { erro: "A senha precisa ter de 8 a 72 caracteres." });
    if (pessoa?.user_id) return resposta(409, { erro: "Esse e-mail já está na equipe." });
    if (!pessoa) {
      const { error } = await servico.from("equipe").insert({ email, nome, papel: "operador" });
      if (error) return resposta(500, { erro: "Não foi possível salvar." });
    }
    const { error } = await servico.auth.admin.createUser({ email, password: senha, email_confirm: true });
    if (error) {
      if (!pessoa) await servico.from("equipe").delete().eq("email", email);
      return resposta(400, { erro: "Não foi possível criar o acesso: " + error.message });
    }
    return resposta(200, { ok: true });
  }

  if (!pessoa?.user_id) return resposta(404, { erro: "Pessoa não encontrada." });
  if (pessoa.papel === "admin") return resposta(400, { erro: "O acesso do administrador não é alterado por aqui." });

  if (acao === "ativar" || acao === "desativar") {
    const ativo = acao === "ativar";
    const { error } = await servico.from("equipe").update({ ativo }).eq("email", email);
    if (error) return resposta(500, { erro: "Não foi possível salvar." });
    const { error: erroBan } = await servico.auth.admin.updateUserById(pessoa.user_id, { ban_duration: ativo ? "none" : "876000h" });
    if (erroBan) return resposta(500, { erro: "O envio foi ajustado, mas o login não. Tente de novo." });
    return resposta(200, { ok: true });
  }

  if (acao === "senha") {
    if (senhaRuim) return resposta(400, { erro: "A senha precisa ter de 8 a 72 caracteres." });
    const { error } = await servico.auth.admin.updateUserById(pessoa.user_id, { password: senha });
    if (error) return resposta(400, { erro: "Não foi possível trocar a senha: " + error.message });
    return resposta(200, { ok: true });
  }

  return resposta(400, { erro: "Ação desconhecida." });
});
