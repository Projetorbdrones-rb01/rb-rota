#pragma once

// Endereco do registro interno da RB Drones (Supabase).
// A chave abaixo e a chave PUBLICA: sozinha ela nao le nem grava nada,
// porque o banco exige login de alguem da equipe (ver banco/001_registro_interno.sql).
// Nunca coloque aqui a chave "secret" ou "service_role".
namespace RBConfig {
inline constexpr const char *kEndereco = "https://gtjuoumxwvngpkmyjqyq.supabase.co";
inline constexpr const char *kChavePublica = "sb_publishable_e4QJ6maqbiVkqPwtnIJCdQ_4pBpP35w";
}
