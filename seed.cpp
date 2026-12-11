// seed.cpp - Sinh dữ liệu giả: 50 User, 100 Khế ước (Contract) và các bảng liên quan.
// Dữ liệu tuân theo luật của dự án để test cho đúng:
//   - Mentor đang dạy tối đa 3 hợp đồng Active cùng lúc
//   - Mỗi cặp {A,B} chỉ có tối đa 1 hợp đồng Active (Mutual Lock)
//   - Offer đang có hợp đồng Active thì trạng thái 'Full'
//   - Learner phải còn Token mới được học lớp giá 1 Token
// LƯU Ý: chương trình XÓA SẠCH dữ liệu cũ (kể cả dữ liệu mẫu trong file .sql) rồi mới sinh mới.
#include "db.h"
#include <cstdlib>
#include <ctime>
#include <set>
#include <utility>
using namespace std;

const int NUM_USERS = 50;
const int NUM_MENTORS = 20;      // user 1..20 là Mentor (có Mentor_Profile và đăng Offer)
const int NUM_CONTRACTS = 100;
const int NUM_PENDING = 20;      // số yêu cầu đang chờ duyệt

// ---------- Dữ liệu dùng chung trong lúc sinh ----------
struct OfferInfo { int id, mentorId, cost, duration; };

vector<OfferInfo> offers;
vector<int> tokens(NUM_USERS + 1, 3);       // số Token hiện tại của từng user (id từ 1)
vector<int> activeCount(NUM_USERS + 1, 0);  // số hợp đồng Active mà mentor đang dạy
set<pair<int, int>> usedRequests;           // cặp (offer, learner) đã có yêu cầu (bảng Requests có UNIQUE)
set<pair<int, int>> activePairs;            // cặp {A,B} đang có hợp đồng Active
set<int> busyOffers;                        // offer đang có hợp đồng Active

int rnd(int a, int b) { return a + rand() % (b - a + 1); }   // số ngẫu nhiên từ a đến b

// 347 -> "3.47" (để ghi vào cột DECIMAL)
string dec2(int hundredths) {
    string cents = to_string(hundredths % 100);
    if (cents.size() < 2) cents = "0" + cents;
    return to_string(hundredths / 100) + "." + cents;
}

// ---------- 1. Xóa dữ liệu cũ ----------
// TRUNCATE làm id chạy lại từ 1, nên user_id = 1..50, offer_id = 1..40
void clearAll(Db& db) {
    db.run("SET FOREIGN_KEY_CHECKS = 0");
    const char* tables[] = {"Notifications", "Reputation_Log", "Token_Transactions", "Reviews",
                            "Contracts", "Requests", "Offers", "Categories", "Mentor_Profile", "Users"};
    for (const char* t : tables) db.run(string("TRUNCATE TABLE ") + t);
    db.run("SET FOREIGN_KEY_CHECKS = 1");
}

// ---------- 2. Users + Token ban đầu ----------
void seedUsers(Db& db) {
    const char* ho[] = {"Nguyen", "Tran", "Le", "Pham", "Hoang", "Vu", "Dang", "Bui"};
    const char* dem[] = {"Van", "Thi", "Minh", "Hoang", "Thu", "Quoc", "Ngoc", "Duc"};
    const char* ten[] = {"An", "Binh", "Cuong", "Dung", "Ha", "Khanh", "Linh", "Nam", "Phuong", "Quan", "Son", "Trang"};

    for (int i = 1; i <= NUM_USERS; i++) {
        string name = string(ho[rnd(0, 7)]) + " " + dem[rnd(0, 7)] + " " + ten[rnd(0, 11)];
        string email = "sv" + to_string(i) + "@hust.edu.vn";
        // Reputation random 0.00 - 5.00 (cột reputation_score chỉ cho phép 0..5)
        string rep = dec2(rnd(0, 500));

        db.run("INSERT INTO Users (full_name, email, password_hash, token_balance, reputation_score) VALUES ('" +
               name + "', '" + email + "', 'hash_gia_123456', 3, " + rep + ")");
        // Ghi sổ: mỗi user được cấp 3 Token ban đầu
        db.run("INSERT INTO Token_Transactions (user_id, contract_id, amount, transaction_type) VALUES (" +
               to_string(i) + ", NULL, 3, 'Initial_Grant')");
    }
}

// ---------- 3. Categories ----------
void seedCategories(Db& db) {
    db.run("INSERT INTO Categories (category_name, description) VALUES "
           "('Lap trinh', 'C++, Python, SQL, Web'), "
           "('Ngoai ngu', 'IELTS, TOEIC, giao tiep'), "
           "('Thiet ke', 'Figma, Photoshop, UI/UX'), "
           "('Ky nang mem', 'Thuyet trinh, quan ly thoi gian')");
}

// ---------- 4. Mentor_Profile + Offers ----------
// Mỗi mentor đăng 2 Offer. Mentor 1..5 có 1 lớp miễn phí (0 Token).
void seedMentorsAndOffers(Db& db) {
    int durations[] = {7, 14, 30, 45, 60};   // đều >= 7 ngày và < 365 ngày
    for (int m = 1; m <= NUM_MENTORS; m++) {
        db.run("INSERT INTO Mentor_Profile (mentor_id, bio) VALUES (" + to_string(m) +
               ", 'Mentor so " + to_string(m) + "')");

        for (int k = 0; k < 2; k++) {
            OfferInfo o;
            o.mentorId = m;
            o.cost = (k == 1 && m <= 5) ? 0 : 1;
            o.duration = durations[rnd(0, 4)];
            string title = "Lop hoc " + to_string(m) + "-" + to_string(k + 1);

            db.run("INSERT INTO Offers (mentor_id, category_id, title, token_cost, duration_days) VALUES (" +
                   to_string(m) + ", " + to_string(rnd(1, 4)) + ", '" + title + "', " +
                   to_string(o.cost) + ", " + to_string(o.duration) + ")");
            o.id = (int)db.lastId();
            offers.push_back(o);
        }
    }
}

// ---------- 5. Khế ước ----------

// Có 5 loại hợp đồng (chia theo số thứ tự để dễ test từng worker)
string kindOf(int i) {
    if (i < 65) return "completed";   // 65 hợp đồng đã hoàn thành, 2 bên đã chấm
    if (i < 80) return "running";     // 15 hợp đồng đang chạy
    if (i < 85) return "expired";     // 5 hợp đồng vừa hết hạn (còn trong 48h) -> Worker 1 xử lý
    if (i < 90) return "overdue";     // 5 hợp đồng quá hạn hơn 48h, 1 bên chưa chấm -> Worker 2 xử lý
    return "cancelled";               // 10 hợp đồng bị hủy
}

// Chọn ngẫu nhiên 1 Offer + 1 Learner thỏa luật. Không tìm được thì trả về false.
bool pickDeal(bool isActive, OfferInfo& offer, int& learner) {
    for (int attempt = 0; attempt < 2000; attempt++) {
        offer = offers[rnd(0, (int)offers.size() - 1)];
        learner = rnd(1, NUM_USERS);
        int mentor = offer.mentorId;

        if (learner == mentor) continue;                              // không tự học của mình
        if (usedRequests.count({offer.id, learner})) continue;        // đã xin lớp này rồi
        if (offer.cost == 1 && tokens[learner] == 0) continue;        // hết Token thì không học lớp 1 Token

        if (isActive) {
            if (activeCount[mentor] >= 3) continue;                   // mentor dạy tối đa 3 lớp cùng lúc
            if (busyOffers.count(offer.id)) continue;                 // lớp này đang bận
            if (activePairs.count({min(mentor, learner), max(mentor, learner)})) continue;   // Mutual Lock
        }
        return true;
    }
    return false;
}

void addTokenTx(Db& db, int userId, long long cid, int amount, const string& type) {
    db.run("INSERT INTO Token_Transactions (user_id, contract_id, amount, transaction_type) VALUES (" +
           to_string(userId) + ", " + to_string(cid) + ", " + to_string(amount) + ", '" + type + "')");
}

void addReview(Db& db, long long cid, int reviewer, int reviewee, int rating, bool revealed) {
    db.run("INSERT INTO Reviews (contract_id, reviewer_id, reviewee_id, rating, comment, is_revealed) VALUES (" +
           to_string(cid) + ", " + to_string(reviewer) + ", " + to_string(reviewee) + ", " +
           to_string(rating) + ", 'Danh gia tu dong sinh', " + (revealed ? "TRUE" : "FALSE") + ")");
}

void createContract(Db& db, const string& kind) {
    bool isActive = (kind == "running" || kind == "expired" || kind == "overdue");

    OfferInfo offer;
    int learner;
    if (!pickDeal(isActive, offer, learner)) {
        cout << "Khong tim duoc cap phu hop cho hop dong loai " << kind << endl;
        return;
    }
    int mentor = offer.mentorId;

    // (a) Tạo Request đã được chấp nhận
    db.run("INSERT INTO Requests (offer_id, learner_id, message, status) VALUES (" +
           to_string(offer.id) + ", " + to_string(learner) + ", 'Xin hoc lop nay', 'Accepted')");
    long long reqId = db.lastId();
    usedRequests.insert({offer.id, learner});

    // (b) Tính mốc thời gian: "startAgo" = bắt đầu cách đây bao nhiêu ngày
    int startAgo = 0, endAgo = -1;      // endAgo = -1 nghĩa là chưa kết thúc (completed_at = NULL)
    string status = "Active";
    if (kind == "completed") {
        startAgo = offer.duration + rnd(3, 60);
        endAgo = startAgo - offer.duration;
        status = "Completed";
    } else if (kind == "running") {
        startAgo = rnd(0, offer.duration - 1);   // còn trong thời hạn
    } else if (kind == "expired") {
        startAgo = offer.duration + 1;           // hết hạn cách đây 1 ngày (trong cửa sổ 48h)
    } else if (kind == "overdue") {
        startAgo = offer.duration + 3;           // hết hạn cách đây 3 ngày (đã quá 48h)
    } else {
        startAgo = rnd(1, 30);
        status = "Cancelled";
    }
    string completedAt = (endAgo >= 0) ? "NOW() - INTERVAL " + to_string(endAgo) + " DAY" : "NULL";

    // (c) Tạo Contract
    db.run("INSERT INTO Contracts (request_id, offer_id, mentor_id, learner_id, status, started_at, completed_at) VALUES (" +
           to_string(reqId) + ", " + to_string(offer.id) + ", " + to_string(mentor) + ", " + to_string(learner) +
           ", '" + status + "', NOW() - INTERVAL " + to_string(startAgo) + " DAY, " + completedAt + ")");
    long long cid = db.lastId();

    // (d) Chuyển Token (chỉ lớp giá 1 Token)
    if (offer.cost == 1) {
        addTokenTx(db, learner, cid, -1, "Contract_Spend");
        tokens[learner]--;
        if (kind == "cancelled") {                    // hủy thì hoàn Token cho learner
            addTokenTx(db, learner, cid, 1, "Refund");
            tokens[learner]++;
        } else {                                      // không hủy thì mentor nhận 1 Token
            addTokenTx(db, mentor, cid, 1, "Contract_Earn");
            tokens[mentor]++;
        }
    }

    // (e) Đánh giá
    if (kind == "completed") {                        // cả 2 đã chấm -> lộ điểm
        addReview(db, cid, learner, mentor, rnd(2, 5), true);
        addReview(db, cid, mentor, learner, rnd(2, 5), true);
    }
    if (kind == "expired" && rnd(0, 1) == 1) {        // có thể 1 bên đã chấm sớm
        addReview(db, cid, mentor, learner, rnd(3, 5), false);
    }
    if (kind == "overdue") {                          // mentor chấm đúng hạn, learner chưa chấm
        addReview(db, cid, mentor, learner, rnd(3, 5), false);
    }

    // (f) Cập nhật các luật giữ chỗ cho hợp đồng Active
    if (isActive) {
        activeCount[mentor]++;
        busyOffers.insert(offer.id);
        activePairs.insert({min(mentor, learner), max(mentor, learner)});
        db.run("UPDATE Offers SET status = 'Full' WHERE offer_id = " + to_string(offer.id));
    }
}

// ---------- 6. Yêu cầu đang chờ duyệt (Pending) ----------
void seedPendingRequests(Db& db) {
    int made = 0;
    for (int attempt = 0; attempt < 5000 && made < NUM_PENDING; attempt++) {
        OfferInfo offer = offers[rnd(0, (int)offers.size() - 1)];
        int learner = rnd(1, NUM_USERS);
        if (learner == offer.mentorId) continue;
        if (usedRequests.count({offer.id, learner})) continue;

        db.run("INSERT INTO Requests (offer_id, learner_id, message, status) VALUES (" +
               to_string(offer.id) + ", " + to_string(learner) + ", 'Xin hoc lop nay', 'Pending')");
        usedRequests.insert({offer.id, learner});
        made++;
    }
}

// ---------- 7. Ghi số Token cuối cùng vào bảng Users ----------
void saveTokenBalances(Db& db) {
    for (int i = 1; i <= NUM_USERS; i++) {
        db.run("UPDATE Users SET token_balance = " + to_string(tokens[i]) +
               " WHERE user_id = " + to_string(i));
    }
}

// ---------- 8. Dữ liệu demo cho Worker 3 (quỹ sinh tồn) ----------
// Cho 3 user cuối hết sạch Token và lần giao dịch cuối cách đây 31 ngày.
void seedSurvivalDemo(Db& db) {
    string ids = "(" + to_string(NUM_USERS - 2) + ", " + to_string(NUM_USERS - 1) + ", " + to_string(NUM_USERS) + ")";
    db.run("UPDATE Users SET token_balance = 0 WHERE user_id IN " + ids);
    db.run("UPDATE Token_Transactions SET created_at = NOW() - INTERVAL 31 DAY WHERE user_id IN " + ids);
}

int main() {
    srand((unsigned)time(nullptr));
    Db db;

    cout << "Xoa du lieu cu..." << endl;
    clearAll(db);

    db.begin();   // gom tất cả INSERT vào 1 transaction cho nhanh
    seedUsers(db);
    seedCategories(db);
    seedMentorsAndOffers(db);
    for (int i = 0; i < NUM_CONTRACTS; i++) createContract(db, kindOf(i));
    seedPendingRequests(db);
    saveTokenBalances(db);
    seedSurvivalDemo(db);
    db.commit();

    cout << "Xong! Da sinh " << NUM_USERS << " user, " << offers.size() << " offer, hop dong va yeu cau." << endl;
    return 0;
}
