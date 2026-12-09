// db.h - vài hàm nhỏ dùng chung để nói chuyện với MySQL (C API)
#pragma once
#include <mysql.h>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
using namespace std;

typedef vector<vector<string>> Rows;   // kết quả SELECT: Rows[dòng][cột]

// Đổi thông tin kết nối ở đây (hoặc đặt biến môi trường DB_HOST, DB_PASS...)
inline string env(const char* name, const char* fallback) {
    const char* v = getenv(name);
    return v ? v : fallback;
}

// Mở 1 kết nối tới MySQL. Mỗi thread phải tự mở kết nối RIÊNG.
inline MYSQL* connectDB() {
    MYSQL* c = mysql_init(nullptr);
    mysql_options(c, MYSQL_SET_CHARSET_NAME, "utf8mb4");
    if (!mysql_real_connect(c, env("DB_HOST", "127.0.0.1").c_str(),
                            env("DB_USER", "root").c_str(),
                            env("DB_PASS", "123456").c_str(),
                            env("DB_NAME", "skillswap").c_str(), 3306, nullptr, 0)) {
        cerr << "Loi ket noi MySQL: " << mysql_error(c) << endl;
        exit(1);
    }
    return c;
}

// Chạy lệnh INSERT / UPDATE / DELETE
inline bool run(MYSQL* c, const string& sql) {
    if (mysql_query(c, sql.c_str())) {
        cerr << "Loi SQL: " << mysql_error(c) << "\n  -> " << sql << endl;
        return false;
    }
    return true;
}

// Chạy lệnh SELECT, trả về toàn bộ dòng dưới dạng chuỗi
inline Rows query(MYSQL* c, const string& sql) {
    Rows rows;
    if (mysql_query(c, sql.c_str())) {
        cerr << "Loi SQL: " << mysql_error(c) << "\n  -> " << sql << endl;
        return rows;
    }
    MYSQL_RES* res = mysql_store_result(c);
    int cols = mysql_num_fields(res);
    while (MYSQL_ROW r = mysql_fetch_row(res)) {
        vector<string> one;
        for (int i = 0; i < cols; i++) one.push_back(r[i] ? r[i] : "NULL");
        rows.push_back(one);
    }
    mysql_free_result(res);
    return rows;
}

inline string S(long long x) { return to_string(x); }   // số nguyên -> chuỗi cho gọn
inline string D(double x)     { return to_string(x); }   // số thập phân -> chuỗi
