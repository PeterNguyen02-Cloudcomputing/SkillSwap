// workers.h - 3 tiến trình chạy ngầm của SkillSwap (phần việc của thành viên C)
//
//   Worker 1: hợp đồng hết hạn      -> gửi thông báo "có 48 giờ để đánh giá"
//   Worker 2: quá 48 giờ chưa chấm  -> phạt người trễ, tự ghi 5 sao cho người đúng hạn
//   Worker 3: kinh tế               -> tặng Token sinh tồn + chốt top 25% Elite hàng tháng
//
// Cách dùng trong main của app (Crow/Drogon):   startWorkers();
#pragma once
#include "db.h"
#include <chrono>
#include <ctime>
#include <thread>
using namespace std;

// ===== Các hằng số cấu hình =====
const int WORKER_SLEEP_SECONDS = 60;   // mỗi worker nghỉ bao lâu giữa 2 lần quét
const int REVIEW_HOURS = 48;           // thời hạn chấm điểm sau khi hợp đồng hết hạn
const int SURVIVAL_DAYS = 30;          // 0 Token sau 30 ngày thì được tặng 1 Token
const string PENALTY = "1.00";         // số điểm Reputation bị trừ khi chấm trễ

// Thời điểm hợp đồng hết hạn = ngày bắt đầu + số ngày cam kết của Offer.
// (câu SQL nào dùng cũng phải JOIN: Contracts c JOIN Offers o)
const string END_TIME = "DATE_ADD(c.started_at, INTERVAL o.duration_days DAY)";

inline void sleepSeconds(int s) {
    this_thread::sleep_for(chrono::seconds(s));
}

// ---------------------------------------------------------------
// Các hàm nhỏ dùng chung
// ---------------------------------------------------------------

// Gửi 1 thông báo cho user (nội dung không được chứa dấu nháy ')
inline void sendNotification(Db& db, const string& userId, const string& text) {
    db.run("INSERT INTO Notifications (user_id, content) VALUES (" + userId + ", '" + text + "')");
}

// User này đã nộp đánh giá cho hợp đồng chưa?
inline bool hasReviewed(Db& db, const string& cid, const string& userId) {
    string n = db.scalar("SELECT COUNT(*) FROM Reviews WHERE contract_id = " + cid +
                         " AND reviewer_id = " + userId);
    return n == "1";
}

// ---------------------------------------------------------------
// WORKER 1: hợp đồng hết hạn -> nhắc đánh giá
// ---------------------------------------------------------------
// Bảng Contracts chưa có trạng thái 'Awaiting_Review', nên hợp đồng nào
// "còn Active nhưng đã quá hạn" chính là hợp đồng đang chờ đánh giá.
// Giao diện cũng dựa vào điều kiện này để bung Popup ép chấm điểm.
inline void checkExpiredContracts(Db& db) {
    auto rows = db.select(
        "SELECT c.contract_id, c.mentor_id, c.learner_id "
        "FROM Contracts c JOIN Offers o ON c.offer_id = o.offer_id "
        "WHERE c.status = 'Active' AND " + END_TIME + " <= NOW()");

    for (auto& r : rows) {
        string cid = r[0], mentor = r[1], learner = r[2];
        string tag = "[HD #" + cid + "][HET HAN]";   // dấu hiệu để không nhắc 2 lần

        string seen = db.scalar("SELECT COUNT(*) FROM Notifications WHERE user_id = " + mentor +
                                " AND content LIKE '" + tag + "%'");
        if (seen != "0") continue;   // đã nhắc rồi

        string msg = tag + " Khe uoc da ket thuc. Ban co " + to_string(REVIEW_HOURS) +
                     " gio de danh gia doi tac.";
        sendNotification(db, mentor, msg);
        sendNotification(db, learner, msg);
        cout << "[Worker 1] Hop dong #" << cid << " het han -> da nhac danh gia" << endl;
    }
}

// ---------------------------------------------------------------
// WORKER 2: quá 48 giờ mà chưa chấm điểm -> phạt
// ---------------------------------------------------------------

// Phạt người chấm trễ: trừ Reputation (không để âm), tăng nợ đánh giá, ghi log, báo tin
inline void punish(Db& db, const string& cid, const string& userId) {
    db.run("UPDATE Users SET reputation_score = GREATEST(reputation_score - " + PENALTY + ", 0), "
           "review_debt_count = review_debt_count + 1 WHERE user_id = " + userId);
    db.run("INSERT INTO Reputation_Log (user_id, contract_id, score_change, reason) VALUES (" +
           userId + ", " + cid + ", -" + PENALTY + ", 'Cham tre danh gia qua 48h')");
    sendNotification(db, userId,
        "[HD #" + cid + "][PHAT] CANH BAO: Ban bi tru 1 Reputation do qua han danh gia. "
        "Tinh nang tim lop tam khoa.");
}

// Bảo vệ người tử tế: tự ghi 5 sao từ người chấm trễ cho người đã nộp đúng hạn
inline void autoFiveStar(Db& db, const string& cid, const string& lateUser, const string& onTimeUser) {
    db.run("INSERT INTO Reviews (contract_id, reviewer_id, reviewee_id, rating, comment, is_revealed) VALUES (" +
           cid + ", " + lateUser + ", " + onTimeUser + ", 5, 'Tu dong 5 sao do doi tac khong danh gia', TRUE)");
}

inline void punishLateReviewers(Db& db) {
    // Hợp đồng còn Active và đã quá hạn + 48 giờ
    auto rows = db.select(
        "SELECT c.contract_id, c.mentor_id, c.learner_id "
        "FROM Contracts c JOIN Offers o ON c.offer_id = o.offer_id "
        "WHERE c.status = 'Active' AND "
        "DATE_ADD(" + END_TIME + ", INTERVAL " + to_string(REVIEW_HOURS) + " HOUR) <= NOW()");

    for (auto& r : rows) {
        string cid = r[0], mentor = r[1], learner = r[2];
        bool mentorDone = hasReviewed(db, cid, mentor);
        bool learnerDone = hasReviewed(db, cid, learner);

        db.begin();
        if (!mentorDone) punish(db, cid, mentor);
        if (!learnerDone) punish(db, cid, learner);

        if (mentorDone && !learnerDone) autoFiveStar(db, cid, learner, mentor);
        if (learnerDone && !mentorDone) autoFiveStar(db, cid, mentor, learner);

        // Chốt sổ: mở khóa điểm (đánh giá mù kép) và đóng hợp đồng
        db.run("UPDATE Reviews SET is_revealed = TRUE WHERE contract_id = " + cid);
        db.run("UPDATE Contracts SET status = 'Completed', completed_at = NOW() WHERE contract_id = " + cid);
        db.commit();
        cout << "[Worker 2] Hop dong #" << cid << " qua han -> da phat va chot so" << endl;
    }
}

// ---------------------------------------------------------------
// WORKER 3a: quỹ sinh tồn
// ---------------------------------------------------------------
// Bảng Users chưa có cột last_login, nên dùng quy tắc tương đương:
// user có 0 Token và lần biến động Token gần nhất đã cách đây >= 30 ngày.
// (Mỗi lần tặng cũng ghi vào Token_Transactions nên tháng sau mới tặng tiếp.)
inline void giveSurvivalToken(Db& db) {
    auto rows = db.select(
        "SELECT u.user_id FROM Users u WHERE u.token_balance = 0 AND "
        "COALESCE((SELECT MAX(t.created_at) FROM Token_Transactions t WHERE t.user_id = u.user_id), "
        "u.created_at) <= NOW() - INTERVAL " + to_string(SURVIVAL_DAYS) + " DAY");

    for (auto& r : rows) {
        string userId = r[0];
        db.begin();
        db.run("UPDATE Users SET token_balance = token_balance + 1 WHERE user_id = " + userId);
        db.run("INSERT INTO Token_Transactions (user_id, contract_id, amount, transaction_type) "
               "VALUES (" + userId + ", NULL, 1, 'Subsidy')");
        sendNotification(db, userId, "He thong tang ban 1 Token Skill sinh ton.");
        db.commit();
        cout << "[Worker 3] Tang 1 Token cho user #" << userId << endl;
    }
}

// ---------------------------------------------------------------
// WORKER 3b: chốt Elite = top 25% Reputation
// ---------------------------------------------------------------
// Cờ Elite nằm ở Mentor_Profile.is_elite_mentor nên chỉ user có hồ sơ Mentor mới được gắn.
inline void updateEliteRank(Db& db) {
    int total = atoi(db.scalar("SELECT COUNT(*) FROM Users").c_str());
    if (total == 0) return;

    int topCount = (total + 3) / 4;   // 25% số user, làm tròn lên
    // Điểm của người đứng thứ topCount = ngưỡng để vào top 25%
    string threshold = db.scalar("SELECT reputation_score FROM Users "
                                 "ORDER BY reputation_score DESC LIMIT 1 OFFSET " + to_string(topCount - 1));
    if (threshold == "") return;

    db.begin();
    db.run("UPDATE Mentor_Profile SET is_elite_mentor = FALSE");   // reset hết, ai tụt hạng sẽ mất cờ
    db.run("UPDATE Mentor_Profile SET is_elite_mentor = TRUE WHERE mentor_id IN "
           "(SELECT user_id FROM Users WHERE reputation_score >= " + threshold +
           " AND reputation_score > 0)");                            // điểm 0 thì không được tính
    db.commit();
    cout << "[Worker 3] Da chot Elite, nguong Reputation = " << threshold << endl;
}

// ---------------------------------------------------------------
// Vòng lặp của từng thread: mỗi thread có KẾT NỐI DB riêng
// ---------------------------------------------------------------
inline void worker1() {
    Db db;
    while (true) {
        checkExpiredContracts(db);
        sleepSeconds(WORKER_SLEEP_SECONDS);
    }
}

inline void worker2() {
    Db db;
    while (true) {
        punishLateReviewers(db);
        sleepSeconds(WORKER_SLEEP_SECONDS);
    }
}

inline void worker3() {
    Db db;
    int lastMonth = -1;   // tháng đã chốt Elite gần nhất
    while (true) {
        giveSurvivalToken(db);

        time_t now = time(nullptr);
        int thisMonth = localtime(&now)->tm_mon;
        if (thisMonth != lastMonth) {   // sang tháng mới (hoặc mới khởi động) thì chốt Elite
            updateEliteRank(db);
            lastMonth = thisMonth;
        }
        sleepSeconds(WORKER_SLEEP_SECONDS);
    }
}

// Gọi 1 lần trong main(): bật 3 thread chạy nền
inline void startWorkers() {
    thread(worker1).detach();
    thread(worker2).detach();
    thread(worker3).detach();
    cout << "Da bat 3 worker chay ngam." << endl;
}
