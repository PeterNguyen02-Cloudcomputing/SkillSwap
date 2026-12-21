#include "crow_all.h"
#include "db.h"
#include "logic.h"
#include "workers.h"
#include <algorithm>
#include <csignal>
#include <iostream>
#include <string>
#include <vector>

using namespace skillswap;

struct CorsMiddleware {
    struct context {};
    void before_handle(crow::request& req, crow::response& res, context&) {
        if (req.method == crow::HTTPMethod::Options) {
            res.code = 204;
            res.add_header("Access-Control-Allow-Origin", "*");
            res.add_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
            res.add_header("Access-Control-Allow-Headers", "Content-Type, Authorization");
            res.end();
        }
    }
    void after_handle(crow::request&, crow::response& res, context&) {
        res.add_header("Access-Control-Allow-Origin", "*");
        res.add_header("Access-Control-Allow-Headers", "Content-Type, Authorization");
    }
};

static crow::App<CorsMiddleware>* g_appPtr = nullptr;
void handleSignal(int) { if (g_appPtr) g_appPtr->stop(); }

int safeInt(const char* raw, int fallback) {
    if (!raw || !*raw) return fallback;
    try { return std::stoi(raw); } catch (...) { return fallback; }
}

std::string getAuthUser(const crow::request& req, SessionStore& sessions) {
    std::string auth = req.get_header_value("Authorization");
    if (auth.rfind("Bearer ", 0) == 0) return sessions.lookup(auth.substr(7));

    std::string cookie = req.get_header_value("Cookie");
    size_t pos = cookie.find("sid=");
    if (pos != std::string::npos) {
        size_t end = cookie.find(';', pos);
        std::string sid = cookie.substr(pos + 4, end == std::string::npos ? end : end - (pos + 4));
        return sessions.lookup(sid);
    }
    return "";
}

crow::response jsonErr(int code, const std::string& msg) {
    crow::json::wvalue j;
    j["error"] = msg;
    return crow::response(code, j);
}

int main() {
    mysql_library_init(0, nullptr, nullptr);
    SessionStore sessions;

    crow::App<CorsMiddleware> app;
    g_appPtr = &app;
    std::signal(SIGINT, handleSignal);
    std::signal(SIGTERM, handleSignal);

    // 1. POST /api/register
    CROW_ROUTE(app, "/api/register").methods("POST"_method)
    ([&](const crow::request& req) {
        auto body = crow::json::load(req.body);
        if (!body || !body.has("student_id") || !body.has("full_name") ||
            !body.has("password") || !body.has("contact_info")) {
            return jsonErr(400, "Thieu thong tin dang ky");
        }

        std::string sid     = body["student_id"].s();
        std::string name    = body["full_name"].s();
        std::string pass    = body["password"].s();
        std::string contact = body["contact_info"].s();
        if (sid.empty() || sid.size() > 10 || name.empty() || name.size() > 50 || pass.size() < 6) {
            return jsonErr(400, "MSSV (<=10 ky tu), ho ten (<=50 ky tu) hoac mat khau (>=6) khong hop le");
        }

        Db db;
        TransactionGuard tx(db);
        if (!tx.ok()) return jsonErr(500, "Loi transaction");

        std::string hash = hashPassword(pass);
        if (!db.exec(
                "INSERT INTO Users (Student_ID, Full_Name, Password_Hash, Contact_Info, "
                "Token, Reputation, Is_Elite, Review_Debt, Last_Login) VALUES (" +
                db.q(sid) + ", " + db.q(name) + ", " + db.q(hash) + ", " + db.q(contact) +
                ", 3, 0.00, FALSE, FALSE, NOW())")) {
            return jsonErr(409, "Ma sinh vien da ton tai");
        }
        if (!db.exec("INSERT INTO Token_Transactions (Student_ID, Contract_ID, Amount, Type) VALUES (" +
                     db.q(sid) + ", NULL, 3, 'Initial')")) {
            return jsonErr(500, "Loi ghi so cai Token");
        }
        if (!tx.commit()) return jsonErr(500, "Commit that bai");

        crow::json::wvalue res;
        res["message"]    = "Dang ky thanh cong";
        res["student_id"] = sid;
        res["token"]      = 3;
        return crow::response(201, res);
    });

    // 2. POST /api/login
    CROW_ROUTE(app, "/api/login").methods("POST"_method)
    ([&](const crow::request& req) {
        auto body = crow::json::load(req.body);
        if (!body || !body.has("student_id") || !body.has("password")) {
            return jsonErr(400, "Thieu student_id hoac password");
        }
        std::string sid  = body["student_id"].s();
        std::string pass = body["password"].s();

        Db db;
        Rows rows = db.select(
            "SELECT Password_Hash, Full_Name, Token, Reputation, Is_Elite, Review_Debt "
            "FROM Users WHERE Student_ID = " + db.q(sid));
        if (rows.empty() || !verifyPassword(pass, rows[0][0])) {
            return jsonErr(401, "Sai ma sinh vien hoac mat khau");
        }

        db.exec("UPDATE Users SET Last_Login = NOW() WHERE Student_ID = " + db.q(sid));
        std::string token = sessions.create(sid);

        crow::json::wvalue j;
        j["session_id"]  = token;
        j["student_id"]  = sid;
        j["full_name"]   = rows[0][1];
        j["token"]       = std::stoi(rows[0][2]);
        j["reputation"]  = std::stod(rows[0][3]);
        j["is_elite"]    = (rows[0][4] == "1");
        j["review_debt"] = (rows[0][5] == "1");

        crow::response resp(200, j);
        resp.add_header("Set-Cookie", "sid=" + token + "; Path=/; HttpOnly; SameSite=Lax");
        return resp;
    });

    // 3. GET /api/me (Hồ sơ + danh sách hợp đồng Awaiting_Review bắt buộc chấm)
    CROW_ROUTE(app, "/api/me").methods("GET"_method)
    ([&](const crow::request& req) {
        std::string me = getAuthUser(req, sessions);
        if (me.empty()) return jsonErr(401, "Chua dang nhap");

        Db db;
        Rows u = db.select(
            "SELECT u.Student_ID, u.Full_Name, u.Contact_Info, u.Avatar_URL, u.Token, "
            "       u.Reputation, u.Is_Elite, u.Review_Debt, mp.Student_Intake_Status, "
            "       mp.Active_Contracts, mp.Max_Concurrent, mp.Offer_Count, mp.Max_Offers "
            "FROM Users u LEFT JOIN Mentor_Profile mp ON u.Student_ID = mp.Mentor_ID "
            "WHERE u.Student_ID = " + db.q(me));
        if (u.empty()) return jsonErr(404, "Khong tim thay user");

        Rows pendingReviews = db.select(
            "SELECT c.Contract_ID, o.Subject_Name, c.Review_Deadline, "
            "       CASE WHEN c.Mentor_ID = " + db.q(me) + " THEN c.Learner_ID ELSE c.Mentor_ID END "
            "FROM Contracts c JOIN Offers o ON c.Offer_ID = o.Offer_ID "
            "WHERE c.Status = 'Awaiting_Review' "
            "  AND (c.Mentor_ID = " + db.q(me) + " OR c.Learner_ID = " + db.q(me) + ") "
            "  AND NOT EXISTS (SELECT 1 FROM Reviews rv "
            "                  WHERE rv.Contract_ID = c.Contract_ID AND rv.Rater_ID = " + db.q(me) + ")");

        crow::json::wvalue j;
        j["student_id"]           = u[0][0];
        j["full_name"]            = u[0][1];
        j["contact_info"]         = u[0][2];
        j["avatar_url"]           = u[0][3];
        j["token"]                = std::stoi(u[0][4]);
        j["reputation"]           = std::stod(u[0][5]);
        j["is_elite"]             = (u[0][6] == "1");
        j["review_debt"]          = (u[0][7] == "1");
        j["is_mentor"]            = !u[0][8].empty();
        j["intake_status"]        = u[0][8];
        j["active_contracts"]     = u[0][9].empty() ? 0 : std::stoi(u[0][9]);
        j["max_concurrent"]       = u[0][10].empty() ? 3 : std::stoi(u[0][10]);
        j["offer_count"]          = u[0][11].empty() ? 0 : std::stoi(u[0][11]);
        j["max_offers"]           = u[0][12].empty() ? 5 : std::stoi(u[0][12]);
        j["unread_notifications"] = std::stoi(db.scalar(
            "SELECT COUNT(*) FROM Notifications WHERE Student_ID = " + db.q(me) +
            " AND Is_Read = FALSE", "0"));

        std::vector<crow::json::wvalue> modals;
        for (const auto& pr : pendingReviews) {
            crow::json::wvalue item;
            item["contract_id"]     = std::stoll(pr[0]);
            item["subject_name"]    = pr[1];
            item["review_deadline"] = pr[2];
            item["partner_id"]      = pr[3];
            modals.push_back(std::move(item));
        }
        j["mandatory_reviews"] = std::move(modals);
        return crow::response(200, j);
    });

    // 4. GET /api/categories
    CROW_ROUTE(app, "/api/categories").methods("GET"_method)
    ([&]() {
        Db db;
        Rows rows = db.select("SELECT Category_ID, Category_Name FROM Categories ORDER BY Category_ID");
        std::vector<crow::json::wvalue> arr;
        for (const auto& r : rows) {
            crow::json::wvalue c;
            c["category_id"]   = std::stoi(r[0]);
            c["category_name"] = r[1];
            arr.push_back(std::move(c));
        }
        crow::json::wvalue res;
        res["categories"] = std::move(arr);
        return crow::response(200, res);
    });

    // 5. GET /api/feed?page=1&category_id=&q=&free_only=0
    CROW_ROUTE(app, "/api/feed").methods("GET"_method)
    ([&](const crow::request& req) {
        int page = std::max(1, safeInt(req.url_params.get("page"), 1));
        int offset = (page - 1) * 10;

        Db db;
        std::string where = "WHERE o.Status = 'Available' ";
        if (const char* cat = req.url_params.get("category_id"); cat && *cat) {
            where += "AND o.Category_ID = " + std::to_string(safeInt(cat, 0)) + " ";
        }
        if (const char* kw = req.url_params.get("q"); kw && *kw) {
            where += "AND o.Subject_Name LIKE " + db.q("%" + std::string(kw) + "%") + " ";
        }
        if (const char* freeOnly = req.url_params.get("free_only");
            freeOnly && std::string(freeOnly) == "1") {
            where += "AND o.Price = 0 ";
        }

        Rows rows = db.select(
            "SELECT o.Offer_ID, o.Subject_Name, o.Description, o.Price, o.Duration_Days, "
            "       o.Created_At, c.Category_Name, u.Student_ID, u.Full_Name, "
            "       u.Reputation, u.Is_Elite "
            "FROM Offers o "
            "JOIN Categories c ON o.Category_ID = c.Category_ID "
            "JOIN Users u ON o.Mentor_ID = u.Student_ID " + where +
            "ORDER BY u.Reputation DESC, o.Created_At DESC "
            "LIMIT 10 OFFSET " + std::to_string(offset));

        std::vector<crow::json::wvalue> items;
        for (const auto& r : rows) {
            crow::json::wvalue o;
            o["offer_id"]      = std::stoll(r[0]);
            o["subject_name"]  = r[1];
            o["description"]   = r[2];
            o["price"]         = std::stoi(r[3]);
            o["duration_days"] = std::stoi(r[4]);
            o["created_at"]    = r[5];
            o["category_name"] = r[6];
            o["mentor_id"]     = r[7];
            o["mentor_name"]   = r[8];
            o["reputation"]    = std::stod(r[9]);
            o["is_elite"]      = (r[10] == "1");
            items.push_back(std::move(o));
        }

        crow::json::wvalue res;
        res["page"]   = page;
        res["offers"] = std::move(items);
        return crow::response(200, res);
    });

    // 6. POST /api/offers (Tạo Offer; tự tạo Mentor_Profile nếu là lần đầu đăng dạy)
    CROW_ROUTE(app, "/api/offers").methods("POST"_method)
    ([&](const crow::request& req) {
        std::string me = getAuthUser(req, sessions);
        if (me.empty()) return jsonErr(401, "Chua dang nhap");

        auto body = crow::json::load(req.body);
        if (!body || !body.has("category_id") || !body.has("subject_name") ||
            !body.has("price") || !body.has("duration_days")) {
            return jsonErr(400, "Thieu thong tin Offer");
        }

        int categoryId      = body["category_id"].i();
        std::string subject = body["subject_name"].s();
        std::string desc    = body.has("description") ? std::string(body["description"].s()) : "";
        int price           = body["price"].i();
        int duration        = body["duration_days"].i();

        if (subject.empty() || subject.size() > 100 || desc.size() > 200) {
            return jsonErr(400, "Ten mon (<=100) hoac mo ta (<=200) khong hop le");
        }
        if (price != 0 && price != 1) return jsonErr(400, "Price chi duoc la 0 hoac 1");
        if (duration < 7 || duration > 364) return jsonErr(400, "Duration_Days phai tu 7 den 364");

        Db db;
        TransactionGuard tx(db);
        if (!tx.ok()) return jsonErr(500, "Loi transaction");

        db.exec("INSERT IGNORE INTO Mentor_Profile (Mentor_ID, Student_Intake_Status, Status_Updated_At) "
                "VALUES (" + db.q(me) + ", 'Available', NOW())");

        Rows check = db.select(
            "SELECT u.Is_Elite, mp.Offer_Count, mp.Max_Offers "
            "FROM Users u JOIN Mentor_Profile mp ON u.Student_ID = mp.Mentor_ID "
            "WHERE u.Student_ID = " + db.q(me) + " FOR UPDATE");
        if (check.empty()) return jsonErr(404, "Khong tim thay ho so");

        if (price == 0 && check[0][0] != "1") {
            return jsonErr(403, "Chi Mentor Elite (Top 25%) moi duoc mo lop 0 Token");
        }
        if (std::stoi(check[0][1]) >= std::stoi(check[0][2])) {
            return jsonErr(400, "Ban da dat gioi han so bai dang toi da");
        }

        if (!db.exec(
                "INSERT INTO Offers (Mentor_ID, Category_ID, Subject_Name, Description, "
                "Price, Duration_Days, Status) VALUES (" +
                db.q(me) + ", " + std::to_string(categoryId) + ", " + db.q(subject) + ", " +
                db.q(desc) + ", " + std::to_string(price) + ", " + std::to_string(duration) +
                ", 'Available')")) {
            return jsonErr(400, "Khong tao duoc Offer: " + db.lastError());
        }
        unsigned long long offerId = db.lastId();

        if (!db.exec("UPDATE Mentor_Profile SET Offer_Count = Offer_Count + 1, "
                     "Status_Updated_At = NOW() WHERE Mentor_ID = " + db.q(me))) {
            return jsonErr(500, "Loi cap nhat Offer_Count");
        }
        if (!tx.commit()) return jsonErr(500, "Commit that bai");

        crow::json::wvalue res;
        res["offer_id"] = offerId;
        res["message"]  = "Dang Offer thanh cong";
        return crow::response(201, res);
    });

    // 7. POST /api/bookmarks & DELETE /api/bookmarks/<offer_id>
    CROW_ROUTE(app, "/api/bookmarks").methods("POST"_method)
    ([&](const crow::request& req) {
        std::string me = getAuthUser(req, sessions);
        if (me.empty()) return jsonErr(401, "Chua dang nhap");
        auto body = crow::json::load(req.body);
        if (!body || !body.has("offer_id")) return jsonErr(400, "Thieu offer_id");

        Db db;
        if (!db.exec("INSERT IGNORE INTO Bookmarks (Student_ID, Offer_ID) VALUES (" +
                     db.q(me) + ", " + std::to_string(body["offer_id"].i()) + ")")) {
            return jsonErr(400, "Khong luu duoc Bookmark");
        }
        crow::json::wvalue res;
        res["message"] = "Da luu bai dang";
        return crow::response(201, res);
    });

    CROW_ROUTE(app, "/api/bookmarks/<int>").methods("DELETE"_method)
    ([&](const crow::request& req, int offerId) {
        std::string me = getAuthUser(req, sessions);
        if (me.empty()) return jsonErr(401, "Chua dang nhap");
        Db db;
        db.exec("DELETE FROM Bookmarks WHERE Student_ID = " + db.q(me) +
                " AND Offer_ID = " + std::to_string(offerId));
        crow::json::wvalue res;
        res["message"] = "Da bo luu";
        return crow::response(200, res);
    });

    // 8. POST /api/requests (Learner bấm Need Matching)
    CROW_ROUTE(app, "/api/requests").methods("POST"_method)
    ([&](const crow::request& req) {
        std::string me = getAuthUser(req, sessions);
        if (me.empty()) return jsonErr(401, "Chua dang nhap");

        auto body = crow::json::load(req.body);
        if (!body || !body.has("offer_id")) return jsonErr(400, "Thieu offer_id");
        long long offerId = body["offer_id"].i();

        Db db;
        Rows u = db.select("SELECT Token, Review_Debt FROM Users WHERE Student_ID = " + db.q(me));
        if (u.empty()) return jsonErr(404, "User khong ton tai");
        if (u[0][1] == "1") {
            return jsonErr(403, "Tai khoan dang co Review_Debt, tam khoa tim lop");
        }

        Rows o = db.select(
            "SELECT Mentor_ID, Price, Status, Subject_Name FROM Offers WHERE Offer_ID = " +
            std::to_string(offerId));
        if (o.empty()) return jsonErr(404, "Khong tim thay Offer");
        if (o[0][2] != "Available") return jsonErr(400, "Lop nay hien khong con mo");
        if (o[0][0] == me) return jsonErr(400, "Khong the tu xin hoc lop cua chinh minh");
        if (o[0][1] == "1" && std::stoi(u[0][0]) < 1) {
            return jsonErr(400, "Ban da het Token Skill (can toi thieu 1 Token)");
        }
        if (hasMutualLock(db, me, o[0][0])) {
            return jsonErr(409, "Mutual Lock: Hai ban dang co khe uoc chua ket thuc");
        }

        if (!db.exec("INSERT INTO Requests (Offer_ID, Learner_ID, Status) VALUES (" +
                     std::to_string(offerId) + ", " + db.q(me) + ", 'Pending')")) {
            return jsonErr(409, "Ban da gui yeu cau cho lop nay roi");
        }
        unsigned long long reqId = db.lastId();
        notifyUser(db, o[0][0], "NEW_REQUEST",
            "Sinh vien " + me + " vua bam Need Matching vao lop " + o[0][3] + ".");

        crow::json::wvalue res;
        res["request_id"] = reqId;
        res["message"]    = "Da gui yeu cau Need Matching";
        return crow::response(201, res);
    });

    // 9. PUT /api/contracts/agree (action: "Agree" | "Decline")
    CROW_ROUTE(app, "/api/contracts/agree").methods("PUT"_method)
    ([&](const crow::request& req) {
        std::string me = getAuthUser(req, sessions);
        if (me.empty()) return jsonErr(401, "Chua dang nhap");

        auto body = crow::json::load(req.body);
        if (!body || !body.has("request_id")) return jsonErr(400, "Thieu request_id");
        long long requestId = body["request_id"].i();
        std::string action  = body.has("action") ? std::string(body["action"].s()) : "Agree";
        if (action != "Agree" && action != "Decline") {
            return jsonErr(400, "action chi duoc la Agree hoac Decline");
        }

        Db db;
        TransactionGuard tx(db);
        if (!tx.ok()) return jsonErr(500, "Loi transaction");

        Rows r = db.select(
            "SELECT rq.Offer_ID, rq.Learner_ID, rq.Status, "
            "       o.Mentor_ID, o.Price, o.Duration_Days, o.Status, o.Subject_Name "
            "FROM Requests rq JOIN Offers o ON rq.Offer_ID = o.Offer_ID "
            "WHERE rq.Request_ID = " + std::to_string(requestId) + " FOR UPDATE");
        if (r.empty()) return jsonErr(404, "Khong tim thay Request");

        long long offerId     = std::stoll(r[0][0]);
        std::string learnerId = r[0][1];
        std::string reqStatus = r[0][2];
        std::string mentorId  = r[0][3];
        int price             = std::stoi(r[0][4]);
        int duration          = std::stoi(r[0][5]);
        std::string offerSt   = r[0][6];
        std::string subject   = r[0][7];

        if (mentorId != me) return jsonErr(403, "Chi Mentor chu bai dang moi duoc duyet");
        if (reqStatus != "Pending") return jsonErr(400, "Yeu cau nay da duoc xu ly truoc do");

        if (action == "Decline") {
            if (!db.exec("UPDATE Requests SET Status = 'Decline', Responded_At = NOW() "
                         "WHERE Request_ID = " + std::to_string(requestId))) {
                return jsonErr(500, "Loi cap nhat Request");
            }
            notifyUser(db, learnerId, "MATCH_DECLINED",
                "Yeu cau hoc " + subject + " cua ban da bi Mentor tu choi.");
            tx.commit();
            crow::json::wvalue res;
            res["message"] = "Da tu choi yeu cau";
            return crow::response(200, res);
        }

        if (offerSt != "Available") return jsonErr(400, "Offer khong con Available");
        if (hasMutualLock(db, mentorId, learnerId)) {
            return jsonErr(409, "Mutual Lock: Hai ban dang co khe uoc chua ket thuc");
        }

        Rows mp = db.select(
            "SELECT Active_Contracts, Max_Concurrent FROM Mentor_Profile "
            "WHERE Mentor_ID = " + db.q(mentorId) + " FOR UPDATE");
        if (mp.empty() || std::stoi(mp[0][0]) >= std::stoi(mp[0][1])) {
            return jsonErr(400, "Mentor da dat gioi han khe uoc Active cung luc");
        }

        if (price == 1) {
            std::string lTok = db.scalar(
                "SELECT Token FROM Users WHERE Student_ID = " + db.q(learnerId) + " FOR UPDATE", "0");
            if (std::stoi(lTok) < 1) return jsonErr(400, "Learner khong du Token");
        }

        if (!db.exec("UPDATE Requests SET Status = 'Agree', Responded_At = NOW() "
                     "WHERE Request_ID = " + std::to_string(requestId))) return jsonErr(500, "Loi Request");
        if (!db.exec("UPDATE Offers SET Status = 'Busy' WHERE Offer_ID = " +
                     std::to_string(offerId))) return jsonErr(500, "Loi Offer");

        if (!db.exec(
                "INSERT INTO Contracts (Offer_ID, Request_ID, Mentor_ID, Learner_ID, Token_Cost, "
                "Start_Date, Duration_Days, End_Date, Status, Review_Status) VALUES (" +
                std::to_string(offerId) + ", " + std::to_string(requestId) + ", " +
                db.q(mentorId) + ", " + db.q(learnerId) + ", " + std::to_string(price) +
                ", NOW(), " + std::to_string(duration) +
                ", DATE_ADD(NOW(), INTERVAL " + std::to_string(duration) + " DAY), 'Active', 'None')")) {
            return jsonErr(500, "Loi tao Contract: " + db.lastError());
        }
        unsigned long long contractId = db.lastId();

        if (price == 1) {
            if (!db.exec("UPDATE Users SET Token = Token - 1 WHERE Student_ID = " + db.q(learnerId)))
                return jsonErr(500, "Loi tru Token Learner");
            if (!db.exec("UPDATE Users SET Token = Token + 1 WHERE Student_ID = " + db.q(mentorId)))
                return jsonErr(500, "Loi cong Token Mentor");
            if (!db.exec("INSERT INTO Token_Transactions (Student_ID, Contract_ID, Amount, Type) VALUES (" +
                         db.q(learnerId) + ", " + std::to_string(contractId) + ", -1, 'Learn')"))
                return jsonErr(500, "Loi log Learn");
            if (!db.exec("INSERT INTO Token_Transactions (Student_ID, Contract_ID, Amount, Type) VALUES (" +
                         db.q(mentorId) + ", " + std::to_string(contractId) + ", 1, 'Teach')"))
                return jsonErr(500, "Loi log Teach");
        }

        if (!db.exec(
                "UPDATE Mentor_Profile "
                "SET Active_Contracts = Active_Contracts + 1, "
                "    Student_Intake_Status = CASE WHEN Active_Contracts + 1 >= Max_Concurrent "
                "                                 THEN 'Busy' ELSE 'Available' END, "
                "    Status_Updated_At = NOW() "
                "WHERE Mentor_ID = " + db.q(mentorId))) {
            return jsonErr(500, "Loi cap nhat Mentor_Profile");
        }

        notifyUser(db, learnerId, "MATCH_AGREED",
            "Yeu cau hoc " + subject + " cua ban da duoc Mentor chap nhan.",
            static_cast<long long>(contractId));

        if (!tx.commit()) return jsonErr(500, "Commit that bai");

        crow::json::wvalue res;
        res["contract_id"] = contractId;
        res["message"]     = "Da tao khe uoc thanh cong";
        return crow::response(201, res);
    });

    // 10. POST /api/reviews (Đánh giá mù kép)
    CROW_ROUTE(app, "/api/reviews").methods("POST"_method)
    ([&](const crow::request& req) {
        std::string me = getAuthUser(req, sessions);
        if (me.empty()) return jsonErr(401, "Chua dang nhap");

        auto body = crow::json::load(req.body);
        if (!body || !body.has("contract_id") || !body.has("rating")) {
            return jsonErr(400, "Thieu contract_id hoac rating");
        }
        long long contractId = body["contract_id"].i();
        int rating           = body["rating"].i();
        if (rating < 1 || rating > 5) return jsonErr(400, "Rating phai tu 1 den 5");

        Db db;
        TransactionGuard tx(db);
        if (!tx.ok()) return jsonErr(500, "Loi transaction");

        Rows ct = db.select(
            "SELECT Mentor_ID, Learner_ID, Status FROM Contracts "
            "WHERE Contract_ID = " + std::to_string(contractId) + " FOR UPDATE");
        if (ct.empty()) return jsonErr(404, "Khong tim thay khe uoc");
        if (ct[0][2] != "Awaiting_Review") {
            return jsonErr(400, "Khe uoc chua o trang thai cho danh gia (Awaiting_Review)");
        }

        std::string partner;
        if (ct[0][0] == me)      partner = ct[0][1];
        else if (ct[0][1] == me) partner = ct[0][0];
        else return jsonErr(403, "Ban khong tham gia khe uoc nay");

        double myRep = std::stod(
            db.scalar("SELECT Reputation FROM Users WHERE Student_ID = " + db.q(me), "0.00"));
        double baseScore = calcBaseWeightedScore(rating, myRep);

        if (!db.exec(
                "INSERT INTO Reviews (Contract_ID, Rater_ID, Ratee_ID, Rating, "
                "Rater_Rep_Snapshot, Weighted_Score, Is_Revealed, Is_Auto) VALUES (" +
                std::to_string(contractId) + ", " + db.q(me) + ", " + db.q(partner) + ", " +
                std::to_string(rating) + ", " + fmtDec2(myRep) + ", " + fmtDec2(baseScore) +
                ", FALSE, FALSE)")) {
            return jsonErr(409, "Ban da nop danh gia cho khe uoc nay roi");
        }

        // Gỡ Review_Debt nếu không còn hợp đồng quá hạn nào khác chưa chấm
        std::string stillOverdue = db.scalar(
            "SELECT COUNT(*) FROM Contracts c "
            "WHERE c.Status = 'Awaiting_Review' AND c.Review_Deadline < NOW() "
            "  AND (c.Mentor_ID = " + db.q(me) + " OR c.Learner_ID = " + db.q(me) + ") "
            "  AND NOT EXISTS (SELECT 1 FROM Reviews rv "
            "                  WHERE rv.Contract_ID = c.Contract_ID AND rv.Rater_ID = " + db.q(me) + ")", "0");
        if (stillOverdue == "0") {
            db.exec("UPDATE Users SET Review_Debt = FALSE WHERE Student_ID = " + db.q(me));
        }

        int totalReviews = std::stoi(db.scalar(
            "SELECT COUNT(*) FROM Reviews WHERE Contract_ID = " + std::to_string(contractId), "0"));

        crow::json::wvalue res;
        if (totalReviews < 2) {
            db.exec("UPDATE Contracts SET Review_Status = 'Awaiting_Partner' "
                    "WHERE Contract_ID = " + std::to_string(contractId));
            if (!tx.commit()) return jsonErr(500, "Commit that bai");
            res["status"]  = "Awaiting_Partner";
            res["message"] = "Da nop danh gia. Dang cho doi tac cham de mo khoa ket qua.";
            return crow::response(200, res);
        }

        if (!finalizeContract(db, contractId) || !tx.commit()) {
            return jsonErr(500, "Loi chot khe uoc");
        }

        Rows revealed = db.select(
            "SELECT Rater_ID, Rating, Weighted_Score FROM Reviews "
            "WHERE Contract_ID = " + std::to_string(contractId));
        res["status"] = "Completed";
        for (const auto& rv : revealed) {
            if (rv[0] == me) {
                res["your_rating"] = std::stoi(rv[1]);
            } else {
                res["partner_rating"] = std::stoi(rv[1]);
                res["weighted_score"] = std::stod(rv[2]);
            }
        }
        return crow::response(200, res);
    });

    // 11. GET /api/dashboard (Request chờ duyệt + Hợp đồng + Thông tin liên lạc đối tác)
    CROW_ROUTE(app, "/api/dashboard").methods("GET"_method)
    ([&](const crow::request& req) {
        std::string me = getAuthUser(req, sessions);
        if (me.empty()) return jsonErr(401, "Chua dang nhap");

        Db db;
        Rows incoming = db.select(
            "SELECT rq.Request_ID, o.Offer_ID, o.Subject_Name, rq.Learner_ID, u.Full_Name, rq.Created_At "
            "FROM Requests rq JOIN Offers o ON rq.Offer_ID = o.Offer_ID "
            "JOIN Users u ON rq.Learner_ID = u.Student_ID "
            "WHERE o.Mentor_ID = " + db.q(me) + " AND rq.Status = 'Pending' "
            "ORDER BY rq.Created_At DESC");

        Rows contracts = db.select(
            "SELECT c.Contract_ID, o.Subject_Name, c.Status, c.Review_Status, c.Start_Date, "
            "       c.End_Date, c.Review_Deadline, c.Mentor_ID, m.Full_Name, m.Contact_Info, "
            "       c.Learner_ID, l.Full_Name, l.Contact_Info "
            "FROM Contracts c "
            "JOIN Offers o ON c.Offer_ID = o.Offer_ID "
            "JOIN Users m  ON c.Mentor_ID = m.Student_ID "
            "JOIN Users l  ON c.Learner_ID = l.Student_ID "
            "WHERE c.Mentor_ID = " + db.q(me) + " OR c.Learner_ID = " + db.q(me) + " "
            "ORDER BY c.Start_Date DESC");

        crow::json::wvalue j;
        std::vector<crow::json::wvalue> reqArr, ctArr;
        for (const auto& r : incoming) {
            crow::json::wvalue item;
            item["request_id"]   = std::stoll(r[0]);
            item["offer_id"]     = std::stoll(r[1]);
            item["subject_name"] = r[2];
            item["learner_id"]   = r[3];
            item["learner_name"] = r[4];
            item["created_at"]   = r[5];
            reqArr.push_back(std::move(item));
        }
        for (const auto& c : contracts) {
            bool isMentor = (c[7] == me);
            crow::json::wvalue item;
            item["contract_id"]     = std::stoll(c[0]);
            item["subject_name"]    = c[1];
            item["status"]          = c[2];
            item["review_status"]   = c[3];
            item["start_date"]      = c[4];
            item["end_date"]        = c[5];
            item["review_deadline"] = c[6];
            item["role"]            = isMentor ? "Mentor" : "Learner";
            item["partner_id"]      = isMentor ? c[10] : c[7];
            item["partner_name"]    = isMentor ? c[11] : c[8];
            item["partner_contact"] = isMentor ? c[12] : c[9];
            ctArr.push_back(std::move(item));
        }
        j["pending_requests"] = std::move(reqArr);
        j["contracts"]        = std::move(ctArr);
        return crow::response(200, j);
    });

    // 12. GET /api/notifications & PUT /api/notifications/read
    CROW_ROUTE(app, "/api/notifications").methods("GET"_method)
    ([&](const crow::request& req) {
        std::string me = getAuthUser(req, sessions);
        if (me.empty()) return jsonErr(401, "Chua dang nhap");

        Db db;
        Rows rows = db.select(
            "SELECT Notification_ID, Contract_ID, Type, Message, Is_Read, Created_At "
            "FROM Notifications WHERE Student_ID = " + db.q(me) +
            " ORDER BY Created_At DESC LIMIT 30");

        std::vector<crow::json::wvalue> arr;
        for (const auto& r : rows) {
            crow::json::wvalue n;
            n["notification_id"] = std::stoll(r[0]);
            n["contract_id"]     = r[1].empty() ? 0 : std::stoll(r[1]);
            n["type"]            = r[2];
            n["message"]         = r[3];
            n["is_read"]         = (r[4] == "1");
            n["created_at"]      = r[5];
            arr.push_back(std::move(n));
        }
        crow::json::wvalue res;
        res["notifications"] = std::move(arr);
        return crow::response(200, res);
    });

    CROW_ROUTE(app, "/api/notifications/read").methods("PUT"_method)
    ([&](const crow::request& req) {
        std::string me = getAuthUser(req, sessions);
        if (me.empty()) return jsonErr(401, "Chua dang nhap");
        Db db;
        db.exec("UPDATE Notifications SET Is_Read = TRUE WHERE Student_ID = " + db.q(me));
        crow::json::wvalue res;
        res["message"] = "Da danh dau da doc";
        return crow::response(200, res);
    });

    if (envOr("DISABLE_WORKERS", "0") != "1") {
        startWorkers();
    } else {
        std::cout << "[Workers] Dang tat (DISABLE_WORKERS=1).\n";
    }

    int port = safeInt(std::getenv("PORT"), 8080);
    std::cout << "[SkillSwap] Server running at http://127.0.0.1:" << port << "\n";
    app.port(port).multithreaded().run();

    stopWorkers();
    mysql_library_end();
    return 0;
}