// =============================================================================
// Personal Expense Tracker — C++ Web Application
// =============================================================================
// Backend server using cpp-httplib (header-only HTTP library) and SQLite.
// Build:  g++ -std=c++17 -O2 -o server.exe server.cpp sqlite3.c -lws2_32
// Run:    ./server.exe        → opens http://127.0.0.1:8080
// =============================================================================

#include "httplib.h"
#include "sqlite3.h"

#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <fstream>
#include <ctime>
#include <algorithm>
#include <iomanip>
#include <mutex>
#include <filesystem>

namespace fs = std::filesystem;

// ─── Minimal JSON helpers (no external dependency) ──────────────────────────

// Escape a string for safe embedding inside a JSON value.
static std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:   out += c;
        }
    }
    return out;
}

// Format a double to 2 decimal places.
static std::string fmt2(double v) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(2) << v;
    return os.str();
}

static std::string fmt1(double v) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(1) << v;
    return os.str();
}

// ─── Very small JSON request parser ─────────────────────────────────────────

// Parses a flat JSON object like {"key":"value","num":123} into a map.
// Handles string values, numbers, and simple tokens (true/false/null).
struct JsonObject {
    std::map<std::string, std::string> data;

    std::string get(const std::string& key, const std::string& def = "") const {
        auto it = data.find(key);
        return it != data.end() ? it->second : def;
    }

    double getDouble(const std::string& key, double def = 0.0) const {
        auto it = data.find(key);
        if (it == data.end()) return def;
        try { return std::stod(it->second); } catch (...) { return def; }
    }

    int getInt(const std::string& key, int def = 0) const {
        auto it = data.find(key);
        if (it == data.end()) return def;
        try { return std::stoi(it->second); } catch (...) { return def; }
    }
};

static void skip_ws(const std::string& s, size_t& i) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r'))
        ++i;
}

static std::string parse_string(const std::string& s, size_t& i) {
    if (i >= s.size() || s[i] != '"') return "";
    ++i; // skip opening quote
    std::string result;
    while (i < s.size() && s[i] != '"') {
        if (s[i] == '\\' && i + 1 < s.size()) {
            ++i;
            switch (s[i]) {
                case '"':  result += '"';  break;
                case '\\': result += '\\'; break;
                case 'n':  result += '\n'; break;
                case 'r':  result += '\r'; break;
                case 't':  result += '\t'; break;
                default:   result += s[i]; break;
            }
        } else {
            result += s[i];
        }
        ++i;
    }
    if (i < s.size()) ++i; // skip closing quote
    return result;
}

static JsonObject parse_json(const std::string& body) {
    JsonObject obj;
    size_t i = 0;
    skip_ws(body, i);
    if (i >= body.size() || body[i] != '{') return obj;
    ++i;

    while (i < body.size()) {
        skip_ws(body, i);
        if (i >= body.size() || body[i] == '}') break;

        // Key
        std::string key = parse_string(body, i);
        skip_ws(body, i);
        if (i >= body.size() || body[i] != ':') break;
        ++i;
        skip_ws(body, i);

        // Value
        if (i < body.size() && body[i] == '"') {
            obj.data[key] = parse_string(body, i);
        } else {
            // Number or token
            size_t start = i;
            while (i < body.size() && body[i] != ',' && body[i] != '}' &&
                   body[i] != ' ' && body[i] != '\n' && body[i] != '\r')
                ++i;
            obj.data[key] = body.substr(start, i - start);
        }

        skip_ws(body, i);
        if (i < body.size() && body[i] == ',') ++i;
    }

    return obj;
}

// ─── Date validation ────────────────────────────────────────────────────────

static bool is_leap_year(int y) {
    return (y % 400 == 0) || (y % 4 == 0 && y % 100 != 0);
}

static bool valid_date(const std::string& d) {
    if (d.size() != 10 || d[4] != '-' || d[7] != '-') return false;
    for (int i = 0; i < 10; ++i) {
        if (i == 4 || i == 7) continue;
        if (!isdigit(static_cast<unsigned char>(d[i]))) return false;
    }
    int y = std::stoi(d.substr(0, 4));
    int m = std::stoi(d.substr(5, 2));
    int day = std::stoi(d.substr(8, 2));
    if (y < 1900 || m < 1 || m > 12) return false;
    int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (m == 2 && is_leap_year(y)) days[1] = 29;
    return day >= 1 && day <= days[m - 1];
}

static bool valid_month(const std::string& m) {
    if (m.size() != 7 || m[4] != '-') return false;
    for (int i = 0; i < 7; ++i) {
        if (i == 4) continue;
        if (!isdigit(static_cast<unsigned char>(m[i]))) return false;
    }
    int mon = std::stoi(m.substr(5, 2));
    return mon >= 1 && mon <= 12;
}

// ─── Challenge & Date Helpers ───────────────────────────────────────────────

static std::tm parse_tm(const std::string& d) {
    std::tm tm = {};
    if (d.size() >= 10) {
        tm.tm_year = std::stoi(d.substr(0, 4)) - 1900;
        tm.tm_mon  = std::stoi(d.substr(5, 2)) - 1;
        tm.tm_mday = std::stoi(d.substr(8, 2));
    }
    return tm;
}

static std::string format_tm(const std::tm& tm) {
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
    return std::string(buf);
}

static std::string add_days(const std::string& d, int days) {
    std::tm tm = parse_tm(d);
    tm.tm_isdst = -1;
    tm.tm_mday += days;
    std::mktime(&tm);
    return format_tm(tm);
}

static int days_diff(const std::string& d1, const std::string& d2) {
    std::tm tm1 = parse_tm(d1);
    std::tm tm2 = parse_tm(d2);
    tm1.tm_isdst = -1;
    tm2.tm_isdst = -1;
    std::time_t t1 = std::mktime(&tm1);
    std::time_t t2 = std::mktime(&tm2);
    return static_cast<int>(std::round(std::difftime(t2, t1) / 86400.0));
}

static std::string get_today_str() {
    time_t now = time(nullptr);
    struct tm t;
#ifdef _WIN32
    localtime_s(&t, &now);
#else
    localtime_r(&now, &t);
#endif
    char buf[16];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
    return buf;
}

static bool is_category_non_essential(const std::string& cat, const std::string& non_ess_list) {
    if (non_ess_list.empty()) {
        return (cat != "Bills" && cat != "Healthcare" && cat != "Education");
    }
    std::stringstream ss(non_ess_list);
    std::string item;
    while (std::getline(ss, item, ',')) {
        size_t s = item.find_first_not_of(" \t\r\n");
        size_t e = item.find_last_not_of(" \t\r\n");
        if (s != std::string::npos && e != std::string::npos) {
            item = item.substr(s, e - s + 1);
        }
        if (item == cat) return true;
    }
    return false;
}

// ─── Database layer ─────────────────────────────────────────────────────────

static sqlite3* db = nullptr;
static std::mutex db_mutex;

static void init_db() {
    const char* sql = R"(
        CREATE TABLE IF NOT EXISTS expenses (
            id          INTEGER PRIMARY KEY AUTOINCREMENT,
            date        TEXT    NOT NULL,
            category    TEXT    NOT NULL,
            description TEXT,
            amount      REAL    NOT NULL
        );
        CREATE TABLE IF NOT EXISTS budgets (
            month  TEXT PRIMARY KEY,
            amount REAL NOT NULL
        );
        CREATE TABLE IF NOT EXISTS savings_goals (
            id       INTEGER PRIMARY KEY AUTOINCREMENT,
            name     TEXT    NOT NULL,
            target   REAL    NOT NULL,
            saved    REAL    NOT NULL DEFAULT 0,
            deadline TEXT    NOT NULL
        );
        CREATE TABLE IF NOT EXISTS no_spend_challenges (
            id                       INTEGER PRIMARY KEY AUTOINCREMENT,
            name                     TEXT    NOT NULL,
            start_date               TEXT    NOT NULL,
            end_date                 TEXT    NOT NULL,
            duration_days            INTEGER NOT NULL DEFAULT 7,
            target_savings           REAL    NOT NULL DEFAULT 0,
            non_essential_categories TEXT    NOT NULL,
            status                   TEXT    NOT NULL DEFAULT 'active',
            notes                    TEXT
        );
    )";
    char* err = nullptr;
    sqlite3_exec(db, sql, nullptr, nullptr, &err);
    if (err) {
        std::cerr << "DB init error: " << err << "\n";
        sqlite3_free(err);
    }
}

// ─── Static file serving helpers ────────────────────────────────────────────

static std::string read_file_content(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return "";
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static std::string guess_mime(const std::string& path) {
    if (path.size() >= 5 && path.substr(path.size()-5) == ".html") return "text/html";
    if (path.size() >= 4 && path.substr(path.size()-4) == ".css")  return "text/css";
    if (path.size() >= 3 && path.substr(path.size()-3) == ".js")   return "application/javascript";
    if (path.size() >= 5 && path.substr(path.size()-5) == ".json") return "application/json";
    if (path.size() >= 4 && path.substr(path.size()-4) == ".png")  return "image/png";
    if (path.size() >= 4 && path.substr(path.size()-4) == ".jpg")  return "image/jpeg";
    if (path.size() >= 4 && path.substr(path.size()-4) == ".svg")  return "image/svg+xml";
    if (path.size() >= 4 && path.substr(path.size()-4) == ".ico")  return "image/x-icon";
    return "application/octet-stream";
}

// ─── Main ───────────────────────────────────────────────────────────────────

int main() {
    // Determine directory where the executable lives
    fs::path exe_dir = fs::current_path();

    // Open (or create) the SQLite database
    std::string db_path = (exe_dir / "expenses.db").string();
    if (sqlite3_open(db_path.c_str(), &db) != SQLITE_OK) {
        std::cerr << "Cannot open database: " << sqlite3_errmsg(db) << "\n";
        return 1;
    }
    init_db();

    httplib::Server svr;

    // Determine static file paths
    std::string templates_dir = (exe_dir / "templates").string();
    std::string static_dir    = (exe_dir / "templates" / "static").string();

    // ── Serve index.html ────────────────────────────────────────────────
    svr.Get("/", [&](const httplib::Request&, httplib::Response& res) {
        std::string html = read_file_content(templates_dir + "/index.html");
        if (html.empty()) {
            res.status = 404;
            res.set_content("index.html not found", "text/plain");
            return;
        }
        res.set_content(html, "text/html");
    });

    // ── Serve static assets (/static/*) ─────────────────────────────────
    svr.Get(R"(/static/(.+))", [&](const httplib::Request& req, httplib::Response& res) {
        std::string file = req.matches[1];
        // Prevent directory traversal
        if (file.find("..") != std::string::npos) {
            res.status = 403;
            return;
        }
        std::string path = static_dir + "/" + file;
        std::string content = read_file_content(path);
        if (content.empty()) {
            res.status = 404;
            res.set_content("Not found", "text/plain");
            return;
        }
        res.set_content(content, guess_mime(path));
    });

    // =====================================================================
    //  API: EXPENSES
    // =====================================================================

    // GET /api/expenses
    svr.Get("/api/expenses", [](const httplib::Request&, httplib::Response& res) {
        std::lock_guard<std::mutex> lk(db_mutex);
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "SELECT id, date, category, description, amount "
                          "FROM expenses ORDER BY date DESC, id DESC";
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            res.status = 500;
            res.set_content(R"({"error":"Database error"})", "application/json");
            return;
        }

        std::ostringstream json;
        json << "[";
        bool first = true;
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            if (!first) json << ",";
            first = false;
            int id = sqlite3_column_int(stmt, 0);
            const char* date = (const char*)sqlite3_column_text(stmt, 1);
            const char* cat  = (const char*)sqlite3_column_text(stmt, 2);
            const char* desc = (const char*)sqlite3_column_text(stmt, 3);
            double amt = sqlite3_column_double(stmt, 4);

            json << "{"
                 << "\"id\":" << id << ","
                 << "\"date\":\"" << json_escape(date ? date : "") << "\","
                 << "\"category\":\"" << json_escape(cat ? cat : "") << "\","
                 << "\"description\":\"" << json_escape(desc ? desc : "") << "\","
                 << "\"amount\":" << fmt2(amt)
                 << "}";
        }
        json << "]";
        sqlite3_finalize(stmt);
        res.set_content(json.str(), "application/json");
    });

    // POST /api/expenses
    svr.Post("/api/expenses", [](const httplib::Request& req, httplib::Response& res) {
        auto data = parse_json(req.body);
        std::string date = data.get("date");
        std::string category = data.get("category");
        std::string description = data.get("description");
        double amount = data.getDouble("amount");

        if (!valid_date(date)) {
            res.status = 400;
            res.set_content(R"({"error":"Enter a valid date (YYYY-MM-DD)."})", "application/json");
            return;
        }
        if (category.empty()) {
            res.status = 400;
            res.set_content(R"({"error":"Category is required."})", "application/json");
            return;
        }
        if (amount <= 0) {
            res.status = 400;
            res.set_content(R"({"error":"Amount must be greater than zero."})", "application/json");
            return;
        }

        std::lock_guard<std::mutex> lk(db_mutex);
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "INSERT INTO expenses (date, category, description, amount) VALUES (?,?,?,?)";
        sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        sqlite3_bind_text(stmt, 1, date.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, category.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, description.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(stmt, 4, amount);

        if (sqlite3_step(stmt) != SQLITE_DONE) {
            res.status = 500;
            res.set_content(R"({"error":"Failed to insert expense."})", "application/json");
            sqlite3_finalize(stmt);
            return;
        }

        int64_t new_id = sqlite3_last_insert_rowid(db);
        sqlite3_finalize(stmt);

        res.status = 201;
        res.set_content("{\"message\":\"Expense added!\",\"id\":" +
                        std::to_string(new_id) + "}", "application/json");
    });

    // PUT /api/expenses/:id
    svr.Put(R"(/api/expenses/(\d+))", [](const httplib::Request& req, httplib::Response& res) {
        int expense_id = std::stoi(req.matches[1]);
        auto data = parse_json(req.body);

        std::string date = data.get("date");
        std::string category = data.get("category");
        std::string description = data.get("description");
        double amount = data.getDouble("amount");

        if (!valid_date(date) || category.empty() || amount <= 0) {
            res.status = 400;
            res.set_content(R"({"error":"Please enter valid expense details."})", "application/json");
            return;
        }

        std::lock_guard<std::mutex> lk(db_mutex);
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "UPDATE expenses SET date=?, category=?, description=?, amount=? WHERE id=?";
        sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        sqlite3_bind_text(stmt, 1, date.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, category.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, description.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(stmt, 4, amount);
        sqlite3_bind_int(stmt, 5, expense_id);

        sqlite3_step(stmt);
        int changes = sqlite3_changes(db);
        sqlite3_finalize(stmt);

        if (changes == 0) {
            res.status = 404;
            res.set_content(R"({"error":"Expense not found."})", "application/json");
            return;
        }
        res.set_content(R"({"message":"Expense updated!"})", "application/json");
    });

    // DELETE /api/expenses/:id
    svr.Delete(R"(/api/expenses/(\d+))", [](const httplib::Request& req, httplib::Response& res) {
        int expense_id = std::stoi(req.matches[1]);

        std::lock_guard<std::mutex> lk(db_mutex);
        sqlite3_stmt* stmt = nullptr;
        sqlite3_prepare_v2(db, "DELETE FROM expenses WHERE id=?", -1, &stmt, nullptr);
        sqlite3_bind_int(stmt, 1, expense_id);
        sqlite3_step(stmt);
        int changes = sqlite3_changes(db);
        sqlite3_finalize(stmt);

        if (changes == 0) {
            res.status = 404;
            res.set_content(R"({"error":"Expense not found."})", "application/json");
            return;
        }
        res.set_content(R"({"message":"Expense deleted!"})", "application/json");
    });

    // =====================================================================
    //  API: BUDGETS
    // =====================================================================

    // GET /api/budgets
    svr.Get("/api/budgets", [](const httplib::Request&, httplib::Response& res) {
        std::lock_guard<std::mutex> lk(db_mutex);
        sqlite3_stmt* stmt = nullptr;
        sqlite3_prepare_v2(db, "SELECT month, amount FROM budgets ORDER BY month DESC",
                           -1, &stmt, nullptr);

        std::ostringstream json;
        json << "[";
        bool first = true;
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            if (!first) json << ",";
            first = false;
            const char* month = (const char*)sqlite3_column_text(stmt, 0);
            double amount = sqlite3_column_double(stmt, 1);
            json << "{\"month\":\"" << json_escape(month ? month : "")
                 << "\",\"amount\":" << fmt2(amount) << "}";
        }
        json << "]";
        sqlite3_finalize(stmt);
        res.set_content(json.str(), "application/json");
    });

    // POST /api/budgets
    svr.Post("/api/budgets", [](const httplib::Request& req, httplib::Response& res) {
        auto data = parse_json(req.body);
        std::string month = data.get("month");
        double amount = data.getDouble("amount", -1);

        if (!valid_month(month)) {
            res.status = 400;
            res.set_content(R"({"error":"Month must use YYYY-MM format."})", "application/json");
            return;
        }
        if (amount < 0) {
            res.status = 400;
            res.set_content(R"({"error":"Budget cannot be negative."})", "application/json");
            return;
        }

        std::lock_guard<std::mutex> lk(db_mutex);
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "INSERT INTO budgets (month, amount) VALUES (?, ?) "
                          "ON CONFLICT(month) DO UPDATE SET amount=excluded.amount";
        sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        sqlite3_bind_text(stmt, 1, month.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(stmt, 2, amount);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);

        res.set_content(R"({"message":"Budget saved!"})", "application/json");
    });

    // =====================================================================
    //  API: SAVINGS GOALS
    // =====================================================================

    // GET /api/goals
    svr.Get("/api/goals", [](const httplib::Request&, httplib::Response& res) {
        std::lock_guard<std::mutex> lk(db_mutex);
        sqlite3_stmt* stmt = nullptr;
        sqlite3_prepare_v2(db,
            "SELECT id, name, target, saved, deadline FROM savings_goals ORDER BY deadline",
            -1, &stmt, nullptr);

        std::ostringstream json;
        json << "[";
        bool first = true;
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            if (!first) json << ",";
            first = false;
            int id = sqlite3_column_int(stmt, 0);
            const char* name = (const char*)sqlite3_column_text(stmt, 1);
            double target = sqlite3_column_double(stmt, 2);
            double saved  = sqlite3_column_double(stmt, 3);
            const char* deadline = (const char*)sqlite3_column_text(stmt, 4);

            double remaining = std::max(0.0, target - saved);
            double progress  = target > 0 ? std::min(100.0, saved / target * 100.0) : 0;

            json << "{"
                 << "\"id\":" << id << ","
                 << "\"name\":\"" << json_escape(name ? name : "") << "\","
                 << "\"target\":" << fmt2(target) << ","
                 << "\"saved\":" << fmt2(saved) << ","
                 << "\"deadline\":\"" << json_escape(deadline ? deadline : "") << "\","
                 << "\"remaining\":" << fmt2(remaining) << ","
                 << "\"progress\":" << fmt1(progress)
                 << "}";
        }
        json << "]";
        sqlite3_finalize(stmt);
        res.set_content(json.str(), "application/json");
    });

    // POST /api/goals
    svr.Post("/api/goals", [](const httplib::Request& req, httplib::Response& res) {
        auto data = parse_json(req.body);
        std::string name     = data.get("name");
        std::string deadline = data.get("deadline");
        double target = data.getDouble("target");
        double saved  = data.getDouble("saved");

        if (name.empty() || !valid_date(deadline)) {
            res.status = 400;
            res.set_content(R"({"error":"Enter a goal name and valid deadline."})", "application/json");
            return;
        }
        if (target <= 0 || saved < 0 || saved > target) {
            res.status = 400;
            res.set_content(R"({"error":"Check your target and saved amounts."})", "application/json");
            return;
        }

        std::lock_guard<std::mutex> lk(db_mutex);
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "INSERT INTO savings_goals (name, target, saved, deadline) VALUES (?,?,?,?)";
        sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(stmt, 2, target);
        sqlite3_bind_double(stmt, 3, saved);
        sqlite3_bind_text(stmt, 4, deadline.c_str(), -1, SQLITE_TRANSIENT);

        if (sqlite3_step(stmt) != SQLITE_DONE) {
            res.status = 500;
            res.set_content(R"({"error":"Failed to create goal."})", "application/json");
            sqlite3_finalize(stmt);
            return;
        }

        int64_t new_id = sqlite3_last_insert_rowid(db);
        sqlite3_finalize(stmt);

        res.status = 201;
        res.set_content("{\"message\":\"Savings goal created!\",\"id\":" +
                        std::to_string(new_id) + "}", "application/json");
    });

    // PUT /api/goals/:id
    svr.Put(R"(/api/goals/(\d+))", [](const httplib::Request& req, httplib::Response& res) {
        int goal_id = std::stoi(req.matches[1]);
        auto data = parse_json(req.body);

        std::string name     = data.get("name");
        std::string deadline = data.get("deadline");
        double target = data.getDouble("target");
        double saved  = data.getDouble("saved");

        if (name.empty() || !valid_date(deadline)) {
            res.status = 400;
            res.set_content(R"({"error":"Enter a goal name and valid deadline."})", "application/json");
            return;
        }
        if (target <= 0 || saved < 0 || saved > target) {
            res.status = 400;
            res.set_content(R"({"error":"Check your target and saved amounts."})", "application/json");
            return;
        }

        std::lock_guard<std::mutex> lk(db_mutex);
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "UPDATE savings_goals SET name=?, target=?, saved=?, deadline=? WHERE id=?";
        sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(stmt, 2, target);
        sqlite3_bind_double(stmt, 3, saved);
        sqlite3_bind_text(stmt, 4, deadline.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 5, goal_id);

        sqlite3_step(stmt);
        int changes = sqlite3_changes(db);
        sqlite3_finalize(stmt);

        if (changes == 0) {
            res.status = 404;
            res.set_content(R"({"error":"Goal not found."})", "application/json");
            return;
        }
        res.set_content(R"({"message":"Goal updated!"})", "application/json");
    });

    // DELETE /api/goals/:id
    svr.Delete(R"(/api/goals/(\d+))", [](const httplib::Request& req, httplib::Response& res) {
        int goal_id = std::stoi(req.matches[1]);

        std::lock_guard<std::mutex> lk(db_mutex);
        sqlite3_stmt* stmt = nullptr;
        sqlite3_prepare_v2(db, "DELETE FROM savings_goals WHERE id=?", -1, &stmt, nullptr);
        sqlite3_bind_int(stmt, 1, goal_id);
        sqlite3_step(stmt);
        int changes = sqlite3_changes(db);
        sqlite3_finalize(stmt);

        if (changes == 0) {
            res.status = 404;
            res.set_content(R"({"error":"Goal not found."})", "application/json");
            return;
        }
        res.set_content(R"({"message":"Goal deleted!"})", "application/json");
    });

    // =====================================================================
    //  API: NO-SPEND CHALLENGES
    // =====================================================================

    // GET /api/challenges
    svr.Get("/api/challenges", [](const httplib::Request&, httplib::Response& res) {
        std::lock_guard<std::mutex> lk(db_mutex);
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "SELECT id, name, start_date, end_date, duration_days, "
                          "target_savings, non_essential_categories, status, notes "
                          "FROM no_spend_challenges ORDER BY id DESC";
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            res.status = 500;
            res.set_content(R"({"error":"Database error"})", "application/json");
            return;
        }

        std::string today = get_today_str();

        std::ostringstream json;
        json << "[";
        bool first = true;

        while (sqlite3_step(stmt) == SQLITE_ROW) {
            if (!first) json << ",";
            first = false;

            int id                   = sqlite3_column_int(stmt, 0);
            const char* name         = (const char*)sqlite3_column_text(stmt, 1);
            const char* start_date   = (const char*)sqlite3_column_text(stmt, 2);
            const char* end_date     = (const char*)sqlite3_column_text(stmt, 3);
            int duration_days        = sqlite3_column_int(stmt, 4);
            double target_savings    = sqlite3_column_double(stmt, 5);
            const char* non_ess_cats = (const char*)sqlite3_column_text(stmt, 6);
            const char* status       = (const char*)sqlite3_column_text(stmt, 7);
            const char* notes        = (const char*)sqlite3_column_text(stmt, 8);

            std::string s_name     = name ? name : "";
            std::string s_start    = start_date ? start_date : "";
            std::string s_end      = end_date ? end_date : "";
            std::string s_non_ess  = non_ess_cats ? non_ess_cats : "";
            std::string s_status   = status ? status : "active";
            std::string s_notes    = notes ? notes : "";

            if (duration_days <= 0) duration_days = 7;

            // Fetch expenses within challenge range
            sqlite3_stmt* exp_stmt = nullptr;
            const char* exp_sql = "SELECT date, category, amount FROM expenses WHERE date >= ? AND date <= ?";
            sqlite3_prepare_v2(db, exp_sql, -1, &exp_stmt, nullptr);
            sqlite3_bind_text(exp_stmt, 1, s_start.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(exp_stmt, 2, s_end.c_str(), -1, SQLITE_TRANSIENT);

            std::map<std::string, double> non_essential_by_date;
            double total_spent = 0.0;
            double non_essential_spent = 0.0;

            while (sqlite3_step(exp_stmt) == SQLITE_ROW) {
                const char* d = (const char*)sqlite3_column_text(exp_stmt, 0);
                const char* c = (const char*)sqlite3_column_text(exp_stmt, 1);
                double a      = sqlite3_column_double(exp_stmt, 2);

                std::string date_str = d ? d : "";
                std::string cat_str  = c ? c : "";

                total_spent += a;
                if (is_category_non_essential(cat_str, s_non_ess)) {
                    non_essential_spent += a;
                    non_essential_by_date[date_str] += a;
                }
            }
            sqlite3_finalize(exp_stmt);

            // Calculate daily breakdown for the 7 (or N) days
            int clean_days = 0;
            int failed_days = 0;
            std::ostringstream days_json;
            days_json << "[";

            for (int i = 0; i < duration_days; ++i) {
                if (i > 0) days_json << ",";
                std::string day_date = add_days(s_start, i);
                double day_spent = non_essential_by_date[day_date];
                std::string day_status;

                if (day_date > today) {
                    day_status = "upcoming";
                } else if (day_spent > 0.001) {
                    day_status = "spent";
                    failed_days++;
                } else {
                    day_status = "clean";
                    clean_days++;
                }

                days_json << "{"
                          << "\"day\":" << (i + 1) << ","
                          << "\"date\":\"" << json_escape(day_date) << "\","
                          << "\"spent\":" << fmt2(day_spent) << ","
                          << "\"status\":\"" << day_status << "\""
                          << "}";
            }
            days_json << "]";

            // Days calculations
            int days_passed = 0;
            if (today >= s_start) {
                int diff = days_diff(s_start, today) + 1;
                days_passed = std::max(0, std::min(duration_days, diff));
            }
            int days_remaining = std::max(0, duration_days - days_passed);

            // Savings achieved = target_savings - non_essential_spent (capped at 0 min)
            double savings_achieved = std::max(0.0, target_savings - non_essential_spent);
            double progress_percent = duration_days > 0 ? std::min(100.0, (clean_days * 100.0) / duration_days) : 0;

            json << "{"
                 << "\"id\":" << id << ","
                 << "\"name\":\"" << json_escape(s_name) << "\","
                 << "\"start_date\":\"" << json_escape(s_start) << "\","
                 << "\"end_date\":\"" << json_escape(s_end) << "\","
                 << "\"duration_days\":" << duration_days << ","
                 << "\"target_savings\":" << fmt2(target_savings) << ","
                 << "\"non_essential_categories\":\"" << json_escape(s_non_ess) << "\","
                 << "\"status\":\"" << json_escape(s_status) << "\","
                 << "\"notes\":\"" << json_escape(s_notes) << "\","
                 << "\"total_spent\":" << fmt2(total_spent) << ","
                 << "\"non_essential_spent\":" << fmt2(non_essential_spent) << ","
                 << "\"savings_achieved\":" << fmt2(savings_achieved) << ","
                 << "\"clean_days\":" << clean_days << ","
                 << "\"failed_days\":" << failed_days << ","
                 << "\"days_passed\":" << days_passed << ","
                 << "\"days_remaining\":" << days_remaining << ","
                 << "\"progress_percent\":" << fmt1(progress_percent) << ","
                 << "\"days\":" << days_json.str()
                 << "}";
        }

        json << "]";
        sqlite3_finalize(stmt);
        res.set_content(json.str(), "application/json");
    });

    // POST /api/challenges
    svr.Post("/api/challenges", [](const httplib::Request& req, httplib::Response& res) {
        auto data = parse_json(req.body);
        std::string name       = data.get("name", "7-Day No-Spend Challenge");
        std::string start_date = data.get("start_date");
        int duration_days      = data.getInt("duration_days", 7);
        double target_savings  = data.getDouble("target_savings", 0.0);
        std::string non_ess    = data.get("non_essential_categories", "Food & Dining,Shopping,Entertainment,Others");
        std::string notes      = data.get("notes");

        if (name.empty()) name = "7-Day No-Spend Challenge";
        if (!valid_date(start_date)) start_date = get_today_str();
        if (duration_days <= 0) duration_days = 7;
        if (target_savings < 0) target_savings = 0.0;

        std::string end_date = add_days(start_date, duration_days - 1);

        std::lock_guard<std::mutex> lk(db_mutex);
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "INSERT INTO no_spend_challenges "
                          "(name, start_date, end_date, duration_days, target_savings, non_essential_categories, status, notes) "
                          "VALUES (?, ?, ?, ?, ?, ?, 'active', ?)";
        sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, start_date.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, end_date.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 4, duration_days);
        sqlite3_bind_double(stmt, 5, target_savings);
        sqlite3_bind_text(stmt, 6, non_ess.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 7, notes.c_str(), -1, SQLITE_TRANSIENT);

        if (sqlite3_step(stmt) != SQLITE_DONE) {
            res.status = 500;
            res.set_content(R"({"error":"Failed to create challenge."})", "application/json");
            sqlite3_finalize(stmt);
            return;
        }

        int64_t new_id = sqlite3_last_insert_rowid(db);
        sqlite3_finalize(stmt);

        res.status = 201;
        res.set_content("{\"message\":\"No-spend challenge started!\",\"id\":" +
                        std::to_string(new_id) + "}", "application/json");
    });

    // PUT /api/challenges/:id
    svr.Put(R"(/api/challenges/(\d+))", [](const httplib::Request& req, httplib::Response& res) {
        int challenge_id = std::stoi(req.matches[1]);
        auto data = parse_json(req.body);

        std::string status = data.get("status");
        if (status.empty()) status = "completed";

        std::lock_guard<std::mutex> lk(db_mutex);
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "UPDATE no_spend_challenges SET status=? WHERE id=?";
        sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        sqlite3_bind_text(stmt, 1, status.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 2, challenge_id);

        sqlite3_step(stmt);
        int changes = sqlite3_changes(db);
        sqlite3_finalize(stmt);

        if (changes == 0) {
            res.status = 404;
            res.set_content(R"({"error":"Challenge not found."})", "application/json");
            return;
        }
        res.set_content(R"({"message":"Challenge updated!"})", "application/json");
    });

    // DELETE /api/challenges/:id
    svr.Delete(R"(/api/challenges/(\d+))", [](const httplib::Request& req, httplib::Response& res) {
        int challenge_id = std::stoi(req.matches[1]);

        std::lock_guard<std::mutex> lk(db_mutex);
        sqlite3_stmt* stmt = nullptr;
        sqlite3_prepare_v2(db, "DELETE FROM no_spend_challenges WHERE id=?", -1, &stmt, nullptr);
        sqlite3_bind_int(stmt, 1, challenge_id);
        sqlite3_step(stmt);
        int changes = sqlite3_changes(db);
        sqlite3_finalize(stmt);

        if (changes == 0) {
            res.status = 404;
            res.set_content(R"({"error":"Challenge not found."})", "application/json");
            return;
        }
        res.set_content(R"({"message":"Challenge deleted!"})", "application/json");
    });

    // =====================================================================
    //  API: DASHBOARD SUMMARY
    // =====================================================================

    svr.Get("/api/dashboard", [](const httplib::Request& req, httplib::Response& res) {
        // Determine which month to query
        std::string month;
        if (req.has_param("month")) {
            month = req.get_param_value("month");
        }
        if (month.empty()) {
            time_t now = time(nullptr);
            struct tm t;
#ifdef _WIN32
            localtime_s(&t, &now);
#else
            localtime_r(&now, &t);
#endif
            char buf[8];
            snprintf(buf, sizeof(buf), "%04d-%02d", t.tm_year + 1900, t.tm_mon + 1);
            month = buf;
        }

        std::string like_pattern = month + "%";

        std::lock_guard<std::mutex> lk(db_mutex);

        // Total expenses for the month
        double total = 0;
        {
            sqlite3_stmt* stmt = nullptr;
            sqlite3_prepare_v2(db,
                "SELECT COALESCE(SUM(amount), 0) FROM expenses WHERE date LIKE ?",
                -1, &stmt, nullptr);
            sqlite3_bind_text(stmt, 1, like_pattern.c_str(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(stmt) == SQLITE_ROW)
                total = sqlite3_column_double(stmt, 0);
            sqlite3_finalize(stmt);
        }

        // Category breakdown
        std::ostringstream cats_json;
        cats_json << "{";
        {
            sqlite3_stmt* stmt = nullptr;
            sqlite3_prepare_v2(db,
                "SELECT category, SUM(amount) AS total FROM expenses "
                "WHERE date LIKE ? GROUP BY category ORDER BY total DESC",
                -1, &stmt, nullptr);
            sqlite3_bind_text(stmt, 1, like_pattern.c_str(), -1, SQLITE_TRANSIENT);
            bool first = true;
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                if (!first) cats_json << ",";
                first = false;
                const char* cat = (const char*)sqlite3_column_text(stmt, 0);
                double cat_total = sqlite3_column_double(stmt, 1);
                cats_json << "\"" << json_escape(cat ? cat : "") << "\":"
                          << fmt2(cat_total);
            }
            sqlite3_finalize(stmt);
        }
        cats_json << "}";

        // Budget for the month
        double budget = 0;
        {
            sqlite3_stmt* stmt = nullptr;
            sqlite3_prepare_v2(db,
                "SELECT amount FROM budgets WHERE month=?",
                -1, &stmt, nullptr);
            sqlite3_bind_text(stmt, 1, month.c_str(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(stmt) == SQLITE_ROW)
                budget = sqlite3_column_double(stmt, 0);
            sqlite3_finalize(stmt);
        }

        // Active goals count
        int goal_count = 0;
        {
            sqlite3_stmt* stmt = nullptr;
            sqlite3_prepare_v2(db,
                "SELECT COUNT(*) FROM savings_goals WHERE saved < target",
                -1, &stmt, nullptr);
            if (sqlite3_step(stmt) == SQLITE_ROW)
                goal_count = sqlite3_column_int(stmt, 0);
            sqlite3_finalize(stmt);
        }

        // Active challenges summary
        int active_challenges = 0;
        std::string active_challenge_title = "None";
        std::string active_challenge_sub = "Start a 7-day challenge";
        {
            sqlite3_stmt* stmt = nullptr;
            sqlite3_prepare_v2(db,
                "SELECT name, start_date, duration_days FROM no_spend_challenges WHERE status='active' ORDER BY id DESC LIMIT 1",
                -1, &stmt, nullptr);
            if (sqlite3_step(stmt) == SQLITE_ROW) {
                const char* c_name = (const char*)sqlite3_column_text(stmt, 0);
                const char* c_start = (const char*)sqlite3_column_text(stmt, 1);
                int c_duration = sqlite3_column_int(stmt, 2);

                std::string today = get_today_str();
                std::string s_start = c_start ? c_start : today;
                int day_num = 1;
                if (today >= s_start) {
                    day_num = std::min(c_duration, std::max(1, days_diff(s_start, today) + 1));
                }

                active_challenge_title = std::string("Day ") + std::to_string(day_num) + " of " + std::to_string(c_duration);
                active_challenge_sub = c_name ? c_name : "7-Day No-Spend";

                sqlite3_stmt* cnt_stmt = nullptr;
                sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM no_spend_challenges WHERE status='active'", -1, &cnt_stmt, nullptr);
                if (sqlite3_step(cnt_stmt) == SQLITE_ROW) {
                    active_challenges = sqlite3_column_int(cnt_stmt, 0);
                }
                sqlite3_finalize(cnt_stmt);
            }
            sqlite3_finalize(stmt);
        }

        double remaining = budget - total;
        double budget_used = budget > 0 ? (total / budget * 100.0) : 0;

        std::ostringstream json;
        json << "{"
             << "\"month\":\"" << json_escape(month) << "\","
             << "\"total_expenses\":" << fmt2(total) << ","
             << "\"budget\":" << fmt2(budget) << ","
             << "\"remaining\":" << fmt2(remaining) << ","
             << "\"budget_used_percent\":" << fmt1(budget_used) << ","
             << "\"category_totals\":" << cats_json.str() << ","
             << "\"active_goals\":" << goal_count << ","
             << "\"active_challenges\":" << active_challenges << ","
             << "\"challenge_title\":\"" << json_escape(active_challenge_title) << "\","
             << "\"challenge_subtitle\":\"" << json_escape(active_challenge_sub) << "\""
             << "}";

        res.set_content(json.str(), "application/json");
    });

    // ── Start the server ────────────────────────────────────────────────
    const int PORT = 8080;
    std::cout << "============================================\n";
    std::cout << "  Personal Expense Tracker (C++ Web App)\n";
    std::cout << "============================================\n";
    std::cout << "  Server running at http://127.0.0.1:" << PORT << "\n";
    std::cout << "  Press Ctrl+C to stop.\n";
    std::cout << "============================================\n";

    svr.listen("0.0.0.0", PORT);

    sqlite3_close(db);
    return 0;
}
