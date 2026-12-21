-- RB Rota: registro interno de uso.
-- Regra geral: quem é da equipe só ENVIA registros; só o papel "admin" LÊ.

create schema if not exists privado;
revoke all on schema privado from public, anon, authenticated;
grant usage on schema privado to authenticated;

-- Pessoas autorizadas ---------------------------------------------------------
create table public.equipe (
    email      text primary key check (email = lower(email) and length(email) between 5 and 200),
    user_id    uuid unique references auth.users (id) on delete set null,
    nome       text not null default '' check (length(nome) <= 120),
    papel      text not null default 'operador' check (papel in ('admin', 'operador')),
    ativo      boolean not null default true,
    criado_em  timestamptz not null default now()
);

-- Troque pelo e-mail de quem administra. O e-mail real não fica neste repositório público.
insert into public.equipe (email, nome, papel)
values ('admin@exemplo.com.br', 'Administrador', 'admin');

-- Só entra no sistema quem já está na lista da equipe.
create function privado.barra_cadastro_desconhecido() returns trigger
language plpgsql security definer set search_path = '' as $$
begin
    if new.email is null
       or not exists (select 1 from public.equipe e where e.email = lower(new.email) and e.ativo) then
        raise exception 'E-mail não autorizado' using errcode = '42501';
    end if;
    return new;
end $$;

create function privado.vincula_usuario() returns trigger
language plpgsql security definer set search_path = '' as $$
begin
    update public.equipe set user_id = new.id where email = lower(new.email);
    return new;
end $$;

create trigger rb_barra_cadastro before insert on auth.users
    for each row execute function privado.barra_cadastro_desconhecido();
create trigger rb_vincula_usuario after insert on auth.users
    for each row execute function privado.vincula_usuario();

create function privado.eh_membro() returns boolean
language sql stable security definer set search_path = '' as $$
    select exists (select 1 from public.equipe e where e.user_id = (select auth.uid()) and e.ativo)
$$;

create function privado.eh_admin() returns boolean
language sql stable security definer set search_path = '' as $$
    select exists (select 1 from public.equipe e
                   where e.user_id = (select auth.uid()) and e.ativo and e.papel = 'admin')
$$;

revoke all on all functions in schema privado from public, anon, authenticated;
grant execute on function privado.eh_membro(), privado.eh_admin() to authenticated;

-- Registros -------------------------------------------------------------------
create table public.eventos (
    id          uuid primary key,
    user_id     uuid not null default auth.uid() references auth.users (id),
    tipo        text not null check (tipo in (
                    'login', 'logout', 'app_aberto',
                    'drone_conectado', 'drone_desconectado',
                    'missao_enviada', 'missao_apagada', 'cerca_enviada',
                    'voo_inicio', 'voo_fim',
                    'parametros_alterados', 'comando',
                    'log_enviado', 'log_nao_enviado')),
    ocorreu_em  timestamptz not null,
    recebido_em timestamptz not null default now(),
    sem_login   boolean not null default false,
    voo_id      uuid,
    drone       text check (length(drone) <= 120),
    aparelho    text check (length(aparelho) <= 160),
    versao_app  text check (length(versao_app) <= 60),
    dados       jsonb not null default '{}'::jsonb
                check (jsonb_typeof(dados) = 'object' and octet_length(dados::text) <= 2000000)
);

comment on column public.eventos.sem_login is
    'Registro feito sem ninguém logado; user_id é de quem fez login depois e enviou.';

create index eventos_ocorreu_idx on public.eventos (ocorreu_em desc);
create index eventos_tipo_idx on public.eventos (tipo, ocorreu_em desc);
create index eventos_user_idx on public.eventos (user_id, ocorreu_em desc);

-- Permissões ------------------------------------------------------------------
alter table public.equipe enable row level security;
alter table public.eventos enable row level security;

revoke all on public.equipe, public.eventos from anon, authenticated;
grant select on public.equipe to authenticated;
grant select on public.eventos to authenticated;
-- Colunas de servidor (user_id, recebido_em) não podem ser informadas pelo app.
grant insert (id, tipo, ocorreu_em, sem_login, voo_id, drone, aparelho, versao_app, dados)
    on public.eventos to authenticated;

create policy "admin le a equipe" on public.equipe for select to authenticated
    using ((select privado.eh_admin()));
create policy "admin le os registros" on public.eventos for select to authenticated
    using ((select privado.eh_admin()));
create policy "equipe envia registros proprios" on public.eventos for insert to authenticated
    with check (user_id = (select auth.uid()) and (select privado.eh_membro()));

-- Arquivos de log -------------------------------------------------------------
insert into storage.buckets (id, name, public, file_size_limit)
values ('logs', 'logs', false, 50 * 1024 * 1024);

create policy "equipe envia logs na propria pasta" on storage.objects for insert to authenticated
    with check (bucket_id = 'logs'
                and (storage.foldername(name))[1] = (select auth.uid())::text
                and (select privado.eh_membro()));
create policy "admin baixa logs" on storage.objects for select to authenticated
    using (bucket_id = 'logs' and (select privado.eh_admin()));
create policy "admin apaga logs" on storage.objects for delete to authenticated
    using (bucket_id = 'logs' and (select privado.eh_admin()));
