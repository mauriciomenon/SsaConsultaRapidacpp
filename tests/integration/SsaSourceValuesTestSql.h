#pragma once

// P103 step 3: the source tables of the import database read back with the columns the old
// main.ssa_source_files / main.ssa_source_values had, so tests keep their expected rows.
inline constexpr const char* kSourceFilesAsBefore =
    "SELECT file_sha256, sheet, file_timestamp, file_name, headers_json "
    "FROM import_db.source_files";

inline constexpr const char* kSourceValuesAsBefore =
    "SELECT v.numero_ssa, h.column_key, h.source_header, h.header_context, "
    "h.header_occurrence, v.value, f.file_timestamp AS first_timestamp, "
    "f.file_sha256 AS first_file, f.sheet AS first_sheet, v.first_row, "
    "l.file_timestamp AS last_timestamp, l.file_sha256 AS last_file, l.sheet AS last_sheet, "
    "v.last_row FROM import_db.source_values AS v "
    "JOIN import_db.source_headers AS h USING (header_id) "
    "JOIN import_db.source_files AS f ON f.file_id = v.first_file_id "
    "JOIN import_db.source_files AS l ON l.file_id = v.last_file_id";
