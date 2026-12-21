#pragma once
#include <mysql/mysql.h>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using Rows = std::vector<std::vector<std::string>>;

inline std::string envOr(const char* key, const char* fallback) {
    const char* v = std::getenv(key);
    return (v && *v) ? std::string(v) : std::string(fallback);
}

class Db {
public:
    Db() {
        conn_ = mysql_init(nullptr);
        if (!conn_) throw std::runtime_error("mysql_init failed");

        mysql_options(conn_, MYSQL_SET_CHARSET_NAME, "utf8mb4");
        unsigned int timeout = 10;
        mysql_options(conn_, MYSQL_OPT_CONNECT_TIMEOUT, &timeout);

        std::string host = envOr("DB_HOST", "127.0.0.1");
        std::string user = envOr("DB_USER", "root");
        std::string pass = envOr("DB_PASS", "123456");
        std::string name = envOr("DB_NAME", "skillswap_db");
        unsigned int port = static_cast<unsigned int>(std::stoi(envOr("DB_PORT", "3306")));

        if (!mysql_real_connect(conn_, host.c_str(), user.c_str(), pass.c_str(),
                                name.c_str(), port, nullptr, 0)) {
            std::string err = mysql_error(conn_);
            mysql_close(conn_);
            conn_ = nullptr;
            throw std::runtime_error("MySQL connect error: " + err);
        }
    }

    ~Db() {
        if (conn_) mysql_close(conn_);
    }

    Db(const Db&) = delete;
    Db& operator=(const Db&) = delete;

    std::string esc(const std::string& raw) {
        std::string out(raw.size() * 2 + 1, '\0');
        unsigned long len = mysql_real_escape_string(conn_, out.data(), raw.c_str(), raw.size());
        out.resize(len);
        return out;
    }

    std::string q(const std::string& raw) {
        return "'" + esc(raw) + "'";
    }

    bool exec(const std::string& sql) {
        if (mysql_query(conn_, sql.c_str()) != 0) {
            lastError_ = mysql_error(conn_);
            std::cerr << "[SQL Error] " << lastError_ << "\n  -> " << sql << std::endl;
            return false;
        }
        lastError_.clear();
        return true;
    }

    Rows select(const std::string& sql) {
        Rows rows;
        if (mysql_query(conn_, sql.c_str()) != 0) {
            lastError_ = mysql_error(conn_);
            std::cerr << "[SQL Error] " << lastError_ << "\n  -> " << sql << std::endl;
            return rows;
        }
        lastError_.clear();
        MYSQL_RES* res = mysql_store_result(conn_);
        if (!res) return rows;

        int cols = static_cast<int>(mysql_num_fields(res));
        while (MYSQL_ROW r = mysql_fetch_row(res)) {
            std::vector<std::string> row;
            row.reserve(cols);
            for (int i = 0; i < cols; ++i) {
                row.emplace_back(r[i] ? r[i] : "");
            }
            rows.push_back(std::move(row));
        }
        mysql_free_result(res);
        return rows;
    }

    std::string scalar(const std::string& sql, const std::string& fallback = "") {
        Rows r = select(sql);
        if (r.empty() || r[0].empty()) return fallback;
        return r[0][0];
    }

    unsigned long long lastId() const { return mysql_insert_id(conn_); }
    unsigned long long affectedRows() const { return mysql_affected_rows(conn_); }
    const std::string& lastError() const { return lastError_; }

    bool begin()    { return exec("START TRANSACTION"); }
    bool commit()   { return exec("COMMIT"); }
    bool rollback() { return exec("ROLLBACK"); }

private:
    MYSQL* conn_ = nullptr;
    std::string lastError_;
};

// Tự động ROLLBACK nếu có lỗi giữa chừng trước khi gọi commit()
class TransactionGuard {
public:
    explicit TransactionGuard(Db& db) : db_(db) { active_ = db_.begin(); }
    ~TransactionGuard() { if (active_) db_.rollback(); }
    bool ok() const { return active_; }
    bool commit() {
        if (!active_) return false;
        active_ = false;
        return db_.commit();
    }
private:
    Db& db_;
    bool active_ = false;
};