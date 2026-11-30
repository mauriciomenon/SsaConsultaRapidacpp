-- config/schema_optimized.sql
-- Schema otimizado para o banco de dados SSA_Consulta_Rapida
-- Remove duplicações e padroniza estrutura mantendo compatibilidade

CREATE TABLE IF NOT EXISTS ssa_table (
    -- Chave primária
    id INTEGER PRIMARY KEY AUTOINCREMENT,

    -- Identificadores e Status (CONSOLIDADO)
    numero_ssa TEXT,
    situacao TEXT,
    derivada_de TEXT,

    -- Localização (CONSOLIDADO)
    localizacao_codigo TEXT,
    descricao_localizacao TEXT,
    equipamento TEXT,

    -- Datas e Cronometragem (CONSOLIDADO)
    semana_cadastro INTEGER,
    data_cadastro TEXT,      -- Formato: DD/MM/AAAA HH:MM:SS ou YYYY-MM-DD HH:MM:SS

    -- Descrições (CONSOLIDADO)
    descricao_ssa TEXT,
    descricao_execucao TEXT,

    -- Setores e Pessoas (CONSOLIDADO)
    setor_emissor TEXT,
    setor_executor TEXT,
    solicitante TEXT,
    responsavel_programacao TEXT,
    responsavel_execucao TEXT,

    -- Serviços e Origem (CONSOLIDADO)
    servico_origem TEXT,
    sistema_origem TEXT,
    arquivo_origem TEXT,
    data_planilha TEXT,

    -- Prioridades (CONSOLIDADO)
    grau_prioridade_emissao TEXT,
    grau_prioridade_planejamento TEXT,

    -- Flags e Características
    execucao_simples TEXT,

    -- Programação
    semana_programada INTEGER,

    -- Prazos e Tempo
    prazo_limite TEXT,
    status_execucao_prazo TEXT,
    tempo_disponivel TEXT,
    data_limite TEXT,
    tempo_excedido TEXT,
    desde TEXT,
    tempo_total TEXT,
    desde_1 TEXT,
    total_tempo_tpe_planejado TEXT,
    total_tempo_tex_planejado TEXT,
    total_tempo_tpo_planejado TEXT,
    total_horas_programadas TEXT,
    total_tempo_tpe_executada TEXT,

    -- Execução
    semana_executada INTEGER,
    num_reprogramacoes INTEGER,
    execucao_parcial TEXT,
    anomalia TEXT,

    -- Campos adicionais encontrados nos arquivos Excel
    registros_espera TEXT,
    num_reprobaciones INTEGER,
    situacao_espera TEXT,
    numero_desvios INTEGER,
    ate TEXT,
    justificativa TEXT,
    total_tempo_tex_executada TEXT,
    parciais TEXT,
    situacao_da_parcial TEXT,
    ate_1 TEXT,
    ate_2 TEXT,
    desde_2 TEXT,
    total_tempo_tpo_executada TEXT,
    atividade_especial TEXT,
    equipamento_retirado TEXT,
    sn_retirado TEXT,
    destino TEXT,
    equipamento_instalado TEXT,
    sn_instalado TEXT,
    sn_extra TEXT,
    origem TEXT,
    desativacao_da_localizacao TEXT,
    instalacao_estimada TEXT,
    executado TEXT,
    concluido TEXT,
    data_inicio_programada TEXT,
    data_programacao TEXT,
    data_inicio_reprogramada TEXT,
    data_reprogramacao TEXT,
    situacao_reprogramacao TEXT,
    total_de_reprogramacoes INTEGER,
    situacao_de_desvio TEXT,
    numero_ssa_relacionada_1 TEXT,
    numero_ssa_relacionada_2 TEXT,
    numero_ssa_relacionada_3 TEXT,
    setor_emissor_relacionado_1 TEXT,
    setor_emissor_relacionado_2 TEXT,
    setor_executor_relacionado_1 TEXT,
    setor_executor_relacionado_2 TEXT,
    situacao_relacionada_1 TEXT,
    situacao_relacionada_2 TEXT,
    relacao TEXT

    -- REMOVIDAS as seguintes colunas duplicadas:
    -- "Número da SSA" (migrado para numero_ssa)
    -- "Semana de Cadastro" (migrado para semana_cadastro)  
    -- "Descrição Execução" (migrado para descricao_execucao)
    -- "Responsável na Programação" (migrado para responsavel_programacao)
    -- "Responsável na Execução" (migrado para responsavel_execucao)
    -- "Grau de Prioridade Emissão" (migrado para grau_prioridade_emissao)
    -- "Grau de Prioridade Planejamento" (migrado para grau_prioridade_planejamento)
);

-- Eventos hierarquicos de relatorios (desvios, reprogramacoes e parciais).
-- Variantes de payload sao preservadas para evitar sobrescrita silenciosa.
CREATE TABLE IF NOT EXISTS ssa_event_records (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    numero_ssa TEXT NOT NULL,
    record_type TEXT NOT NULL,
    record_order INTEGER NOT NULL CHECK (record_order > 0),
    record_label TEXT NOT NULL,
    payload_json TEXT NOT NULL,
    arquivo_origem TEXT NOT NULL,
    data_planilha TEXT,
    data_arquivo_origem TEXT,
    source_sheet TEXT NOT NULL,
    source_row INTEGER NOT NULL CHECK (source_row > 0),
    UNIQUE (numero_ssa, record_type, record_order, payload_json)
);
CREATE INDEX IF NOT EXISTS idx_ssa_event_records_lookup
    ON ssa_event_records (numero_ssa, record_type, record_order);

-- Índices para melhorar performance de consultas
CREATE INDEX IF NOT EXISTS idx_numero_ssa ON ssa_table (numero_ssa);
CREATE INDEX IF NOT EXISTS idx_situacao ON ssa_table (situacao);
CREATE INDEX IF NOT EXISTS idx_setor_executor ON ssa_table (setor_executor);
CREATE INDEX IF NOT EXISTS idx_setor_emissor ON ssa_table (setor_emissor);
CREATE INDEX IF NOT EXISTS idx_semana_cadastro ON ssa_table (semana_cadastro);
CREATE INDEX IF NOT EXISTS idx_semana_programada ON ssa_table (semana_programada);
CREATE INDEX IF NOT EXISTS idx_semana_executada ON ssa_table (semana_executada);
CREATE INDEX IF NOT EXISTS idx_data_cadastro ON ssa_table (data_cadastro);
CREATE INDEX IF NOT EXISTS idx_localizacao_codigo ON ssa_table (localizacao_codigo);

-- Índices compostos para consultas complexas
CREATE INDEX IF NOT EXISTS idx_numero_ssa_situacao ON ssa_table (numero_ssa, situacao);
CREATE INDEX IF NOT EXISTS idx_setor_executor_semana ON ssa_table (setor_executor, semana_cadastro);
CREATE INDEX IF NOT EXISTS idx_situacao_semana ON ssa_table (situacao, semana_cadastro);
-- Parcial e cobrindo: leituras do sync de derivadas (WHERE derivada_de IS NOT NULL).
CREATE INDEX IF NOT EXISTS idx_derivada_de_not_null ON ssa_table (derivada_de, numero_ssa) WHERE derivada_de IS NOT NULL;

-- Compatibilidade retroativa: alias legada 'ssas' para leitura
-- Algumas rotinas de teste/legado ainda consultam a tabela 'ssas'.
-- Criamos uma VIEW para manter compatibilidade sem duplicar dados.
CREATE VIEW IF NOT EXISTS ssas AS SELECT * FROM ssa_table;
-- View legada adicional para testes antigos que referenciam 'ssa_chamados'
CREATE VIEW IF NOT EXISTS ssa_chamados AS SELECT * FROM ssa_table;

-- Objetos comuns ao app C++ (mesmo texto de armazenamento/ssa_table_parity.py).
CREATE UNIQUE INDEX IF NOT EXISTS "ux_ssa_table_numero_ssa" ON "ssa_table" ("numero_ssa");
CREATE INDEX IF NOT EXISTS "idx_ssa_table_import_dirty_canonical" ON "ssa_table" ("numero_ssa") WHERE ("numero_ssa" IS NULL OR TYPEOF("numero_ssa") <> 'text' OR INSTR("numero_ssa", CHAR(0)) <> 0 OR "numero_ssa" NOT GLOB '[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]') OR ("derivada_de" IS NOT NULL AND (TYPEOF("derivada_de") <> 'text' OR INSTR("derivada_de", CHAR(0)) <> 0 OR ("derivada_de" <> '' AND "derivada_de" NOT GLOB '[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]'))) OR ("numero_ssa_relacionada_1" IS NOT NULL AND (TYPEOF("numero_ssa_relacionada_1") <> 'text' OR INSTR("numero_ssa_relacionada_1", CHAR(0)) <> 0 OR ("numero_ssa_relacionada_1" <> '' AND "numero_ssa_relacionada_1" NOT GLOB '[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]'))) OR ("numero_ssa_relacionada_2" IS NOT NULL AND (TYPEOF("numero_ssa_relacionada_2") <> 'text' OR INSTR("numero_ssa_relacionada_2", CHAR(0)) <> 0 OR ("numero_ssa_relacionada_2" <> '' AND "numero_ssa_relacionada_2" NOT GLOB '[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]'))) OR ("numero_ssa_relacionada_3" IS NOT NULL AND (TYPEOF("numero_ssa_relacionada_3") <> 'text' OR INSTR("numero_ssa_relacionada_3", CHAR(0)) <> 0 OR ("numero_ssa_relacionada_3" <> '' AND "numero_ssa_relacionada_3" NOT GLOB '[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]')));
CREATE INDEX IF NOT EXISTS "idx_ssa_table_status_last_numero_ssa_desc" ON "ssa_table" (CASE WHEN UPPER(COALESCE("situacao", '')) NOT IN ('SCA', 'SCC', 'SES', 'STE') THEN 0 ELSE 1 END ASC, "numero_ssa" DESC);
CREATE TABLE IF NOT EXISTS "ssa_table_derived_counts" ("parent_ssa" TEXT PRIMARY KEY NOT NULL, "qtd_derivadas" INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS "ssa_table_derived_counts_meta" (initialized INTEGER PRIMARY KEY NOT NULL CHECK(initialized = 1));
INSERT INTO "ssa_table_derived_counts" ("parent_ssa", "qtd_derivadas") SELECT TRIM(COALESCE("derivada_de", '')), COUNT(*) FROM "ssa_table" WHERE TRIM(COALESCE("derivada_de", '')) <> '' AND NOT EXISTS (SELECT 1 FROM "ssa_table_derived_counts_meta") GROUP BY TRIM(COALESCE("derivada_de", '')) ON CONFLICT("parent_ssa") DO UPDATE SET "qtd_derivadas" = excluded."qtd_derivadas";
INSERT OR IGNORE INTO "ssa_table_derived_counts_meta" (initialized) VALUES (1);
CREATE TRIGGER IF NOT EXISTS "trg_ssa_table_derived_count_insert" AFTER INSERT ON "ssa_table" WHEN TRIM(COALESCE(NEW."derivada_de", '')) <> '' BEGIN INSERT INTO "ssa_table_derived_counts" ("parent_ssa", "qtd_derivadas") SELECT TRIM(COALESCE(NEW."derivada_de", '')), 1 WHERE TRIM(COALESCE(NEW."derivada_de", '')) <> '' ON CONFLICT("parent_ssa") DO UPDATE SET "qtd_derivadas" = "qtd_derivadas" + 1; END;
CREATE TRIGGER IF NOT EXISTS "trg_ssa_table_derived_count_delete" AFTER DELETE ON "ssa_table" WHEN TRIM(COALESCE(OLD."derivada_de", '')) <> '' BEGIN UPDATE "ssa_table_derived_counts" SET "qtd_derivadas" = "qtd_derivadas" - 1 WHERE "parent_ssa" = TRIM(COALESCE(OLD."derivada_de", '')); DELETE FROM "ssa_table_derived_counts" WHERE "parent_ssa" = TRIM(COALESCE(OLD."derivada_de", '')) AND "qtd_derivadas" <= 0; END;
CREATE TRIGGER IF NOT EXISTS "trg_ssa_table_derived_count_update" AFTER UPDATE OF "derivada_de" ON "ssa_table" WHEN TRIM(COALESCE(OLD."derivada_de", '')) <> TRIM(COALESCE(NEW."derivada_de", '')) BEGIN UPDATE "ssa_table_derived_counts" SET "qtd_derivadas" = "qtd_derivadas" - 1 WHERE "parent_ssa" = TRIM(COALESCE(OLD."derivada_de", '')); DELETE FROM "ssa_table_derived_counts" WHERE "parent_ssa" = TRIM(COALESCE(OLD."derivada_de", '')) AND "qtd_derivadas" <= 0; INSERT INTO "ssa_table_derived_counts" ("parent_ssa", "qtd_derivadas") SELECT TRIM(COALESCE(NEW."derivada_de", '')), 1 WHERE TRIM(COALESCE(NEW."derivada_de", '')) <> '' ON CONFLICT("parent_ssa") DO UPDATE SET "qtd_derivadas" = "qtd_derivadas" + 1; END;
