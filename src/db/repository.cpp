#include "src/db/repository.h"
#include "src/db/sqlite3.h"
#include "src/utils/platform_utils.h"
#include "src/utils/raii.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>

namespace yanlv {

namespace {

struct SqliteStmtDeleter {
    void operator()(sqlite3_stmt* stmt) const noexcept {
        if (stmt) sqlite3_finalize(stmt);
    }
};
using SqliteStmtPtr = utils::UniqueHandle<sqlite3_stmt*, SqliteStmtDeleter>;

SqliteStmtPtr PrepareStmt(sqlite3* db, const char* sql) {
    SqliteStmtPtr stmt;
    if (sqlite3_prepare_v2(db, sql, -1, stmt.outPtr(), nullptr) != SQLITE_OK) {
        stmt.reset();
    }
    return stmt;
}

int64_t GetTodayStartTimestamp() {
    auto now = std::time(nullptr);
    std::tm tmNow{};
    utils::LocalTimeSafe(now, tmNow);
    tmNow.tm_hour = 0;
    tmNow.tm_min = 0;
    tmNow.tm_sec = 0;
    return static_cast<int64_t>(std::mktime(&tmNow));
}

bool TryParseInt64(const std::string& s, int64_t& out) {
    if (s.empty()) return false;
    try {
        size_t idx = 0;
        long long val = std::stoll(s, &idx);
        if (idx != s.size()) return false;
        out = static_cast<int64_t>(val);
        return true;
    } catch (...) {
        return false;
    }
}

bool TryParseInt(const std::string& s, int& out) {
    int64_t val = 0;
    if (!TryParseInt64(s, val)) return false;
    out = static_cast<int>(val);
    return true;
}

struct SqliteDbDeleter {
    void operator()(sqlite3* db) const noexcept {
        if (db) sqlite3_close(db);
    }
};
using SqliteDbPtr = utils::UniqueHandle<sqlite3*, SqliteDbDeleter>;

std::filesystem::path MakeFsPath(const std::wstring& wpath) {
#ifdef _WIN32
    return std::filesystem::path(wpath);
#else
    return std::filesystem::path(utils::WideToUtf8(wpath));
#endif
}

std::wstring FsPathToWide(const std::filesystem::path& p) {
#ifdef _WIN32
    return p.wstring();
#else
    return utils::Utf8ToWide(p.string());
#endif
}

std::string FormatDateYmd(std::time_t t) {
    std::tm tmVal{};
    utils::LocalTimeSafe(t, tmVal);
    char buf[16] = {0};
    std::strftime(buf, sizeof(buf), "%Y-%m-%d", &tmVal);
    return std::string(buf);
}

std::string EscapeJsonString(const std::string& input) {
    std::string out;
    out.reserve(input.size() + 8);
    for (unsigned char c : input) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8] = {0};
                std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    return out;
}

struct SyncCategoryRow {
    int64_t id = 0;
    std::string nameUtf8;
    int64_t createdAt = 0;
};

struct SyncRecordRow {
    int64_t categoryId = 1;
    int64_t startTime = 0;
    int64_t endTime = 0;
    int64_t plannedDuration = 0;
    int64_t actualDuration = 0;
    int finishType = 0;
};

using RecordSignature = std::tuple<int64_t, int64_t, int64_t, int64_t, int>;

size_t SkipJsonWs(const std::string& s, size_t pos) {
    while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) ++pos;
    return pos;
}

bool ParseJsonStringAt(const std::string& s, size_t& pos, std::string& out) {
    pos = SkipJsonWs(s, pos);
    if (pos >= s.size() || s[pos] != '"') return false;
    ++pos;
    out.clear();
    while (pos < s.size()) {
        char c = s[pos++];
        if (c == '"') return true;
        if (c == '\\') {
            if (pos >= s.size()) return false;
            char esc = s[pos++];
            switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            default: out.push_back(esc); break;
            }
        } else {
            out.push_back(c);
        }
    }
    return false;
}

bool ParseJsonInt64At(const std::string& s, size_t& pos, int64_t& out) {
    pos = SkipJsonWs(s, pos);
    if (pos >= s.size()) return false;
    size_t start = pos;
    if (s[pos] == '-') ++pos;
    while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) ++pos;
    if (pos == start || (s[start] == '-' && pos == start + 1)) return false;
    return TryParseInt64(s.substr(start, pos - start), out);
}

bool SkipJsonValue(const std::string& s, size_t& pos) {
    pos = SkipJsonWs(s, pos);
    if (pos >= s.size()) return false;
    char c = s[pos];
    if (c == '"') {
        std::string dummy;
        return ParseJsonStringAt(s, pos, dummy);
    }
    if (c == '{' || c == '[') {
        char openCh = c;
        char closeCh = (c == '{') ? '}' : ']';
        int depth = 0;
        while (pos < s.size()) {
            char cur = s[pos];
            if (cur == '"') {
                std::string dummy;
                if (!ParseJsonStringAt(s, pos, dummy)) return false;
                continue;
            }
            if (cur == openCh) ++depth;
            else if (cur == closeCh) {
                --depth;
                ++pos;
                if (depth == 0) return true;
                continue;
            }
            ++pos;
        }
        return false;
    }
    while (pos < s.size() && s[pos] != ',' && s[pos] != '}' && s[pos] != ']') {
        ++pos;
    }
    return true;
}

bool FindJsonArrayStart(const std::string& json, const std::string& key, size_t& outPos) {
    std::string needle = "\"" + key + "\"";
    size_t search = 0;
    while (search < json.size()) {
        size_t keyPos = json.find(needle, search);
        if (keyPos == std::string::npos) return false;
        size_t pos = SkipJsonWs(json, keyPos + needle.size());
        if (pos < json.size() && json[pos] == ':') {
            pos = SkipJsonWs(json, pos + 1);
            if (pos < json.size() && json[pos] == '[') {
                outPos = pos + 1;
                return true;
            }
        }
        search = keyPos + needle.size();
    }
    return false;
}

bool ParseSyncPayloadFromJson(const std::string& json,
                              std::vector<SyncCategoryRow>& outCats,
                              std::vector<SyncRecordRow>& outRecs) {
    size_t pos = 0;
    bool foundAny = false;

    if (FindJsonArrayStart(json, "categories", pos)) {
        foundAny = true;
        while (pos < json.size()) {
            pos = SkipJsonWs(json, pos);
            if (pos >= json.size() || json[pos] == ']') break;
            if (json[pos] == ',') { ++pos; continue; }
            if (json[pos] != '{') return false;
            ++pos;

            SyncCategoryRow cat;
            while (pos < json.size()) {
                pos = SkipJsonWs(json, pos);
                if (pos < json.size() && json[pos] == '}') { ++pos; break; }
                if (pos < json.size() && json[pos] == ',') { ++pos; continue; }
                std::string k;
                if (!ParseJsonStringAt(json, pos, k)) return false;
                pos = SkipJsonWs(json, pos);
                if (pos >= json.size() || json[pos] != ':') return false;
                ++pos;
                if (k == "id") {
                    if (!ParseJsonInt64At(json, pos, cat.id)) return false;
                } else if (k == "name") {
                    if (!ParseJsonStringAt(json, pos, cat.nameUtf8)) return false;
                } else if (k == "created_at") {
                    if (!ParseJsonInt64At(json, pos, cat.createdAt)) return false;
                } else {
                    if (!SkipJsonValue(json, pos)) return false;
                }
            }
            if (!cat.nameUtf8.empty()) outCats.push_back(std::move(cat));
        }
    }

    if (FindJsonArrayStart(json, "records", pos)) {
        foundAny = true;
        while (pos < json.size()) {
            pos = SkipJsonWs(json, pos);
            if (pos >= json.size() || json[pos] == ']') break;
            if (json[pos] == ',') { ++pos; continue; }
            if (json[pos] != '{') return false;
            ++pos;

            SyncRecordRow rec;
            int64_t finishVal = 0;
            while (pos < json.size()) {
                pos = SkipJsonWs(json, pos);
                if (pos < json.size() && json[pos] == '}') { ++pos; break; }
                if (pos < json.size() && json[pos] == ',') { ++pos; continue; }
                std::string k;
                if (!ParseJsonStringAt(json, pos, k)) return false;
                pos = SkipJsonWs(json, pos);
                if (pos >= json.size() || json[pos] != ':') return false;
                ++pos;
                if (k == "category_id") {
                    if (!ParseJsonInt64At(json, pos, rec.categoryId)) return false;
                } else if (k == "start_time") {
                    if (!ParseJsonInt64At(json, pos, rec.startTime)) return false;
                } else if (k == "end_time") {
                    if (!ParseJsonInt64At(json, pos, rec.endTime)) return false;
                } else if (k == "planned_duration") {
                    if (!ParseJsonInt64At(json, pos, rec.plannedDuration)) return false;
                } else if (k == "actual_duration") {
                    if (!ParseJsonInt64At(json, pos, rec.actualDuration)) return false;
                } else if (k == "finish_type") {
                    if (!ParseJsonInt64At(json, pos, finishVal)) return false;
                    rec.finishType = static_cast<int>(finishVal);
                } else {
                    if (!SkipJsonValue(json, pos)) return false;
                }
            }
            outRecs.push_back(rec);
        }
    }
    return foundAny;
}

bool LoadSyncPayloadFromSqlite(const std::wstring& filePath,
                               std::vector<SyncCategoryRow>& outCats,
                               std::vector<SyncRecordRow>& outRecs) {
    SqliteDbPtr srcDb;
    std::string utf8Path = utils::WideToUtf8(filePath);
    if (sqlite3_open_v2(utf8Path.c_str(), srcDb.outPtr(), SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        return false;
    }

    if (auto stmt = PrepareStmt(srcDb.get(), "SELECT id, name, created_at FROM categories ORDER BY id ASC;")) {
        while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            SyncCategoryRow cat;
            cat.id = sqlite3_column_int64(stmt.get(), 0);
            const char* nameText = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 1));
            if (nameText) cat.nameUtf8 = nameText;
            cat.createdAt = sqlite3_column_int64(stmt.get(), 2);
            if (!cat.nameUtf8.empty()) outCats.push_back(std::move(cat));
        }
    } else {
        return false;
    }

    if (auto stmt = PrepareStmt(srcDb.get(),
            "SELECT category_id, start_time, end_time, planned_duration, actual_duration, finish_type FROM records;")) {
        while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            SyncRecordRow rec;
            rec.categoryId = sqlite3_column_int64(stmt.get(), 0);
            rec.startTime = sqlite3_column_int64(stmt.get(), 1);
            rec.endTime = sqlite3_column_int64(stmt.get(), 2);
            rec.plannedDuration = sqlite3_column_int64(stmt.get(), 3);
            rec.actualDuration = sqlite3_column_int64(stmt.get(), 4);
            rec.finishType = sqlite3_column_int(stmt.get(), 5);
            outRecs.push_back(rec);
        }
    } else {
        return false;
    }
    return true;
}

bool UpsertSetting(sqlite3* db, const std::string& key, const std::string& val) {
    const char* sql =
        "INSERT INTO settings (key, value) VALUES (?, ?) "
        "ON CONFLICT(key) DO UPDATE SET value = excluded.value;";
    auto stmt = PrepareStmt(db, sql);
    if (!stmt) return false;
    sqlite3_bind_text(stmt.get(), 1, key.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt.get(), 2, val.c_str(), -1, SQLITE_TRANSIENT);
    return sqlite3_step(stmt.get()) == SQLITE_DONE;
}

} // namespace

Repository& Repository::Instance() {
    static Repository instance;
    return instance;
}

Repository::~Repository() {
    Close();
}

void Repository::Close() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_db) {
        sqlite3_close(m_db);
        m_db = nullptr;
    }
}

bool Repository::Initialize(const std::wstring& dbPath) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_db) {
        sqlite3_close(m_db);
        m_db = nullptr;
    }

    std::string utf8Path = utils::WideToUtf8(dbPath);
    int rc = sqlite3_open_v2(utf8Path.c_str(), &m_db, 
                             SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr);
    if (rc != SQLITE_OK) {
        if (m_db) {
            sqlite3_close(m_db);
            m_db = nullptr;
        }
        return false;
    }

    // 启用 WAL 模式以提升并发与崩溃容灾性能
    sqlite3_exec(m_db, "PRAGMA journal_mode = WAL;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "PRAGMA synchronous = NORMAL;", nullptr, nullptr, nullptr);
    sqlite3_exec(m_db, "PRAGMA foreign_keys = ON;", nullptr, nullptr, nullptr);

    return CreateTables() && EnsureDefaultCategory();
}

bool Repository::CreateTables() {
    const char* sql = 
        "CREATE TABLE IF NOT EXISTS categories ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  name TEXT NOT NULL UNIQUE,"
        "  created_at INTEGER NOT NULL"
        ");"
        "CREATE TABLE IF NOT EXISTS records ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  category_id INTEGER NOT NULL,"
        "  start_time INTEGER NOT NULL,"
        "  end_time INTEGER NOT NULL,"
        "  planned_duration INTEGER NOT NULL,"
        "  actual_duration INTEGER NOT NULL,"
        "  finish_type INTEGER NOT NULL,"
        "  FOREIGN KEY(category_id) REFERENCES categories(id)"
        ");"
        "CREATE TABLE IF NOT EXISTS active_session ("
        "  id INTEGER PRIMARY KEY CHECK (id = 1),"
        "  category_id INTEGER NOT NULL,"
        "  start_time INTEGER NOT NULL,"
        "  planned_duration INTEGER NOT NULL,"
        "  elapsed_seconds INTEGER NOT NULL,"
        "  is_paused INTEGER NOT NULL"
        ");"
        "CREATE TABLE IF NOT EXISTS settings ("
        "  key TEXT PRIMARY KEY,"
        "  value TEXT NOT NULL"
        ");";

    char* errMsg = nullptr;
    int rc = sqlite3_exec(m_db, sql, nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        if (errMsg) sqlite3_free(errMsg);
        return false;
    }
    return true;
}

bool Repository::EnsureDefaultCategory() {
    const char* sql = "INSERT OR IGNORE INTO categories (id, name, created_at) VALUES (1, '未分类', strftime('%s', 'now'));";
    return sqlite3_exec(m_db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}

std::vector<Category> Repository::GetAllCategories() {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<Category> result;
    if (!m_db) return result;

    const char* sql = "SELECT id, name, created_at FROM categories ORDER BY id ASC;";
    if (auto stmt = PrepareStmt(m_db, sql)) {
        while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            Category cat;
            cat.id = sqlite3_column_int64(stmt.get(), 0);
            const char* nameText = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 1));
            if (nameText) cat.name = utils::Utf8ToWide(nameText);
            cat.createdAt = sqlite3_column_int64(stmt.get(), 2);
            result.push_back(cat);
        }
    }
    return result;
}

int64_t Repository::AddCategory(const std::wstring& name) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db || name.empty()) return -1;

    const char* sql = "INSERT INTO categories (name, created_at) VALUES (?, strftime('%s', 'now'));";
    int64_t newId = -1;
    if (auto stmt = PrepareStmt(m_db, sql)) {
        std::string utf8Name = utils::WideToUtf8(name);
        sqlite3_bind_text(stmt.get(), 1, utf8Name.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt.get()) == SQLITE_DONE) {
            newId = sqlite3_last_insert_rowid(m_db);
        }
    }
    return newId;
}

bool Repository::UpdateCategoryName(int64_t id, const std::wstring& newName) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db || id <= 0 || newName.empty()) return false;

    const char* sql = "UPDATE categories SET name = ? WHERE id = ?;";
    auto stmt = PrepareStmt(m_db, sql);
    if (!stmt) return false;
    std::string utf8Name = utils::WideToUtf8(newName);
    sqlite3_bind_text(stmt.get(), 1, utf8Name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt.get(), 2, id);
    return (sqlite3_step(stmt.get()) == SQLITE_DONE) && (sqlite3_changes(m_db) > 0);
}

bool Repository::DeleteCategory(int64_t id) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db || id <= 1) return false; // 默认类别 1 ("未分类") 绝不允许删除

    if (sqlite3_exec(m_db, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr) != SQLITE_OK) {
        return false;
    }

    auto execBindId = [this, id](const char* sql, int* outChanges = nullptr) -> bool {
        auto stmt = PrepareStmt(m_db, sql);
        if (!stmt) return false;
        sqlite3_bind_int64(stmt.get(), 1, id);
        bool ok = (sqlite3_step(stmt.get()) == SQLITE_DONE);
        if (ok && outChanges) {
            *outChanges = sqlite3_changes(m_db);
        }
        return ok;
    };

    // 1. 将原先属于该类别的所有历史学习记录安全迁移重置为“未分类”(id=1)
    // 2. 如果 active_session 暂存会话正在专注该类别，重置为 1
    // 3. 从 categories 表中删除该类别
    int deletedRows = 0;
    bool ok = execBindId("UPDATE records SET category_id = 1 WHERE category_id = ?;")
           && execBindId("UPDATE active_session SET category_id = 1 WHERE category_id = ?;")
           && execBindId("DELETE FROM categories WHERE id = ?;", &deletedRows)
           && (deletedRows > 0);

    if (!ok) {
        sqlite3_exec(m_db, "ROLLBACK;", nullptr, nullptr, nullptr);
        return false;
    }

    if (sqlite3_exec(m_db, "COMMIT;", nullptr, nullptr, nullptr) != SQLITE_OK) {
        sqlite3_exec(m_db, "ROLLBACK;", nullptr, nullptr, nullptr);
        return false;
    }
    sqlite3_wal_checkpoint_v2(m_db, nullptr, SQLITE_CHECKPOINT_PASSIVE, nullptr, nullptr);
    return true;
}

std::wstring Repository::GetCategoryName(int64_t id) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db) return L"";

    const char* sql = "SELECT name FROM categories WHERE id = ?;";
    std::wstring name;
    if (auto stmt = PrepareStmt(m_db, sql)) {
        sqlite3_bind_int64(stmt.get(), 1, id);
        if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            const char* text = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 0));
            if (text) name = utils::Utf8ToWide(text);
        }
    }
    return name;
}

int64_t Repository::AddRecord(const StudyRecord& record) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db) return -1;

    const char* sql = 
        "INSERT INTO records (category_id, start_time, end_time, planned_duration, actual_duration, finish_type) "
        "VALUES (?, ?, ?, ?, ?, ?);";
    int64_t newId = -1;
    if (auto stmt = PrepareStmt(m_db, sql)) {
        sqlite3_bind_int64(stmt.get(), 1, record.categoryId);
        sqlite3_bind_int64(stmt.get(), 2, record.startTime);
        sqlite3_bind_int64(stmt.get(), 3, record.endTime);
        sqlite3_bind_int64(stmt.get(), 4, record.plannedDuration);
        sqlite3_bind_int64(stmt.get(), 5, record.actualDuration);
        sqlite3_bind_int(stmt.get(), 6, static_cast<int>(record.finishType));
        if (sqlite3_step(stmt.get()) == SQLITE_DONE) {
            newId = sqlite3_last_insert_rowid(m_db);
        }
    }
    return newId;
}

bool Repository::UpdateRecordCategory(int64_t recordId, int64_t newCategoryId) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db || recordId <= 0 || newCategoryId <= 0) return false;

    const char* sql = "UPDATE records SET category_id = ? WHERE id = ?;";
    auto stmt = PrepareStmt(m_db, sql);
    if (!stmt) return false;
    sqlite3_bind_int64(stmt.get(), 1, newCategoryId);
    sqlite3_bind_int64(stmt.get(), 2, recordId);
    return (sqlite3_step(stmt.get()) == SQLITE_DONE) && (sqlite3_changes(m_db) > 0);
}

bool Repository::DeleteRecord(int64_t recordId) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db || recordId <= 0) return false;

    const char* sql = "DELETE FROM records WHERE id = ?;";
    auto stmt = PrepareStmt(m_db, sql);
    if (!stmt) return false;
    sqlite3_bind_int64(stmt.get(), 1, recordId);
    return (sqlite3_step(stmt.get()) == SQLITE_DONE) && (sqlite3_changes(m_db) > 0);
}

std::vector<StudyRecord> Repository::GetRecords(int64_t categoryIdFilter, int limit) {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<StudyRecord> result;
    if (!m_db) return result;

    std::string sql = 
        "SELECT r.id, r.category_id, c.name, r.start_time, r.end_time, "
        "       r.planned_duration, r.actual_duration, r.finish_type "
        "FROM records r "
        "LEFT JOIN categories c ON r.category_id = c.id ";
    if (categoryIdFilter > 0) {
        sql += "WHERE r.category_id = ? ";
    }
    sql += "ORDER BY r.start_time DESC LIMIT ?;";

    if (auto stmt = PrepareStmt(m_db, sql.c_str())) {
        int paramIdx = 1;
        if (categoryIdFilter > 0) {
            sqlite3_bind_int64(stmt.get(), paramIdx++, categoryIdFilter);
        }
        sqlite3_bind_int(stmt.get(), paramIdx++, limit > 0 ? limit : 200);

        while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            StudyRecord rec;
            rec.id = sqlite3_column_int64(stmt.get(), 0);
            rec.categoryId = sqlite3_column_int64(stmt.get(), 1);
            const char* catName = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 2));
            rec.categoryName = catName ? utils::Utf8ToWide(catName) : L"未分类";
            rec.startTime = sqlite3_column_int64(stmt.get(), 3);
            rec.endTime = sqlite3_column_int64(stmt.get(), 4);
            rec.plannedDuration = sqlite3_column_int64(stmt.get(), 5);
            rec.actualDuration = sqlite3_column_int64(stmt.get(), 6);
            rec.finishType = static_cast<FinishType>(sqlite3_column_int(stmt.get(), 7));
            result.push_back(rec);
        }
    }
    return result;
}

StudyStatistics Repository::GetOverallStatistics() {
    std::lock_guard<std::mutex> lock(m_mutex);
    StudyStatistics stats;
    if (!m_db) return stats;

    // 总体累计
    const char* sqlTotal = "SELECT COALESCE(SUM(actual_duration), 0), COUNT(id) FROM records;";
    if (auto stmt = PrepareStmt(m_db, sqlTotal)) {
        if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            stats.totalDurationSeconds = sqlite3_column_int64(stmt.get(), 0);
            stats.totalCount = sqlite3_column_int64(stmt.get(), 1);
        }
    }

    // 今日统计
    int64_t todayStart = GetTodayStartTimestamp();
    const char* sqlToday = "SELECT COALESCE(SUM(actual_duration), 0), COUNT(id) FROM records WHERE start_time >= ?;";
    if (auto stmt = PrepareStmt(m_db, sqlToday)) {
        sqlite3_bind_int64(stmt.get(), 1, todayStart);
        if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            stats.todayDurationSeconds = sqlite3_column_int64(stmt.get(), 0);
            stats.todayCount = sqlite3_column_int64(stmt.get(), 1);
        }
    }

    return stats;
}

std::vector<CategoryStatistics> Repository::GetCategoryStatistics() {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<CategoryStatistics> result;
    if (!m_db) return result;

    const char* sql = 
        "SELECT c.id, c.name, COALESCE(SUM(r.actual_duration), 0) AS total_sec, COUNT(r.id) AS total_cnt "
        "FROM categories c "
        "LEFT JOIN records r ON c.id = r.category_id "
        "GROUP BY c.id, c.name "
        "ORDER BY total_sec DESC, c.id ASC;";

    if (auto stmt = PrepareStmt(m_db, sql)) {
        while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            CategoryStatistics item;
            item.categoryId = sqlite3_column_int64(stmt.get(), 0);
            const char* name = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 1));
            item.categoryName = name ? utils::Utf8ToWide(name) : L"未分类";
            item.totalDurationSeconds = sqlite3_column_int64(stmt.get(), 2);
            item.totalCount = sqlite3_column_int64(stmt.get(), 3);
            result.push_back(item);
        }
    }
    return result;
}

bool Repository::SaveActiveSession(const ActiveSession& session) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db) return false;

    const char* sql = 
        "INSERT INTO active_session (id, category_id, start_time, planned_duration, elapsed_seconds, is_paused) "
        "VALUES (1, ?, ?, ?, ?, ?) "
        "ON CONFLICT(id) DO UPDATE SET "
        "category_id = excluded.category_id, "
        "start_time = excluded.start_time, "
        "planned_duration = excluded.planned_duration, "
        "elapsed_seconds = excluded.elapsed_seconds, "
        "is_paused = excluded.is_paused;";

    auto stmt = PrepareStmt(m_db, sql);
    if (!stmt) return false;
    sqlite3_bind_int64(stmt.get(), 1, session.categoryId);
    sqlite3_bind_int64(stmt.get(), 2, session.startTime);
    sqlite3_bind_int64(stmt.get(), 3, session.plannedDuration);
    sqlite3_bind_int64(stmt.get(), 4, session.elapsedSeconds);
    sqlite3_bind_int(stmt.get(), 5, session.isPaused ? 1 : 0);
    return sqlite3_step(stmt.get()) == SQLITE_DONE;
}

bool Repository::ClearActiveSession() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db) return false;
    const char* sql = "DELETE FROM active_session WHERE id = 1;";
    return sqlite3_exec(m_db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}

bool Repository::CheckAndRecoverInterruptedSession(StudyRecord* outRecovered) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db) return false;

    const char* sql = "SELECT category_id, start_time, planned_duration, elapsed_seconds FROM active_session WHERE id = 1;";
    bool hasSession = false;
    ActiveSession session;

    if (auto stmt = PrepareStmt(m_db, sql)) {
        if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            hasSession = true;
            session.categoryId = sqlite3_column_int64(stmt.get(), 0);
            session.startTime = sqlite3_column_int64(stmt.get(), 1);
            session.plannedDuration = sqlite3_column_int64(stmt.get(), 2);
            session.elapsedSeconds = sqlite3_column_int64(stmt.get(), 3);
        }
    }

    if (hasSession && session.elapsedSeconds > 0) {
        // 将未正常闭环的 session 恢复为一条中断记录
        StudyRecord rec;
        rec.categoryId = session.categoryId;
        rec.startTime = session.startTime;
        rec.endTime = session.startTime + session.elapsedSeconds;
        rec.plannedDuration = session.plannedDuration;
        rec.actualDuration = session.elapsedSeconds;
        rec.finishType = FinishType::Interrupted;

        const char* insertSql = 
            "INSERT INTO records (category_id, start_time, end_time, planned_duration, actual_duration, finish_type) "
            "VALUES (?, ?, ?, ?, ?, ?);";
        if (auto insStmt = PrepareStmt(m_db, insertSql)) {
            sqlite3_bind_int64(insStmt.get(), 1, rec.categoryId);
            sqlite3_bind_int64(insStmt.get(), 2, rec.startTime);
            sqlite3_bind_int64(insStmt.get(), 3, rec.endTime);
            sqlite3_bind_int64(insStmt.get(), 4, rec.plannedDuration);
            sqlite3_bind_int64(insStmt.get(), 5, rec.actualDuration);
            sqlite3_bind_int(insStmt.get(), 6, static_cast<int>(rec.finishType));
            if (sqlite3_step(insStmt.get()) == SQLITE_DONE) {
                rec.id = sqlite3_last_insert_rowid(m_db);
                if (outRecovered) {
                    *outRecovered = rec;
                }
            }
        }
        // 清理暂存表
        sqlite3_exec(m_db, "DELETE FROM active_session WHERE id = 1;", nullptr, nullptr, nullptr);
        return true;
    }

    // 若 elapsedSeconds 为 0，直接清空无效 session
    sqlite3_exec(m_db, "DELETE FROM active_session WHERE id = 1;", nullptr, nullptr, nullptr);
    return false;
}

bool Repository::LoadConfig(AppConfig& config) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db) return false;

    const char* sql = "SELECT key, value FROM settings;";
    if (auto stmt = PrepareStmt(m_db, sql)) {
        while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            const char* key = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 0));
            const char* val = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 1));
            if (!key || !val) continue;

            std::string sKey(key);
            std::string sVal(val);
            if (sKey == "break_mode") config.breakMode = (sVal == "auto" ? BreakMode::Auto : BreakMode::Remind);
            else if (sKey == "last_duration") {
                int64_t dur = 0;
                if (TryParseInt64(sVal, dur) && dur > 0) config.lastDurationSeconds = dur;
            }
            else if (sKey == "last_category") {
                int64_t catId = 0;
                if (TryParseInt64(sVal, catId) && catId > 0) config.lastCategoryId = catId;
            }
            else if (sKey == "custom_media") config.customMediaPath = utils::Utf8ToWide(sVal);
            else if (sKey == "video_muted") config.videoMuted = (sVal == "1");
            else if (sKey == "clock_x") TryParseInt(sVal, config.clockPosX);
            else if (sKey == "clock_y") TryParseInt(sVal, config.clockPosY);
            else if (sKey == "always_on_top") config.alwaysOnTop = (sVal == "1");
            else if (sKey == "clock_opacity") {
                int op = config.clockOpacityPercent;
                if (TryParseInt(sVal, op)) config.clockOpacityPercent = (std::clamp)(op, 0, 100);
            }
            else if (sKey == "clock_font_size") {
                int fs = config.clockFontSize;
                if (TryParseInt(sVal, fs) && fs > 0) config.clockFontSize = fs;
            }
            else if (sKey == "clock_text_color") {
                config.clockTextColor = sVal;
            }
            else if (sKey == "show_real_time") config.showRealTimeWhenIdle = (sVal == "1");
            else if (sKey == "break_duration_seconds") {
                int bd = config.breakDurationSeconds;
                if (TryParseInt(sVal, bd)) config.breakDurationSeconds = (std::clamp)(bd, 60, 3600);
            }
            else if (sKey == "auto_loop_pomodoro") config.autoLoopPomodoro = (sVal == "1");
            else if (sKey == "multi_monitor_break") config.multiMonitorBreak = (sVal == "1");
            else if (sKey == "sync_folder_path") config.syncFolderPath = utils::Utf8ToWide(sVal);
            else if (sKey == "hotkey_toggle_clock") config.hotkeyToggleClock = sVal;
            else if (sKey == "hotkey_toggle_pause") config.hotkeyTogglePause = sVal;
        }
    }
    if (config.clockTextColor.empty()) {
        config.clockTextColor = "#0F172A";
    }
    utils::HotkeySpec dummySpec{};
    if (!utils::ParseHotkeySpec(config.hotkeyToggleClock, dummySpec)) {
        config.hotkeyToggleClock = "Ctrl+Alt+Y";
    }
    if (!utils::ParseHotkeySpec(config.hotkeyTogglePause, dummySpec)) {
        config.hotkeyTogglePause = "Ctrl+Alt+P";
    }
    return true;
}

bool Repository::SaveConfig(const AppConfig& config) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db) return false;

    if (sqlite3_exec(m_db, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr) != SQLITE_OK) {
        return false;
    }

    int clampedBreak = (std::clamp)(config.breakDurationSeconds, 60, 3600);
    bool ok = UpsertSetting(m_db, "break_mode", config.breakMode == BreakMode::Auto ? "auto" : "remind")
           && UpsertSetting(m_db, "last_duration", std::to_string(config.lastDurationSeconds))
           && UpsertSetting(m_db, "last_category", std::to_string(config.lastCategoryId))
           && UpsertSetting(m_db, "break_duration_seconds", std::to_string(clampedBreak))
           && UpsertSetting(m_db, "auto_loop_pomodoro", config.autoLoopPomodoro ? "1" : "0")
           && UpsertSetting(m_db, "multi_monitor_break", config.multiMonitorBreak ? "1" : "0")
           && UpsertSetting(m_db, "sync_folder_path", utils::WideToUtf8(config.syncFolderPath))
           && UpsertSetting(m_db, "hotkey_toggle_clock", config.hotkeyToggleClock)
           && UpsertSetting(m_db, "hotkey_toggle_pause", config.hotkeyTogglePause)
           && UpsertSetting(m_db, "custom_media", utils::WideToUtf8(config.customMediaPath))
           && UpsertSetting(m_db, "video_muted", config.videoMuted ? "1" : "0")
           && UpsertSetting(m_db, "clock_x", std::to_string(config.clockPosX))
           && UpsertSetting(m_db, "clock_y", std::to_string(config.clockPosY))
           && UpsertSetting(m_db, "always_on_top", config.alwaysOnTop ? "1" : "0")
           && UpsertSetting(m_db, "clock_opacity", std::to_string(config.clockOpacityPercent))
           && UpsertSetting(m_db, "clock_font_size", std::to_string(config.clockFontSize))
           && UpsertSetting(m_db, "clock_text_color", config.clockTextColor)
           && UpsertSetting(m_db, "show_real_time", config.showRealTimeWhenIdle ? "1" : "0");

    if (!ok || sqlite3_exec(m_db, "COMMIT;", nullptr, nullptr, nullptr) != SQLITE_OK) {
        sqlite3_exec(m_db, "ROLLBACK;", nullptr, nullptr, nullptr);
        return false;
    }
    sqlite3_wal_checkpoint_v2(m_db, nullptr, SQLITE_CHECKPOINT_PASSIVE, nullptr, nullptr);
    return true;
}

bool Repository::SaveClockPosition(int x, int y, bool alwaysOnTop) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db) return false;

    if (sqlite3_exec(m_db, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr) != SQLITE_OK) {
        return false;
    }

    bool ok = UpsertSetting(m_db, "clock_x", std::to_string(x))
           && UpsertSetting(m_db, "clock_y", std::to_string(y))
           && UpsertSetting(m_db, "always_on_top", alwaysOnTop ? "1" : "0");

    if (!ok || sqlite3_exec(m_db, "COMMIT;", nullptr, nullptr, nullptr) != SQLITE_OK) {
        sqlite3_exec(m_db, "ROLLBACK;", nullptr, nullptr, nullptr);
        return false;
    }
    sqlite3_wal_checkpoint_v2(m_db, nullptr, SQLITE_CHECKPOINT_PASSIVE, nullptr, nullptr);
    return true;
}

std::vector<DailyStatistics> Repository::GetDailyStatistics(int days) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (days <= 0) days = 7;

    std::vector<DailyStatistics> result;
    result.reserve(static_cast<size_t>(days));

    std::time_t now = std::time(nullptr);
    std::tm tmToday{};
    utils::LocalTimeSafe(now, tmToday);
    tmToday.tm_hour = 0;
    tmToday.tm_min = 0;
    tmToday.tm_sec = 0;

    std::unordered_map<std::string, size_t> dateToIdx;
    int64_t earliestTs = 0;
    for (int i = days - 1; i >= 0; --i) {
        std::tm tmDay = tmToday;
        tmDay.tm_mday -= i;
        std::time_t dayT = std::mktime(&tmDay);
        if (i == days - 1) {
            earliestTs = static_cast<int64_t>(dayT);
        }
        DailyStatistics ds;
        ds.dateStr = FormatDateYmd(dayT);
        dateToIdx[ds.dateStr] = result.size();
        result.push_back(std::move(ds));
    }

    if (!m_db) return result;

    const char* sql = "SELECT start_time, actual_duration FROM records WHERE start_time >= ?;";
    if (auto stmt = PrepareStmt(m_db, sql)) {
        sqlite3_bind_int64(stmt.get(), 1, earliestTs);
        while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            int64_t st = sqlite3_column_int64(stmt.get(), 0);
            int64_t dur = sqlite3_column_int64(stmt.get(), 1);
            std::string key = FormatDateYmd(static_cast<std::time_t>(st));
            auto it = dateToIdx.find(key);
            if (it != dateToIdx.end()) {
                result[it->second].totalDurationSeconds += dur;
                result[it->second].totalCount += 1;
            }
        }
    }
    return result;
}

bool Repository::ExportRecordsToJson(const std::wstring& filePath) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db || filePath.empty()) return false;

    std::vector<SyncCategoryRow> cats;
    if (auto stmt = PrepareStmt(m_db, "SELECT id, name, created_at FROM categories ORDER BY id ASC;")) {
        while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            SyncCategoryRow c;
            c.id = sqlite3_column_int64(stmt.get(), 0);
            const char* n = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 1));
            if (n) c.nameUtf8 = n;
            c.createdAt = sqlite3_column_int64(stmt.get(), 2);
            cats.push_back(std::move(c));
        }
    } else {
        return false;
    }

    std::vector<SyncRecordRow> recs;
    if (auto stmt = PrepareStmt(m_db,
            "SELECT category_id, start_time, end_time, planned_duration, actual_duration, finish_type "
            "FROM records ORDER BY start_time ASC, id ASC;")) {
        while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            SyncRecordRow r;
            r.categoryId = sqlite3_column_int64(stmt.get(), 0);
            r.startTime = sqlite3_column_int64(stmt.get(), 1);
            r.endTime = sqlite3_column_int64(stmt.get(), 2);
            r.plannedDuration = sqlite3_column_int64(stmt.get(), 3);
            r.actualDuration = sqlite3_column_int64(stmt.get(), 4);
            r.finishType = sqlite3_column_int(stmt.get(), 5);
            recs.push_back(r);
        }
    } else {
        return false;
    }

    std::ofstream ofs(MakeFsPath(filePath), std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;

    ofs << "{\n"
        << "  \"version\": 1,\n"
        << "  \"exported_at\": " << static_cast<int64_t>(std::time(nullptr)) << ",\n"
        << "  \"categories\": [\n";
    for (size_t i = 0; i < cats.size(); ++i) {
        ofs << "    {\"id\": " << cats[i].id
            << ", \"name\": \"" << EscapeJsonString(cats[i].nameUtf8)
            << "\", \"created_at\": " << cats[i].createdAt << "}";
        if (i + 1 < cats.size()) ofs << ",";
        ofs << "\n";
    }
    ofs << "  ],\n"
        << "  \"records\": [\n";
    for (size_t i = 0; i < recs.size(); ++i) {
        const auto& r = recs[i];
        ofs << "    {\"category_id\": " << r.categoryId
            << ", \"start_time\": " << r.startTime
            << ", \"end_time\": " << r.endTime
            << ", \"planned_duration\": " << r.plannedDuration
            << ", \"actual_duration\": " << r.actualDuration
            << ", \"finish_type\": " << r.finishType << "}";
        if (i + 1 < recs.size()) ofs << ",";
        ofs << "\n";
    }
    ofs << "  ]\n}\n";
    return ofs.good();
}

bool Repository::ImportAndMergeFromFile(const std::wstring& filePath, SyncSummary& outSummary) {
    outSummary = SyncSummary{};
    if (filePath.empty()) return false;

    std::filesystem::path fsPath = MakeFsPath(filePath);
    std::string ext = fsPath.extension().string();
    for (char& c : ext) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }

    std::vector<SyncCategoryRow> srcCats;
    std::vector<SyncRecordRow> srcRecs;
    if (ext == ".db" || ext == ".sqlite" || ext == ".sqlite3") {
        if (!LoadSyncPayloadFromSqlite(filePath, srcCats, srcRecs)) {
            return false;
        }
    } else {
        std::ifstream ifs(fsPath, std::ios::binary);
        if (!ifs.is_open()) return false;
        std::ostringstream ss;
        ss << ifs.rdbuf();
        if (!ParseSyncPayloadFromJson(ss.str(), srcCats, srcRecs)) {
            return false;
        }
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_db) return false;

    if (sqlite3_exec(m_db, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr) != SQLITE_OK) {
        return false;
    }

    std::unordered_map<std::string, int64_t> existingCats;
    if (auto stmt = PrepareStmt(m_db, "SELECT id, name FROM categories;")) {
        while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            int64_t id = sqlite3_column_int64(stmt.get(), 0);
            const char* n = reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 1));
            if (n) existingCats[n] = id;
        }
    }

    std::set<RecordSignature> existingSigs;
    if (auto stmt = PrepareStmt(m_db,
            "SELECT start_time, end_time, planned_duration, actual_duration, finish_type FROM records;")) {
        while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
            existingSigs.emplace(
                sqlite3_column_int64(stmt.get(), 0),
                sqlite3_column_int64(stmt.get(), 1),
                sqlite3_column_int64(stmt.get(), 2),
                sqlite3_column_int64(stmt.get(), 3),
                sqlite3_column_int(stmt.get(), 4)
            );
        }
    }

    std::unordered_map<int64_t, int64_t> catIdMap;
    catIdMap[1] = 1;

    for (const auto& sc : srcCats) {
        if (sc.id == 1) continue;
        auto it = existingCats.find(sc.nameUtf8);
        if (it != existingCats.end()) {
            catIdMap[sc.id] = it->second;
            continue;
        }
        auto insCat = PrepareStmt(m_db, "INSERT INTO categories (name, created_at) VALUES (?, ?);");
        if (!insCat) {
            sqlite3_exec(m_db, "ROLLBACK;", nullptr, nullptr, nullptr);
            return false;
        }
        sqlite3_bind_text(insCat.get(), 1, sc.nameUtf8.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(insCat.get(), 2, sc.createdAt > 0 ? sc.createdAt : static_cast<int64_t>(std::time(nullptr)));
        if (sqlite3_step(insCat.get()) != SQLITE_DONE) {
            sqlite3_exec(m_db, "ROLLBACK;", nullptr, nullptr, nullptr);
            return false;
        }
        int64_t newCatId = sqlite3_last_insert_rowid(m_db);
        existingCats[sc.nameUtf8] = newCatId;
        catIdMap[sc.id] = newCatId;
        ++outSummary.categoriesAdded;
    }

    for (const auto& sr : srcRecs) {
        RecordSignature sig(sr.startTime, sr.endTime, sr.plannedDuration, sr.actualDuration, sr.finishType);
        if (existingSigs.find(sig) != existingSigs.end()) {
            ++outSummary.recordsSkipped;
            continue;
        }
        int64_t targetCatId = 1;
        auto mapIt = catIdMap.find(sr.categoryId);
        if (mapIt != catIdMap.end()) {
            targetCatId = mapIt->second;
        }

        auto insRec = PrepareStmt(m_db,
            "INSERT INTO records (category_id, start_time, end_time, planned_duration, actual_duration, finish_type) "
            "VALUES (?, ?, ?, ?, ?, ?);");
        if (!insRec) {
            sqlite3_exec(m_db, "ROLLBACK;", nullptr, nullptr, nullptr);
            return false;
        }
        sqlite3_bind_int64(insRec.get(), 1, targetCatId);
        sqlite3_bind_int64(insRec.get(), 2, sr.startTime);
        sqlite3_bind_int64(insRec.get(), 3, sr.endTime);
        sqlite3_bind_int64(insRec.get(), 4, sr.plannedDuration);
        sqlite3_bind_int64(insRec.get(), 5, sr.actualDuration);
        sqlite3_bind_int(insRec.get(), 6, sr.finishType);
        if (sqlite3_step(insRec.get()) != SQLITE_DONE) {
            sqlite3_exec(m_db, "ROLLBACK;", nullptr, nullptr, nullptr);
            return false;
        }
        existingSigs.insert(sig);
        ++outSummary.recordsAdded;
    }

    if (sqlite3_exec(m_db, "COMMIT;", nullptr, nullptr, nullptr) != SQLITE_OK) {
        sqlite3_exec(m_db, "ROLLBACK;", nullptr, nullptr, nullptr);
        return false;
    }
    sqlite3_wal_checkpoint_v2(m_db, nullptr, SQLITE_CHECKPOINT_PASSIVE, nullptr, nullptr);
    return true;
}

bool Repository::SyncWithFolder(const std::wstring& folderPath, SyncSummary& outSummary) {
    outSummary = SyncSummary{};
    if (folderPath.empty()) return false;

    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path dir = MakeFsPath(folderPath);
    if (!fs::exists(dir, ec)) {
        fs::create_directories(dir, ec);
    }
    if (ec || !fs::is_directory(dir, ec)) {
        return false;
    }

    std::vector<fs::path> remoteFiles;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (ec) break;
        if (!entry.is_regular_file(ec)) continue;
        std::string fname = entry.path().filename().string();
        if (fname.rfind("yanlv_sync", 0) == 0 && entry.path().extension() == ".json") {
            remoteFiles.push_back(entry.path());
        }
    }
    std::sort(remoteFiles.begin(), remoteFiles.end());

    for (const auto& rf : remoteFiles) {
        SyncSummary fileSummary;
        if (ImportAndMergeFromFile(FsPathToWide(rf), fileSummary)) {
            outSummary.categoriesAdded += fileSummary.categoriesAdded;
            outSummary.recordsAdded += fileSummary.recordsAdded;
            outSummary.recordsSkipped += fileSummary.recordsSkipped;
        }
    }

    fs::path localOut = dir / ("yanlv_sync_" + utils::GetMachineHostTag() + ".json");
    return ExportRecordsToJson(FsPathToWide(localOut));
}

} // namespace yanlv
